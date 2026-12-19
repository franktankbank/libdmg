#pragma once

#include "HFSVolume.hpp"
#include "PartitionedDisk.hpp"
#include "Reader.hpp"
#include <memory>
#include <string_view>

// An opened disk image: a UDIF image, a GPT or Apple partition map disk, or a
// bare HFS+ volume, and the first HFS+/HFSX volume in it.
struct DiskImage {
    std::shared_ptr<Reader> file;
    std::unique_ptr<PartitionedDisk> partitions;
    std::shared_ptr<HFSVolume> volume;
};

// Throws file_not_found_error if the file cannot be opened,
// function_not_implemented_error if it is not a disk image this code reads or
// has no HFS+ volume, and the reader exceptions for damaged images.
void openDiskImage(const char *path, DiskImage &image);

// The partition scheme of the image's whole disk, named as macOS's hdiutil
// names it: "GUID_partition_scheme", "Apple_partition_scheme", or "" if the
// image has no partition map (its volume is the whole disk).
auto partitionScheme(const DiskImage &image) -> std::string_view;
