#pragma once

#include "Reader.hpp"
#include "be.hpp"
#include "hfsplus.hpp"
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

class HFSBTreeNode {
  public:
    HFSBTreeNode() { initConveniencePointerFromBuffer(); }

    ~HFSBTreeNode() = default;
    HFSBTreeNode(HFSBTreeNode &&) = delete;
    auto operator=(HFSBTreeNode &&) -> HFSBTreeNode & = delete;

    HFSBTreeNode(const std::shared_ptr<Reader> &treeReader, uint32_t nodeIndex,
                 uint16_t nodeSize) {
        m_descriptorData.resize(nodeSize);

        int32_t const read =
            treeReader->read(m_descriptorData.data(), nodeSize,
                             static_cast<uint64_t>(nodeSize) * nodeIndex);
        if (std::cmp_less(read, nodeSize)) {
            throw std::runtime_error(
                "Short read of BTree node. " + std::to_string(read) +
                " bytes read instead of " + std::to_string(nodeSize));
        }

        initConveniencePointerFromBuffer();
    }

    HFSBTreeNode(const HFSBTreeNode &that) {
        *this = that; // calling assgnment op below
    }

    auto operator=(const HFSBTreeNode &that) -> HFSBTreeNode & {
        m_descriptorData = that.m_descriptorData;
        initConveniencePointerFromBuffer();
        return *this;
    }

    auto kind() const -> NodeKind { return m_descriptor->kind; }

    auto recordCount() const -> uint16_t {
        return be(m_descriptor->numRecords);
    }

    auto descriptor() const -> BTNodeDescriptor * { return m_descriptor; }

    auto nodeSize() const -> uint16_t { return m_descriptorData.size(); }

    auto isInvalid() const -> bool { return m_descriptor == nullptr; }

    auto forwardLink() const -> uint32_t { return be(m_descriptor->fLink); }

    template <typename KeyType> auto getKey() const -> KeyType * {
        return reinterpret_cast<KeyType *>(descPtr() +
                                           sizeof(BTNodeDescriptor));
    }

    template <typename KeyType>
    auto getRecordKey(uint16_t recordIndex) const -> KeyType * {
        uint16_t const recordOffset = be(*(m_firstRecordOffset - recordIndex));

        return reinterpret_cast<KeyType *>(descPtr() + recordOffset);
    }

    template <typename DataType>
    auto getRecordData(uint16_t recordIndex) const -> DataType * {
        auto *keyLength = getRecordKey<uint16_t>(recordIndex);
        char *keyPtr = reinterpret_cast<char *>(keyLength);

        return reinterpret_cast<DataType *>(keyPtr + be(*keyLength) +
                                            sizeof(uint16_t));
    }

    template <typename KeyType> class RecordIterator {
      public:
        using iterator_category = std::random_access_iterator_tag;
        using value_type = KeyType *;
        using difference_type = std::ptrdiff_t;
        using reference = KeyType *;
        using pointer = KeyType *;

        RecordIterator() : m_node(nullptr), m_index(0) {}

        RecordIterator(const HFSBTreeNode *node, int index)
            : m_node(node), m_index(index) {}

        auto operator*() const -> KeyType * {
            return m_node->getRecordKey<KeyType>(m_index);
        }
        auto operator++() -> RecordIterator & {
            m_index++;
            return *this;
        }
        auto operator++(int) const -> RecordIterator {
            auto tmp = *this;
            (*this)++;
            return tmp;
        }
        auto operator--() const -> RecordIterator & {
            m_index--;
            return *this;
        }
        auto operator--(int) const -> RecordIterator {
            auto tmp = *this;
            (*this)--;
            return tmp;
        }

        auto operator-(const RecordIterator &that) const -> difference_type {
            return m_index - that.m_index;
        }

        auto operator+=(difference_type n) -> RecordIterator & {
            m_index += n;
            return *this;
        }

        auto operator-=(difference_type n) const -> RecordIterator & {
            m_index -= n;
            return *this;
        }

        auto operator!=(const RecordIterator &that) const -> bool {
            return m_index != that.m_index;
        }
        auto operator==(const RecordIterator &that) const -> bool {
            return m_index == that.m_index;
        }
        [[nodiscard]] auto index() const -> int { return m_index; }

        auto operator+(difference_type n) const -> RecordIterator {
            RecordIterator tmp(*this);
            tmp.m_index += n;
            return tmp;
        }
        friend auto operator+(difference_type n, const RecordIterator &it)
            -> RecordIterator {
            return it + n;
        }
        auto operator-(difference_type n) const -> RecordIterator {
            RecordIterator tmp(*this);
            tmp.m_index -= n;
            return tmp;
        }
        auto operator<(const RecordIterator &that) const -> bool {
            return m_index < that.m_index;
        }
        auto operator>(const RecordIterator &that) const -> bool {
            return m_index > that.m_index;
        }
        auto operator<=(const RecordIterator &that) const -> bool {
            return m_index <= that.m_index;
        }
        auto operator>=(const RecordIterator &that) const -> bool {
            return m_index >= that.m_index;
        }
        auto operator[](difference_type n) const -> KeyType * {
            return m_node->getRecordKey<KeyType>(m_index + n);
        }

      private:
        const HFSBTreeNode *m_node;
        mutable int m_index;
    };

    template <typename KeyType> auto begin() const -> RecordIterator<KeyType> {
        return RecordIterator<KeyType>(this, 0);
    }

    template <typename KeyType> auto end() const -> RecordIterator<KeyType> {
        return RecordIterator<KeyType>(this, recordCount());
    }

  private:
    auto descPtr() const -> char * {
        return reinterpret_cast<char *>(m_descriptor);
    }
    // Initialised convenience pointer from m_descriptorData
    void initConveniencePointerFromBuffer() {
        if (!m_descriptorData.empty()) // required check!
        {
            m_descriptor =
                reinterpret_cast<BTNodeDescriptor *>(m_descriptorData.data());
            m_firstRecordOffset = reinterpret_cast<uint16_t *>(
                descPtr() + m_descriptorData.size() - sizeof(uint16_t));
        } else {
            m_descriptor = nullptr;
            m_firstRecordOffset = nullptr;
        }
    }

    std::vector<uint8_t> m_descriptorData;
    // convenience initialised by initConveniencePointerFromBuffer()
    mutable BTNodeDescriptor *m_descriptor{};
    uint16_t *m_firstRecordOffset{};
};
