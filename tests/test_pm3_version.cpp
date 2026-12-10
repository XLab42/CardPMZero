/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

// Unit test for src/model/pm3_version.cpp, run by CI (see tests/CMakeLists.txt).
// Fixtures marked REAL are `hw version` output from the owner's devices as the app's runner
// passes it on (ANSI colours stripped), client and firmware 85287c5ae. CONSTRUCTED ones are
// built from the client source at that commit (client/src/cmdhw.c, comms.c, proxmark3.c).
#include "pm3_version.h"

#include "check.h"

#include <cstddef>
#include <string>

using namespace model;

// REAL: PM3 Easy (generic board, XC2S30 FPGA). No "chip mismatch" line.
static const char* kRealPm3Easy =
    "[ Proxmark3 ]\n"
    "\n"
    " [ Client ]\n"
    "  Iceman/HEAD/v4.23346-1153-g85287c5ae-suspect 2026-12-08 01:22:15 0c475ac55\n"
    "  Compiler.................. GCC 14.2.0\n"
    "  Platform.................. Linux / aarch64\n"
    "  Readline support.......... present\n"
    "  QT GUI support............ absent\n"
    "  Native BT support......... absent\n"
    "  Python script support..... absent\n"
    "  Python SWIG support....... absent\n"
    "  Lua script support........ present ( 5.4.7 )\n"
    "  Lua SWIG support.......... present\n"
    "\n"
    " [ Model ]\n"
    "  Firmware.................. PM3 GENERIC\n"
    "\n"
    " [ ARM ]\n"
    "  Bootrom.... Iceman/master/v4.23346-1153-g85287c5ae-suspect 2026-11-27 17:38:59 0c475ac55\n"
    "  OS......... Iceman/master/v4.23346-1153-g85287c5ae-suspect 2026-11-27 17:39:12 0c475ac55\n"
    "  Compiler... GCC 12.2.0\n"
    "\n"
    " [ FPGA ] \n"
    " fpga_pm3_hf.ncd image 2s30vq100 27-11-2026 17:35:21\n"
    " fpga_pm3_lf.ncd image 2s30vq100 27-11-2026 17:35:21\n"
    " fpga_pm3_felica.ncd image 2s30vq100 27-11-2026 17:35:21\n"
    " fpga_pm3_hf_15.ncd image 2s30vq100 27-11-2026 17:35:21\n"
    "\n"
    " [ Hardware ]\n"
    "  --= uC: AT91SAM7S512 Rev A\n"
    "  --= Embedded Processor: ARM7TDMI\n"
    "  --= Internal SRAM size: 64K bytes\n"
    "  --= Architecture identifier: AT91SAM7Sxx Series\n"
    "  --= Embedded flash memory 512K bytes ( 85% used )\n";

// REAL from " [ Model ]" on: PM5 over USB (processor unique ID zeroed).
static const char* kRealPm5 =
    " [ Model ]\n"
    "  Firmware.................. PM5\n"
    "  External flash............ present\n"
    " [ ARM ]\n"
    "  Bootrom.... Iceman/master/v4.23346-1153-g85287c5ae-suspect 2026-12-08 10:53:07 0c475ac55\n"
    "  OS......... Iceman/master/v4.23346-1153-g85287c5ae-suspect 2026-12-08 10:53:24 0c475ac55\n"
    "  Compiler... GCC 12.2.0\n"
    " [ FPGA ] \n"
    "  Usercode... 0x000006CB ( ok )\n"
    " [ Hardware ]\n"
    "  --= uC: AT32F437\n"
    "  --= Nonvolatile Program Memory Size: 1024 KB, Used: 396449 bytes (38%)\n"
    "  --= Processor Unique ID: 0x000000000000000000000000\n";

// CONSTRUCTED: an iCopy-X (XC3S100E FPGA) on firmware of the same commit. Its model line still
// reads "PM3 GENERIC"; the client's FPGA check (cmdhw.c, FPGA_TYPE "2s30vq100") fails and it
// prints "FPGA firmware... chip mismatch" after the firmware's own FPGA list.
static const char* kIcopyLike =
    " [ Model ]\n"
    "  Firmware.................. PM3 GENERIC\n"
    "  External flash............ present\n"
    "\n"
    " [ ARM ]\n"
    "  Bootrom.... Iceman/master/v4.23346-1153-g85287c5ae-suspect 2026-11-27 17:38:59 0c475ac55\n"
    "  OS......... Iceman/master/v4.23346-1153-g85287c5ae-suspect 2026-11-27 17:39:12 0c475ac55\n"
    "  Compiler... GCC 12.2.0\n"
    "\n"
    " [ FPGA ] \n"
    " fpga_icopyx_hf.ncd image 3s100evq100 27-11-2026 17:35:21\n"
    "  FPGA firmware... chip mismatch\n"
    "\n"
    " [ Hardware ]\n"
    "  --= uC: AT91SAM7S512 Rev A\n";

// CONSTRUCTED: firmware of another release. The client refuses the connection and exits,
// so `hw version` prints no model or ARM section at all.
static const char* kCapabilitiesMismatch =
    "[!!] Capabilities structure version sent by Proxmark3 is not the one expected by this "
    "client! (v11 != v13)\n"
    "[!!] Please flash the Proxmark3 with a version matching the client.\n"
    "[!!] ERROR: cannot communicate with the Proxmark3\n";

static std::string replace_all(std::string text, const std::string& from, const std::string& to) {
    for (std::size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
        text.replace(at, from.size(), to);
    }
    return text;
}

int main() {
    const std::string kVersion = "v4.23346-1153-g85287c5ae";

    // short_version: strips the "Iceman/<branch>/" prefix, the build time and build markers.
    CHECK(short_version("Iceman/master/v4.23346-1153-g85287c5ae-suspect 2026-11-27 17:39:12 0c475ac55") ==
          kVersion);
    CHECK(short_version("Iceman/HEAD/v4.23346-1153-g85287c5ae-suspect 2026-12-08 01:22:15 0c475ac55") ==
          kVersion);
    CHECK(short_version(kVersion) == kVersion);
    CHECK(short_version("  Iceman/master/v4.20728-dirty 2025-01-01 00:00:00 abcdef012\r") == "v4.20728");
    CHECK(short_version("").empty());

    // same_firmware: one commit, whatever abbreviation length each clone picked.
    CHECK(same_firmware(kVersion, kVersion));
    CHECK(same_firmware(kVersion, "v4.23346-1153-g85287c5ae8"));
    CHECK(same_firmware("v4.23346-1153-g85287c5ae8", kVersion));
    CHECK(same_firmware("v4.20728", "v4.20728"));                       // exact release tag
    CHECK(!same_firmware(kVersion, "v4.23346-1153-g85287c5af"));        // other commit
    CHECK(!same_firmware(kVersion, "v4.23346-1154-g85287c5ae"));        // other distance
    CHECK(!same_firmware(kVersion, "v4.23347-1153-g85287c5ae"));        // other tag
    CHECK(!same_firmware("v4.23346-1153-g852", "v4.23346-1153-g8528")); // too short to trust
    CHECK(!same_firmware(kVersion, "v4.20728"));
    CHECK(!same_firmware("", ""));
    CHECK(!same_firmware(kVersion, ""));

    // platform_for_model: the names current clients print on the Firmware line.
    CHECK(platform_for_model("PM3 GENERIC") == "PM3GENERIC");
    CHECK(platform_for_model("GENERIC") == "PM3GENERIC");  // RDV4 firmware, generic signature
    CHECK(platform_for_model("RDV4") == "PM3RDV4");
    CHECK(platform_for_model("PM5").empty());  // PM5 firmware is not bundled
    CHECK(platform_for_model("N/A").empty());  // RDV4 firmware, bad signature
    CHECK(platform_for_model("").empty());

    // serial_has_flash_id: Iceman firmware built WITH_FLASH appends the flash id.
    CHECK(serial_has_flash_id("iceman__0123456789ABCDEF"));
    CHECK(!serial_has_flash_id("iceman"));
    CHECK(!serial_has_flash_id(""));
    CHECK(!serial_has_flash_id("xiceman__0123456789ABCDEF"));

    {
        // REAL PM3 Easy: the bundled PM3GENERIC image is offered.
        Pm3Info info;
        CHECK(parse_hw_version(kRealPm3Easy, info));
        CHECK(info.model == "PM3 GENERIC");
        CHECK(info.platform == "PM3GENERIC");
        CHECK(info.os_version == kVersion);
        CHECK(info.bootrom_version == kVersion);
        CHECK(!info.fpga_mismatch);
        CHECK(!firmware_mismatch(kRealPm3Easy));
    }
    {
        // The same output with CRLF line ends parses the same.
        Pm3Info info;
        CHECK(parse_hw_version(replace_all(kRealPm3Easy, "\n", "\r\n"), info));
        CHECK(info.model == "PM3 GENERIC" && info.platform == "PM3GENERIC");
        CHECK(info.os_version == kVersion && info.bootrom_version == kVersion);
        CHECK(!info.fpga_mismatch);
    }
    {
        // REAL PM5: answers, but no bundled image for it. Its "Usercode" FPGA line is not a mismatch.
        Pm3Info info;
        CHECK(parse_hw_version(kRealPm5, info));
        CHECK(info.model == "PM5");
        CHECK(info.platform.empty());
        CHECK(info.os_version == kVersion);
        CHECK(!info.fpga_mismatch);
    }
    {
        // iCopy-X look-alike: "PM3 GENERIC" by name, but the FPGA check failed -> no image.
        Pm3Info info;
        CHECK(parse_hw_version(kIcopyLike, info));
        CHECK(info.model == "PM3 GENERIC");
        CHECK(info.fpga_mismatch);
        CHECK(info.platform.empty());
        CHECK(info.os_version == kVersion);
    }
    {
        // Still caught if colour codes were left in the value.
        Pm3Info info;
        const std::string coloured =
            replace_all(kIcopyLike, "chip mismatch", "\x1b[31mchip mismatch\x1b[0m");
        CHECK(parse_hw_version(coloured, info));
        CHECK(info.fpga_mismatch && info.platform.empty());
    }
    {
        // A previous result never leaks into the next parse.
        Pm3Info info;
        CHECK(parse_hw_version(kIcopyLike, info) && info.fpga_mismatch);
        CHECK(parse_hw_version(kRealPm3Easy, info));
        CHECK(!info.fpga_mismatch && info.platform == "PM3GENERIC");
    }
    {
        // Other firmware release: no answer to parse, and the mismatch hint applies.
        Pm3Info info;
        CHECK(!parse_hw_version(kCapabilitiesMismatch, info));
        CHECK(info.model.empty() && info.platform.empty() && info.os_version.empty());
        CHECK(!info.fpga_mismatch);
        CHECK(firmware_mismatch(kCapabilitiesMismatch));
        CHECK(firmware_mismatch(
            "[!] ARM firmware does not match the source at the time the client was compiled\n"));
    }
    {
        // Nothing at all (port gone): no answer.
        Pm3Info info;
        CHECK(!parse_hw_version("", info));
        CHECK(!firmware_mismatch(""));
    }

    return test::report("pm3_version");
}
