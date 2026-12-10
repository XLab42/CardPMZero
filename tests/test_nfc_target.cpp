/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

// Unit test for src/model/nfc_target.cpp, run by CI (see tests/CMakeLists.txt).
// Fixtures marked REAL are captured output from libnfc 1.8.0 on the CardputerZero.
#include "nfc_target.h"

#include "check.h"

#include <cstddef>
#include <string>

using namespace model;

// REAL: nfc-list -v on the owner's CardputerZero + PN532 (CH340), NTAG215 on the reader.
static const char* kRealNtagList =
    "nfc-list uses libnfc 1.8.0\n"
    "NFC device: user defined default device opened\n"
    "1 ISO14443A passive target(s) found:\n"
    "ISO/IEC 14443A (106 kbps) target:\n"
    "    ATQA (SENS_RES): 00  44  \n"
    "* UID size: double\n"
    "* bit frame anticollision supported\n"
    "       UID (NFCID1): 04  b8  9d  a6  8a  26  81  \n"
    "      SAK (SEL_RES): 00  \n"
    "* Not compliant with ISO/IEC 14443-4\n"
    "* Not compliant with ISO/IEC 18092\n"
    "\n"
    "Fingerprinting based on MIFARE type Identification Procedure:\n"
    "* MIFARE Ultralight\n"
    "* MIFARE Ultralight C\n"
    "Other possible matches based on ATQA & SAK values:\n"
    "\n"
    "0 Felica (212 kbps) passive target(s) found.\n"
    "\n"
    "0 Felica (424 kbps) passive target(s) found.\n"
    "\n"
    "0 ISO14443B passive target(s) found.\n"
    "\n"
    "0 ISO14443B' passive target(s) found.\n"
    "\n"
    "0 ISO14443B-2 ST SRx passive target(s) found.\n"
    "\n"
    "0 ISO14443B-2 ASK CTx passive target(s) found.\n"
    "\n"
    "0 ISO14443B iClass passive target(s) found.\n"
    "\n"
    "0 ISO14443A-3 Jewel passive target(s) found.\n"
    "\n"
    "0 ISO14443A-2 NFC Barcode passive target(s) found.\n";

// Same format, nothing on the reader.
static const char* kNoTagList =
    "nfc-list uses libnfc 1.8.0\n"
    "NFC device: user defined default device opened\n"
    "0 ISO14443A passive target(s) found.\n"
    "\n"
    "0 Felica (212 kbps) passive target(s) found.\n"
    "\n"
    "0 ISO14443A-3 Jewel passive target(s) found.\n"
    "\n"
    "0 ISO14443A-2 NFC Barcode passive target(s) found.\n";

// REAL: nfc-mfultralight r on the same NTAG215.
static const char* kRealUlRead =
    "NFC device: user defined default device opened\n"
    "1 ISO14443A passive target(s) found:\n"
    "\t04b89da68a2681\n"
    "Using MIFARE Ultralight card with UID: 04b89da68a2681\n"
    "WARNING: Tag is EV1 or NTAG - PASSWORD may be required\n"
    "NTAG Type: NTAG215 (504 user bytes)\n"
    "Reading 135 pages |.......|\n"
    "Done, 135 of 135 pages read (0 pages failed).\n"
    "Writing data to file: real_ul.mfd ... Done.\n";

static const char* kClassic1k =
    "1 ISO14443A passive target(s) found:\n"
    "ISO/IEC 14443A (106 kbps) target:\n"
    "    ATQA (SENS_RES): 00  04  \n"
    "       UID (NFCID1): de  ad  be  ef  \n"
    "      SAK (SEL_RES): 08  \n"
    "0 ISO14443A-3 Jewel passive target(s) found.\n";

static const char* kClassic4k =
    "1 ISO14443A passive target(s) found:\n"
    "    ATQA (SENS_RES): 00  02  \n"
    "       UID (NFCID1): 01  02  03  04  \n"
    "      SAK (SEL_RES): 18  \n";

static const char* kDesfire =
    "1 ISO14443A passive target(s) found:\n"
    "    ATQA (SENS_RES): 03  44  \n"
    "       UID (NFCID1): 04  aa  bb  cc  dd  ee  ff  \n"
    "      SAK (SEL_RES): 20  \n";

// REAL: no reader on the port (nfc-list still exits 0; nfc-mfultralight exits 1).
static const char* kNoDevice =
    "error\tlibnfc.driver.pn532_uart\tInvalid serial port: /dev/ttyUSB9\n"
    "nfc-list: ERROR: Unable to open NFC device: pn532_uart:/dev/ttyUSB9\n"
    "nfc-list uses libnfc 1.8.0\n";
static const char* kNoDeviceUl =
    "error\tlibnfc.driver.pn532_uart\tInvalid serial port: /dev/ttyUSB9\n"
    "nfc-mfultralight: ERROR: Error opening NFC device\n";

static unsigned byte_at(const std::string& d, std::size_t i) {
    return static_cast<unsigned char>(d[i]);
}

int main() {
    // nfc-list
    {
        NfcTarget t = parse_nfc_list(kRealNtagList);
        CHECK(t.kind == TagKind::Ultralight);
        CHECK(t.uid == "04 b8 9d a6 8a 26 81");
        CHECK(t.atqa == "00 44");
        CHECK(t.sak == "00");
    }
    CHECK(parse_nfc_list(kNoTagList).kind == TagKind::None);
    CHECK(parse_nfc_list("").kind == TagKind::None);
    {
        NfcTarget t = parse_nfc_list(kClassic1k);
        CHECK(t.kind == TagKind::MifareClassic);
        CHECK(t.uid == "de ad be ef");
        CHECK(t.blocks == 64);
        CHECK(t.type_name == "MIFARE Classic 1K");
    }
    {
        NfcTarget t = parse_nfc_list(kClassic4k);
        CHECK(t.kind == TagKind::MifareClassic);
        CHECK(t.blocks == 256);
    }
    CHECK(parse_nfc_list(kDesfire).kind == TagKind::Other);

    // device
    CHECK(nfc_no_device(kNoDevice));
    CHECK(nfc_no_device(kNoDeviceUl));
    CHECK(!nfc_no_device(kRealNtagList));
    CHECK(!nfc_no_device(kRealUlRead));  // "user defined default device opened" is not an error

    // model names
    CHECK(ultralight_model(kRealUlRead) == "NTAG215 (504 user bytes)");
    CHECK(ultralight_model("EV1 type: MF0UL21 (128 user bytes)\n") == "MF0UL21 (128 user bytes)");
    CHECK(ultralight_model(kRealNtagList).empty());

    // transfer results
    CHECK(nfc_transfer_ok(kRealUlRead));
    // NTAG215 with every prompt answered "n": UID x2, lock, CC and dynamic lock pages skipped.
    CHECK(nfc_transfer_ok(
        "Write OTP/Capability Bytes ? [yN] Write Lock Bytes (Warning: OTP if set) ? [yN] "
        "Write Dynamic Lock Bytes ? [yN] "
        "Write UID bytes (only for special writeable UID cards) ? [yN] "
        "Writing 135 pages |sss....s....|\n"
        "Done, 130 of 135 pages written (5 pages skipped, 0 pages failed).\n"));
    CHECK(!nfc_transfer_ok("Done, 127 of 135 pages written (5 pages skipped, 3 pages failed).\n"));
    CHECK(!nfc_transfer_ok("Done, 130 of 135 pages read (5 pages failed).\n"));
    CHECK(nfc_transfer_ok("Reading out 64 blocks |...|\nDone, 64 of 64 blocks read.\nWriting data to file: x.mfd ...Done.\n"));
    CHECK(!nfc_transfer_ok("Done, 60 of 64 blocks read.\n"));
    // Classic writes, as libnfc master prints them ('w' skips block 0). The app does not write
    // Classic with libnfc 1.8.0, whose counts are wrong: 'w' prints "60 of 64" (fails here)
    // and 'W' "64 of 64" (passes here) though it writes one block per sector.
    CHECK(nfc_transfer_ok("Writing 64 blocks |...|\nDone, 63 of 64 blocks written.\n"));
    CHECK(nfc_transfer_ok("Card unlocked\nDone, 64 of 64 blocks written.\n"));            // magic 'W'
    CHECK(!nfc_transfer_ok("Writing 64 blocks |...|\nDone, 60 of 64 blocks written.\n"));  // 1.8.0 'w'
    CHECK(!nfc_transfer_ok("Done, 50 of 64 blocks written.\n"));
    CHECK(!nfc_transfer_ok("Writing data to file: x.mfd ... Done.\n"));  // no result line
    CHECK(!nfc_transfer_ok("Writing 135 pages |ss..f\nnfc-mfultralight: ERROR: tag was removed\n"));
    CHECK(!nfc_transfer_ok("!\nError: authentication failed for block 0x03\n"));
    CHECK(!nfc_transfer_ok(""));

    // keys
    CHECK(nfc_needs_keys("!\nError: authentication failed for block 0x03\n"));
    CHECK(nfc_needs_keys("Error: authentication failed for block 07\n"));
    CHECK(!nfc_needs_keys(kRealUlRead));
    CHECK(!nfc_needs_keys("Done, 64 of 64 blocks read.\n"));

    // size mismatch (dump for another NTAG size)
    CHECK(nfc_size_mismatch(
        "nfc-mfultralight: ERROR: Could not read from dump file or size mismatch: "
        "/home/user1/cardpmzero/dumps/.pn532-write.mfd (read 540, expected 180)\n"));
    CHECK(!nfc_size_mismatch(kRealUlRead));

    // config pages. NTAG215 = 135 pages: dyn lock 0x82, CFG0 0x83, CFG1 0x84, PWD 0x85, PACK 0x86.
    {
        // The owner's real NTAG215 dump: already open (AUTH0 ff, ACCESS 00), PWD reads as 0.
        std::string d(540, '\0');
        const unsigned char tail[] = {0x00, 0x00, 0x00, 0xbd, 0x04, 0x00, 0x00, 0xff,
                                      0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                      0x00, 0x00, 0x00, 0x00};
        for (int i = 0; i < 20; ++i) {
            d[0x82 * 4 + i] = static_cast<char>(tail[i]);
        }
        d[0x10] = 'D';  // a data byte (page 4)
        const std::string before = d;
        CHECK(open_ultralight_config(d));
        CHECK(d.size() == 540);
        CHECK(byte_at(d, 0x83 * 4 + 3) == 0xff);                     // AUTH0 still off
        CHECK(byte_at(d, 0x84 * 4) == 0x00);                         // ACCESS unchanged
        CHECK(d.substr(0x85 * 4, 4) == std::string(4, '\xff'));      // PWD -> factory
        CHECK(d.substr(0x86 * 4, 4) == before.substr(0x86 * 4, 4));  // PACK unchanged
        CHECK(d.substr(0, 0x85 * 4) == before.substr(0, 0x85 * 4));  // all before PWD same
    }
    {
        // A protected source (amiibo-style): AUTH0 = 04; ACCESS with PROT + CFGLCK set.
        std::string d(540, '\0');
        d[0x83 * 4 + 0] = 0x04;
        d[0x83 * 4 + 3] = 0x04;
        d[0x84 * 4 + 0] = static_cast<char>(0xdf);  // PROT | CFGLCK | 0x1f
        CHECK(open_ultralight_config(d));
        CHECK(byte_at(d, 0x83 * 4 + 3) == 0xff);  // no password protection
        CHECK(byte_at(d, 0x83 * 4 + 0) == 0x04);  // MIRROR byte kept
        CHECK(byte_at(d, 0x84 * 4) == 0x1f);      // PROT and CFGLCK cleared, rest kept
    }
    {
        // Other layouts: NTAG213 (45 pages) CFG0 at 0x29; EV1 MF0UL11 (20 pages) CFG0 at 0x10.
        std::string n213(45 * 4, '\0');
        n213[0x29 * 4 + 3] = 0x04;
        n213[0x2a * 4] = static_cast<char>(0xc0);
        CHECK(open_ultralight_config(n213));
        CHECK(byte_at(n213, 0x29 * 4 + 3) == 0xff);
        CHECK(byte_at(n213, 0x2a * 4) == 0x00);
        CHECK(n213.substr(0x2b * 4, 4) == std::string(4, '\xff'));
        std::string ul11(20 * 4, '\0');
        CHECK(open_ultralight_config(ul11));
        CHECK(byte_at(ul11, 0x10 * 4 + 3) == 0xff);
        std::string ul21(41 * 4, '\0'), n216(231 * 4, '\0');
        CHECK(open_ultralight_config(ul21) && byte_at(ul21, 0x25 * 4 + 3) == 0xff);
        CHECK(open_ultralight_config(n216) && byte_at(n216, 0xe3 * 4 + 3) == 0xff);
    }
    {
        // No config pages: plain Ultralight (16 pages), Classic 1K, odd sizes: untouched.
        std::string ul(64, 'u'), c1k(1024, 'c'), odd(541, 'o'), empty;
        CHECK(!open_ultralight_config(ul) && ul == std::string(64, 'u'));
        CHECK(!open_ultralight_config(c1k) && c1k == std::string(1024, 'c'));
        CHECK(!open_ultralight_config(odd) && odd == std::string(541, 'o'));
        CHECK(!open_ultralight_config(empty));
    }

    return test::report("nfc_target");
}
