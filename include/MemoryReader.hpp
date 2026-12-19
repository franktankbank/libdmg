#pragma once

#include "Reader.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>

class MemoryReader : public Reader {
  public:
    MemoryReader(const uint8_t *start, size_t length);
    auto read(void *buf, int32_t count, uint64_t offset) -> int32_t override;
    auto length() -> uint64_t override;

  private:
    std::vector<uint8_t> m_data;
};
