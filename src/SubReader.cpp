#include "Reader.hpp"
#include <algorithm>
#include <cstdint>
#include <memory>
#include <utility>

#include <SubReader.hpp>

SubReader::SubReader(std::shared_ptr<Reader> parent, uint64_t offset,
                     uint64_t size)
    : m_parent(std::move(parent)), m_offset(offset), m_size(size) {}

auto SubReader::read(void *buf, int32_t count, uint64_t offset) -> int32_t {
    if (offset > m_size) {
        return 0;
    }
    if (offset + count > m_size) {
        count = static_cast<int32_t>(m_size - offset);
    }

    return m_parent->read(buf, count, offset + m_offset);
}

auto SubReader::length() -> uint64_t { return m_size; }

void SubReader::adviseOptimalBlock(uint64_t offset, uint64_t &blockStart,
                                   uint64_t &blockEnd) {
    m_parent->adviseOptimalBlock(m_offset + offset, blockStart, blockEnd);

    blockStart = std::max(blockStart, m_offset);
    blockStart -= m_offset;

    blockEnd -= m_offset;
    blockEnd = std::min(blockEnd, m_size);
}
