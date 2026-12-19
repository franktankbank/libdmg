#include <LicenseAgreement.hpp>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <iconv.h>
#include <string>
#include <utility>
#include <vector>

namespace {

// The first resource ID of the agreement resources; LPic entries give the
// others as offsets from it.
const int kBaseResourceID = 5000;

struct Region {
    uint16_t code;        // Mac region code (Script Manager "ver..." constants)
    const char *language; // BCP 47
    const char *encoding; // iconv name of the region's Mac text encoding
};

// Region codes to languages as
// CFLocaleCreateCanonicalLocaleIdentifierFromScriptManagerCodes reports them on
// macOS 26.7.3 (black-box, see tests/dmg-license.md); the text encoding is the
// one the Mac script of that language uses. Regions without a converter
// available here are left out.
const std::array<Region, 57> kRegions = {
    {{.code = 0, .language = "en-US", .encoding = "MACINTOSH"},
     {.code = 1, .language = "fr-FR", .encoding = "MACINTOSH"},
     {.code = 2, .language = "en-GB", .encoding = "MACINTOSH"},
     {.code = 3, .language = "de-DE", .encoding = "MACINTOSH"},
     {.code = 4, .language = "it-IT", .encoding = "MACINTOSH"},
     {.code = 5, .language = "nl-NL", .encoding = "MACINTOSH"},
     {.code = 6, .language = "nl-BE", .encoding = "MACINTOSH"},
     {.code = 7, .language = "sv-SE", .encoding = "MACINTOSH"},
     {.code = 8, .language = "es-ES", .encoding = "MACINTOSH"},
     {.code = 9, .language = "da-DK", .encoding = "MACINTOSH"},
     {.code = 10, .language = "pt-PT", .encoding = "MACINTOSH"},
     {.code = 11, .language = "fr-CA", .encoding = "MACINTOSH"},
     {.code = 12, .language = "nb-NO", .encoding = "MACINTOSH"},
     {.code = 13, .language = "he-IL", .encoding = "MACHEBREW"},
     {.code = 14, .language = "ja-JP", .encoding = "SHIFT_JIS"},
     {.code = 15, .language = "en-AU", .encoding = "MACINTOSH"},
     {.code = 16, .language = "ar", .encoding = "MACARABIC"},
     {.code = 17, .language = "fi-FI", .encoding = "MACINTOSH"},
     {.code = 18, .language = "fr-CH", .encoding = "MACINTOSH"},
     {.code = 19, .language = "de-CH", .encoding = "MACINTOSH"},
     {.code = 20, .language = "el-GR", .encoding = "MACGREEK"},
     {.code = 21, .language = "is-IS", .encoding = "MACICELAND"},
     {.code = 23, .language = "el-CY", .encoding = "MACGREEK"},
     {.code = 24, .language = "tr-TR", .encoding = "MACTURKISH"},
     {.code = 25, .language = "hr-HR", .encoding = "MACCROATIAN"},
     {.code = 36, .language = "it-CH", .encoding = "MACINTOSH"},
     {.code = 39, .language = "ro-RO", .encoding = "MACROMANIA"},
     {.code = 41, .language = "lt-LT", .encoding = "MACCENTRALEUROPE"},
     {.code = 42, .language = "pl-PL", .encoding = "MACCENTRALEUROPE"},
     {.code = 43, .language = "hu-HU", .encoding = "MACCENTRALEUROPE"},
     {.code = 44, .language = "et-EE", .encoding = "MACCENTRALEUROPE"},
     {.code = 45, .language = "lv-LV", .encoding = "MACCENTRALEUROPE"},
     {.code = 47, .language = "fo-FO", .encoding = "MACICELAND"},
     {.code = 49, .language = "ru-RU", .encoding = "MACCYRILLIC"},
     {.code = 51, .language = "ko-KR", .encoding = "EUC-KR"},
     {.code = 52, .language = "zh-CN", .encoding = "GB2312"},
     {.code = 53, .language = "zh-TW", .encoding = "BIG5"},
     {.code = 54, .language = "th-TH", .encoding = "MACTHAI"},
     {.code = 56, .language = "cs-CZ", .encoding = "MACCENTRALEUROPE"},
     {.code = 57, .language = "sk-SK", .encoding = "MACCENTRALEUROPE"},
     {.code = 61, .language = "be-BY", .encoding = "MACCYRILLIC"},
     {.code = 62, .language = "uk-UA", .encoding = "MACUKRAINE"},
     {.code = 65, .language = "sr-RS", .encoding = "MACCYRILLIC"},
     {.code = 66, .language = "sl-SI", .encoding = "MACCROATIAN"},
     {.code = 67, .language = "mk-MK", .encoding = "MACCYRILLIC"},
     {.code = 68, .language = "hr-HR", .encoding = "MACCROATIAN"},
     {.code = 71, .language = "pt-BR", .encoding = "MACINTOSH"},
     {.code = 72, .language = "bg-BG", .encoding = "MACCYRILLIC"},
     {.code = 73, .language = "ca-ES", .encoding = "MACINTOSH"},
     {.code = 82, .language = "en-CA", .encoding = "MACINTOSH"},
     {.code = 86, .language = "es-419", .encoding = "MACINTOSH"},
     {.code = 92, .language = "de-AT", .encoding = "MACINTOSH"},
     {.code = 98, .language = "fr-BE", .encoding = "MACINTOSH"},
     {.code = 100, .language = "en-SG", .encoding = "MACINTOSH"},
     {.code = 101, .language = "nn-NO", .encoding = "MACINTOSH"},
     {.code = 102, .language = "af-ZA", .encoding = "MACINTOSH"},
     {.code = 108, .language = "en-IE", .encoding = "MACINTOSH"}}};

auto regionForCode(uint16_t code) -> const Region * {
    for (const Region &region : kRegions) {
        if (region.code == code) {
            return &region;
        }
    }
    return nullptr;
}

auto readBE16(const std::vector<uint8_t> &data, size_t offset) -> uint16_t {
    return static_cast<uint16_t>(data.at(offset) << 8 | data.at(offset + 1));
}

// Converts text in the given encoding to UTF-8; false if it is not valid in
// that encoding.
auto toUTF8(const uint8_t *bytes, size_t length, const char *encoding,
            std::string &out) -> bool {
    iconv_t cd = iconv_open("UTF-8", encoding);
    if (cd ==
        reinterpret_cast<iconv_t>(-1)) { // NOLINT(performance-no-int-to-ptr)
        return false;
    }

    out.clear();
    char *in = reinterpret_cast<char *>(const_cast<uint8_t *>(bytes));
    size_t inLeft = length;
    bool ok = true;
    std::array<char, 1024> buffer{};

    while (ok && inLeft > 0) {
        char *outPtr = buffer.data();
        size_t outLeft = buffer.size();
        size_t const result = iconv(cd, &in, &inLeft, &outPtr, &outLeft);
        out.append(buffer.data(), outPtr - buffer.data());
        if (std::cmp_equal(result, -1) && errno != E2BIG) {
            ok = false;
        }
    }

    iconv_close(cd);
    return ok;
}

// Mac text uses CR for line breaks; each one becomes a '\n' (so a CR LF pair is
// two line breaks).
void normalizeLineBreaks(std::string &text) {
    for (char &c : text) {
        if (c == '\r') {
            c = '\n';
        }
    }
}

// Reads the Pascal strings of a 'STR#' resource: language name, agree,
// disagree, print, save, prompt.
auto readStrings(const std::vector<uint8_t> &data, const char *encoding,
                 LicenseAgreement &agreement) -> bool {
    if (data.size() < 2) {
        return false;
    }

    std::vector<std::string *> targets = {
        &agreement.languageName, &agreement.agree, &agreement.disagree,
        &agreement.print,        &agreement.save,  &agreement.message};
    size_t const count = readBE16(data, 0);
    size_t offset = 2;

    for (size_t i = 0; i < count && i < targets.size() / targets.at(0)->size();
         i++) {
        if (offset >= data.size() ||
            offset + 1 + data.at(offset) > data.size()) {
            return false;
        }
        std::string value;
        if (!toUTF8(&data.at(offset + 1), data.at(offset), encoding, value)) {
            return false;
        }
        normalizeLineBreaks(value);
        *targets.at(i) = value;
        offset += 1 + data.at(offset);
    }
    return count >= targets.size() / targets.at(0)->size();
}

} // namespace

auto loadLicenseAgreements(const ResourceLoader &loadResource)
    -> std::vector<LicenseAgreement> {
    std::vector<LicenseAgreement> agreements;
    std::vector<uint8_t> lpic;

    // LPic: default language, entry count, then per entry the region code, the
    // resource ID offset and a two-byte-text flag (all big-endian 16-bit). A
    // table whose size does not match its count is unusable.
    if (!loadResource("LPic", kBaseResourceID, lpic) || lpic.size() < 4) {
        return agreements;
    }
    size_t const count = readBE16(lpic, 2);
    if (lpic.size() != 4 + (count * 6)) {
        return agreements;
    }
    uint16_t const defaultLanguage = readBE16(lpic, 0);

    std::vector<int> resourceIDs;
    std::vector<uint16_t> regionCodes;
    for (size_t i = 0; i < count; i++) {
        uint16_t const regionCode = readBE16(lpic, 4 + (i * 6));
        int const resourceID =
            kBaseResourceID +
            static_cast<int16_t>(readBE16(lpic, 4 + (i * 6) + 2));
        const Region *region = regionForCode(regionCode);
        if (region == nullptr) {
            continue;
        }

        LicenseAgreement agreement;
        std::vector<uint8_t> data;
        agreement.language = region->language;

        if (loadResource("TEXT", resourceID, data)) {
            if (!toUTF8(data.data(), data.size(), region->encoding,
                        agreement.text)) {
                continue;
            }
        } else if (loadResource("RTF ", resourceID, data)) {
            agreement.isRTF = true;
            if (!toUTF8(data.data(), data.size(), region->encoding,
                        agreement.text)) {
                continue;
            }
        } else {
            continue;
        }
        normalizeLineBreaks(agreement.text);

        if (loadResource("STR#", resourceID, data)) {
            agreement.hasStrings =
                readStrings(data, region->encoding, agreement);
        }

        agreements.push_back(agreement);
        resourceIDs.push_back(resourceID);
        regionCodes.push_back(regionCode);
    }

    if (agreements.empty()) {
        return agreements;
    }

    // The default language field is described both as a region code and, by
    // tools that write it, as a resource ID (5000 and up); either names an
    // entry. If it names none, the first language is the default.
    size_t defaultIndex = 0;
    for (size_t i = 0; i < agreements.size(); i++) {
        if (defaultLanguage >= kBaseResourceID
                ? std::cmp_equal(resourceIDs.at(i), defaultLanguage)
                : regionCodes.at(i) == defaultLanguage) {
            defaultIndex = i;
            break;
        }
    }
    agreements.at(defaultIndex).isDefault = true;

    return agreements;
}
