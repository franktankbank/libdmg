#pragma once

#include "HFSVolume.hpp"
#include "Reader.hpp"
#include "hfsplus.hpp"
#include <cstdint>
#include <vector>

class HFSVolume;

class HFSFork : public Reader {
  public:
    HFSFork(HFSVolume *vol, const HFSPlusForkData &fork,
            HFSCatalogNodeID cnid = static_cast<uint32_t>(kHFS::kHFSNullID),
            bool resourceFork = false);
    auto read(void *buf, int32_t count, uint64_t offset) -> int32_t override;
    auto length() -> uint64_t override;

  private:
    void loadFromOverflowsFile(uint32_t blocksSoFar);

    HFSVolume *m_volume;
    HFSPlusForkData m_fork;
    std::vector<HFSPlusExtentDescriptor> m_extents;

    HFSCatalogNodeID m_cnid;
    bool m_resourceFork;
};
