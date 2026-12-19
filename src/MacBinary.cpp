#include "Reader.hpp"
#include <cstdint>
#include <memory>
#include <utility>

#include <MacBinary.hpp>
#include <SubReader.hpp>
#include <be.hpp>
#include <exceptions.hpp>

MacBinary::MacBinary(std::shared_ptr<Reader> reader)
    : m_reader(std::move(reader)), m_header() {
    if (m_reader->read(&m_header, sizeof(m_header), 0) != sizeof(m_header)) {
        throw io_error("Error reading MacBinary header");
    }
}

auto MacBinary::getDataFork() -> std::shared_ptr<Reader> {
    uint32_t extraLen = 0;

    if (be(m_header.signature) == 'mBIN') {
        extraLen = be(m_header.sec_header_len);
    }

    return std::make_shared<SubReader>(m_reader, sizeof(m_header) + extraLen,
                                       be(m_header.data_len));
}

auto MacBinary::getResourceFork() -> std::shared_ptr<Reader> {
    uint32_t extraLen = 0;

    if (be(m_header.signature) == 'mBIN') {
        extraLen = be(m_header.sec_header_len);
    }

    extraLen += be(m_header.data_len);
    extraLen = (extraLen + 127) / 128 * 128;

    return std::make_shared<SubReader>(m_reader, sizeof(m_header) + extraLen,
                                       be(m_header.resource_len));
}
