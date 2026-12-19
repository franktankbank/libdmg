#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <list>
#include <string>
#include <unordered_map>
#include <utility>

class CacheZone {
  public:
    explicit CacheZone(size_t maxBlocks);

    static constexpr int BLOCK_SIZE = 4096;

    // Blocks belong to a file, which is identified by a tag; the same tag
    // always gives the same identifier. Lookups and stores by identifier avoid
    // hashing the tag, which is a path for the files of a volume.
    auto tagId(const std::string &tag) -> uint64_t;

    void store(uint64_t tag, uint64_t blockId, const uint8_t *data,
               size_t bytes);
    auto get(uint64_t tag, uint64_t blockId, uint8_t *data, size_t offset,
             size_t maxBytes) -> size_t;
    void store(const std::string &vfile, uint64_t blockId, const uint8_t *data,
               size_t bytes) {
        store(tagId(vfile), blockId, data, bytes);
    }
    auto get(const std::string &vfile, uint64_t blockId, uint8_t *data,
             size_t offset, size_t maxBytes) -> size_t {
        return get(tagId(vfile), blockId, data, offset, maxBytes);
    }

    void setMaxBlocks(size_t max);
    [[nodiscard]] auto maxBlocks() const -> size_t { return m_maxBlocks; }

    [[nodiscard]] auto hitRate() const -> float {
        return static_cast<float>(m_hits) / static_cast<float>(m_queries);
    }
    [[nodiscard]] auto size() const -> size_t { return m_cache.size(); }

  private:
    void evictCache();

    using CacheKey =
        std::pair<uint64_t, uint64_t>; // block number, tag identifier

    // Mixes both parts, so that neighbouring blocks of neighbouring files end
    // up in different buckets
    struct CacheKeyHash {
        auto operator()(const CacheKey &key) const -> size_t {
            uint64_t h =
                ((key.first + 0x9e3779b97f4a7c15ULL) * 0xbf58476d1ce4e5b9ULL) ^
                ((key.second + 0x94d049bb133111ebULL) * 0xd6e8feb86659fd93ULL);
            h ^= h >> 32;
            h *= 0x9e3779b97f4a7c15ULL;
            return static_cast<size_t>(h ^ (h >> 29));
        }
    };

    struct CacheEntry {
        CacheEntry() = default; // the data is filled in by store(), not cleared
        std::list<CacheKey>::iterator itAge;
        std::array<uint8_t, BLOCK_SIZE> data{};
    };

    using Cache = std::unordered_map<CacheKey, CacheEntry, CacheKeyHash>;

    Cache m_cache;
    std::unordered_map<std::string, uint64_t> m_tags;
    std::list<CacheKey> m_cacheAge;
    size_t m_maxBlocks;
    uint64_t m_queries = 0, m_hits = 0;
};
