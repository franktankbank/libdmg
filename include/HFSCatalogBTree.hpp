#pragma once

#include "CacheZone.hpp"
#include "HFSBTree.hpp"
#include "HFSBTreeNode.hpp"
#include "HFSFork.hpp"
#include "HFSVolume.hpp"
#include "Reader.hpp"
#include "hfsplus.hpp"
#include <cstdint>
#include <ctime>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>

class HFSCatalogBTree : protected HFSBTree {
  public:
    // using HFSBTree::HFSBTree;
    HFSCatalogBTree(std::shared_ptr<HFSFork> fork, HFSVolume *volume,
                    const std::shared_ptr<CacheZone> &zone);

    auto listDirectory(
        const std::string &path,
        std::map<std::string, std::shared_ptr<HFSPlusCatalogFileOrFolder>>
            &contents) -> int;

    auto
    findHFSPlusCatalogFileOrFolderForParentIdAndName(HFSCatalogNodeID parentID,
                                                     const std::string &elem)
        -> std::shared_ptr<HFSPlusCatalogFileOrFolder>;

    auto stat(std::string path, HFSPlusCatalogFileOrFolder *s) -> int;
    auto openFile(const std::string &path, std::shared_ptr<Reader> &forkOut,
                  bool resourceFork = false) -> int;

    [[nodiscard]] auto isCaseSensitive() const -> bool;

    // The volume's name as stored: the name of the root folder, UTF-8. HFS+
    // names may contain '/' (which POSIX paths show as ':'); it is returned
    // unchanged.
    auto volumeName() -> std::string;

    // Debug only
    void dumpTree() const;

    static auto appleToUnixTime(uint32_t apple) -> time_t;

  protected:
    auto readSymlink(HFSPlusCatalogFile *file) -> std::string;

  private:
    void appendNameAndHFSPlusCatalogFileOrFolderFromLeafForParentId(
        const std::shared_ptr<HFSBTreeNode> &leafNodePtr, HFSCatalogNodeID cnid,
        std::map<std::string, std::shared_ptr<HFSPlusCatalogFileOrFolder>>
            &map);
    void appendNameAndHFSPlusCatalogFileOrFolderFromLeafForParentIdAndName(
        const std::shared_ptr<HFSBTreeNode> &leafNodePtr, HFSCatalogNodeID cnid,
        const std::string &name,
        std::map<std::string, std::shared_ptr<HFSPlusCatalogFileOrFolder>> &map)
        const;

    static auto caseInsensitiveComparator(const Key *indexKey,
                                          const Key *desiredKey) -> int;
    static auto caseSensitiveComparator(const Key *indexKey,
                                        const Key *desiredKey) -> int;
    static auto idOnlyComparator(const Key *indexKey, const Key *desiredKey)
        -> int;
    static void fixEndian(HFSPlusCatalogFileOrFolder &ff);
    static void replaceChars(std::string &str, char oldChar, char newChar);

    void dumpTree(int nodeIndex, int depth) const;

    HFSVolume *m_volume;
    HFSCatalogNodeID m_hardLinkDirID{0};
    // Records found by stat(), by normalised path; emptied when it reaches this
    // many
    static const size_t MAX_STAT_CACHE_ENTRIES = 65536;
    std::unordered_map<std::string, HFSPlusCatalogFileOrFolder> m_statCache;
};
