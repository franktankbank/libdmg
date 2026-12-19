#include "CacheZone.hpp"
#include "HFSBTree.hpp"
#include "HFSBTreeNode.hpp"
#include "HFSFork.hpp"
#include "HFSVolume.hpp"
#include "Reader.hpp"
#include "fastunicodecompare.hpp"
#include "hfsplus.hpp"
#include <HFSCatalogBTree.hpp>
#include <algorithm>
#include <be.hpp>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <exceptions.hpp>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <unichar.hpp>
#include <utility>
#include <vector>
static const int MAX_SYMLINKS = 50;

HFSCatalogBTree::HFSCatalogBTree(std::shared_ptr<HFSFork> fork,
                                 HFSVolume *volume,
                                 const std::shared_ptr<CacheZone> &zone)
    : HFSBTree(std::move(fork), zone, "Catalog"), m_volume(volume) {
    HFSPlusCatalogFileOrFolder ff{};
    int const rv = stat(std::string("\0\0\0\0HFS+ Private Data", 21), &ff);
    if (rv == 0) {
        m_hardLinkDirID = be(ff.folder.folderID);
    }
}

auto HFSCatalogBTree::isCaseSensitive() const -> bool {
    return m_volume->isHFSX() &&
           m_header.keyCompareType == KeyCompareType::kHFSBinaryCompare;
}

auto HFSCatalogBTree::caseInsensitiveComparator(const Key *indexKey,
                                                const Key *desiredKey) -> int {
    const auto *catIndexKey =
        reinterpret_cast<const HFSPlusCatalogKey *>(indexKey);
    const auto *catDesiredKey =
        reinterpret_cast<const HFSPlusCatalogKey *>(desiredKey);

    if (be(catDesiredKey->parentID) < be(catIndexKey->parentID)) {
        return 1;
    }
    if (be(catDesiredKey->parentID) > be(catIndexKey->parentID)) {
        return -1;
    }

    // Hack for "\0\0\0\0HFS+ Private Data" which should come as last in
    // ordering (issue #11)
    auto const firstIndex =
        static_cast<uint16_t>((catIndexKey->nodeName.string.at(0) << 8) |
                              catIndexKey->nodeName.string.at(1));
    auto const firstDesired =
        static_cast<uint16_t>((catDesiredKey->nodeName.string.at(0) << 8) |
                              catDesiredKey->nodeName.string.at(1));
    if (firstIndex == 0) {
        return 1;
    }
    if (firstDesired == 0) {
        return -1;
    }

    return FastUnicodeCompare(
        const_cast<uint16_t *>(catIndexKey->nodeName.string.data()),
        be(catIndexKey->nodeName.length),
        const_cast<uint16_t *>(catDesiredKey->nodeName.string.data()),
        be(catDesiredKey->nodeName.length));
}

auto HFSCatalogBTree::caseSensitiveComparator(const Key *indexKey,
                                              const Key *desiredKey) -> int {
    const auto *catIndexKey =
        reinterpret_cast<const HFSPlusCatalogKey *>(indexKey);
    const auto *catDesiredKey =
        reinterpret_cast<const HFSPlusCatalogKey *>(desiredKey);

    if (be(catDesiredKey->parentID) < be(catIndexKey->parentID)) {
        return 1;
    }
    if (be(catDesiredKey->parentID) > be(catIndexKey->parentID)) {
        return -1;
    }

    uint16_t const indexLength = be(catIndexKey->nodeName.length);
    uint16_t const desiredLength = be(catDesiredKey->nodeName.length);
    uint16_t const minLength = std::min(indexLength, desiredLength);

    int const cmp = memcmp(catIndexKey->nodeName.string.data(),
                           catDesiredKey->nodeName.string.data(),
                           static_cast<size_t>(minLength * 2));
    if (cmp != 0) {
        return cmp;
    }
    return static_cast<int>(indexLength) - static_cast<int>(desiredLength);
}

auto HFSCatalogBTree::idOnlyComparator(const Key *indexKey,
                                       const Key *desiredKey) -> int {
    const auto *catIndexKey =
        reinterpret_cast<const HFSPlusCatalogKey *>(indexKey);
    const auto *catDesiredKey =
        reinterpret_cast<const HFSPlusCatalogKey *>(desiredKey);

    if (be(catDesiredKey->parentID) > be(catIndexKey->parentID)) {
        return -1;
    }
    if (be(catIndexKey->parentID) > be(catDesiredKey->parentID)) {
        return 1;
    }
    return 0;
}

auto HFSCatalogBTree::listDirectory(
    const std::string &path,
    std::map<std::string, std::shared_ptr<HFSPlusCatalogFileOrFolder>>
        &contents) -> int {
    HFSPlusCatalogFileOrFolder dir{};
    int rv = 0;
    std::vector<std::shared_ptr<HFSBTreeNode>> leaves;
    HFSPlusCatalogKey key{};
    std::map<std::string, std::shared_ptr<HFSPlusCatalogFileOrFolder>>
        beContents;

    contents.clear();

    // determine the CNID of the directory
    rv = stat(path, &dir);
    if (rv != 0) {
        return rv;
    }

    if (be(dir.folder.recordType) != RecordType::kHFSPlusFolderRecord) {
        return -ENOTDIR;
    }

    // find leaves that may contain directory elements
    key.parentID = dir.folder.folderID;
    leaves = findLeafNodes(reinterpret_cast<Key *>(&key), idOnlyComparator);

    for (const std::shared_ptr<HFSBTreeNode> &leafPtr : leaves) {
        // std::cerr << "**** Looking for elems with CNID " << be(key.parentID)
        // << std::endl;
        appendNameAndHFSPlusCatalogFileOrFolderFromLeafForParentId(
            leafPtr, be(key.parentID), beContents);
    }

    for (auto const &beContent : beContents) {
        std::string filename = beContent.first;

        /* Filter out :
         * - "\0\0\0\0HFS+ Private Data" (truth is, every filename whose first
         * char is \0 will be filtered out)
         * - ".HFS+ Private Directory Data\r"
         * - ".journal"
         * - ".journal_info_block"
         * from root directory
         */
        if (be(dir.folder.folderID) !=
                static_cast<uint8_t>(kHFS::kHFSRootFolderID) ||
            (filename.at(0) != 0 &&
             filename != ".HFS+ Private Directory Data\r" &&
             filename != ".journal" && filename != ".journal_info_block")) {
            replaceChars(
                filename, '/',
                ':'); // Issue #36: / and : have swapped meaning in HFS+
            contents[filename] = beContent.second;
        }
    }

    return 0;
}

namespace {
void split(const std::string &s, char delim, std::vector<std::string> &elems) {
    std::stringstream ss(s);
    std::string item;

    while (std::getline(ss, item, delim)) {
        elems.push_back(item);
    }
}
} // namespace

auto HFSCatalogBTree::findHFSPlusCatalogFileOrFolderForParentIdAndName(
    HFSCatalogNodeID parentID, const std::string &elem)
    -> std::shared_ptr<HFSPlusCatalogFileOrFolder> {
    HFSPlusCatalogKey key{};
    key.parentID = htobe32(parentID);
    std::vector<std::shared_ptr<HFSBTreeNode>> leaves;
    leaves = findLeafNodes(reinterpret_cast<Key *>(&key), idOnlyComparator);
    std::map<std::string, std::shared_ptr<HFSPlusCatalogFileOrFolder>>
        beContents;
    for (const std::shared_ptr<HFSBTreeNode> &leafPtr : leaves) {
        // std::cerr << "**** Looking for elems with CNID " << be(key.parentID)
        // << std::endl;
        appendNameAndHFSPlusCatalogFileOrFolderFromLeafForParentIdAndName(
            leafPtr, be(key.parentID), elem, beContents);
    }
    if (beContents.empty()) {
        return nullptr;
    }
    if (beContents.size() > 1) {
        throw io_error("Multiple records with same name");
    }

    return beContents.begin()->second;
}

auto HFSCatalogBTree::volumeName() -> std::string {
    // The root folder is the only record whose parent is kHFSRootParentID, and
    // its key carries the volume name.
    HFSPlusCatalogKey key{};
    key.parentID = htobe32(static_cast<uint8_t>(kHFS::kHFSRootParentID));

    for (const std::shared_ptr<HFSBTreeNode> &leafPtr :
         findLeafNodes(reinterpret_cast<Key *>(&key), idOnlyComparator)) {
        for (int i = 0; std::cmp_less(i, leafPtr->recordCount()); i++) {
            auto const *recordKey = leafPtr->getRecordKey<HFSPlusCatalogKey>(i);
            auto const *ff =
                leafPtr->getRecordData<HFSPlusCatalogFileOrFolder>(i);

            if (be(recordKey->parentID) ==
                    static_cast<uint8_t>(kHFS::kHFSRootParentID) &&
                be(ff->folder.recordType) == RecordType::kHFSPlusFolderRecord &&
                be(ff->folder.folderID) ==
                    static_cast<uint8_t>(kHFS::kHFSRootFolderID)) {
                return UnicharToString(recordKey->nodeName);
            }
        }
    }

    throw io_error("The catalog has no root folder");
}

auto HFSCatalogBTree::stat(std::string path, HFSPlusCatalogFileOrFolder *s)
    -> int {
    std::vector<std::string> elems;
    std::shared_ptr<HFSBTreeNode> const leafNodePtr;
    std::shared_ptr<HFSPlusCatalogFileOrFolder> last = nullptr;

    memset(s, 0, sizeof(*s));

    if (path.starts_with('/')) {
        path = path.substr(1);
    }
    if (!path.empty() && path.ends_with('/')) {
        path = path.substr(0, path.length() - 1);
    }

    // The catalog does not change while the volume is open, and one file is
    // looked up by path repeatedly (attributes, extended attributes, open),
    // each time walking the tree from the root.
    auto const cached = m_statCache.find(path);
    if (cached != m_statCache.end()) {
        *s = cached->second;
        return 0;
    }

    elems.emplace_back();
    split(path, '/', elems);

    for (auto elem : elems) {
        replaceChars(elem, ':',
                     '/'); // Issue #36: / and : have swapped meaning in HFS+

        HFSCatalogNodeID const parentID =
            last ? be(last->folder.folderID)
                 : static_cast<uint8_t>(kHFS::kHFSRootParentID);

        last = findHFSPlusCatalogFileOrFolderForParentIdAndName(parentID, elem);
        if (last == nullptr) {
            return -ENOENT;
        }
    }
    if (be(last->file.userInfo.fileType) ==
            static_cast<uint32_t>(kHardLink::kHardLinkFileType) &&
        m_hardLinkDirID != 0) {
        std::string iNodePath;
        iNodePath += "iNode";
        iNodePath +=
            std::to_string(be(last->file.permissions.special.iNodeNum));
        std::shared_ptr<HFSPlusCatalogFileOrFolder> const leafNodeHl =
            findHFSPlusCatalogFileOrFolderForParentIdAndName(m_hardLinkDirID,
                                                             iNodePath);
        if (leafNodeHl != nullptr) {
            last = leafNodeHl;
        }
    }
    *s = *last;

    if (m_statCache.size() >= MAX_STAT_CACHE_ENTRIES) {
        m_statCache.clear();
    }
    m_statCache.emplace(path, *last);

    return 0;
}

void HFSCatalogBTree::
    appendNameAndHFSPlusCatalogFileOrFolderFromLeafForParentId(
        const std::shared_ptr<HFSBTreeNode> &leafNodePtr, HFSCatalogNodeID cnid,
        std::map<std::string, std::shared_ptr<HFSPlusCatalogFileOrFolder>>
            &map) {
    appendNameAndHFSPlusCatalogFileOrFolderFromLeafForParentIdAndName(
        leafNodePtr, cnid, "", map);
}

void HFSCatalogBTree::
    appendNameAndHFSPlusCatalogFileOrFolderFromLeafForParentIdAndName(
        const std::shared_ptr<HFSBTreeNode> &leafNodePtr, HFSCatalogNodeID cnid,
        const std::string &name,
        std::map<std::string, std::shared_ptr<HFSPlusCatalogFileOrFolder>> &map)
        const {
    for (int i = 0; std::cmp_less(i, leafNodePtr->recordCount()); i++) {
        HFSPlusCatalogKey const *recordKey = nullptr;
        HFSPlusCatalogFileOrFolder *ff = nullptr;
        RecordType recType{};

        recordKey = leafNodePtr->getRecordKey<HFSPlusCatalogKey>(i);
        ff = leafNodePtr->getRecordData<HFSPlusCatalogFileOrFolder>(i);

        recType = be(ff->folder.recordType);

        switch (recType) {
        case RecordType::kHFSPlusFolderRecord:
        case RecordType::kHFSPlusFileRecord: {

            // do NOT skip "\0\0\0\0HFS+ Private Data", we need it to get is
            // folderID in constructor
            if (be(recordKey->parentID) == cnid) {
                bool equal = name.empty();
                if (!equal) {
                    if (isCaseSensitive()) {
                        equal = EqualCase(recordKey->nodeName, name);
                    } else {
                        equal = EqualNoCase(recordKey->nodeName, name);
                    }
                }

                if (equal) {
                    std::string const name =
                        UnicharToString(recordKey->nodeName);
                    map[name] = std::shared_ptr<HFSPlusCatalogFileOrFolder>(
                        leafNodePtr, ff); // retain leafPtr, act as a
                                          // HFSPlusCatalogFileOrFolder
                }
            }
            break;
        }
        case RecordType::kHFSPlusFolderThreadRecord:
        case RecordType::kHFSPlusFileThreadRecord:
            break;
        case RecordType::kInvalid:
            (void)0;
        }
    }
}

auto HFSCatalogBTree::appleToUnixTime(uint32_t apple) -> time_t {
    const time_t offset = 2082844800L; // Nb of seconds between 1st January 1904
                                       // 12:00:00 and unix epoch
    if (apple == 0) {
        return 0; // 0 stays 0, even if it change the date from 1904 to 1970.
    }
    // Force time to wrap around and stay positive number. That's how Mac does
    // it. File from before 70 will have date in the future. Example : Time
    // value 2082844799, that should be Dec 31st 12:59:59 PM will become
    // February 7th 2106 6:28:15 AM.
    return static_cast<uint32_t>(apple - offset);
}

auto HFSCatalogBTree::openFile(const std::string &path,
                               std::shared_ptr<Reader> &forkOut,
                               bool resourceFork) -> int {
    HFSPlusCatalogFileOrFolder ff{};
    int rv = 0;

    forkOut.reset();

    rv = stat(path, &ff);
    if (rv < 0) {
        return rv;
    }

    if (be(ff.folder.recordType) != RecordType::kHFSPlusFileRecord) {
        return -EISDIR;
    }

    forkOut = std::make_shared<HFSFork>(
        m_volume, resourceFork ? ff.file.resourceFork : ff.file.dataFork,
        be(ff.file.fileID), resourceFork);

    return 0;
}

void HFSCatalogBTree::replaceChars(std::string &str, char oldChar,
                                   char newChar) {
    size_t pos = 0;

    while ((pos = str.find(oldChar, pos)) != std::string::npos) {
        str.at(pos) = newChar;
        pos++;
    }
}
