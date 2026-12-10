/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "nfc_target.h"

#include <algorithm>
#include <cctype>

namespace model {
namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool contains(const std::string& haystack, const char* needle) {
    return lower(haystack).find(needle) != std::string::npos;
}

// Value after "label:" on the line that contains it: trimmed, inner whitespace runs
// collapsed to one space (libnfc prints hex bytes as "04  b8  9d  ").
std::string value_after(const std::string& output, const char* label) {
    const auto at = output.find(label);
    if (at == std::string::npos) {
        return {};
    }
    const auto colon = output.find(':', at);
    if (colon == std::string::npos) {
        return {};
    }
    const auto end = output.find('\n', colon);
    const std::string raw =
        output.substr(colon + 1, end == std::string::npos ? std::string::npos : end - colon - 1);
    std::string value;
    bool space = false;
    for (const char c : raw) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            space = !value.empty();
            continue;
        }
        if (space) {
            value.push_back(' ');
            space = false;
        }
        value.push_back(c);
    }
    return value;
}

// First hex byte of a space-separated string ("00 04" -> 0x00), or -1.
int first_byte(const std::string& bytes) {
    std::size_t i = 0;
    while (i < bytes.size() && std::isspace(static_cast<unsigned char>(bytes[i]))) {
        ++i;
    }
    if (i + 1 >= bytes.size() || !std::isxdigit(static_cast<unsigned char>(bytes[i])) ||
        !std::isxdigit(static_cast<unsigned char>(bytes[i + 1]))) {
        return -1;
    }
    return static_cast<int>(std::stoul(bytes.substr(i, 2), nullptr, 16));
}

// The decimal number that ends right before `pos` (spaces skipped), or -1.
long number_before(const std::string& text, std::size_t pos) {
    std::size_t e = pos;
    while (e > 0 && text[e - 1] == ' ') {
        --e;
    }
    std::size_t s = e;
    while (s > 0 && std::isdigit(static_cast<unsigned char>(text[s - 1]))) {
        --s;
    }
    return s < e ? std::stol(text.substr(s, e - s)) : -1;
}

// The decimal number that starts at `pos` (spaces skipped), or -1.
long number_after(const std::string& text, std::size_t pos) {
    std::size_t s = pos;
    while (s < text.size() && text[s] == ' ') {
        ++s;
    }
    std::size_t e = s;
    while (e < text.size() && std::isdigit(static_cast<unsigned char>(text[e]))) {
        ++e;
    }
    return s < e ? std::stol(text.substr(s, e - s)) : -1;
}

} // namespace

NfcTarget parse_nfc_list(const std::string& output) {
    NfcTarget target;
    // libnfc prints one count line per modulation: "1 ISO14443A passive target(s) found:"
    // and also "0 ISO14443A-3 Jewel ..." / "0 ISO14443A-2 NFC Barcode ...". Only the plain
    // "ISO14443A passive" line counts here.
    const std::string lo = lower(output);
    const auto line = lo.find("iso14443a passive target");
    if (line == std::string::npos || number_before(lo, line) < 1) {
        return target;  // kind == None
    }

    target.uid = value_after(output, "UID (NFCID1)");
    target.atqa = value_after(output, "SENS_RES");
    target.sak = value_after(output, "SEL_RES");

    const int sak = first_byte(target.sak);
    if (sak < 0) {
        target.kind = TagKind::Other;
        target.type_name = "ISO14443A tag";
    }
    else if (sak & 0x20) {
        // ISO14443-4 (DESFire, some JavaCards): not handled here.
        target.kind = TagKind::Other;
        target.type_name = "ISO14443-4 (DESFire?)";
    }
    else if (sak & 0x08) {
        target.kind = TagKind::MifareClassic;
        // SAK bit 0x10 marks the 2K/4K size (0x18/0x38 = 4K, 0x08 = 1K).
        const bool is_4k = (sak & 0x10) != 0;
        target.blocks = is_4k ? 256 : 64;
        target.type_name = is_4k ? "MIFARE Classic 4K" : "MIFARE Classic 1K";
    }
    else if (sak == 0x00) {
        target.kind = TagKind::Ultralight;
        target.type_name = "NTAG / Ultralight";
    }
    else {
        target.kind = TagKind::Other;
        target.type_name = "ISO14443A tag";
    }
    return target;
}

bool nfc_no_device(const std::string& output) {
    return contains(output, "unable to open") || contains(output, "no nfc device") ||
           contains(output, "could not open") || contains(output, "error opening");
}

bool nfc_transfer_ok(const std::string& output) {
    // The result line (libnfc 1.8):
    //   nfc-mfultralight  "Done, 135 of 135 pages read (0 pages failed)."
    //                     "Done, 131 of 135 pages written (4 pages skipped, 0 pages failed)."
    //   nfc-mfclassic     "Done, 64 of 64 blocks read."
    //                     "Done, 63 of 64 blocks written."   (libnfc master: 'w' skips block 0)
    // libnfc 1.8.0's nfc-mfclassic miscounts writes ('w': "60 of 64"; 'W': "64 of 64" after
    // writing one block per sector), so the app does not write MIFARE Classic with it.
    // A failed run stops before this line (an error is printed instead).
    const std::string lo = lower(output);
    const auto done = lo.find("done, ");
    if (done == std::string::npos) {
        return false;
    }
    const auto eol = lo.find('\n', done);
    const std::string line = lo.substr(done, eol == std::string::npos ? std::string::npos : eol - done);

    const auto failed = line.find("pages failed");
    if (failed != std::string::npos) {
        return number_before(line, failed) == 0;
    }
    const auto of = line.find(" of ");
    if (of == std::string::npos) {
        return false;
    }
    const long n = number_before(line, of);
    const long m = number_after(line, of + 4);
    if (n < 0 || m <= 0) {
        return false;
    }
    if (line.find("written") != std::string::npos) {
        return n >= m - 1;  // every block, or every block but block 0
    }
    return n == m;
}

bool nfc_needs_keys(const std::string& output) {
    return contains(output, "authentication failed") || contains(output, "no known key") ||
           contains(output, "no authentication key") || contains(output, "key not found");
}

std::string ultralight_model(const std::string& output) {
    // nfc-mfultralight (libnfc 1.8): "NTAG Type: NTAG215 (504 user bytes)",
    // "EV1 type: MF0UL21 (128 user bytes)".
    std::string model = value_after(output, "NTAG Type");
    if (model.empty()) {
        model = value_after(output, "EV1 type");
    }
    return model;
}

bool nfc_size_mismatch(const std::string& output) {
    // "ERROR: Could not read from dump file or size mismatch: x.mfd (read 540, expected 180)"
    return contains(output, "size mismatch");
}

bool open_ultralight_config(std::string& dump) {
    if (dump.size() % 4 != 0) {
        return false;
    }
    const std::size_t pages = dump.size() / 4;
    switch (pages) {
        case 20:   // Ultralight EV1 MF0UL11
        case 41:   // Ultralight EV1 MF0UL21
        case 45:   // NTAG213
        case 135:  // NTAG215
        case 231:  // NTAG216
            break;
        default:
            return false;
    }
    const std::size_t cfg0 = (pages - 4) * 4;  // MIRROR/MOD, RFUI, MIRROR_PAGE, AUTH0
    const std::size_t cfg1 = (pages - 3) * 4;  // ACCESS (bit 7 PROT, bit 6 CFGLCK), ...
    const std::size_t pwd = (pages - 2) * 4;   // reads back as 00 00 00 00
    dump[cfg0 + 3] = static_cast<char>(0xFF);
    dump[cfg1] = static_cast<char>(static_cast<unsigned char>(dump[cfg1]) & 0x3F);
    for (std::size_t i = 0; i < 4; ++i) {
        dump[pwd + i] = static_cast<char>(0xFF);
    }
    return true;
}

const char* tag_kind_name(TagKind kind) {
    switch (kind) {
        case TagKind::None:
            return "no tag";
        case TagKind::MifareClassic:
            return "MIFARE Classic";
        case TagKind::Ultralight:
            return "NTAG / Ultralight";
        case TagKind::Other:
            return "unsupported tag";
    }
    return "tag";
}

} // namespace model
