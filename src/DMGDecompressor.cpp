#include <DMGDecompressor.hpp>
#include <Reader.hpp>
#include <array>
#include <bzlib.h>
#include <cstdint>
#include <dmg.hpp>
#include <new>
#include <zlib-ng.h>
#ifdef COMPILE_WITH_LZFSE
#include <lzfse.h>
#endif
#include <adc.hpp>
#include <algorithm>
#include <cassert>
#include <cstring>
#include <exceptions.hpp>
#include <limits>
#include <memory>
#include <vector>

class DMGDecompressor_Zlib : public DMGDecompressor {
  public:
    explicit DMGDecompressor_Zlib(const std::shared_ptr<Reader> &reader);
    ~DMGDecompressor_Zlib() override;

    DMGDecompressor_Zlib(const DMGDecompressor_Zlib &) = delete;
    auto operator=(const DMGDecompressor_Zlib &)
        -> DMGDecompressor_Zlib & = delete;
    DMGDecompressor_Zlib(DMGDecompressor_Zlib &&) = delete;
    auto operator=(DMGDecompressor_Zlib &&) -> DMGDecompressor_Zlib & = delete;

    auto decompress(void *output, int32_t count, int64_t offset)
        -> int32_t override;

  private:
    virtual auto decompress(void *output, int32_t count) -> int32_t;
    zng_stream m_strm{};
};

class DMGDecompressor_Bzip2 : public DMGDecompressor {
  public:
    explicit DMGDecompressor_Bzip2(const std::shared_ptr<Reader> &reader);
    ~DMGDecompressor_Bzip2() override;

    DMGDecompressor_Bzip2(const DMGDecompressor_Bzip2 &) = delete;
    auto operator=(const DMGDecompressor_Bzip2 &)
        -> DMGDecompressor_Bzip2 & = delete;
    DMGDecompressor_Bzip2(DMGDecompressor_Bzip2 &&) = delete;
    auto operator=(DMGDecompressor_Bzip2 &&)
        -> DMGDecompressor_Bzip2 & = delete;

    auto decompress(void *output, int32_t count, int64_t offset)
        -> int32_t override;

  private:
    virtual auto decompress(void *output, int32_t count) -> int32_t;
    bz_stream m_strm{};
};

class DMGDecompressor_ADC : public DMGDecompressor {
  public:
    // The ADC decoder is fed (and consumes) whatever it is given a piece at a
    // time, so its input is kept at the former size
    explicit DMGDecompressor_ADC(const std::shared_ptr<Reader> &reader)
        : DMGDecompressor(reader, 8 * 1024) {}
    auto decompress(void *output, int32_t count, int64_t offset)
        -> int32_t override;
};

class DMGDecompressor_LZFSE : public DMGDecompressor {
  public:
    explicit DMGDecompressor_LZFSE(const std::shared_ptr<Reader> &reader)
        : DMGDecompressor(reader, 1) {} // reads its input itself
    auto decompress(void *output, int32_t count, int64_t offset)
        -> int32_t override;

  private:
    virtual auto decompress(void *output, int32_t outputBytes) -> int32_t;
};

DMGDecompressor::DMGDecompressor(const std::shared_ptr<Reader> &reader,
                                 uint32_t inputBufferSize)
    : m_reader(reader) {
    // There is no use for a buffer larger than the compressed data
    m_bufSize = std::max<uint64_t>(
        1, std::min<uint64_t>(inputBufferSize, reader->length()));
    m_buf = std::make_unique<std::vector<char>>(m_bufSize);
}

auto DMGDecompressor::create(RunType runType,
                             const std::shared_ptr<Reader> &reader)
    -> std::unique_ptr<DMGDecompressor> {
    switch (runType) {
    case RunType::Zlib:
        return std::make_unique<DMGDecompressor_Zlib>(reader);
    case RunType::Bzip2:
        return std::make_unique<DMGDecompressor_Bzip2>(reader);
    case RunType::ADC:
        return std::make_unique<DMGDecompressor_ADC>(reader);
#ifdef COMPILE_WITH_LZFSE
    case RunType::LZFSE:
        return std::make_shared<DMGDecompressor_LZFSE>(reader);
#endif
    default:
        return nullptr;
    }
}

auto DMGDecompressor::readSome(char **ptr) -> int {
    *ptr = m_buf->data();
    int const rd =
        m_reader->read(m_buf.get(), static_cast<int32_t>(m_bufSize), m_pos);

    if (rd <= 0) {
        throw io_error("DMGDecompressor cannot read from stream");
    }

    return rd;
}

void DMGDecompressor::readExactly(void *buf, uint64_t count) {
    uint64_t done = 0;

    while (done < count) {
        const int32_t thistime = static_cast<int32_t>(std::min<uint64_t>(
            count - done, std::numeric_limits<int32_t>::max()));
        const int32_t rd = m_reader->read(static_cast<char *>(buf) + done,
                                          thistime, m_pos + done);

        if (rd <= 0) {
            throw io_error("DMGDecompressor cannot read from stream");
        }
        done += rd;
    }
    processed(static_cast<int>(count));
}

void DMGDecompressor::processed(int bytes) { m_pos += bytes; }

DMGDecompressor_Zlib::DMGDecompressor_Zlib(
    const std::shared_ptr<Reader> &reader)
    : DMGDecompressor(reader) {
    memset(&m_strm, 0, sizeof(m_strm));
    if (zng_inflateInit(&m_strm) != Z_OK) {
        throw std::bad_alloc();
    }
}

DMGDecompressor_Zlib::~DMGDecompressor_Zlib() { zng_inflateEnd(&m_strm); }

auto DMGDecompressor_Zlib::decompress(void *output, int32_t count) -> int32_t {
    int status = 0;
    char *input = nullptr;
    int bytesRead = 0;

    m_strm.next_out = static_cast<uint8_t *>(output);
    m_strm.avail_out = count;
    if (count == 0) {
        return 0;
    }
    while (m_strm.avail_out > 0) {
        if (m_strm.avail_in == 0) {
            bytesRead = readSome(&input);
            if (bytesRead <= 0) {
                throw io_error("Error reading zlib stream");
            }
            processed(bytesRead);
            m_strm.next_in = reinterpret_cast<uint8_t *>(input);
            m_strm.avail_in = static_cast<uint32_t>(bytesRead);
        }

        status = zng_inflate(&m_strm, Z_SYNC_FLUSH);

        if (status == Z_STREAM_END) {
            return static_cast<int32_t>(count - m_strm.avail_out);
        }
        if (status < 0) {
            return status;
        }
    }

    return count;
}

auto DMGDecompressor_Zlib::decompress(void *output, int32_t count,
                                      int64_t offset) -> int32_t {
    int32_t const done = 0;

    while (offset > 0) {
        std::array<char, 4096> waste{};
        int32_t const to_read = static_cast<int32_t>(
            std::min(static_cast<int64_t>(waste.size()), offset));
        int32_t const bytesDecompressed = decompress(waste.data(), to_read);
        if (bytesDecompressed <= 0) {
            return bytesDecompressed;
        }
        offset -= bytesDecompressed;
    }
    int32_t const bytesDecompressed =
        decompress(static_cast<uint8_t *>(output) + done, count);
    return bytesDecompressed;
}

DMGDecompressor_Bzip2::DMGDecompressor_Bzip2(
    const std::shared_ptr<Reader> &reader)
    : DMGDecompressor(reader) {
    memset(&m_strm, 0, sizeof(m_strm));
    if (BZ2_bzDecompressInit(&m_strm, 0, 0) != Z_OK) {
        throw std::bad_alloc();
    }
}

DMGDecompressor_Bzip2::~DMGDecompressor_Bzip2() {
    BZ2_bzDecompressEnd(&m_strm);
}

auto DMGDecompressor_Bzip2::decompress(void *output, int32_t count) -> int32_t {
    int status = 0;
    char *input = nullptr;
    int bytesRead = 0;

    m_strm.next_out = static_cast<char *>(output);
    m_strm.avail_out = count;
    if (count == 0) {
        return 0;
    }
    while (m_strm.avail_out > 0) {
        if (m_strm.avail_in == 0) {
            bytesRead = readSome(&input);
            if (bytesRead <= 0) {
                throw io_error("Error reading bz2 stream");
            }
            processed(bytesRead);
            m_strm.next_in = input;
            m_strm.avail_in = static_cast<uint32_t>(bytesRead);
        }

        status = BZ2_bzDecompress(&m_strm);

        if (status == BZ_STREAM_END) {
            break;
        }
        if (status < 0) {
            return status;
        }
    }

    return count;
}

auto DMGDecompressor_Bzip2::decompress(void *output, int32_t count,
                                       int64_t offset) -> int32_t {
    int32_t const done = 0;

    while (offset > 0) {
        std::array<char, 4096> waste{};
        int32_t const to_read = static_cast<int32_t>(
            std::min(static_cast<int64_t>(waste.size()), offset));
        int32_t const bytesDecompressed = decompress(waste.data(), to_read);
        if (bytesDecompressed <= 0) {
            return bytesDecompressed;
        }
        offset -= bytesDecompressed;
    }
    int32_t const bytesDecompressed =
        decompress(static_cast<uint8_t *>(output), count);
    return bytesDecompressed;
}

auto DMGDecompressor_ADC::decompress(void *output, int32_t count,
                                     int64_t offset) -> int32_t {
    if (offset < 0) {
        throw io_error("offset < 0");
    }

    int32_t countLeft = count;
    int nb_read = 0;
    int32_t nb_input_char_used = 0;
    char *inputBuffer = nullptr;
    int restartIndex = 0;
    int bytes_written = 0;

    std::array<uint8_t, 0x20000 + 0x80>
        decrompressBuffer{}; // 2x maximum lookback + maximum
                             // size of a decompressed chunk

    while (countLeft > 0) {
        nb_read = readSome(&inputBuffer);

        nb_input_char_used =
            adc_decompress(nb_read, reinterpret_cast<uint8_t *>(inputBuffer),
                           decrompressBuffer.size(), decrompressBuffer.data(),
                           restartIndex, &bytes_written);

        if (nb_input_char_used == 0) {
            throw io_error("nb_input_char_used == 0");
        }

        if (bytes_written >= offset + countLeft) {
            memcpy(output, decrompressBuffer.data() + offset, countLeft);
            countLeft = 0;
        } else if (bytes_written >= 0x20000) {
            if (offset < 0x10000) {
                memcpy(output, decrompressBuffer.data() + offset,
                       0x10000 - offset);
                output = (static_cast<uint8_t *>(output)) + 0x10000 - offset;
                offset = 0;
                countLeft -= static_cast<int32_t>(0x10000 - offset);
            } else {
                // to copy = 0
                offset -= 0x10000;
            }
            memmove(decrompressBuffer.data(),
                    decrompressBuffer.data() + 0x10000,
                    bytes_written -
                        0x10000); // memory can overlap, so memmove in mandatory
            restartIndex = bytes_written - 0x10000;
        } else {
            restartIndex = bytes_written;
        }

        processed(nb_input_char_used);
    }
    return count;
}

#ifdef COMPILE_WITH_LZFSE

auto DMGDecompressor_LZFSE::decompress(void *output, int32_t outputBytes)
    -> int32_t {
    // A LZFSE block is decoded from its whole compressed data, which is read in
    // one go
    const uint64_t inputBytes = readerLength();
    std::unique_ptr<std::vector<char>> const input =
        std::make_unique<std::vector<char>>(inputBytes);

    readExactly(input.get(), inputBytes);

    const size_t out_size = lzfse_decode_buffer(
        static_cast<uint8_t *>(output), outputBytes,
        reinterpret_cast<const uint8_t *>(input.get()), inputBytes, nullptr);

    if (out_size == 0) {
        throw io_error("DMGDecompressor_LZFSE failed");
    }

    return static_cast<int32_t>(out_size);
}

auto DMGDecompressor_LZFSE::decompress(void *output, int32_t count,
                                       int64_t offset) -> int32_t {
    int32_t done = 0;

    while (offset > 0) {
        std::array<char, 4096> waste{};
        int32_t const to_read = static_cast<int32_t>(
            std::min(static_cast<int64_t>(waste.size()), offset));
        int32_t const bytesDecompressed = decompress(waste.data(), to_read);
        // bytesDecompressed seems to be always equal to to_read
        assert(bytesDecompressed == to_read);
        offset -= bytesDecompressed;
    }
    done = decompress(output, count);
    return done;
}

#endif
