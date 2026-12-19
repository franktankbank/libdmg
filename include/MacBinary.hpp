#pragma once

#include "Reader.hpp"
#include <array>
#include <cstdint>
#include <memory>

#pragma pack(1)
struct MacBinaryHeader {
    uint8_t old_ver;
    uint8_t filename_len;
    std::array<char, 63> filename;
    uint32_t file_type, file_creator;
    uint8_t orig_finder_flags;
    uint8_t zero;
    uint16_t vertical_pos, horizontal_pos;
    uint16_t win_folder_id;
    uint8_t _protected, zero2;
    uint32_t data_len, resource_len;
    uint32_t created, last_modified;
    uint16_t getinfo_comment_len;
    uint8_t finder_flags;
    uint32_t signature; // 'mBIN'
    uint8_t script;
    uint8_t ext_finder_flags;
    std::array<uint8_t, 8> unused;
    uint32_t total_len; // unused
    uint16_t sec_header_len;
    uint8_t version_write, version_read;
    uint16_t crc;
    std::array<char, 2> padding; // pad to 128 bytes
};
#pragma pack()

class MacBinary {
  public:
    explicit MacBinary(std::shared_ptr<Reader> reader);

    auto getDataFork() -> std::shared_ptr<Reader>;
    auto getResourceFork() -> std::shared_ptr<Reader>;

    static auto isMacBinary(std::shared_ptr<Reader> reader) -> bool;

  private:
    std::shared_ptr<Reader> m_reader;
    MacBinaryHeader m_header;
};
