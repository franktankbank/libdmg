#pragma once

#include <cstdint>

auto FastUnicodeCompare(const uint16_t *str1, uint16_t length1,
                        const uint16_t *str2, uint16_t length2) -> int32_t;
