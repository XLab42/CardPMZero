/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "output_summary.h"

#include <algorithm>
#include <array>
#include <vector>

namespace model {
namespace {

bool starts_with(const std::string& text, const char* prefix) {
    return text.rfind(prefix, 0) == 0;
}

bool contains(const std::string& text, const char* part) {
    return text.find(part) != std::string::npos;
}

std::string trim_right(std::string text) {
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) {
        text.pop_back();
    }
    return text;
}

// Connection banner and start-up lines the client prints before every command.
bool is_banner(const std::string& msg) {
    static constexpr std::array<const char*, 11> kBanner = {
        "Session log",
        "Output will be flushed",
        "loaded `",
        "execute command from commandline",
        "Using UART port",
        "Communicating with PM3",
        "Max frame size",
        "Emulator memory",
        "Waiting for Proxmark3",
        "Offline mode",
        "Press <Enter> to exit",
    };
    return std::any_of(kBanner.begin(), kBanner.end(),
                       [&](const char* b) { return starts_with(msg, b); });
}

// Progress and per-probe noise: says how the search went, not what was found.
bool is_noise(const std::string& msg) {
    return starts_with(msg, "Searching for") || starts_with(msg, "Received ") ||
           (starts_with(msg, "Got ") && contains(msg, "samples")) || contains(msg, "demod failed") ||
           (starts_with(msg, "loaded ") && contains(msg, " keys"));
}

} // namespace

std::string summarize_output(const std::string& raw, bool finished) {
    std::vector<std::string> results;
    std::vector<std::string> hints;
    std::vector<std::string> device_report;  // [#] lines, e.g. the whole of `hw status`

    std::size_t start = 0;
    while (start <= raw.size()) {
        std::size_t end = raw.find('\n', start);
        if (end == std::string::npos) {
            end = raw.size();
        }
        const std::string line = trim_right(raw.substr(start, end - start));
        start = end + 1;
        if (line.empty()) {
            continue;
        }

        // "[x] message": split the marker off; the command echo is "[usb|script] pm3 --> ..."
        std::string marker;
        std::string msg = line;
        if (line[0] == '[') {
            const std::size_t close = line.find(']');
            if (close != std::string::npos && close <= 12) {
                marker = line.substr(1, close - 1);
                msg = line.substr(close + 1);
                if (!msg.empty() && msg[0] == ' ') {
                    msg.erase(0, 1);  // the one separator space; keep alignment spaces
                }
            }
        }
        if (contains(line, "pm3 --> ") || is_banner(msg) || is_noise(msg) ||
            trim_right(msg).empty()) {
            continue;
        }

        if (marker == "?") {
            std::string hint = starts_with(msg, "Hint") ? msg : "Hint: " + msg;
            if (std::find(hints.begin(), hints.end(), hint) == hints.end()) {
                hints.push_back(hint);
            }
        }
        else if (marker == "+" || marker == "-" || marker.empty()) {
            results.push_back(msg);
        }
        else if (marker == "!" || marker == "!!") {
            results.push_back("! " + msg);
        }
        else if (marker == "#") {
            device_report.push_back(msg);
        }
        // "=" info chatter, spinner glyphs (\ | /) and anything else: dropped
    }

    // Commands that only report device state (`hw status`) print it all as [#].
    if (results.empty()) {
        results.swap(device_report);
    }

    std::string out;
    if (results.empty()) {
        out = finished ? "Nothing found." : "Working...";
        out += "\n";
    }
    for (const auto& r : results) {
        out += r;
        out += '\n';
    }
    if (!hints.empty()) {
        out += '\n';
        for (const auto& h : hints) {
            out += h;
            out += '\n';
        }
    }
    return out;
}

} // namespace model
