#pragma once

#include "PartitionedDisk.hpp"
#include "Reader.hpp"
#include "apm.hpp"
#include <memory>
#include <vector>

class AppleDisk : public PartitionedDisk {
  public:
    explicit AppleDisk(std::shared_ptr<Reader> reader);

    AppleDisk(std::shared_ptr<Reader> readerBlock0,
              const std::shared_ptr<Reader> &readerPM);

    [[nodiscard]] auto partitions() const
        -> const std::vector<Partition> & override {
        return m_partitions;
    }
    auto readerForPartition(int index) -> std::shared_ptr<Reader> override;

    static auto isAppleDisk(const std::shared_ptr<Reader> &reader) -> bool;

  private:
    auto load(const std::shared_ptr<Reader> &readerPM) -> void;
    friend class DMGDisk;

    std::shared_ptr<Reader> m_reader;
    Block0 m_block0;
    std::vector<Partition> m_partitions;
};
