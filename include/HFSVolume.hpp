#pragma once

#include "CacheZone.hpp"
#include "Reader.hpp"
#include "hfs.hpp"
#include "hfsplus.hpp"
#include <cstdint>
#include <memory>
#include <string>

class HFSCatalogBTree;
class HFSFork;
class HFSExtentsOverflowBTree;
class HFSAttributeBTree;

class HFSVolume {
  public:
    explicit HFSVolume(std::shared_ptr<Reader> reader);

    ~HFSVolume();

    // Prevent copying
    HFSVolume(const HFSVolume &) = delete;
    auto operator=(const HFSVolume &) -> HFSVolume & = delete;
    HFSVolume(HFSVolume &&) noexcept;
    auto operator=(HFSVolume &&) noexcept -> HFSVolume &;

    void usage(uint64_t &totalBytes, uint64_t &freeBytes) const;
    [[nodiscard]] auto blockSize() const -> uint32_t;
    auto rootCatalogTree() -> HFSCatalogBTree *;
    auto volumeName() -> std::string; // see HFSCatalogBTree::volumeName

    [[nodiscard]] auto isHFSX() const -> bool;
    auto attributes() -> HFSAttributeBTree * { return m_attributes.get(); }
    [[nodiscard]] auto volumeSize() const -> uint64_t {
        return m_reader->length();
    }

    static auto isHFSPlus(const std::shared_ptr<Reader> &reader) -> bool;

    auto getFileZone() -> std::shared_ptr<CacheZone> { return m_fileZone; }
    auto getBtreeZone() -> std::shared_ptr<CacheZone> { return m_btreeZone; }

  private:
    void processEmbeddedHFSPlus(HFSMasterDirectoryBlock *block);

    std::shared_ptr<Reader> m_reader;
    std::shared_ptr<Reader> m_embeddedReader;
    std::unique_ptr<HFSExtentsOverflowBTree> m_overflowExtents;
    std::unique_ptr<HFSAttributeBTree> m_attributes;
    HFSPlusVolumeHeader m_header;
    std::shared_ptr<CacheZone> m_fileZone, m_btreeZone;

    friend class HFSBTree;
    friend class HFSFork;
};
