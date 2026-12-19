#include <AppleDisk.hpp>
#include <Reader.hpp>
#include <SubReader.hpp>
#include <apm.hpp>
#include <be.hpp>
#include <cstddef>
#include <cstdint>
#include <exceptions.hpp>
#include <memory>
#include <utility>

AppleDisk::AppleDisk(std::shared_ptr<Reader> reader)
    : m_reader(std::move(reader)), m_block0() {
    load(nullptr);
}

AppleDisk::AppleDisk(std::shared_ptr<Reader> readerBlock0,
                     const std::shared_ptr<Reader> &readerPM)
    : m_reader(std::move(readerBlock0)), m_block0() {
    load(readerPM);
}

auto AppleDisk::load(const std::shared_ptr<Reader> &readerPM) -> void {
    size_t blockSize = 0;

    m_reader->read(&m_block0, sizeof(m_block0), 0);

    if (be(m_block0.sbSig) != BLOCK0_SIGNATURE) {
        throw io_error("Invalid block0 signature");
    }

    blockSize = be(m_block0.sbBlkSize);

    if (blockSize == 0U) {
        int lastOK = -1;
        blockSize = 512;

        for (int i = 0; i < 63; i++) {
            DPME dpme{};
            uint64_t offset = 0;

            if (!readerPM) {
                offset = (i + 1) * blockSize;
            } else {
                offset = i * blockSize;
            }

            if (!readerPM) {
                m_reader->read(&dpme, sizeof(dpme), offset);
            } else {
                readerPM->read(&dpme, sizeof(dpme), offset);
            }

            if (be(dpme.dpme_signature) != DPME_SIGNATURE) {
                continue;
            }

            if (lastOK != i - 1) {
                blockSize *= i - lastOK;
                break;
            }
            lastOK = i;
        }
    }

    for (int i = 0; i < 63; i++) {
        DPME dpme{};
        uint64_t offset = 0;
        Partition part;

        if (!readerPM) {
            offset = (i + 1) * blockSize;
        } else {
            offset = i * blockSize;
        }

        if (!readerPM) {
            if (m_reader->read(&dpme, sizeof(dpme), offset) != sizeof(dpme)) {
                break;
            }
        } else {
            if (readerPM->read(&dpme, sizeof(dpme), offset) != sizeof(dpme)) {
                break;
            }
        }

        if (be(dpme.dpme_signature) != DPME_SIGNATURE) {
            continue;
        }

        part.name = dpme.dpme_name.data();
        part.type = dpme.dpme_type.data();
        part.offset =
            static_cast<uint64_t>(be(dpme.dpme_pblock_start)) * blockSize;
        part.size = static_cast<uint64_t>(be(dpme.dpme_pblocks)) * blockSize;

        m_partitions.push_back(part);
    }
}

auto AppleDisk::isAppleDisk(const std::shared_ptr<Reader> &reader) -> bool {
    decltype(Block0::sbSig) sig = 0;
    reader->read(&sig, sizeof(sig), 0);
    return be(sig) == BLOCK0_SIGNATURE;
}

auto AppleDisk::readerForPartition(int index) -> std::shared_ptr<Reader> {
    const Partition &part = m_partitions.at(index);
    return std::shared_ptr<Reader>(
        new SubReader(m_reader, part.offset, part.size));
}
