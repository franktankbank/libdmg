#pragma once

#include <cstdint>

class Reader {
  public:
    Reader() = default;
    virtual ~Reader() = default;

    Reader(const Reader &) = delete;
    auto operator=(const Reader &) -> Reader & = delete;
    Reader(Reader &&) = delete;
    auto operator=(Reader &&) -> Reader & = delete;

    virtual auto read(void *buf, int32_t count, uint64_t offset) -> int32_t = 0;
    virtual auto length() -> uint64_t = 0;

    // Advises cache on the amount of data it should read in order to avoid
    // repeatedly decompressing the same blocks of data.
    virtual void adviseOptimalBlock(uint64_t offset, uint64_t &blockStart,
                                    uint64_t &blockEnd);
};
