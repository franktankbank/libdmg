#include "hfsplus.hpp"
#include <HFSExtentsOverflowBTree.hpp>
#include <HFSFork.hpp>
#include <algorithm>
#include <be.hpp>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <exceptions.hpp>
#include <stdexcept>
#include <utility>

HFSFork::HFSFork(HFSVolume *vol, const HFSPlusForkData &fork,
                 HFSCatalogNodeID cnid, bool resourceFork)
    : m_volume(vol), m_fork(fork), m_cnid(cnid), m_resourceFork(resourceFork) {
    for (int i = 0; i < 8; i++) {
        auto const &elem = m_fork.extents.at(i);
        if (elem.blockCount > 0) {
            m_extents.push_back(
                HFSPlusExtentDescriptor{.startBlock = be(elem.startBlock),
                                        .blockCount = be(elem.blockCount)});
        }
    }
}

auto HFSFork::length() -> uint64_t { return be(m_fork.logicalSize); }

void HFSFork::loadFromOverflowsFile(uint32_t blocksSoFar) {
    const size_t oldCount = m_extents.size();

    if (m_cnid == 0U) {
        throw std::logic_error(
            "Cannot search extents file, CNID is kHFSNullID");
    }

    if (oldCount < 8) {
        throw io_error(
            "Loaded extent count < 8, but appropriate extent not found");
    }

    m_volume->m_overflowExtents->findExtentsForFile(m_cnid, m_resourceFork,
                                                    blocksSoFar, m_extents);
    if (m_extents.size() == oldCount) {
        throw io_error("Overflow extents not found for given CNID");
    }
}

auto HFSFork::read(void *buf, int32_t count, uint64_t offset) -> int32_t {
    const auto blockSize = be(m_volume->m_header.blockSize);
    const uint32_t firstBlock = offset / blockSize;
    uint32_t blocksSoFar = 0;
    int firstExtent = 0;
    int extent = 0;
    uint32_t read = 0;
    uint64_t offsetInExtent = 0;

    if (offset > be(m_fork.logicalSize)) {
        count = 0;
    } else if (offset + count > be(m_fork.logicalSize)) {
        count = static_cast<int32_t>(be(m_fork.logicalSize) - offset);
    }

    if (count == 0) {
        return 0;
    }

    firstExtent = -1;
    blocksSoFar = 0;
    offsetInExtent = offset;
    int i = 0;
    while (firstExtent == -1) {
        // locate the first extent
        for (; i < m_extents.size(); i++) {
            if (m_extents.at(i).blockCount + blocksSoFar > firstBlock) {
                firstExtent = i;
                break;
            }

            blocksSoFar += m_extents.at(i).blockCount;
            offsetInExtent -=
                m_extents.at(i).blockCount * static_cast<uint64_t>(blockSize);
        }

        if (firstExtent == -1) {
            loadFromOverflowsFile(blocksSoFar);
        }
    }

    // start reading blocks
    extent = firstExtent;
    while (std::cmp_less(read, count) && read + offset < length()) {
        int32_t thistime = 0;
        int32_t reallyRead = 0;
        uint64_t volumeOffset = 0;

        if (extent >= m_extents.size()) {
            loadFromOverflowsFile(blocksSoFar);
        }

        thistime = static_cast<int32_t>(std::min<int64_t>(
            static_cast<int64_t>((m_extents.at(extent).blockCount *
                                  static_cast<uint64_t>(blockSize)) -
                                 offsetInExtent),
            count - read));

        if (thistime == 0) {
            throw std::logic_error("Internal error: thistime == 0");
        }

        volumeOffset = (m_extents.at(extent).startBlock *
                        static_cast<uint64_t>(blockSize)) +
                       offsetInExtent;

        reallyRead = m_volume->m_reader->read(static_cast<char *>(buf) + read,
                                              thistime, volumeOffset);
        assert(reallyRead <= thistime);

        read += reallyRead;

        if (reallyRead != thistime) {
            break;
        }

        blocksSoFar += m_extents.at(extent).blockCount;
        extent++;
        offsetInExtent = 0;
    }

    assert(read <= count);

    return static_cast<int32_t>(read);
}
