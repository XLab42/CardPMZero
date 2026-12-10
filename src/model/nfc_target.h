/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <string>

// Pure parsing of the libnfc tool output (nfc-list, nfc-mfclassic, nfc-mfultralight).
// No I/O, so it is unit-tested on its own. See src/platform/nfc_runner for running the tools.
namespace model {

enum class TagKind {
    None,            // no tag on the reader
    MifareClassic,   // MIFARE Classic 1K/4K (read/write with default keys)
    Ultralight,      // MIFARE Ultralight / NTAG
    Other,           // ISO14443-4 (DESFire, ...) or anything we don't handle here
};

struct NfcTarget {
    TagKind kind = TagKind::None;
    std::string uid;        // "de ad be ef"
    std::string atqa;       // SENS_RES, e.g. "00 04"
    std::string sak;        // SEL_RES, e.g. "08"
    std::string type_name;  // friendly: "MIFARE Classic 1K", "NTAG / Ultralight", ...
    int blocks = 0;         // MIFARE Classic: 64 (1K) or 256 (4K); 0 if unknown
};

// Reads `nfc-list -v` output. kind == None when no passive target is reported.
NfcTarget parse_nfc_list(const std::string& output);

// True when libnfc could not open / find the reader on the given port: nfc-list says
// "Unable to open NFC device" (and still exits 0), the others "Error opening NFC device".
bool nfc_no_device(const std::string& output);

// nfc-mfclassic / nfc-mfultralight finished successfully: its "Done, N of M ..." result line
// reports 0 pages failed (Ultralight), every block read, or every block written but the
// skipped block 0 (Classic 'w'). A failed run prints an error instead of that line.
bool nfc_transfer_ok(const std::string& output);

// The model nfc-mfultralight reports: "NTAG215 (504 user bytes)" ("NTAG Type: ...") or
// "MF0UL21 (128 user bytes)" ("EV1 type: ..."). Empty for a plain Ultralight.
std::string ultralight_model(const std::string& output);

// nfc-mfultralight refused the dump because it is for another tag size (NTAG213 vs 215, ...).
bool nfc_size_mismatch(const std::string& output);

// Opens the config pages of an nfc-mfultralight dump before it is written. The NTAG21x and
// Ultralight EV1 layouts (20, 41, 45, 135, 231 pages) end in CFG0, CFG1, PWD, PACK, and
// nfc-mfultralight writes those even when told to skip the lock bytes. So: AUTH0 = 0xFF (no
// password protection), PROT and CFGLCK cleared, PWD back to the factory FF FF FF FF. A dump
// of a protected tag then can't leave the target password-protected or config-locked.
// Returns false, bytes untouched, for any other size (plain Ultralight has no config pages).
bool open_ultralight_config(std::string& dump);

// A MIFARE Classic read/write failed because the tag uses non-default keys
// ("No authentication key found", "authentication failed"). That is out of scope here
// (key recovery belongs on the Proxmark), so the UI says so plainly.
bool nfc_needs_keys(const std::string& output);

const char* tag_kind_name(TagKind kind);

} // namespace model
