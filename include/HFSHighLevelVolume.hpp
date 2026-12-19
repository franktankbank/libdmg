#pragma once

#include "HFSCatalogBTree.hpp"
#include "HFSVolume.hpp"
#include "Reader.hpp"
#include "hfsplus.hpp"
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <sys/stat.h>
#include <vector>

struct decmpfs_disk_header;

// HFSHighLevelVolume wraps HFSVolume to provide a more high-level approach to
// the filesystem. It transparently decompresses compressed files (decmpfs) and
// translates HFS+ file information to well-known Unix-like types.
class HFSHighLevelVolume {
  public:
    explicit HFSHighLevelVolume(std::shared_ptr<HFSVolume> volume);

    [[nodiscard]] auto isHFSX() const -> bool { return m_volume->isHFSX(); }
    [[nodiscard]] auto volumeSize() const -> uint64_t {
        return m_volume->volumeSize();
    }

    // See exceptions.h for the list of possible exceptions
    auto listDirectory(const std::string &path)
        -> std::map<std::string, struct stat>;
    auto openFile(const std::string &path) -> std::shared_ptr<Reader>;
    auto stat(const std::string &path) -> struct stat;
    auto listXattr(const std::string &path) -> std::vector<std::string>;
    auto getXattr(const std::string &path, const std::string &xattrName)
        -> std::vector<uint8_t>;

  private:
    static void hfs_nativeToStat(const HFSPlusCatalogFileOrFolder &ff,
                                 struct stat *stat, bool resourceFork = false);
    void hfs_nativeToStat_decmpfs(const HFSPlusCatalogFileOrFolder &ff,
                                  struct stat *stat, bool resourceFork = false);
    auto get_decmpfs(HFSCatalogNodeID cnid, std::vector<uint8_t> &holder)
        -> decmpfs_disk_header *;

    std::shared_ptr<HFSVolume> m_volume;
    HFSCatalogBTree *m_tree;
};
