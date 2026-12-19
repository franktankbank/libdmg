#pragma once

#include "CacheZone.hpp"
#include "HFSBTree.hpp"
#include "HFSFork.hpp"
#include "hfsplus.hpp"
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

class HFSAttributeBTree : protected HFSBTree {
  public:
    HFSAttributeBTree(std::shared_ptr<HFSFork> fork,
                      const std::shared_ptr<CacheZone> &zone);

    using AttributeMap = std::map<std::string, std::vector<uint8_t>>;

    auto getattr(HFSCatalogNodeID cnid) -> AttributeMap;
    auto getattr(HFSCatalogNodeID cnid, const std::string &attrName,
                 std::vector<uint8_t> &data) -> bool;

  private:
    static auto cnidComparator(const Key *indexKey, const Key *desiredKey)
        -> int;
    static auto cnidAttrComparator(const Key *indexKey, const Key *desiredKey)
        -> int;
};
