/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <string>

namespace model {

// What `hw version` says about the connected Proxmark3.
struct Pm3Info {
    std::string model;            // "PM3 GENERIC", as the client prints it
    std::string platform;         // firmware build name: "PM3GENERIC", "PM3RDV4", ... or empty
    std::string os_version;       // "v4.23346-1153-g85287c5ae"
    std::string bootrom_version;  // same format, for the bootloader
    // The client printed "FPGA firmware... chip mismatch": the FPGA bitstream in the running
    // firmware is not for the FPGA the bundled client expects (XC2S30, as on a PM3 Easy /
    // RDV4). An iCopy-X (XC3S100E) or PM3 Ultimate (XC2S50) also prints "PM3 GENERIC" as its
    // model, and this line is the only thing in `hw version` that tells them apart. When set,
    // `platform` is left empty so no bundled image (wrong bitstream) is offered.
    bool fpga_mismatch = false;
};

// Parses `hw version` output. Returns true when the Proxmark answered (its OS line was found).
bool parse_hw_version(const std::string& output, Pm3Info& info);

// "Iceman/master/v4.23346-1153-g85287c5ae-suspect 2026-11-27 17:39:12 0c475ac55"
//   -> "v4.23346-1153-g85287c5ae"   (also accepts a bare "v4.23346-1153-g85287c5ae")
std::string short_version(const std::string& build_line);

// True when two short versions name the same source commit: identical, or the same
// "v<tag>-<commits>-g<hash>" with one hash an abbreviation of the other. git sizes the
// abbreviation per clone, so CI's build and a computer's build of one commit can show
// 9 vs 10 hex digits. Empty is never the same as anything.
bool same_firmware(const std::string& a, const std::string& b);

// Firmware build name for a model string: "PM3 GENERIC" -> "PM3GENERIC". Empty if unknown
// (including "PM5": its firmware is not bundled). Current clients print only "RDV4",
// "GENERIC", "PM3 GENERIC" or "PM5" here, never an iCopy-X / Ultimate name; those devices
// are caught by Pm3Info::fpga_mismatch instead (the ICOPY / ULTIMATE cases are kept for
// clients that do name them).
std::string platform_for_model(const std::string& model);

// True when client output says the client and the Proxmark firmware do not match:
// the connect error "Capabilities structure version ... (v13 != v11)" or the
// `hw version` warning "ARM firmware does not match the source ...".
bool firmware_mismatch(const std::string& output);

// True for a USB serial like "iceman__0123456789ABCDEF": Iceman firmware built with
// external flash (RDV4, PM5, iCopy-X, PM3 Ultimate) adds the flash id, so this is never a
// generic PM3 (Easy).
bool serial_has_flash_id(const std::string& usb_serial);

// Shown when firmware_mismatch() is true.
inline constexpr const char* kMismatchHint =
    "Client and firmware differ: Settings > Proxmark3 firmware";

} // namespace model
