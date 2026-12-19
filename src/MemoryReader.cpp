#include <MemoryReader.hpp>
#include <cstdint>
#include <cstring>
#include <vector>

MemoryReader::MemoryReader(const uint8_t *start, size_t length) {
    m_data = std::vector<uint8_t>(start, start + length);
}

auto MemoryReader::read(void *buf, int32_t count, uint64_t offset) -> int32_t {
    if (offset > m_data.size()) {
        return 0;
    }
    if (count + offset > m_data.size()) {
        count = static_cast<int32_t>(m_data.size() - offset);
    }

    memcpy(buf, &m_data.at(offset), count);
    return count;
}

auto MemoryReader::length() -> uint64_t { return m_data.size(); }
