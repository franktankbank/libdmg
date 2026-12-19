#include <algorithm>

#include <CacheZone.hpp>
#include <Reader.hpp>
#include <cstdint>

void Reader::adviseOptimalBlock(uint64_t offset, uint64_t &blockStart,
                                uint64_t &blockEnd) {
    // Default implementation returns a block aligned to a 4096-byte boundary
    blockStart = offset & ~static_cast<uint64_t>(CacheZone::BLOCK_SIZE - 1);
    blockEnd = blockStart + CacheZone::BLOCK_SIZE;

    const uint64_t len = length();
    blockEnd = std::min(blockEnd, len);
}
