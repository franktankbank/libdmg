#include "HFSFork.hpp"
#include <CacheZone.hpp>
#include <CachedReader.hpp>
#include <HFSBTree.hpp>
#include <HFSBTreeNode.hpp>
#include <algorithm>
#include <be.hpp>
#include <cstdint>
#include <cstring>
#include <exceptions.hpp>
#include <hfsplus.hpp>
#include <iostream>
#include <memory>
#include <set>
#include <utility>
#include <vector>

HFSBTree::HFSBTree(std::shared_ptr<HFSFork> fork,
                   const std::shared_ptr<CacheZone> &zone, const char *cacheTag)
    : m_fork(std::move(fork)), m_header() {
    BTNodeDescriptor desc0{};

    m_reader = std::make_shared<CachedReader>(m_fork, zone, cacheTag);

    if (m_reader->read(&desc0, sizeof(desc0), 0) != sizeof(desc0)) {
        throw io_error("Failed to read BTNodeDescriptor zero");
    }

    if (desc0.kind != NodeKind::kBTHeaderNode) {
        throw io_error("Wrong kind of BTree header");
    }

    if (m_reader->read(&m_header, sizeof(m_header), sizeof(desc0)) !=
        sizeof(m_header)) {
        throw io_error("Failed to read BTHeaderRec");
    }
}

auto HFSBTree::findLeafNode(const Key *indexKey, KeyComparator comp,
                            bool wildcard) -> std::shared_ptr<HFSBTreeNode> {
    return traverseTree(static_cast<int>(be(m_header.rootNode)), indexKey, comp,
                        wildcard);
}

auto HFSBTree::findLeafNodes(const Key *indexKey, KeyComparator comp)
    -> std::vector<std::shared_ptr<HFSBTreeNode>> {
    std::vector<std::shared_ptr<HFSBTreeNode>> rv;
    std::set<uint32_t> uniqLink; // for broken filesystems
    std::shared_ptr<HFSBTreeNode> currentPtr =
        findLeafNode(indexKey, comp, true);

    if (!currentPtr) {
        return rv;
    }

    rv.push_back(currentPtr);

    while (currentPtr->forwardLink() != 0) {
        Key const *key = nullptr;

        if (uniqLink.contains(currentPtr->forwardLink())) {
            std::cerr << "WARNING: forward link loop detected!\n";
            break;
        }
        uniqLink.insert(currentPtr->forwardLink());

        currentPtr = std::make_shared<HFSBTreeNode>(
            m_reader, currentPtr->forwardLink(), currentPtr->nodeSize());

        key =
            currentPtr->getKey<Key>(); // TODO: or the key of the first record?

        if (comp(key, indexKey) > 0) {
            break;
        }

        rv.push_back(currentPtr);
    }

    return rv;
}

auto HFSBTree::traverseTree(int nodeIndex, const Key *indexKey,
                            KeyComparator comp, bool wildcard)
    -> std::shared_ptr<HFSBTreeNode> {
    std::shared_ptr<HFSBTreeNode> nodePtr = std::make_shared<HFSBTreeNode>(
        m_reader, nodeIndex, be(m_header.nodeSize));
    HFSBTreeNode const &node = *nodePtr;

    switch (node.kind()) {
    case NodeKind::kBTIndexNode: {
        int position = 0;
        uint32_t const *childIndex = nullptr;

        if (wildcard) {
            auto const it = std::ranges::lower_bound(
                node.begin<Key>(), node.end<Key>(), indexKey,
                [=](const Key *keyA,
                    const Key *keyB) -> bool { // can be equal to keyB
                    return comp(keyA, keyB) < 0;
                });

            position = it.index() - 1;
        } else {
            auto const it = std::ranges::upper_bound(
                node.begin<Key>(), node.end<Key>(), indexKey,
                [=](const Key *keyA, const Key *keyB) -> bool { // is > keyB
                    return comp(keyA, keyB) < 0;
                });

            position = it.index() - 1;
        }
        position = std::max(position, 0);

        // recurse down
        childIndex = node.getRecordData<uint32_t>(position);

        return traverseTree(static_cast<int>(be(*childIndex)), indexKey, comp,
                            wildcard);
    }
    case NodeKind::kBTLeafNode: {
        return nodePtr;
    }
    case NodeKind::kBTHeaderNode:
    case NodeKind::kBTMapNode:
        break;
    default:
        std::cerr << "Invalid node kind! Kind: "
                  << static_cast<int>(node.kind()) << '\n';
    }
    return nullptr;
}
