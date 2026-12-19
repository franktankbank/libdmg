#pragma once

#include "Reader.hpp"
#include "dmg.hpp"
#include <cstdint>
#include <map>
#include <memory>

class DMGPartition : public Reader {
  public:
    DMGPartition(std::shared_ptr<Reader> disk, BLKXTable *table);
    ~DMGPartition() override;

    DMGPartition(const DMGPartition &) = delete;
    auto operator=(const DMGPartition &) -> DMGPartition & = delete;
    DMGPartition(DMGPartition &&) = delete;
    auto operator=(DMGPartition &&) -> DMGPartition & = delete;

    auto read(void *buf, int32_t count, uint64_t offset) -> int32_t override;
    auto length() -> uint64_t override;
    void adviseOptimalBlock(uint64_t offset, uint64_t &blockStart,
                            uint64_t &blockEnd) override;

  private:
    auto readRun(void *buf, int32_t runIndex, uint64_t offsetInSector,
                 int32_t count) -> int32_t;

    std::shared_ptr<Reader> m_disk;
    BLKXTable *m_table;
    std::map<uint64_t, uint32_t> m_sectors;
};
