#include "Reader.hpp"
#include <ResourceFork.hpp>
#include <SubReader.hpp>
#include <be.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <rsrc.hpp>
#include <stdexcept>
#include <utility>
#include <vector>

ResourceFork::ResourceFork(std::shared_ptr<Reader> reader)
    : m_reader(std::move(reader)) {
    loadResources();
}

inline auto operator<(const ResourceFork::Resource &t,
                      const ResourceFork::Resource &that) -> bool {
    if (t.type < that.type) {
        return true;
    }
    if (t.type > that.type) {
        return false;
    }
    return t.id < that.id;
}

void ResourceFork::loadResources() {
    HFSResourceForkHeader header{};
    HFSResourceMapHeader mapHeader{};
    HFSResourceList listHeader;

    if (m_reader->read(&header, sizeof(header), 0) != sizeof(header)) {
        throw std::runtime_error("Short read of resource fork header");
    }

    header.dataOffset = be(header.dataOffset);
    header.mapOffset = be(header.mapOffset);
    header.dataLength = be(header.dataLength);
    header.mapLength = be(header.mapLength);

    if (m_reader->read(&mapHeader, sizeof(mapHeader), header.mapOffset) !=
        sizeof(mapHeader)) {
        throw std::runtime_error("Short read of resource fork map header");
    }

    mapHeader.listOffset = be(mapHeader.listOffset);

    if (m_reader->read(&listHeader, sizeof(listHeader),
                       header.mapOffset + mapHeader.listOffset) !=
        sizeof(listHeader)) {
        throw std::runtime_error("Short read of resource fork map list");
    }

    listHeader.count = be(listHeader.count);

    int const pos = static_cast<int>(header.mapOffset + mapHeader.listOffset +
                                     offsetof(HFSResourceList, items));
    for (int i = 0; i < listHeader.count + 1; i++) {
        HFSResourceListItem item{};
        std::unique_ptr<std::vector<HFSResourcePointer>> ptrs;
        const int offset = static_cast<int>(pos + (sizeof(item) * i));

        if (m_reader->read(&item, sizeof(item), offset) != sizeof(item)) {
            throw std::runtime_error("Short read of an HFSResourceListItem");
        }

        item.type = be(item.type);
        item.count = be(item.count);
        item.offset = be(item.offset);

        ptrs =
            std::make_unique<std::vector<HFSResourcePointer>>(item.count + 1);

        if (m_reader->read(ptrs.get(),
                           static_cast<int32_t>(sizeof(HFSResourcePointer) *
                                                (item.count + 1)),
                           offset + item.offset) !=
            sizeof(HFSResourcePointer) * (item.count + 1)) {
            throw std::runtime_error("Short read of HFSResourcePointers");
        }

        for (int j = 0; j < item.count + 1; j++) {
            HFSResourceHeader hdr;
            Resource const res = {.type = item.type,
                                  .id = be(ptrs->data()[j].resourceId)};
            ResourceLocation loc{};

            loc.offset = header.dataOffset + be(ptrs->data()[j].dataOffset);

            if (m_reader->read(&hdr, sizeof(hdr), loc.offset) != sizeof(hdr)) {
                throw std::runtime_error("Short read of HFSResourceHeader");
            }

            loc.offset += offsetof(HFSResourceHeader, data);
            loc.length = be(hdr.length);

            m_resources.insert({res, loc});
        }
    }
}

auto ResourceFork::getResource(uint32_t resourceType, uint16_t id)
    -> std::shared_ptr<Reader> {
    Resource const res = {.type = resourceType, .id = id};
    auto const it = m_resources.find(res);

    if (it == m_resources.end()) {
        return nullptr;
    }
    return std::shared_ptr<Reader>(
        new SubReader(m_reader, it->second.offset, it->second.length));
}
