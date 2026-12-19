#pragma once

#include <cstdint>
#ifdef __FreeBSD__
#include <sys/endian.h>
#elif defined(__APPLE__)
#include <TargetConditionals.h>
#include <libkern/OSByteOrder.h>

#if TARGET_RT_LITTLE_ENDIAN
#define __BYTE_ORDER __LITTLE_ENDIAN

constexpr auto be16toh(uint16_t x) -> uint16_t { return __builtin_bswap16(x); }
constexpr auto be32toh(uint32_t x) -> uint32_t { return __builtin_bswap32(x); }
constexpr auto be64toh(uint64_t x) -> uint64_t { return __builtin_bswap64(x); }

constexpr auto htobe16(uint16_t x) -> uint16_t { return __builtin_bswap16(x); }
constexpr auto htobe32(uint32_t x) -> uint32_t { return __builtin_bswap32(x); }
constexpr auto htobe64(uint64_t x) -> uint64_t { return __builtin_bswap64(x); }

constexpr auto le16toh(uint16_t x) -> uint16_t { return x; }
constexpr auto le32toh(uint32_t x) -> uint32_t { return x; }
constexpr auto le64toh(uint64_t x) -> uint64_t { return x; }

#else
#define __BYTE_ORDER __BIG_ENDIAN

constexpr auto le16toh(uint16_t x) -> uint16_t { return __builtin_bswap16(x); }
constexpr auto le32toh(uint32_t x) -> uint32_t { return __builtin_bswap32(x); }
constexpr auto le64toh(uint64_t x) -> uint64_t { return __builtin_bswap64(x); }

constexpr auto htobe16(uint16_t x) -> uint16_t { return x; }
constexpr auto htobe32(uint32_t x) -> uint32_t { return x; }
constexpr auto htobe64(uint64_t x) -> uint64_t { return x; }

constexpr auto be16toh(uint16_t x) -> uint16_t { return x; }
constexpr auto be32toh(uint32_t x) -> uint32_t { return x; }
constexpr auto be64toh(uint64_t x) -> uint64_t { return x; }

#endif

#elif defined(_WIN32)
static uint16_t htobe16(uint16_t x) {
    union {
        uint16_t u16;
        uint8_t v[2];
    } ret;
    ret.v[0] = (uint8_t)(x >> 8);
    ret.v[1] = (uint8_t)x;
    return ret.u16;
}

static uint32_t htobe32(uint32_t x) {
    union {
        uint32_t u32;
        uint8_t v[4];
    } ret;
    ret.v[0] = (uint8_t)(x >> 24);
    ret.v[1] = (uint8_t)(x >> 16);
    ret.v[2] = (uint8_t)(x >> 8);
    ret.v[3] = (uint8_t)x;
    return ret.u32;
}

static uint64_t htobe64(uint64_t x) {
    union {
        uint64_t u64;
        uint8_t v[8];
    } ret;
    ret.v[0] = (uint8_t)(x >> 56);
    ret.v[1] = (uint8_t)(x >> 48);
    ret.v[2] = (uint8_t)(x >> 40);
    ret.v[3] = (uint8_t)(x >> 32);
    ret.v[4] = (uint8_t)(x >> 24);
    ret.v[5] = (uint8_t)(x >> 16);
    ret.v[6] = (uint8_t)(x >> 8);
    ret.v[7] = (uint8_t)x;
    return ret.u64;
}

// windows can be only LE
#define __BYTE_ORDER                                                           \
    __LITTLE_ENDIAN // this define is required in HFSCatalogBTree.cpp

constexpr auto be16toh(uint16_t x) -> uint16_t { return htobe16(x); }
constexpr auto be32toh(uint32_t x) -> uint32_t { return htobe32(x); }
constexpr auto be64toh(uint64_t x) -> uint64_t { return htobe64(x); }

constexpr auto le16toh(uint16_t x) -> uint16_t { return x; }
constexpr auto le32toh(uint32_t x) -> uint32_t { return x; }
constexpr auto le64toh(uint64_t x) -> uint64_t { return x; }

#else
#include <endian.h>
#endif
#include "hfsplus.hpp" // for RecordType

template <typename T> auto be(T value) -> T;

template <> inline auto be(RecordType value) -> RecordType {
    return RecordType(be16toh(static_cast<uint16_t>(value)));
}

template <> constexpr auto be(uint16_t value) -> uint16_t {
    return be16toh(value);
}

template <> constexpr auto be(uint32_t value) -> uint32_t {
    return be32toh(value);
}

template <> constexpr auto be(uint64_t value) -> uint64_t {
    return be64toh(value);
}

template <> constexpr auto be(int16_t value) -> int16_t {
    return static_cast<int16_t>(be16toh(value));
}

template <> constexpr auto be(int32_t value) -> int32_t {
    return static_cast<int32_t>(be32toh(value));
}

template <> constexpr auto be(int64_t value) -> int64_t {
    return static_cast<int64_t>(be64toh(value));
}

template <typename T> constexpr auto le(T value) -> T;

template <> constexpr auto le(uint16_t value) -> uint16_t {
    return le16toh(value);
}

template <> constexpr auto le(uint32_t value) -> uint32_t {
    return le32toh(value);
}

template <> constexpr auto le(uint64_t value) -> uint64_t {
    return le64toh(value);
}

template <> constexpr auto le(int16_t value) -> int16_t {
    return static_cast<int16_t>(le16toh(value));
}

template <> constexpr auto le(int32_t value) -> int32_t {
    return static_cast<int32_t>(le32toh(value));
}

template <> constexpr auto le(int64_t value) -> int64_t {
    return static_cast<int64_t>(le64toh(value));
}
