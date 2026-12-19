#include "unicode_helpers.hpp"
#include <CacheZone.hpp>
#include <HFSAttributeBTree.hpp>
#include <HFSBTree.hpp>
#include <HFSBTreeNode.hpp>
#include <HFSFork.hpp>
#include <algorithm>
#include <be.hpp>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <hfsplus.hpp>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <unichar.hpp>
#include <utf8.hpp>
#include <utility>
#include <vector>
HFSAttributeBTree::HFSAttributeBTree(std::shared_ptr<HFSFork> fork,
                                     const std::shared_ptr<CacheZone> &zone)
    : HFSBTree(std::move(fork), zone, "Attribute") {}

auto HFSAttributeBTree::getattr(HFSCatalogNodeID cnid)
    -> std::map<std::string, std::vector<uint8_t>> {
    HFSPlusAttributeKey key{};
    std::vector<std::shared_ptr<HFSBTreeNode>> leaves;
    std::map<std::string, std::vector<uint8_t>> rv;

    memset(&key, 0, sizeof(key));
    key.fileID = htobe32(cnid);

    leaves = findLeafNodes(reinterpret_cast<Key *>(&key), cnidComparator);

    for (std::shared_ptr<HFSBTreeNode> const &leafPtr : leaves) {
        HFSBTreeNode const &leaf = *leafPtr;
        for (int i = 0; std::cmp_less(i, leaf.recordCount()); i++) {
            auto *recordKey = leaf.getRecordKey<HFSPlusAttributeKey>(i);
            HFSPlusAttributeDataInline *data = nullptr;
            std::vector<uint8_t> vecData;
            std::string name;

            if (be(recordKey->fileID) != cnid) {
                continue;
            }

            data = leaf.getRecordData<HFSPlusAttributeDataInline>(i);

            // process data
            if (be(data->recordType) !=
                static_cast<uint32_t>(kHFSPlus::kHFSPlusAttrInlineData)) {
                continue;
            }

            vecData = std::vector<uint8_t>(
                data->attrData.data(), &data->attrData.at(be(data->attrSize)));
            name = UnicharToString(be(recordKey->attrNameLength),
                                   recordKey->attrName.data());

            rv[name] = vecData;
        }
    }

    return rv;
}

auto HFSAttributeBTree::getattr(HFSCatalogNodeID cnid,
                                const std::string &attrName,
                                std::vector<uint8_t> &dataOut) -> bool {
    HFSPlusAttributeKey key{};
    std::shared_ptr<HFSBTreeNode> leafNodePtr;
    std::u16string ucAttrName;
    utf8::unchecked::utf8to16(attrName.begin(), attrName.end(),
                              std::back_inserter(ucAttrName));

    memset(&key, 0, sizeof(key));
    key.fileID = htobe32(cnid);

    key.attrNameLength =
        StringToUnichar(attrName, key.attrName.data(), key.attrName.size());
    key.attrNameLength = htobe16(key.attrNameLength);

    leafNodePtr =
        findLeafNode(reinterpret_cast<Key *>(&key), cnidAttrComparator);
    if (!leafNodePtr) {
        return false;
    }

    HFSBTreeNode const &leafNode = *leafNodePtr; // convenience
    for (int i = 0; std::cmp_less(i, leafNode.recordCount()); i++) {
        auto *recordKey = leafNode.getRecordKey<HFSPlusAttributeKey>(i);
        HFSPlusAttributeDataInline *data = nullptr;

        std::u16string const recAttrName = utf16be_to_native(
            reinterpret_cast<const uint8_t *>(recordKey->attrName.data()),
            be(recordKey->attrNameLength) * 2);

        if (be(recordKey->fileID) == cnid && recAttrName == ucAttrName) {
            data = leafNode.getRecordData<HFSPlusAttributeDataInline>(i);

            // process data
            if (be(data->recordType) !=
                static_cast<uint32_t>(kHFSPlus::kHFSPlusAttrInlineData)) {
                continue;
            }

            dataOut = std::vector<uint8_t>(
                data->attrData.data(), &data->attrData.at(be(data->attrSize)));
            return true;
        }
    }

    return false;
}

auto HFSAttributeBTree::cnidAttrComparator(const Key *indexKey,
                                           const Key *desiredKey) -> int {
    const auto *indexAttributeKey =
        reinterpret_cast<const HFSPlusAttributeKey *>(indexKey);
    const auto *desiredAttributeKey =
        reinterpret_cast<const HFSPlusAttributeKey *>(desiredKey);

    if (be(indexAttributeKey->fileID) > be(desiredAttributeKey->fileID)) {
        return 1;
    }
    if (be(indexAttributeKey->fileID) < be(desiredAttributeKey->fileID)) {
        return -1;
    }

    // Both are UTF-16BE on disk. memcmp gives correct lexicographic order
    // for UTF-16BE without any conversion
    uint16_t const indexLength = be(indexAttributeKey->attrNameLength);
    uint16_t const desiredLength = be(desiredAttributeKey->attrNameLength);
    uint16_t const minLength = std::min(indexLength, desiredLength);

    int const cmp = memcmp(indexAttributeKey->attrName.data(),
                           desiredAttributeKey->attrName.data(),
                           static_cast<size_t>(minLength * 2));
    if (cmp != 0) {
        return cmp;
    }
    return static_cast<int>(indexLength) -
           static_cast<int>(desiredLength); // shorter string sorts first
}

auto HFSAttributeBTree::cnidComparator(const Key *indexKey,
                                       const Key *desiredKey) -> int {
    const auto *indexAttributeKey =
        reinterpret_cast<const HFSPlusAttributeKey *>(indexKey);
    const auto *desiredAttributeKey =
        reinterpret_cast<const HFSPlusAttributeKey *>(desiredKey);

    if (be(indexAttributeKey->fileID) > be(desiredAttributeKey->fileID)) {
        return 1;
    }
    if (be(indexAttributeKey->fileID) < be(desiredAttributeKey->fileID)) {
        return -1;
    }
    return 0;
}
