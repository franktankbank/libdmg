#pragma once

#include "PartitionedDisk.hpp"
#include "Reader.hpp"
#include "gpt.hpp"
#include <memory>
#include <string>
#include <vector>

class GPTDisk : public PartitionedDisk {
  public:
    explicit GPTDisk(std::shared_ptr<Reader> readerWholeDisk);
    GPTDisk(const std::shared_ptr<Reader> &protectiveMBR,
            std::shared_ptr<Reader> partitionTable);

    [[nodiscard]] auto partitions() const
        -> const std::vector<Partition> & override {
        return m_partitions;
    }
    auto readerForPartition(int index) -> std::shared_ptr<Reader> override;

    static auto isGPTDisk(const std::shared_ptr<Reader> &reader) -> bool;

  private:
    void loadPartitions(std::shared_ptr<Reader> table);
    static auto makeGUID(const GPT_GUID &guid) -> std::string;

    std::shared_ptr<Reader> m_reader;
    std::vector<Partition> m_partitions;
};
