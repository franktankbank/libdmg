#include <GPTDisk.hpp>
#include <Reader.hpp>
#include <SubReader.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exceptions.hpp>
#include <gpt.hpp>
#include <iomanip>
#include <ios>
#include <memory>
#include <sstream>
#include <string>
#include <utility>

GPTDisk::GPTDisk(std::shared_ptr<Reader> reader) : m_reader(std::move(reader)) {
    loadPartitions(nullptr);
}

GPTDisk::GPTDisk(const std::shared_ptr<Reader> &protectiveMBR,
                 std::shared_ptr<Reader> partitionTable)
    : m_reader(nullptr) {
    if (!isGPTDisk(protectiveMBR)) {
        throw io_error("Not a GPT disk!");
    }
    loadPartitions(std::move(partitionTable));
}

auto GPTDisk::isGPTDisk(const std::shared_ptr<Reader> &reader) -> bool {
    ProtectiveMBR mbr{};
    if (reader->read(&mbr, sizeof(mbr), 0) != sizeof(mbr)) {
        return false;
    }

    if (mbr.signature != MBR_SIGNATURE) {
        return false;
    }
    if (mbr.partitions.at(0).type != MPT_GPT_FAKE_TYPE) {
        return false;
    }

    return true;
}

auto GPTDisk::makeGUID(const GPT_GUID &guid) -> std::string {
    std::stringstream ss;
    int const pos = 0;

    ss << std::hex << std::uppercase;
    ss << std::setw(8) << std::setfill('0') << guid.data1;

    ss << '-';
    ss << std::setw(4) << std::setfill('0') << guid.data2 << '-' << guid.data3
       << '-';

    for (int i = 0; i < 8; i++) {
        ss << std::setw(2) << std::setfill('0')
           << static_cast<uint32_t>(guid.data4.at(i));
        if (i == 1) {
            ss << '-';
        }
    }

    return ss.str();
}

void GPTDisk::loadPartitions(std::shared_ptr<Reader> table) {
    uint64_t offset = 0;
    int32_t rd = 0;
    std::array<GPTPartition, 128> part{};

    if (table) {
        offset = 0;
    } else {
        offset = static_cast<uint64_t>(2 * 512);
        table = m_reader;
    }

    rd = table->read(part.data(), part.size(), offset);

    for (int i = 0; i < rd / sizeof(GPTPartition); i++) {
        Partition p;
        std::array<char, 37> name{};
        std::string const typeGUID = makeGUID(part.at(i).typeGUID);

        memset(name.data(), 0, name.size());
        for (int j = 0; j < 36; j++) {
            name.at(j) = static_cast<char>(part.at(i).name.at(j));
        }

        p.name = name.data();
        p.size = (part.at(i).lastLBA - part.at(i).firstLBA + 1) * 512;
        p.offset = part.at(i).firstLBA * 512;

        if (typeGUID == GUID_EMPTY) {
            p.type = "Apple_Free";
        } else if (typeGUID == GUID_HFSPLUS) {
            p.type = "Apple_HFS";
        } else {
            p.type = typeGUID;
        }

        m_partitions.push_back(p);
    }
}

auto GPTDisk::readerForPartition(int index) -> std::shared_ptr<Reader> {
    const Partition &part = m_partitions.at(index);
    return std::shared_ptr<Reader>(
        new SubReader(m_reader, part.offset, part.size));
}
