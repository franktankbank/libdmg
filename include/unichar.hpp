#pragma once

#include "be.hpp"
#include "hfsplus.hpp"
#include <cstddef>
#include <cstdint>
#include <string>

auto UnicharToString(uint16_t length, const unichar *string) -> std::string;
auto EqualNoCase(const HFSString &str1, const std::string &str2) -> bool;
auto EqualCase(const HFSString &str1, const std::string &str2) -> bool;
auto StringToUnichar(const std::string &in, unichar *out,
                     size_t maxLength /* in unichars */) -> uint16_t;

// An HFS+ name holds at most 255 units; a larger length (damaged or crafted
// volume) is cut to that.
inline auto UnicharToString(const HFSString &str) -> std::string {
    uint16_t const length = be(str.length);
    return UnicharToString(length > 255 ? 255 : length, str.string.data());
}
