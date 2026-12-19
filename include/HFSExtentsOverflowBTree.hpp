#pragma once

#include "CacheZone.hpp"
#include "HFSBTree.hpp"
#include "HFSFork.hpp"
#include "hfsplus.hpp"
#include <cstdint>
#include <memory>
#include <vector>

class HFSExtentsOverflowBTree : protected HFSBTree {
  public:
    HFSExtentsOverflowBTree(std::shared_ptr<HFSFork> fork,
                            const std::shared_ptr<CacheZone> &zone);
    void findExtentsForFile(HFSCatalogNodeID cnid, bool resourceFork,
                            uint32_t startBlock,
                            std::vector<HFSPlusExtentDescriptor> &extraExtents);

  private:
    static auto cnidComparator(const Key *indexKey, const Key *desiredKey)
        -> int;
};
