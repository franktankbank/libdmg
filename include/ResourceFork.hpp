#pragma once

#include "Reader.hpp"
#include <cstdint>
#include <map>
#include <memory>

class ResourceFork {
  public:
    explicit ResourceFork(std::shared_ptr<Reader> reader);

    auto getResource(uint32_t resourceType, uint16_t id)
        -> std::shared_ptr<Reader>;

  private:
    void loadResources();

    std::shared_ptr<Reader> m_reader;

    struct Resource {
        uint32_t type;
        uint16_t id;
    };
    struct ResourceLocation {
        uint64_t offset;
        uint32_t length;
    };
    friend auto operator<(const ResourceFork::Resource &t,
                          const ResourceFork::Resource &that) -> bool;

    std::map<Resource, ResourceLocation> m_resources;
};
