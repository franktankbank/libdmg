#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

auto utf16be_to_native(const uint8_t *buf, uint16_t charCount)
    -> std::u16string;

auto native_to_utf16be(const std::u16string &src, uint8_t *out, size_t maxBytes)
    -> uint16_t;
