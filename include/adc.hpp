#pragma once

#include <cstdint>

auto adc_decompress(int in_size, const uint8_t *input, int avail_size,
                    uint8_t *output, int restartIndex, int *bytes_written)
    -> int;
auto adc_chunk_type(char _byte) -> int;
auto adc_chunk_size(char _byte) -> int;
auto adc_chunk_offset(const unsigned char *chunk_start) -> int;
