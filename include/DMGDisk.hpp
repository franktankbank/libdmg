#pragma once

#include "CacheZone.hpp"
#include "PartitionedDisk.hpp"
#include "Reader.hpp"
#include "dmg.hpp"
#include <cstdint>
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <libxml/xpath.h>
#include <memory>
#include <string>
#include <vector>

class DMGDisk : public PartitionedDisk {
  public:
    explicit DMGDisk(std::shared_ptr<Reader> reader);
    ~DMGDisk() override;

    DMGDisk(const DMGDisk &) = delete;
    auto operator=(const DMGDisk &) -> DMGDisk & = delete;
    DMGDisk(DMGDisk &&) = delete;
    auto operator=(DMGDisk &&) -> DMGDisk & = delete;

    [[nodiscard]] auto partitions() const
        -> const std::vector<Partition> & override {
        return m_partitions;
    }
    auto readerForPartition(int index) -> std::shared_ptr<Reader> override;

    static auto isDMG(const std::shared_ptr<Reader> &reader) -> bool;

    // The data of the resource of the given type and ID in the image's resource
    // fork (UDIF plist "resource-fork" dictionary); false if the image has no
    // such resource.
    auto resource(const std::string &type, int id, std::vector<uint8_t> &data)
        -> bool;

  private:
    void loadKoly(const UDIFResourceFile &koly);
    auto loadPartitionElements(xmlXPathContextPtr xpathContext,
                               xmlNodeSetPtr nodes) -> bool;
    static auto parseNameAndType(const std::string &nameAndType,
                                 std::string &name, std::string &type) -> bool;
    static auto base64Decode(const std::string &input,
                             std::vector<uint8_t> &output) -> bool;
    auto loadBLKXTableForPartition(int index) -> BLKXTable *;
    auto readerForKolyBlock(int index) -> std::shared_ptr<Reader>;

    std::shared_ptr<Reader> m_reader;
    std::vector<Partition> m_partitions;
    UDIFResourceFile m_udif;
    xmlDocPtr m_kolyXML{};
    std::shared_ptr<CacheZone> m_zone;
};
