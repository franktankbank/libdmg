#include <AppleDisk.hpp>
#include <DMGDisk.hpp>
#include <DiskImage.hpp>
#include <FileReader.hpp>
#include <GPTDisk.hpp>
#include <HFSVolume.hpp>
#include <PartitionedDisk.hpp>
#include <Reader.hpp>
#include <array>
#include <cstring>
#include <exceptions.hpp>
#include <memory>
#include <string_view>
#include <vector>

void openDiskImage(const char *path, DiskImage &image) {
    image.file = std::make_shared<FileReader>(path);

    if (DMGDisk::isDMG(image.file)) {
        image.partitions = std::make_unique<DMGDisk>(image.file);
    } else if (GPTDisk::isGPTDisk(image.file)) {
        image.partitions = std::make_unique<GPTDisk>(image.file);
    } else if (AppleDisk::isAppleDisk(image.file)) {
        image.partitions = std::make_unique<AppleDisk>(image.file);
    } else if (HFSVolume::isHFSPlus(image.file)) {
        image.volume = std::make_shared<HFSVolume>(image.file);
        return;
    } else {
        throw function_not_implemented_error("Unsupported file format");
    }

    const std::vector<PartitionedDisk::Partition> &parts =
        image.partitions->partitions();
    for (size_t i = 0; i < parts.size(); i++) {
        if (parts.at(i).type == "Apple_HFS" ||
            parts.at(i).type == "Apple_HFSX") {
            image.volume = std::make_shared<HFSVolume>(
                image.partitions->readerForPartition(static_cast<int>(i)));
            return;
        }
    }

    // A partition whose name carries no type (a single "Whole_Disk" entry, say)
    // is identified by its contents: an HFS+/HFSX volume header at byte 1024
    // (TN1150), or an APFS container superblock ("NXSB" at byte 32).
    for (size_t i = 0; i < parts.size(); i++) {
        if (!parts.at(i).type.empty()) {
            continue;
        }

        std::shared_ptr<Reader> const reader =
            image.partitions->readerForPartition(static_cast<int>(i));
        if (HFSVolume::isHFSPlus(reader)) {
            image.volume = std::make_shared<HFSVolume>(reader);
            return;
        }

        std::array<char, 4> magic{};
        if (reader->read(magic.data(), magic.size(), 32) == magic.size() &&
            memcmp(magic.data(), "NXSB", 4) == 0) {
            throw function_not_implemented_error(
                "APFS volumes are not supported");
        }
    }

    throw function_not_implemented_error("No suitable partition found in file");
}

auto partitionScheme(const DiskImage &image) -> std::string_view {
    if (!image.partitions) {
        return "";
    }
    if (dynamic_cast<const GPTDisk *>(image.partitions.get()) != nullptr) {
        return "GUID_partition_scheme";
    }
    if (dynamic_cast<const AppleDisk *>(image.partitions.get()) != nullptr) {
        return "Apple_partition_scheme";
    }

    // a UDIF image lists the parts of its map in its own partition table
    for (const PartitionedDisk::Partition &part :
         image.partitions->partitions()) {
        if (part.type == "Apple_partition_map") {
            return "Apple_partition_scheme";
        }
        if (part.type == "Primary GPT Header") {
            return "GUID_partition_scheme";
        }
    }
    return "";
}
