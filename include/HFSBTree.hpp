#pragma once

#include "CacheZone.hpp"
#include "HFSBTreeNode.hpp"
#include "HFSFork.hpp"
#include "HFSVolume.hpp"
#include "Reader.hpp"
#include "hfsplus.hpp"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

class HFSBTree {
  public:
    HFSBTree(std::shared_ptr<HFSFork> fork,
             const std::shared_ptr<CacheZone> &zone, const char *cacheTag);

    struct Key {
        uint16_t length;
        std::vector<char> data;
    } __attribute__((packed));
    enum class CompareResult : int8_t { Smaller = -1, Equal = 0, Greater = 1 };

    // Returns true if the desiredKey >= indexKey
    using KeyComparator = int (*)(const Key *indexKey, const Key *desiredKey);

    // Used when searching for an exact key (e.g. a specific file in a folder)
    auto findLeafNode(const Key *indexKey, KeyComparator comp,
                      bool wildcard = false) -> std::shared_ptr<HFSBTreeNode>;

    // Sued when searching for an inexact key (e.g. when listing a folder)
    // Return value includes the leaf node where the comparator returns true for
    // the first time when approaching from the right, and all following nodes
    // for which the comparator returns true as well.
    auto findLeafNodes(const Key *indexKey, KeyComparator comp)
        -> std::vector<std::shared_ptr<HFSBTreeNode>>;

  protected:
    auto traverseTree(int nodeIndex, const Key *indexKey, KeyComparator comp,
                      bool wildcard) -> std::shared_ptr<HFSBTreeNode>;
    void walkTree(int nodeIndex);

    std::shared_ptr<HFSFork> m_fork;
    std::shared_ptr<Reader> m_reader;
    // char* m_tree;
    BTHeaderRec m_header;
};
