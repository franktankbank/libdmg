#pragma once

#include "Reader.hpp"
#include <cstdint>
#include <memory>

class SubReader : public Reader {
  public:
    SubReader(std::shared_ptr<Reader> parent, uint64_t offset, uint64_t size);

    auto read(void *buf, int32_t count, uint64_t offset) -> int32_t override;
    auto length() -> uint64_t override;
    void adviseOptimalBlock(uint64_t offset, uint64_t &blockStart,
                            uint64_t &blockEnd) override;

  private:
    std::shared_ptr<Reader> m_parent;
    uint64_t m_offset, m_size;
};
