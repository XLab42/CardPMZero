/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <string>

namespace model {

// Clean view of Proxmark3 client output, for the one-key presets (a quick sanity
// check). The CLI and My commands always show the full client log.
//
// Uses the client's own line markers:
//   kept:     [+] results, unmarked lines (tables such as `hw version`),
//             [!] / [!!] warnings, [-] failures that aren't probe noise
//   at end:   [?] hints, deduplicated
//   dropped:  the connection banner, the command echo, [=] progress chatter,
//             spinners and per-probe noise ("COTAG demod failed", "loaded 64 keys")
//   fallback: [#] device-report lines, when there are no results (`hw status`)
// While the command runs and nothing is kept yet, returns "Working...";
// once finished with nothing kept, "Nothing found.".
std::string summarize_output(const std::string& raw, bool finished);

} // namespace model
