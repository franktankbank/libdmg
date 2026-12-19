#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

#include <unicode_helpers.hpp>

auto utf16be_to_native(const uint8_t *buf, uint16_t charCount)
    -> std::u16string {
    std::u16string s;
    s.resize(charCount);
    for (uint16_t i = 0; i < charCount; i++) {
        s.at(i) = static_cast<char16_t>(
            (buf[static_cast<ptrdiff_t>(i * 2)] << 8) | buf[(i * 2) + 1]);
    }
    return s;
}

auto native_to_utf16be(const std::u16string &src, uint8_t *out, size_t maxBytes)
    -> uint16_t {
    uint16_t const count =
        static_cast<uint16_t>(std::min(src.size(), (maxBytes / 2)));
    for (uint16_t i = 0; i < count; i++) {
        out[static_cast<ptrdiff_t>(i * 2)] =
            static_cast<uint8_t>(src.at(i) >> 8);
        out[(i * 2) + 1] = static_cast<uint8_t>(src.at(i) & 0xFF);
    }
    return count;
}
