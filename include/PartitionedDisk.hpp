#pragma once

#include "Reader.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class PartitionedDisk {
  public:
    struct Partition {
        std::string name, type;
        uint64_t offset{}, size{}; // in byte
    };

    PartitionedDisk() = default;

    virtual ~PartitionedDisk() = default;

    PartitionedDisk(const PartitionedDisk &) = delete;
    auto operator=(const PartitionedDisk &) -> PartitionedDisk & = delete;
    PartitionedDisk(PartitionedDisk &&) = delete;
    auto operator=(PartitionedDisk &&) -> PartitionedDisk & = delete;

    [[nodiscard]] virtual auto partitions() const
        -> const std::vector<Partition> & = 0;
    virtual auto readerForPartition(int index) -> std::shared_ptr<Reader> = 0;
};
