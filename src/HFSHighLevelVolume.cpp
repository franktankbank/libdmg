#include "CacheZone.hpp"
#include "HFSCatalogBTree.hpp"
#include "HFSVolume.hpp"
#include "Reader.hpp"
#include "be.hpp"
#include "hfsplus.hpp"
#include <CachedReader.hpp>
#include <HFSAttributeBTree.hpp>
#include <HFSHighLevelVolume.hpp>
#include <HFSZlibReader.hpp>
#include <MemoryReader.hpp>
#include <ResourceFork.hpp>
#include <algorithm>
#include <array>
#include <cassert>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <decmpfs.hpp>
#include <exceptions.hpp>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <sys/_types/_dev_t.h>
#include <sys/_types/_off_t.h>
#include <sys/_types/_s_ifmt.h>
#include <sys/stat.h>
#include <utility>
#include <vector>

constexpr std::string_view RESOURCE_FORK_SUFFIX = "#..namedfork#rsrc";
constexpr std::string_view XATTR_RESOURCE_FORK = "com.apple.ResourceFork";
constexpr std::string_view XATTR_FINDER_INFO = "com.apple.FinderInfo";

HFSHighLevelVolume::HFSHighLevelVolume(std::shared_ptr<HFSVolume> volume)
    : m_volume(std::move(volume)) {
    uint64_t const volumeSize = this->volumeSize();
    if (volumeSize < static_cast<uint64_t>(50 * 1024 * 1024)) {
        // limit cache sizes to volume size
        m_volume->getFileZone()->setMaxBlocks(volumeSize /
                                              CacheZone::BLOCK_SIZE / 2);
        m_volume->getBtreeZone()->setMaxBlocks(volumeSize /
                                               CacheZone::BLOCK_SIZE / 2);
    }

    m_tree = m_volume->rootCatalogTree();
}

namespace {
auto string_endsWith(const std::string &str, const std::string &what) -> bool {
    if (str.size() < what.size()) {
        return false;
    }
    return str.ends_with(what);
}
} // namespace

auto HFSHighLevelVolume::listDirectory(const std::string &path)
    -> std::map<std::string, struct stat> {
    std::map<std::string, std::shared_ptr<HFSPlusCatalogFileOrFolder>> contents;
    std::map<std::string, struct stat> rv;
    int err = 0;

    err = m_tree->listDirectory(path, contents);

    if (err != 0) {
        throw file_not_found_error(path);
    }

    for (auto const &content : contents) {
        struct stat st{};
        hfs_nativeToStat_decmpfs(
            *content.second, &st,
            string_endsWith(content.first, std::string(RESOURCE_FORK_SUFFIX)));

        rv[content.first] = st;
    }

    return rv;
}

auto HFSHighLevelVolume::stat(const std::string &path) -> struct stat {
    HFSPlusCatalogFileOrFolder ff{};
    std::string spath = path;
    int rv = 0;
    bool resourceFork = false;
    struct stat stat{};

    if (string_endsWith(path, std::string(RESOURCE_FORK_SUFFIX))) {
        spath.resize(spath.length() - (RESOURCE_FORK_SUFFIX.length() - 1));
        resourceFork = true;
    }

    rv = m_tree->stat(spath, &ff);
    if (rv != 0) {
        throw file_not_found_error(spath);
    }

    hfs_nativeToStat_decmpfs(ff, &stat, resourceFork);

    return stat;
}

void HFSHighLevelVolume::hfs_nativeToStat_decmpfs(
    const HFSPlusCatalogFileOrFolder &ff, struct stat *stat,
    bool resourceFork) {
    assert(stat != nullptr);

    hfs_nativeToStat(ff, stat, resourceFork);

    // Compressed FS support
    if (((ff.file.permissions.ownerFlags & HFS_PERM_OFLAG_COMPRESSED) != 0) &&
        (stat->st_size == 0)) {
        decmpfs_disk_header const *hdr = nullptr;
        std::vector<uint8_t> xattrData;

        hdr = get_decmpfs(be(ff.file.fileID), xattrData);

        if (hdr != nullptr) {
            stat->st_size = static_cast<off_t>(hdr->uncompressed_size);
        }
    }
}

auto HFSHighLevelVolume::openFile(const std::string &path)
    -> std::shared_ptr<Reader> {
    std::shared_ptr<Reader> file;
    std::string spath = path;
    int rv = 0;
    bool resourceFork = false;
    bool compressed = false;
    HFSPlusCatalogFileOrFolder ff{};

    if (string_endsWith(path, std::string(RESOURCE_FORK_SUFFIX))) {
        spath.resize(spath.length() - (RESOURCE_FORK_SUFFIX.length() - 1));
        resourceFork = true;
    }

    if (!resourceFork) {
        // stat
        rv = m_tree->stat(spath, &ff);
        compressed =
            ((ff.file.permissions.ownerFlags & HFS_PERM_OFLAG_COMPRESSED) != 0);
    }

    if (rv != 0) {
        throw file_not_found_error(path);
    }

    if (!compressed) {
        rv = m_tree->openFile(spath, file, resourceFork);

        if (rv != 0) {
            throw file_not_found_error(path);
        }
    } else {
        decmpfs_disk_header *hdr = nullptr;
        std::vector<uint8_t> holder;

        hdr = get_decmpfs(be(ff.file.fileID), holder);

        if (hdr == nullptr) {
            throw file_not_found_error(path);
        }

        switch (DecmpfsCompressionType(hdr->compression_type)) {
        case DecmpfsCompressionType::UncompressedInline:
            file = std::make_shared<MemoryReader>(hdr->attr_bytes.data(),
                                                  hdr->uncompressed_size);
            break;
        case DecmpfsCompressionType::CompressedInline:
            file = std::make_shared<MemoryReader>(hdr->attr_bytes.data(),
                                                  holder.size() - 16);
            file = std::make_shared<HFSZlibReader>(file, hdr->uncompressed_size,
                                                   true);
            break;
        case DecmpfsCompressionType::CompressedResourceFork: {
            rv = m_tree->openFile(spath, file, true);
            if (rv == 0) {
                std::unique_ptr<ResourceFork> rsrc(new ResourceFork(file));
                file = rsrc->getResource(DECMPFS_MAGIC, DECMPFS_ID);

                if (file) {
                    file = std::make_shared<HFSZlibReader>(
                        file, hdr->uncompressed_size);
                } else {
                    throw function_not_implemented_error(
                        "Could not find decmpfs resource in resource fork");
                }
            }
            break;
        }
        default: {
            std::array<char, 128> msg{};
            snprintf(msg.data(), msg.size(), "Unknown compression type: %u",
                     static_cast<unsigned int>(hdr->compression_type));
            throw function_not_implemented_error(msg.data());
        }
        }
    }

    file = std::make_shared<CachedReader>(file, m_volume->getFileZone(), path);

    return file;
}

void getXattrFinderInfo(const HFSPlusCatalogFileOrFolder &ff,
                        std::array<uint8_t, 32> buf) {
    FileInfo &newUserInfo = (*(reinterpret_cast<FileInfo *>(buf.data())));
    FolderInfo &newFolderInfo = (*(reinterpret_cast<FolderInfo *>(buf.data())));
    ExtendedFileInfo &newFinderInfo(
        *(reinterpret_cast<ExtendedFileInfo *>(buf.data() + 16)));
    ExtendedFolderInfo &newExtendedFolderInfo(
        *(reinterpret_cast<ExtendedFolderInfo *>(buf.data() + 16)));
    if (be(ff.file.recordType) == RecordType::kHFSPlusFileRecord) {
        // Push finder only if there is non zero data in it, excepted
        // non-exposed field.
        newUserInfo = ff.file.userInfo;
        if (be(newUserInfo.fileType) ==
            static_cast<uint32_t>(kSymLink::kSymLinkFileType)) {
            memset(&newUserInfo.fileType, 0, sizeof(newUserInfo.fileType));
        } else {
            newUserInfo.fileType = newUserInfo.fileType;
        }
        if (be(newUserInfo.fileCreator) ==
            static_cast<uint32_t>(kSymLink::kSymLinkCreator)) {
            memset(&newUserInfo.fileCreator, 0,
                   sizeof(newUserInfo.fileCreator));
        } else {
            newUserInfo.fileCreator = newUserInfo.fileCreator;
        }

        newFinderInfo = ff.file.finderInfo;
        newFinderInfo.document_id = 0;
        newFinderInfo.date_added = 0;
        newFinderInfo.write_gen_counter = 0;
    } else {
        // Folder don't hace ressource fork
        // Push finder only if there is non zero data in it, excepted
        // non-exposed field.
        newFolderInfo = ff.folder.userInfo;
        newExtendedFolderInfo = ff.folder.finderInfo;
        newExtendedFolderInfo.document_id = 0;
        newExtendedFolderInfo.date_added = 0;
        newExtendedFolderInfo.write_gen_counter = 0;
    }
}

auto HFSHighLevelVolume::listXattr(const std::string &path)
    -> std::vector<std::string> {
    std::vector<std::string> output;
    HFSPlusCatalogFileOrFolder ff{};
    int err = 0;

    // get CNID
    err = m_tree->stat(path, &ff);

    if (err != 0) {
        throw file_not_found_error(path);
    }

    std::array<uint8_t, 32> buf{};
    const std::array<char, 32> zero = {0};
    getXattrFinderInfo(ff, buf);
    if (memcmp(buf.data(), zero.data(), 32) !=
        0) { // push FinderInfo only is non zero
        output.emplace_back(XATTR_FINDER_INFO);
    }

    // Push ressource fork only if there is one
    if (be(ff.folder.recordType) == RecordType::kHFSPlusFileRecord &&
        ff.file.resourceFork.logicalSize != 0 &&
        ((ff.file.permissions.ownerFlags & HFS_PERM_OFLAG_COMPRESSED) == 0)) {
        output.emplace_back(XATTR_RESOURCE_FORK);
    }

    if (m_volume->attributes() != nullptr) {
        for (const auto &kv :
             m_volume->attributes()->getattr(be(ff.file.fileID))) {
            if (((ff.file.permissions.ownerFlags & HFS_PERM_OFLAG_COMPRESSED) ==
                 0) ||
                kv.first != "com.apple.decmpfs") {
                output.push_back(kv.first);
            }
        }
    }

    return output;
}

auto HFSHighLevelVolume::getXattr(const std::string &path,
                                  const std::string &name)
    -> std::vector<uint8_t> {
    int rv = 0;
    std::string spath = path;
    std::vector<uint8_t> output;

    if (string_endsWith(spath, std::string(RESOURCE_FORK_SUFFIX))) {
        spath.resize(spath.length() - RESOURCE_FORK_SUFFIX.length());
    }

    if (name == XATTR_RESOURCE_FORK) {
        std::shared_ptr<Reader> file;

        rv = m_tree->openFile(spath, file, true);
        if (rv == -EISDIR) {
            throw operation_not_permitted_error();
        }
        if (rv < 0) {
            throw file_not_found_error(path);
        }

        if (file->length() == 0) {
            throw attribute_not_found_error();
        }

        rv = std::min<int>(std::numeric_limits<int>::max(),
                           static_cast<int>(file->length()));
        output.resize(rv);

        file->read(output.data(), rv, 0);
    } else if (name == XATTR_FINDER_INFO) {
        HFSPlusCatalogFileOrFolder ff{};

        rv = m_tree->stat(spath, &ff);
        if (rv != 0) {
            throw file_not_found_error(spath);
        }

        std::array<uint8_t, 32> buf{};
        const std::array<char, 32> zero = {0};
        getXattrFinderInfo(ff, buf);
        // An item whose FinderInfo is all zeros has none, as listXattr says
        // (macOS: ENOATTR)
        if (memcmp(buf.data(), zero.data(), 32) == 0) {
            throw attribute_not_found_error();
        }
        output.insert(output.end(), reinterpret_cast<uint8_t *>(buf.data()),
                      reinterpret_cast<uint8_t *>(buf.data()) + 32);
    } else {
        HFSPlusCatalogFileOrFolder ff{};

        // get CNID
        rv = m_tree->stat(spath, &ff);

        if (rv != 0) {
            throw file_not_found_error(spath);
        }

        if (m_volume->attributes() == nullptr) {
            throw attribute_not_found_error();
        }
        if (!m_volume->attributes()->getattr(be(ff.file.fileID), name,
                                             output)) {
            throw attribute_not_found_error();
        }
    }

    return output;
}

void HFSHighLevelVolume::hfs_nativeToStat(const HFSPlusCatalogFileOrFolder &ff,
                                          struct stat *stat,
                                          bool resourceFork) {
    assert(stat != nullptr);
    memset(stat, 0, sizeof(*stat));

#if defined(__APPLE__) && !defined(DARLING)
    stat->st_birthtime =
        HFSCatalogBTree::appleToUnixTime(be(ff.file.createDate));
#endif
    stat->st_atime = HFSCatalogBTree::appleToUnixTime(be(ff.file.accessDate));
    stat->st_mtime =
        HFSCatalogBTree::appleToUnixTime(be(ff.file.contentModDate));
    stat->st_ctime =
        HFSCatalogBTree::appleToUnixTime(be(ff.file.attributeModDate));
    stat->st_mode = be(ff.file.permissions.fileMode);
    stat->st_uid = be(ff.file.permissions.ownerID);
    stat->st_gid = be(ff.file.permissions.groupID);
    stat->st_ino = be(ff.file.fileID);
    stat->st_blksize = 512;
    stat->st_nlink = be(ff.file.permissions.special.linkCount);

    if (be(ff.file.recordType) == RecordType::kHFSPlusFileRecord) {
        if (!resourceFork) {
            stat->st_size =
                static_cast<off_t>(be(ff.file.dataFork.logicalSize));
            stat->st_blocks = be(ff.file.dataFork.totalBlocks);
        } else {
            stat->st_size =
                static_cast<off_t>(be(ff.file.resourceFork.logicalSize));
            stat->st_blocks = be(ff.file.resourceFork.totalBlocks);
        }

        if (S_ISCHR(stat->st_mode) || S_ISBLK(stat->st_mode)) {
            stat->st_rdev =
                static_cast<dev_t>(be(ff.file.permissions.special.rawDevice));
        }
    }

    if (stat->st_mode == 0U) {
        if (be(ff.file.recordType) == RecordType::kHFSPlusFileRecord) {
            stat->st_mode = S_IFREG;
            stat->st_mode |= 0444;
        } else {
            stat->st_mode = S_IFDIR;
            stat->st_mode |= 0555;
        }
    }
}

auto HFSHighLevelVolume::get_decmpfs(HFSCatalogNodeID cnid,
                                     std::vector<uint8_t> &holder)
    -> decmpfs_disk_header * {
    HFSAttributeBTree *attributes = m_volume->attributes();
    decmpfs_disk_header *hdr = nullptr;

    if (attributes == nullptr) {
        return nullptr;
    }

    if (!attributes->getattr(cnid, static_cast<std::string>(DECMPFS_XATTR_NAME),
                             holder)) {
        return nullptr;
    }

    if (holder.size() < 16) {
        return nullptr;
    }

    hdr = reinterpret_cast<decmpfs_disk_header *>(holder.data());
    if (hdr->compression_magic != DECMPFS_MAGIC) {
        return nullptr;
    }

    return hdr;
}
