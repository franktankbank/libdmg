#pragma once

#include <array>
#include <cstdint>

#pragma pack(1)

constexpr uint16_t BLOCK0_SIGNATURE = 0x4552U;
constexpr uint16_t DPME_SIGNATURE = 0x504DU;

struct DDMap {
    uint32_t ddBlock;
    uint16_t ddSize;
    uint16_t ddType;
};

struct DPME {
    uint16_t dpme_signature;
    uint16_t dpme_reserved_1;
    uint32_t dpme_map_entries;
    uint32_t dpme_pblock_start;
    uint32_t dpme_pblocks;
    std::array<char, 32> dpme_name;
    std::array<char, 32> dpme_type;
    uint32_t dpme_lblock_start;
    uint32_t dpme_lblocks;
    uint32_t dpme_flags;
    uint32_t dpme_boot_block;
    uint32_t dpme_boot_bytes;
    uint32_t dpme_load_addr;
    uint32_t dpme_load_addr_2;
    uint32_t dpme_goto_addr;
    uint32_t dpme_goto_addr_2;
    uint32_t dpme_checksum;
    std::array<uint8_t, 16> dpme_process_id;
    std::array<uint32_t, 32> dpme_reserved_2;
    std::array<uint32_t, 62> dpme_reserved_3;
};

struct Block0 {
    uint16_t sbSig;
    uint16_t sbBlkSize;
    uint32_t sbBlkCount;
    uint16_t sbDevType;
    uint16_t sbDevId;
    uint32_t sbDrvrData;
    uint16_t sbDrvrCount;
    std::array<DDMap, 8> sbDrvrMap;
    std::array<uint8_t, 430> sbReserved;
};

#pragma pack()
