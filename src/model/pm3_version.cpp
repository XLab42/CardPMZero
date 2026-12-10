/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "pm3_version.h"

#include <algorithm>
#include <cstddef>
#include <sstream>

namespace model {
namespace {

std::string trim(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r");
    if (first == std::string::npos) {
        return {};
    }
    const auto last = text.find_last_not_of(" \t\r");
    return text.substr(first, last - first + 1);
}

// "  Firmware.................. PM3 GENERIC" with key "Firmware" -> "PM3 GENERIC".
// The key must start the (trimmed) line and be followed by dots.
bool dotted_value(const std::string& line, const char* key, std::string& value) {
    const std::string text = trim(line);
    const std::string prefix(key);
    if (text.compare(0, prefix.size(), prefix) != 0) {
        return false;
    }
    std::size_t pos = prefix.size();
    if (pos >= text.size() || text[pos] != '.') {
        return false;
    }
    while (pos < text.size() && text[pos] == '.') {
        ++pos;
    }
    value = trim(text.substr(pos));
    return !value.empty();
}

} // namespace

std::string short_version(const std::string& build_line) {
    // First word: "Iceman/master/v4.23346-1153-g85287c5ae-suspect"
    std::string word = trim(build_line);
    const auto space = word.find(' ');
    if (space != std::string::npos) {
        word = word.substr(0, space);
    }
    const auto slash = word.find_last_of('/');
    if (slash != std::string::npos) {
        word = word.substr(slash + 1);
    }
    // Build markers the client adds; they are not part of the source version.
    for (const char* suffix : {"-suspect", "-dirty"}) {
        const auto at = word.find(suffix);
        if (at != std::string::npos) {
            word = word.substr(0, at);
        }
    }
    return word;
}

bool same_firmware(const std::string& a, const std::string& b) {
    if (a.empty() || b.empty()) {
        return false;
    }
    if (a == b) {
        return true;
    }
    const auto ga = a.rfind("-g");
    const auto gb = b.rfind("-g");
    if (ga == std::string::npos || gb == std::string::npos) {
        return false;
    }
    if (a.compare(0, ga, b, 0, gb) != 0) {  // "v4.23346-1153" must match exactly
        return false;
    }
    const std::string hash_a = a.substr(ga + 2);
    const std::string hash_b = b.substr(gb + 2);
    const std::size_t common = std::min(hash_a.size(), hash_b.size());
    // git never abbreviates below 7 digits; shorter is not a commit id.
    return common >= 7 && hash_a.compare(0, common, hash_b, 0, common) == 0;
}

std::string platform_for_model(const std::string& model) {
    const auto has = [&](const char* text) { return model.find(text) != std::string::npos; };
    if (has("RDV4")) return "PM3RDV4";
    if (has("ICOPY")) return "PM3ICOPYX";
    if (has("ULTIMATE")) return "PM3ULTIMATE";
    if (has("GENERIC")) return "PM3GENERIC";
    return {};
}

bool firmware_mismatch(const std::string& output) {
    return output.find("Capabilities structure version sent by Proxmark3") != std::string::npos ||
           output.find("ARM firmware does not match the source") != std::string::npos;
}

bool serial_has_flash_id(const std::string& usb_serial) {
    return usb_serial.rfind("iceman__", 0) == 0;
}

bool parse_hw_version(const std::string& output, Pm3Info& info) {
    info = Pm3Info{};
    bool found_os = false;
    std::istringstream lines(output);
    std::string line;
    std::string value;
    while (std::getline(lines, line)) {
        if (info.model.empty() && dotted_value(line, "Firmware", value)) {
            info.model = value;
            info.platform = platform_for_model(value);
        }
        else if (dotted_value(line, "Bootrom", value)) {
            info.bootrom_version = short_version(value);
        }
        else if (dotted_value(line, "OS", value)) {
            info.os_version = short_version(value);
            found_os = !info.os_version.empty();
        }
        else if (dotted_value(line, "FPGA firmware", value) &&
                 value.find("chip mismatch") != std::string::npos) {
            info.fpga_mismatch = true;
        }
    }
    // The client's FPGA check failed, so this is not the XC2S30 device the model line suggests
    // (iCopy-X and PM3 Ultimate print "PM3 GENERIC" too). Offer no bundled image.
    if (info.fpga_mismatch) {
        info.platform.clear();
    }
    return found_os;
}

} // namespace model
