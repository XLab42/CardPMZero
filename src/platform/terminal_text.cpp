/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "terminal_text.h"

#include <cstddef>
#include <filesystem>
#include <system_error>

namespace platform {

void clean_terminal_chunk(std::string& text, std::string& partial, bool& cr_pending) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '\x1b') {
            // Skip ANSI escape sequences such as ESC[1;32m
            if (i + 1 < text.size() && text[i + 1] == '[') {
                i += 2;
                while (i < text.size() && !(text[i] >= '@' && text[i] <= '~')) {
                    ++i;
                }
            }
            continue;
        }
        if (cr_pending) {
            cr_pending = false;
            if (c != '\n') {
                partial.clear();  // lone \r: the line is being rewritten
            }
        }
        if (c == '\r') {
            cr_pending = true;
            continue;
        }
        if (c == '\n') {
            out += partial;
            out += '\n';
            partial.clear();
            continue;
        }
        partial.push_back(c);
    }
    text.swap(out);
}

void make_dirs(const std::string& path) {
    std::error_code ec;
    std::filesystem::create_directories(path, ec);
}

} // namespace platform
