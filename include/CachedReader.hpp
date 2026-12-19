#pragma once

#include "CacheZone.hpp"
#include "Reader.hpp"
#include <cstdint>
#include <memory>
#include <string>

class CachedReader : public Reader {
  public:
    CachedReader(std::shared_ptr<Reader> reader,
                 std::shared_ptr<CacheZone> zone, std::string tag);

    auto read(void *buf, int32_t count, uint64_t offset) -> int32_t override;
    auto length() -> uint64_t override;

  private:
    void nonCachedRead(void *buf, int32_t count, uint64_t offset);

    std::shared_ptr<Reader> m_reader;
    std::shared_ptr<CacheZone> m_zone;
    std::string m_tag;
};
