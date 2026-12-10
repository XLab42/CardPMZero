/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

// Minimal test harness for the pure-logic unit tests (no LVGL, no hardware).
// Each test is one executable: CHECK() records failures, test::report() prints the tally
// and returns the exit code (0 = all passed), so CI fails on any failed check.

#pragma once

#include <cstdio>

namespace test {

inline int checks = 0;
inline int failures = 0;

inline int report(const char* name) {
    std::printf("%s: %d checks, %d failed\n", name, checks, failures);
    return failures ? 1 : 0;
}

} // namespace test

#define CHECK(cond)                                                          \
    do {                                                                     \
        ++test::checks;                                                      \
        if (!(cond)) {                                                       \
            ++test::failures;                                                \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
        }                                                                    \
    } while (0)
