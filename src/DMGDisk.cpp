#include <AppleDisk.hpp>
#include <CacheZone.hpp>
#include <CachedReader.hpp>
#include <DMGDisk.hpp>
#include <DMGPartition.hpp>
#include <GPTDisk.hpp>
#include <PartitionedDisk.hpp>
#include <Reader.hpp>
#include <SubReader.hpp>
#include <array>
#include <be.hpp>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dmg.hpp>
#include <exceptions.hpp>
#include <iostream>
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <libxml/xmlstring.h>
#include <libxml/xpath.h>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

DMGDisk::DMGDisk(std::shared_ptr<Reader> reader)
    : m_reader(std::move(reader)), m_zone(std::make_shared<CacheZone>(40000)),
      m_udif() {
    uint64_t offset = m_reader->length();

    if (offset < 512) {
        throw io_error("File to small to be a DMG");
    }

    offset -= 512;

    if (m_reader->read(&m_udif, sizeof(m_udif), offset) != sizeof(m_udif)) {
        throw io_error("Cannot read the KOLY block");
    }

    if (be(m_udif.fUDIFSignature) != UDIF_SIGNATURE) {
        throw io_error("Invalid KOLY block signature");
    }

    loadKoly(m_udif);
}

DMGDisk::~DMGDisk() { xmlFreeDoc(m_kolyXML); }

auto DMGDisk::isDMG(const std::shared_ptr<Reader> &reader) -> bool {
    uint64_t const offset = reader->length() - 512;
    decltype(UDIFResourceFile::fUDIFSignature) sig = 0;

    reader->read(&sig, sizeof(sig), offset);
    return be(sig) == UDIF_SIGNATURE;
}

void DMGDisk::loadKoly(const UDIFResourceFile &koly) {
    std::unique_ptr<std::vector<char>> xmlData;
    xmlXPathContextPtr xpathContext = nullptr;
    xmlXPathObjectPtr xpathObj = nullptr;
    uint64_t offset = 0;
    uint64_t length = 0;
    bool simpleWayOK = false;

    offset = be(koly.fUDIFXMLOffset);
    length = be(koly.fUDIFXMLLength);

    xmlData = std::make_unique<std::vector<char>>(length);
    m_reader->read(xmlData.get(), static_cast<int32_t>(length), offset);

    m_kolyXML = xmlParseMemory(xmlData->data(), static_cast<int32_t>(length));

    // #if 0 // Asian copies of OS X put crap UTF characters into XML data
    // making type/name parsing unreliable
    xpathContext = xmlXPathNewContext(m_kolyXML);

    // select all partition dictionaries with partition ID >= 0
    xpathObj = xmlXPathEvalExpression(
        reinterpret_cast<const xmlChar *>(
            "/plist/dict/key[text()='resource-fork']/"
            "following-sibling::dict[1]/key[text()='blkx']"
            "/following-sibling::array[1]/dict[key[text()='ID']/"
            "following-sibling::string[1][text() >= 0]]"),
        xpathContext);

    if ((xpathObj != nullptr) && (xpathObj->nodesetval != nullptr)) {
        simpleWayOK = loadPartitionElements(xpathContext, xpathObj->nodesetval);
    }

    xmlXPathFreeObject(xpathObj);
    xmlXPathFreeContext(xpathContext);
    // #else

    if (!simpleWayOK) {
        std::shared_ptr<Reader> rm1;
        std::shared_ptr<Reader> r1;
        std::shared_ptr<PartitionedDisk> pdisk;

        rm1 = readerForKolyBlock(-1);

        if (rm1) {
            if (AppleDisk::isAppleDisk(rm1)) {
                r1 = readerForKolyBlock(
                    0); // TODO: this is not always partition 0
                pdisk = std::make_shared<AppleDisk>(rm1, r1);
            } else if (GPTDisk::isGPTDisk(rm1)) {
                r1 = readerForKolyBlock(1);
                pdisk = std::make_shared<GPTDisk>(rm1, r1);
            } else {
                throw function_not_implemented_error(
                    "Unknown partition table type");
            }

            m_partitions = pdisk->partitions();
        }
    }
    // #endif
}

auto DMGDisk::loadPartitionElements(xmlXPathContextPtr xpathContext,
                                    xmlNodeSetPtr nodes) -> bool {
    for (int i = 0; i < nodes->nodeNr; i++) {
        xmlXPathObjectPtr xpathObj = nullptr;
        Partition part;
        BLKXTable *table = nullptr;

        if (nodes->nodeTab[i]->type != XML_ELEMENT_NODE) {
            continue;
        }

        xpathContext->node = nodes->nodeTab[i];

        // Prefer the CFName entry; images without one (older ones, for
        // instance) carry the name in Name. A string() expression always yields
        // a result, so test for an empty string, not for a missing result.
        xpathObj = xmlXPathEvalExpression(
            reinterpret_cast<const xmlChar *>(
                "string(key[text()='CFName']/following-sibling::string)"),
            xpathContext);

        if ((xpathObj == nullptr) || (xpathObj->stringval == nullptr) ||
            ((*xpathObj->stringval) == 0U)) {
            xmlXPathFreeObject(xpathObj);
            xpathObj = xmlXPathEvalExpression(
                reinterpret_cast<const xmlChar *>(
                    "string(key[text()='Name']/following-sibling::string)"),
                xpathContext);
        }

        if ((xpathObj == nullptr) || (xpathObj->stringval == nullptr)) {
            throw io_error("Invalid XML data, partition Name key not found");
        }

        table = loadBLKXTableForPartition(i);

        if (table != nullptr) {
            part.offset = be(table->firstSectorNumber) * 512;
            part.size = be(table->sectorCount) * 512;
        }

        const bool ok = parseNameAndType(
            reinterpret_cast<const char *>(xpathObj->stringval), part.name,
            part.type);
        xmlXPathFreeObject(xpathObj);
        operator delete(table);

        if (!ok && m_partitions.empty()) {
            return false;
        }
        m_partitions.push_back(part);
    }

    return true;
}

auto DMGDisk::parseNameAndType(const std::string &nameAndType,
                               std::string &name, std::string &type) -> bool {
    // Format: "Apple (Apple_partition_map : 1)"
    size_t const paren = nameAndType.find('(');
    size_t colon = 0;
    size_t space = 0;

    if (paren == std::string::npos) {
        // No "(Type : N)" part, e.g. "Whole_Disk": the whole string is the
        // name, the type is unknown (empty).
        name = nameAndType;
        type.clear();
        return true;
    }

    name = nameAndType.substr(0, paren - 1);
    colon = nameAndType.find(':', paren);

    if (colon == std::string::npos) {
        return false;
    }

    type = nameAndType.substr(paren + 1, (colon - paren) - 1);
    space = type.rfind(' ');

    if (space != std::string::npos && space == type.length() - 1) {
        type.resize(type.length() - 1); // remove space at the end
    }

    return true;
}

auto DMGDisk::loadBLKXTableForPartition(int index) -> BLKXTable * {
    xmlXPathContextPtr xpathContext = nullptr;
    xmlXPathObjectPtr xpathObj = nullptr;
    std::array<char, 300> expr{};
    BLKXTable *rv = nullptr;

    snprintf(expr.data(), expr.size(),
             "string(/plist/dict/key[text()='resource-fork']/"
             "following-sibling::dict[1]/key[text()='blkx']"
             "/following-sibling::array[1]/dict[key[text()='ID']/"
             "following-sibling::string[text() = "
             "%d]]/key[text()='Data']/following-sibling::data)",
             index);

    xpathContext = xmlXPathNewContext(m_kolyXML);
    xpathObj = xmlXPathEvalExpression(
        reinterpret_cast<const xmlChar *>(expr.data()), xpathContext);

    if ((xpathObj != nullptr) && (xpathObj->stringval != nullptr) &&
        ((*xpathObj->stringval) != 0U)) {
        // load data from base64; a table that does not decode or is shorter
        // than its runs is unusable
        std::vector<uint8_t> data;

        if (base64Decode(reinterpret_cast<char *>(xpathObj->stringval), data) &&
            data.size() >= sizeof(BLKXTable)) {
            const auto *table =
                reinterpret_cast<const BLKXTable *>(data.data());
            if ((data.size() - sizeof(BLKXTable)) / sizeof(BLKXRun) >=
                be(table->blocksRunCount)) {
                rv = static_cast<BLKXTable *>(operator new(data.size()));
                memcpy(rv, data.data(), data.size());
            }
        }
    }

    xmlXPathFreeObject(xpathObj);
    xmlXPathFreeContext(xpathContext);

    return rv;
}

namespace {
inline auto is_base64(uint8_t c) -> bool {
    return ((isalnum(c) != 0) || (c == '+') || (c == '/'));
}
} // namespace

auto DMGDisk::resource(const std::string &type, int id,
                       std::vector<uint8_t> &data) -> bool {
    // Resource types are four printable characters (one of them may be a
    // space); anything else cannot be looked up through an XPath string literal
    // and is not a resource type.
    if (type.size() != 4 || type.find_first_of("'\"") != std::string::npos) {
        return false;
    }

    std::string const expr =
        "string(/plist/dict/key[text()='resource-fork']/"
        "following-sibling::dict[1]/key[text()='" +
        type +
        "']/following-sibling::array[1]/dict[key[text()='ID']/"
        "following-sibling::string[1][text()='" +
        std::to_string(id) +
        "']]/key[text()='Data']/following-sibling::data[1])";

    xmlXPathContextPtr xpathContext = xmlXPathNewContext(m_kolyXML);
    xmlXPathObjectPtr xpathObj = xmlXPathEvalExpression(
        reinterpret_cast<const xmlChar *>(expr.c_str()), xpathContext);
    bool found = false;

    data.clear();
    if ((xpathObj != nullptr) && (xpathObj->stringval != nullptr) &&
        ((*xpathObj->stringval) != 0U)) {
        found =
            base64Decode(reinterpret_cast<char *>(xpathObj->stringval), data);
    }

    xmlXPathFreeObject(xpathObj);
    xmlXPathFreeContext(xpathContext);
    return found;
}

// Base64 (RFC 4648) as plists store <data>: whitespace anywhere is ignored, '='
// padding ends the data.
auto DMGDisk::base64Decode(const std::string &input,
                           std::vector<uint8_t> &output) -> bool {
    static const std::string base64_chars =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

    const int in_len_const = static_cast<int>(input.size());
    int in_len = static_cast<int>(input.size());
    int i = 0;
    int j = 0;
    int in_ = 0;
    std::array<uint8_t, 4> char_array_4{};
    std::array<uint8_t, 3> char_array_3{};

    while (((in_len--) != 0) && (input.at(in_) != '=')) {
        while (
            !is_base64(input.at(in_))) // this loop skips non base64 characters
        {
            if (in_ < in_len_const - 1) {
                in_++;
                continue;
            }
            break;
        }

        if (in_ == in_len_const - 1) {
            break;
        }

        char_array_4.at(i++) = input.at(in_);
        in_++;
        if (i == 4) {
            for (i = 0; i < 4; i++) {
                char_array_4.at(i) =
                    base64_chars.find(static_cast<char>(char_array_4.at(i)));
            }

            char_array_3.at(0) =
                (char_array_4.at(0) << 2) + ((char_array_4.at(1) & 0x30) >> 4);
            char_array_3.at(1) = ((char_array_4.at(1) & 0xf) << 4) +
                                 ((char_array_4.at(2) & 0x3c) >> 2);
            char_array_3.at(2) =
                ((char_array_4.at(2) & 0x3) << 6) + char_array_4.at(3);

            for (i = 0; (i < 3); i++) {
                output.push_back(char_array_3.at(i));
            }
            i = 0;
        }
    }

    if (i != 0) {
        for (j = i; j < 4; j++) {
            char_array_4.at(j) = 0;
        }

        for (j = 0; j < 4; j++) {
            char_array_4.at(j) =
                base64_chars.find(static_cast<char>(char_array_4.at(j)));
        }

        char_array_3.at(0) =
            (char_array_4.at(0) << 2) + ((char_array_4.at(1) & 0x30) >> 4);
        char_array_3.at(1) = ((char_array_4.at(1) & 0xf) << 4) +
                             ((char_array_4.at(2) & 0x3c) >> 2);
        char_array_3.at(2) =
            ((char_array_4.at(2) & 0x3) << 6) + char_array_4.at(3);

        for (j = 0; (j < i - 1); j++) {
            output.push_back(char_array_3.at(j));
        }
    }

    return (!output.empty());
}

auto DMGDisk::readerForPartition(int index) -> std::shared_ptr<Reader> {
    // Partition data tables are numbered from -1 up; a damaged image may lack
    // the one asked for.
    const int lastTableID = static_cast<int>(m_partitions.size()) + 256;

    for (int i = -1; i <= lastTableID; i++) {
        BLKXTable *table = loadBLKXTableForPartition(i);

        if (table == nullptr) {
            continue;
        }

        if (be(table->firstSectorNumber) * 512 ==
            m_partitions.at(index).offset) {
            std::stringstream partName;
            // uint64_t l = m_reader->length();
            uint32_t const data_offset = be(m_udif.fUDIFDataForkOffset);

            partName << "part-" << index;

            if (data_offset != 0U) {
                std::shared_ptr<Reader> const r(new SubReader(
                    m_reader, data_offset, m_reader->length() - data_offset));

                return std::shared_ptr<Reader>(new CachedReader(
                    std::shared_ptr<Reader>(new DMGPartition(r, table)), m_zone,
                    partName.str()));
            }
            return std::shared_ptr<Reader>(new CachedReader(
                std::shared_ptr<Reader>(new DMGPartition(m_reader, table)),
                m_zone, partName.str()));
        }

        operator delete(table); // allocated with operator new(size) in
                                // loadBLKXTableForPartition
    }

    throw io_error("No usable partition data in the image");
}

auto DMGDisk::readerForKolyBlock(int index) -> std::shared_ptr<Reader> {
    BLKXTable *table = loadBLKXTableForPartition(index);
    if (table == nullptr) {
        return nullptr;
    }
    return std::shared_ptr<Reader>(new DMGPartition(m_reader, table));
}
