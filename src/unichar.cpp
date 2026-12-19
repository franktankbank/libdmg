#include "be.hpp"
#include "hfsplus.hpp"
#include "utf8.hpp"
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <fastunicodecompare.hpp>
#include <iterator>
#include <string>
#include <unichar.hpp>
#include <unicode_helpers.hpp>
#include <vector>

auto UnicharToString(uint16_t length, const unichar *string) -> std::string {
    std::u16string const u16 =
        utf16be_to_native(reinterpret_cast<const uint8_t *>(string), length);
    std::string result;
    utf8::unchecked::utf16to8(u16.begin(), u16.end(),
                              std::back_inserter(result));
    return result;
}

auto EqualNoCase(const HFSString &str1, const std::string &str2) -> bool {
    // Convert str2 (UTF-8) to UTF-16BE in a temp buffer, then use
    // FastUnicodeCompare
    std::u16string u16;
    utf8::unchecked::utf8to16(str2.begin(), str2.end(),
                              std::back_inserter(u16));
    auto const len2 = static_cast<uint16_t>(u16.size());

    // Byte-swap str2's UTF-16 to BE in a small buffer
    std::vector<uint8_t> buf2(static_cast<size_t>(len2 * 2));
    native_to_utf16be(u16, buf2.data(), buf2.size());

    return FastUnicodeCompare(
               const_cast<uint16_t *>(str1.string.data()), be(str1.length),
               reinterpret_cast<uint16_t *>(buf2.data()), len2) == 0;
}

auto EqualCase(const HFSString &str1, const std::string &str2) -> bool {
    std::u16string u16;
    utf8::unchecked::utf8to16(str2.begin(), str2.end(),
                              std::back_inserter(u16));

    uint16_t const len1 = be(str1.length);
    auto const len2 = static_cast<uint16_t>(u16.size());
    if (len1 != len2) {
        return false;
    }

    // Compare code unit by code unit (str1 is BE, u16 is native)
    for (uint16_t i = 0; i < len1; i++) {
        auto const c1 = static_cast<uint16_t>(
            (str1.string.at(static_cast<size_t>(i * 2)) << 8) |
            str1.string.at((i * 2) + 1));
        if (c1 != u16.at(i)) {
            return false;
        }
    }
    return true;
}

auto StringToUnichar(const std::string &in, unichar *out, size_t maxLength)
    -> uint16_t {
    std::u16string u16;
    utf8::unchecked::utf8to16(in.begin(), in.end(), std::back_inserter(u16));
    return native_to_utf16be(u16, reinterpret_cast<uint8_t *>(out),
                             maxLength * sizeof(unichar));
}
