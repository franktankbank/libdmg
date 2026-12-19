#include <DMGDecompressor.hpp>
#include <DMGPartition.hpp>
#include <Reader.hpp>
#include <SubReader.hpp>
#include <algorithm>
#include <be.hpp>
#include <cstdint>
#include <cstring>
#include <dmg.hpp>
#include <exceptions.hpp>
#include <memory>
#include <stdexcept>
#include <utility>

static const int SECTOR_SIZE = 512;

DMGPartition::DMGPartition(std::shared_ptr<Reader> disk, BLKXTable *table)
    : m_disk(std::move(disk)), m_table(table) {
    for (uint32_t i = 0; i < be(m_table->blocksRunCount); i++) {
        auto const type = RunType(be(m_table->runs.at(i).type));
        if (type == RunType::Comment || type == RunType::Terminator) {
            continue;
        }

        m_sectors[be(m_table->runs.at(i).sectorStart)] = i;
    }
}

DMGPartition::~DMGPartition() {
    operator delete(m_table); // allocated with operator new(size) by DMGDisk
}

void DMGPartition::adviseOptimalBlock(uint64_t offset, uint64_t &blockStart,
                                      uint64_t &blockEnd) {
    auto itRun = m_sectors.upper_bound(offset / SECTOR_SIZE);

    if (itRun == m_sectors.begin()) {
        throw io_error("Invalid run sector data");
    }

    if (itRun == m_sectors.end()) {
        blockEnd = length();
    } else {
        blockEnd = itRun->first * SECTOR_SIZE;
    }

    itRun--;

    blockStart = itRun->first * SECTOR_SIZE;

    // Issue #22: empty areas may be larger than 2**31 (causing bugs in
    // callers). Moreover, there is no such thing as "optimal block" in
    // zero-filled areas.
    auto const runType = RunType(be(m_table->runs.at(itRun->second).type));
    if (runType == RunType::ZeroFill || runType == RunType::Unknown ||
        runType == RunType::Raw) {
        Reader::adviseOptimalBlock(offset, blockStart, blockEnd);
    }
}

auto DMGPartition::read(void *buf, int32_t count, uint64_t offset) -> int32_t {
    int32_t done = 0;

    while (done < count) {
        auto itRun = m_sectors.upper_bound((offset + done) / SECTOR_SIZE);
        uint64_t offsetInSector = 0;
        int32_t thistime = 0;

        if (offset + done >= length()) {
            break; // read beyond EOF
        }

        if (itRun == m_sectors.begin()) {
            throw io_error("Invalid run sector data");
        }

        itRun--; // move to the sector we want to read

        if (done == 0) {
            offsetInSector = offset - (itRun->first * SECTOR_SIZE);
        }

        thistime = readRun((static_cast<char *>(buf)) + done,
                           static_cast<int32_t>(itRun->second), offsetInSector,
                           count - done);
        if (thistime == 0) {
            throw io_error("Unexpected EOF from readRun");
        }

        done += thistime;
    }

    return done;
}

auto DMGPartition::readRun(void *buf, int32_t runIndex, uint64_t offsetInSector,
                           int32_t count) -> int32_t {
    BLKXRun const *run = &m_table->runs.at(runIndex);
    auto const runType = RunType(be(run->type));

    count = static_cast<int32_t>(std::min<uint64_t>(
        count, (be(run->sectorCount) * 512) - offsetInSector));

    switch (runType) {
    case RunType::Unknown: // My guess is that this value indicates a hole in
                           // the file (sparse file)
    case RunType::ZeroFill:
        memset(buf, 0, count);
        return count;
    case RunType::Raw:
        return m_disk->read(buf, count,
                            be(run->compOffset) + be(m_table->dataStart) +
                                offsetInSector);
    case RunType::LZFSE:
#ifndef COMPILE_WITH_LZFSE
        throw function_not_implemented_error("LZFSE is not yet supported");
#endif
    case RunType::Zlib:
    case RunType::Bzip2:
    case RunType::ADC: {
        std::unique_ptr<DMGDecompressor> decompressor;
        std::shared_ptr<Reader> subReader;

        subReader = std::make_shared<SubReader>(
            m_disk, be(run->compOffset) + be(m_table->dataStart),
            be(run->compLength));
        decompressor = DMGDecompressor::create(runType, subReader);

        if (!decompressor) {
            throw std::logic_error(
                "DMGDecompressor::create() returned nullptr!");
        }

        unsigned long long int const compLength = be(run->sectorCount) * 512;
        if (offsetInSector > compLength) {
            return 0;
        }
        if (offsetInSector + count > compLength) {
            count = static_cast<int32_t>(compLength - offsetInSector);
        }

        int32_t const dec =
            decompressor->decompress(static_cast<uint8_t *>(buf), count,
                                     static_cast<int64_t>(offsetInSector));
        if (dec < count) {
            throw io_error("Error decompressing stream");
        }
        return count;
    }
    default:
        return 0;
    }
}

auto DMGPartition::length() -> uint64_t {
    return be(m_table->sectorCount) * SECTOR_SIZE;
}
