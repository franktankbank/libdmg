#include "Reader.hpp"
#include "zconf-ng.h"
#include <HFSZlibReader.hpp>
#include <algorithm>
#include <array>
#include <be.hpp>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exceptions.hpp>
#include <memory>
#include <new>
#include <utility>
#include <vector>

// HFS+ compresses data in 64KB blocks
static const unsigned int RUN_LENGTH = 64 * 1024;

// Compressed data is read from the parent reader in pieces of this size
static const uint32_t INPUT_BUFFER_SIZE = 64 * 1024;

HFSZlibReader::HFSZlibReader(std::shared_ptr<Reader> parent,
                             uint64_t uncompressedSize, bool singleRun)
    : m_reader(std::move(parent)), m_uncompressedSize(uncompressedSize),
      m_strm() {
    // read the compression table (little endian)
    // uint32_t numEntries
    // uint32_t offsets[(num_entries+1)*2] (offset, length)
    //
    // Each offset points to the start of a 64 KB block

    if (!singleRun) {
        uint32_t numEntries = 0;
        std::unique_ptr<std::vector<uint32_t>> entries;

        if (m_reader->read(&numEntries, sizeof(numEntries), 0) !=
            sizeof(numEntries)) {
            throw io_error("Short read of compression map");
        }

        numEntries = le(numEntries);
        entries = std::make_unique<std::vector<uint32_t>>(
            static_cast<size_t>((numEntries + 1) * 2));

        if (m_reader->read(
                entries.get(),
                static_cast<int32_t>(sizeof(uint32_t) * 2 * (numEntries + 1)),
                sizeof(numEntries)) !=
            sizeof(uint32_t) * 2 * (numEntries + 1)) {
            throw io_error("Short read of compression map entries");
        }

        for (size_t i = 0; i < numEntries + 1; i++) {
            m_offsets.emplace_back(le(entries->data()[i * 2]),
                                   le(entries->data()[(i * 2) + 1]));
        }
    } else {
        // This branch is only used for zlib data stored within extended
        // attributes. In this case, the reader here is a MemoryReader with a
        // small amount of data, thus it is OK to cast the length to uint32_t.
        m_offsets.emplace_back(0, m_reader->length());
    }

    zlibInit();
}

HFSZlibReader::~HFSZlibReader() { zlibExit(); }

void HFSZlibReader::adviseOptimalBlock(uint64_t offset, uint64_t &blockStart,
                                       uint64_t &blockEnd) {
    blockStart = offset & ~static_cast<uint64_t>(RUN_LENGTH - 1);
    blockEnd = std::min(blockStart + RUN_LENGTH, length());
}

void HFSZlibReader::zlibInit() {
    memset(&m_strm, 0, sizeof(m_strm));
    if (zng_inflateInit(&m_strm) != Z_OK) {
        throw std::bad_alloc();
    }
}

void HFSZlibReader::zlibExit() {
    zng_inflateEnd(&m_strm);
    m_inputPos = 0;
    m_lastEnd = 0;
}

// Returns the compressed data of a run from m_inputPos on, as much of it as is
// buffered (at most the rest of the run). The buffer keeps what was read,
// because decompressing a run takes several calls, each of which continues
// where the previous one stopped.
auto HFSZlibReader::compressedInput(int runIndex, uint32_t &available)
    -> const uint8_t * {
    const uint64_t runLength = m_offsets.at(runIndex).second;
    const uint64_t remaining =
        runLength > m_inputPos ? runLength - m_inputPos : 0;

    if (m_inputBufferRun != runIndex || m_inputPos < m_inputBufferStart ||
        m_inputPos >= m_inputBufferStart + m_inputBuffer.size()) {
        const uint32_t toRead =
            std::min<uint64_t>(remaining, INPUT_BUFFER_SIZE);
        int32_t rd = 0;

        m_inputBuffer.resize(toRead);
        if (toRead > 0) {
            rd = std::max<int32_t>(
                0, m_reader->read(m_inputBuffer.data(),
                                  static_cast<int32_t>(toRead),
                                  m_inputPos + m_offsets.at(runIndex).first));
        }
        m_inputBuffer.resize(rd);
        m_inputBufferRun = runIndex;
        m_inputBufferStart = m_inputPos;
    }

    // The buffer starts at m_inputPos or covers it, unless the read failed
    const uint64_t bufferOffset = m_inputPos - m_inputBufferStart;
    if (bufferOffset >= m_inputBuffer.size()) {
        available = 0;
        return nullptr;
    }
    available =
        std::min<uint64_t>(remaining, m_inputBuffer.size() - bufferOffset);
    return &m_inputBuffer.at(bufferOffset);
}

auto HFSZlibReader::readRun(int runIndex, void *buf, int32_t count,
                            uint64_t offset) -> int32_t {
    // We're in a different run or we're skipping back in the run, so we can't
    // resume anything
    if (runIndex != m_lastRun || offset < m_lastEnd) {
        zlibExit();
        zlibInit();
        m_lastEnd = 0;
        m_inputPos = 0;
        m_lastUncompressed = false;
    }

    // We're skipping forward in the current run. Waste decompress the data in
    // between.
    if (m_lastEnd < offset) {
        std::array<char, static_cast<size_t>(16 * 1024)> waste{};

        while (m_lastEnd < offset) {
            int const thistime = static_cast<int>(
                std::min<uint64_t>(waste.size(), offset - m_lastEnd));
            readRun(runIndex, waste.data(), thistime, m_lastEnd);
        }
    }

    // Decompress
    int32_t done = 0;

    while (done < count) {
        int status = 0;
        int thistime = 0;
        uint32_t available = 0;
        const uint8_t *input = nullptr;

        thistime = count - done;

        if (!m_lastUncompressed) {
            input = compressedInput(runIndex, available);
        }

        // Special handling for uncompressed blocks
        if (m_lastUncompressed ||
            (done == 0 && available > 0 && m_inputPos == 0 &&
             (input[0] & 0xf) == 0xf)) {
            if (!m_lastUncompressed) {
                m_inputPos++;
            }

            count = std::min<int32_t>(
                count,
                static_cast<int>(m_offsets.at(runIndex).second - offset - 1));
            int32_t const read = m_reader->read(
                buf, count, m_inputPos + m_offsets.at(runIndex).first);
            m_inputPos += read;

            m_lastEnd += read;
            m_lastUncompressed = true;
            m_lastRun = runIndex;
            return read;
        }

        m_strm.next_in = const_cast<Bytef *>(input);
        m_strm.next_out = (static_cast<Bytef *>(buf)) + done;
        m_strm.avail_in = available;
        m_strm.avail_out = thistime;

        status = zng_inflate(&m_strm, Z_SYNC_FLUSH);

        if (status < 0) {
            throw io_error("Inflate error");
        }

        done += static_cast<int32_t>(thistime - m_strm.avail_out);
        m_inputPos += available - m_strm.avail_in;

        if (status == Z_STREAM_END) {
            break;
        }
    }

    m_lastEnd += done;
    m_lastRun = runIndex;

    return done;
}

auto HFSZlibReader::read(void *buf, int32_t count, uint64_t offset) -> int32_t {
    int32_t done = 0;

    if (offset + count > m_uncompressedSize) {
        count = static_cast<int32_t>(m_uncompressedSize - offset);
    }

    while (done < count) {
        uint64_t runOffset = 0;
        uint32_t thisTime = 0;
        uint32_t read = 0;
        const int runIndex = static_cast<int>((offset + done) / RUN_LENGTH);

        // runOffset only relevant in first run
        if (done == 0) {
            runOffset = offset % RUN_LENGTH;
        }

        thisTime = std::min<uint32_t>(RUN_LENGTH, count - done);
        read = readRun(runIndex, static_cast<char *>(buf) + done,
                       static_cast<int32_t>(thisTime), runOffset);

        if (read != thisTime) {
            throw io_error("Short read from readRun");
        }

        done += static_cast<int32_t>(read);
    }

    return done;
}

auto HFSZlibReader::length() -> uint64_t { return m_uncompressedSize; }
