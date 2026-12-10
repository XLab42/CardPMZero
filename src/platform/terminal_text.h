/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <string>

namespace platform {

// Cleans a chunk of terminal output in place for display: strips ANSI escape sequences
// (e.g. ESC[1;32m) and resolves carriage returns the way a terminal would, so a progress
// bar or spinner that rewrites its line with '\r' collapses to its final text.
//
// Called once per read, so it carries line state across chunks: `partial` holds the current
// unterminated line and `cr_pending` whether the last byte was a '\r'. A lone '\r' (not
// followed by '\n') clears `partial`, because the line is being overwritten. On return `text`
// holds only the completed lines; the unfinished tail stays in `partial` for the next call
// (flush it when the process ends). Both runners share this, so their output reads alike.
void clean_terminal_chunk(std::string& text, std::string& partial, bool& cr_pending);

// Creates `path` and any missing parent directories (like `mkdir -p`); a no-op if it exists.
// Errors are ignored: the caller finds out when it then fails to open a file there.
void make_dirs(const std::string& path);

} // namespace platform
