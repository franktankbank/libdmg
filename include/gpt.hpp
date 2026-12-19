#pragma once

#include "be.hpp"
#include <array>
#include <cstdint>
#include <string_view>

#pragma pack(1)

constexpr uint8_t MPT_GPT_FAKE_TYPE = 0xEEU;

struct MBRPartition {
    uint8_t status;
    std::array<uint8_t, 3> chsFirst;
    uint8_t type;
    std::array<uint8_t, 3> chsLast;
    uint32_t lbaFirst;
    uint32_t numSectors;
};

constexpr uint16_t MBR_SIGNATURE = be<uint16_t>(0x55AAU);

struct ProtectiveMBR {
    std::array<uint8_t, 446> unused;
    std::array<MBRPartition, 4> partitions;
    uint16_t signature;
};

constexpr std::string_view GPT_SIGNATURE = "EFI PART";

struct GPTHeader {
    std::array<char, 8> signature;
    // TODO
};

struct GPT_GUID {
    uint32_t data1;
    uint16_t data2, data3;
    std::array<uint8_t, 8> data4;
};

struct GPTPartition {
    GPT_GUID typeGUID;
    GPT_GUID partitionGUID;
    uint64_t firstLBA, lastLBA;
    uint64_t flags;
    std::array<uint16_t, 36> name;
};

constexpr std::string_view GUID_EMPTY = "00000000-0000-0000-0000-000000000000";

constexpr std::string_view GUID_HFSPLUS =
    "48465300-0000-11AA-AA11-00306543ECAC";

#pragma pack()
