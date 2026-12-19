#pragma once

#include "Reader.hpp"
#include "dmg.hpp"
#include <cstdint>
#include <memory>
#include <vector>

class DMGDecompressor {
  protected:
    // Compressed data is read from the image in pieces of this size, so that a
    // run does not take a read per few KB
    static const uint32_t DEFAULT_INPUT_BUFFER_SIZE = 64 * 1024;

    // inputBufferSize is the most that readSome() reads at once
    explicit DMGDecompressor(
        const std::shared_ptr<Reader> &reader,
        uint32_t inputBufferSize = DEFAULT_INPUT_BUFFER_SIZE);
    auto readSome(char **ptr) -> int;
    // Reads the next count bytes of input in full, and counts them as processed
    void readExactly(void *buf, uint64_t count);
    void processed(int bytes);
    [[nodiscard]] auto readerLength() const -> uint64_t {
        return m_reader->length();
    }

  public:
    virtual ~DMGDecompressor() = default;

    DMGDecompressor(const DMGDecompressor &) = delete;
    auto operator=(const DMGDecompressor &) -> DMGDecompressor & = delete;
    DMGDecompressor(DMGDecompressor &&) = delete;
    auto operator=(DMGDecompressor &&) -> DMGDecompressor & = delete;

    virtual auto decompress(void *output, int32_t count, int64_t offset)
        -> int32_t = 0;

    static auto create(RunType runType, const std::shared_ptr<Reader> &reader)
        -> std::unique_ptr<DMGDecompressor>;

  private:
    std::shared_ptr<Reader> m_reader;
    uint32_t m_pos{0};
    uint32_t m_bufSize;
    std::unique_ptr<std::vector<char>> m_buf;
};
