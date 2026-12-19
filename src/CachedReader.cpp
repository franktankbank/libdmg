#include <CacheZone.hpp>
#include <CachedReader.hpp>
#include <Reader.hpp>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exceptions.hpp>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// The most that nonCachedRead() combines from adjacent advised blocks into one
// read of the backing reader
static const uint64_t MAX_MERGED_READ =
    static_cast<const uint64_t>(1024 * 1024);

CachedReader::CachedReader(std::shared_ptr<Reader> reader,
                           std::shared_ptr<CacheZone> zone, std::string tag)
    : m_reader(std::move(reader)), m_zone(std::move(zone)),
      m_tag(std::move(tag)) {}

auto CachedReader::read(void *buf, int32_t count, uint64_t offset) -> int32_t {
#ifndef NO_CACHE
    int32_t done = 0;         // from 0 till count
    int32_t lastFetchPos = 0; // pos from 0 till count

    if (count + offset > length()) {
        count = static_cast<int32_t>(length() - offset);
    }

    while (done < count) {
        int32_t thistime =
            std::min<int32_t>(count - done, CacheZone::BLOCK_SIZE);
        uint64_t const blockNumber = (offset + done) / CacheZone::BLOCK_SIZE;
        uint64_t blockOffset = 0;
        size_t fromCache = 0;

        if (done == 0) { // this may also happen when cache doesn't contain a
                         // full block, but not on a R/O filesystem
            blockOffset = offset % CacheZone::BLOCK_SIZE;
        }

        thistime = std::min<int32_t>(
            thistime,
            static_cast<int32_t>(CacheZone::BLOCK_SIZE - blockOffset));
        if (thistime == 0) {
            throw std::logic_error("Internal error: thistime == 0");
        }

        fromCache = m_zone->get(m_tag, blockNumber,
                                (static_cast<uint8_t *>(buf)) + done,
                                blockOffset, thistime);

        // Something was retrieved from cache
        if (fromCache > 0) {
            // Fetch all previous data from lastFetchPos till (offset+done) from
            // backing store
            const int32_t toRead = done - lastFetchPos;
            const uint64_t pos = offset + lastFetchPos;

            if (toRead > 0) {
                // Perform non-cached read, while saving everything read into
                // the cache
                nonCachedRead((static_cast<char *>(buf)) + lastFetchPos, toRead,
                              pos);
            }

            // We move lastFetchPos past the current cached read
            lastFetchPos = done + thistime;

            done += static_cast<int32_t>(fromCache);
        } else {
            // We pretend that the data was read, we'll read it later via
            // nonCachedRead()
            done += thistime;
        }
    }

    if (lastFetchPos < count) {
        // Uncached blocks at the end of the requested range
        const int32_t toRead = done - lastFetchPos;
        const uint64_t pos = offset + lastFetchPos;

        nonCachedRead((static_cast<char *>(buf)) + lastFetchPos, toRead, pos);
    }

    return done;
#else
    return m_reader->read(buf, count, offset);
#endif
}

void CachedReader::nonCachedRead(void *buf, int32_t count, uint64_t offset) {
    uint64_t blockStart = 0;
    uint64_t blockEnd = 0;
    std::unique_ptr<std::vector<uint8_t>> optimalBlockBuffer;
    uint32_t optimalBlockBufferSize = 0;
    uint64_t readPos = offset;

    while (readPos < offset + count) {
        int32_t thistime = 0;
        int32_t rd = 0;

        m_reader->adviseOptimalBlock(readPos, blockStart, blockEnd);

        // Does the returned block contain what we asked for?
        if (blockStart > readPos || blockEnd <= readPos) {
            throw std::logic_error(
                "Illegal range returned by adviseOptimalBlock()");
        }
        if (blockEnd - blockStart > std::numeric_limits<int32_t>::max()) {
            throw std::logic_error(
                "Range returned by adviseOptimalBlock() is too large");
        }

        // Backing readers that advise small blocks (4 KB by default) would turn
        // one request into many small reads. Blocks that follow each other, as
        // far as the request needs them, are fetched with a single read; the
        // data is cached block by block regardless.
        while (blockEnd < offset + count) {
            uint64_t nextStart = 0;
            uint64_t nextEnd = 0;

            m_reader->adviseOptimalBlock(blockEnd, nextStart, nextEnd);

            if (nextStart != blockEnd || nextEnd <= blockEnd ||
                nextEnd - blockStart > MAX_MERGED_READ) {
                break;
            }
            blockEnd = nextEnd;
        }

        thistime = static_cast<int32_t>(blockEnd - blockStart);
        if (std::cmp_greater(thistime, optimalBlockBufferSize)) {
            optimalBlockBufferSize = thistime;
            optimalBlockBuffer =
                std::make_unique<std::vector<uint8_t>>(optimalBlockBufferSize);
        }

        rd = m_reader->read(optimalBlockBuffer.get(), thistime, blockStart);

        if (rd < thistime) {
            throw io_error("Short read from backing reader");
        }

        // Align to the next BLOCK_SIZE aligned block
        uint64_t cachePos = (blockStart + (CacheZone::BLOCK_SIZE - 1)) &
                            ~static_cast<uint64_t>(CacheZone::BLOCK_SIZE - 1);

        // And start storing everything we've just read into cache
        while (cachePos < blockEnd) {
            const size_t bytes =
                std::min<size_t>(blockEnd - cachePos, CacheZone::BLOCK_SIZE);

            // A block is served from the cache as a whole, so one that only has
            // its first part here, because the advised block ends inside it,
            // must not be cached: the rest of it would be garbage.
            if (bytes < CacheZone::BLOCK_SIZE && blockEnd != length()) {
                break;
            }

            m_zone->store(m_tag, cachePos / CacheZone::BLOCK_SIZE,
                          &optimalBlockBuffer->at(cachePos - blockStart),
                          bytes);
            cachePos += CacheZone::BLOCK_SIZE;
        }

        // Copy into output buffer
        uint32_t optimalOffset =
            0; // offset into optimalBlockBuffer to start copying from
        uint32_t outputOffset = 0; // offset into 'buf' to copy to
        uint32_t toCopy = 0;

        if (readPos > blockStart) {
            optimalOffset = readPos - blockStart;
        }
        outputOffset = readPos - offset;
        toCopy = std::min<uint32_t>(offset + count - readPos,
                                    thistime - optimalOffset);

        std::copy_n(&optimalBlockBuffer->at(optimalOffset), toCopy,
                    reinterpret_cast<uint8_t *>(buf) + outputOffset);

        readPos += toCopy;
    }
}

auto CachedReader::length() -> uint64_t { return m_reader->length(); }
