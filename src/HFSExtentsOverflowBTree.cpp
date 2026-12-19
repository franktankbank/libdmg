#include "CacheZone.hpp"
#include "HFSBTree.hpp"
#include "HFSBTreeNode.hpp"
#include "HFSFork.hpp"
#include "hfsplus.hpp"
#include <HFSExtentsOverflowBTree.hpp>
#include <be.hpp>
#include <cstdint>
#include <exceptions.hpp>
#include <memory>
#include <utility>
#include <vector>

HFSExtentsOverflowBTree::HFSExtentsOverflowBTree(
    std::shared_ptr<HFSFork> fork, const std::shared_ptr<CacheZone> &zone)
    : HFSBTree(std::move(fork), zone, "ExtentsOverflow") {}

void HFSExtentsOverflowBTree::findExtentsForFile(
    HFSCatalogNodeID cnid, bool resourceFork, uint32_t startBlock,
    std::vector<HFSPlusExtentDescriptor> &extraExtents) {
    HFSPlusExtentKey key{};
    std::vector<std::shared_ptr<HFSBTreeNode>> leaves;
    bool first = true;

    key.forkType = resourceFork ? 0xff : 0;
    key.fileID = htobe32(cnid);

    leaves = findLeafNodes(reinterpret_cast<Key *>(&key), cnidComparator);

    for (std::shared_ptr<HFSBTreeNode> const &leafPtr : leaves) {
        HFSBTreeNode const &leaf = *leafPtr;
        for (int i = 0; std::cmp_less(i, leaf.recordCount()); i++) {
            auto const *recordKey = leaf.getRecordKey<HFSPlusExtentKey>(i);
            HFSPlusExtentDescriptor const *extents = nullptr;

            if (recordKey->forkType != key.forkType ||
                recordKey->fileID != key.fileID) {
                continue;
            }

            // std::cout << "Examining extra extents from startBlock " <<
            // be(recordKey->startBlock) << std::endl;
            if (be(recordKey->startBlock) <
                startBlock) { // skip descriptors already contained in the
                              // extents
                              // file
                continue;
            }

            if (first) {
                if (be(recordKey->startBlock) != startBlock) {
                    throw io_error("Unexpected startBlock value");
                }
                first = false;
            }

            extents = leaf.getRecordData<HFSPlusExtentDescriptor>(i);

            // up to 8 extent descriptors per record
            for (int x = 0; x < 8; x++) {
                if (extents[x].blockCount == 0U) {
                    // std::cout << "Extent #" << x << " has zero blockCount\n";
                    break;
                }

                extraExtents.push_back(HFSPlusExtentDescriptor{
                    .startBlock = be(extents[x].startBlock),
                    .blockCount = be(extents[x].blockCount)});
            }
        }
    }
}

auto HFSExtentsOverflowBTree::cnidComparator(const Key *indexKey,
                                             const Key *desiredKey) -> int {
    const auto *indexExtentKey =
        reinterpret_cast<const HFSPlusExtentKey *>(indexKey);
    const auto *desiredExtentKey =
        reinterpret_cast<const HFSPlusExtentKey *>(desiredKey);

    if (indexExtentKey->forkType > desiredExtentKey->forkType) {
        return 1;
    }
    if (indexExtentKey->forkType < desiredExtentKey->forkType) {
        return -1;
    }
    if (be(indexExtentKey->fileID) > be(desiredExtentKey->fileID)) {
        return 1;
    }
    if (be(indexExtentKey->fileID) < be(desiredExtentKey->fileID)) {
        return -1;
    }
    return 0;
}
