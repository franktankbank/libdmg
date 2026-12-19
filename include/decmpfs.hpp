#pragma once

#include <array>
#include <cstdint>
#include <string_view>

constexpr uint32_t DECMPFS_MAGIC = 0x636d7066U; /* cmpf */
constexpr uint16_t DECMPFS_ID = 0xffffU;

constexpr std::string_view DECMPFS_XATTR_NAME = "com.apple.decmpfs";

enum class DecmpfsCompressionType : uint8_t {
    UncompressedInline = 1, // inline = after the header in xattr
    CompressedInline = 3,
    CompressedResourceFork = 4
};

#pragma pack(1)
struct decmpfs_disk_header {
    uint32_t compression_magic;
    uint32_t compression_type;
    uint64_t uncompressed_size;
    std::array<unsigned char, 0> attr_bytes;
};
#pragma pack()
