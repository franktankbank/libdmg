#pragma once

#include "Reader.hpp"
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>
#include <zlib-ng.h>

class HFSZlibReader : public Reader {
  public:
    HFSZlibReader(std::shared_ptr<Reader> parent, uint64_t uncompressedSize,
                  bool singleRun = false);
    ~HFSZlibReader() override;

    HFSZlibReader(const HFSZlibReader &) = delete;
    auto operator=(const HFSZlibReader &) -> HFSZlibReader & = delete;
    HFSZlibReader(HFSZlibReader &&) = delete;
    auto operator=(HFSZlibReader &&) -> HFSZlibReader & = delete;

    auto read(void *buf, int32_t count, uint64_t offset) -> int32_t override;
    auto length() -> uint64_t override;
    void adviseOptimalBlock(uint64_t offset, uint64_t &blockStart,
                            uint64_t &blockEnd) override;

  private:
    auto readRun(int runIndex, void *buf, int32_t count, uint64_t offset)
        -> int32_t;
    auto compressedInput(int runIndex, uint32_t &available) -> const uint8_t *;
    void zlibInit();
    void zlibExit();

    std::shared_ptr<Reader> m_reader;
    bool m_ownParentReader{};
    uint64_t m_uncompressedSize;
    zng_stream m_strm;
    int m_lastRun = -1;
    uint64_t m_lastEnd = 0, m_inputPos = 0;
    bool m_lastUncompressed = false;
    // Compressed data read from m_reader: part of run m_inputBufferRun, from
    // its byte m_inputBufferStart
    std::vector<uint8_t> m_inputBuffer;
    int m_inputBufferRun = -1;
    uint64_t m_inputBufferStart = 0;
    std::vector<std::pair<uint32_t, uint32_t>> m_offsets;
};
