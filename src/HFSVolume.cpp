#include "CacheZone.hpp"
#include "Reader.hpp"
#include "hfs.hpp"
#include "hfsplus.hpp"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

#include <HFSAttributeBTree.hpp>
#include <HFSCatalogBTree.hpp>
#include <HFSExtentsOverflowBTree.hpp>
#include <HFSFork.hpp>
#include <HFSVolume.hpp>
#include <SubReader.hpp>
#include <be.hpp>
#include <exceptions.hpp>

HFSVolume::HFSVolume(std::shared_ptr<Reader> reader)
    : m_reader(std::move(reader)), m_embeddedReader(nullptr),
      m_fileZone(std::make_shared<CacheZone>(6400)),
      m_btreeZone(std::make_shared<CacheZone>(6400)), m_header() {
    static_assert(sizeof(HFSPlusVolumeHeader) >=
                      sizeof(HFSMasterDirectoryBlock),
                  "Bad read is about to happen");

    if (m_reader->read(&m_header, sizeof(m_header), 1024) != sizeof(m_header)) {
        throw io_error("Cannot read volume header");
    }

    if (be(m_header.signature) == HFS_SIGNATURE) {
        auto *block = reinterpret_cast<HFSMasterDirectoryBlock *>(&m_header);
        processEmbeddedHFSPlus(block);
    }

    if (be(m_header.signature) != HFSP_SIGNATURE &&
        be(m_header.signature) != HFSX_SIGNATURE) {
        throw io_error("Invalid HFS+/HFSX signature");
    }

    std::shared_ptr<HFSFork> fork =
        std::make_shared<HFSFork>(this, m_header.extentsFile);
    m_overflowExtents =
        std::make_unique<HFSExtentsOverflowBTree>(fork, m_btreeZone);

    if (m_header.attributesFile.logicalSize != 0) {
        fork = std::make_shared<HFSFork>(
            this, m_header.attributesFile,
            static_cast<uint8_t>(kHFS::kHFSAttributesFileID));
        m_attributes = std::make_unique<HFSAttributeBTree>(fork, m_btreeZone);
    }
}

HFSVolume::~HFSVolume() = default;

HFSVolume::HFSVolume(HFSVolume &&) noexcept = default;

auto HFSVolume::operator=(HFSVolume &&) noexcept -> HFSVolume & = default;

void HFSVolume::processEmbeddedHFSPlus(HFSMasterDirectoryBlock *block) {
    uint32_t const blockSize = be(block->drAlBlkSiz);
    uint64_t offset = 0;
    uint64_t length = 0;

    if (be(block->drEmbedSigWord) != HFSP_SIGNATURE &&
        be(block->drEmbedSigWord) != HFSX_SIGNATURE) {
        throw function_not_implemented_error("Original HFS is not supported");
    }

    offset = (blockSize * be(block->drEmbedExtent.startBlock)) +
             (512 * be(block->drAlBlSt));
    length =
        static_cast<uint64_t>(blockSize) * be(block->drEmbedExtent.blockCount);

    m_embeddedReader = std::make_shared<SubReader>(m_reader, offset, length);
    m_reader = m_embeddedReader;

    m_reader->read(&m_header, sizeof(m_header), 1024);
}

auto HFSVolume::isHFSPlus(const std::shared_ptr<Reader> &reader) -> bool {
    HFSPlusVolumeHeader header{};
    if (reader->read(&header, sizeof(header), 1024) != sizeof(header)) {
        return false;
    }

    if (be(header.signature) == HFS_SIGNATURE) {
        auto const *block =
            reinterpret_cast<HFSMasterDirectoryBlock *>(&header);
        return be(block->drEmbedSigWord) == HFSP_SIGNATURE ||
               be(block->drEmbedSigWord) == HFSX_SIGNATURE;
    }

    return be(header.signature) == HFSP_SIGNATURE ||
           be(header.signature) == HFSX_SIGNATURE;
}

auto HFSVolume::blockSize() const -> uint32_t { return be(m_header.blockSize); }

auto HFSVolume::isHFSX() const -> bool {
    return be(m_header.signature) == HFSX_SIGNATURE;
}

void HFSVolume::usage(uint64_t &totalBytes, uint64_t &freeBytes) const {
    totalBytes = static_cast<uint64_t>(be(m_header.blockSize)) *
                 be(m_header.totalBlocks);
    freeBytes =
        static_cast<uint64_t>(be(m_header.blockSize)) * be(m_header.freeBlocks);
}

auto HFSVolume::rootCatalogTree() -> HFSCatalogBTree * {
    std::shared_ptr<HFSFork> const fork = std::make_shared<HFSFork>(
        this, m_header.catalogFile,
        static_cast<uint8_t>(kHFS::kHFSCatalogFileID));
    auto *btree = new HFSCatalogBTree(fork, this, m_btreeZone);

    return btree;
}

auto HFSVolume::volumeName() -> std::string {
    std::unique_ptr<HFSCatalogBTree> catalog(rootCatalogTree());
    return catalog->volumeName();
}
