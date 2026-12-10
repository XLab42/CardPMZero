/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <chrono>
#include <string>
#include <vector>

namespace platform {

// Runs one libnfc tool against a PN532 board on a serial port:
//   LIBNFC_DEFAULT_DEVICE=pn532_uart:<port>  <tool> <args...>
// Setting the connstring in the environment means no /etc/nfc/libnfc.conf and no root
// (the operator only needs to be in the `dialout` group). Output is collected without
// blocking the UI; call poll() from an LVGL timer. The tools are short (identify, dump,
// write a card), so there is no interactive abort; request_stop()/cancel() signal them.
// The desktop simulator returns canned output instead of starting a process.
class Pn532Runner {
public:
    Pn532Runner() = default;
    ~Pn532Runner();

    Pn532Runner(const Pn532Runner&) = delete;
    Pn532Runner& operator=(const Pn532Runner&) = delete;

    // Path of a libnfc tool ("nfc-list", "nfc-mfclassic", ...) on PATH, or empty.
    // `searched` receives the places tried.
    static std::string find_tool(const std::string& name, std::string* searched = nullptr);
    // libnfc connection string for a serial port: "pn532_uart:/dev/ttyUSB0".
    static std::string connstring(const std::string& port);

    // Starts `tool` (resolved with find_tool) with `args`, pointed at `port`.
    // `stdin_text` is what the tool reads on stdin, then end of input; empty means
    // /dev/null. nfc-mfultralight asks [yN] questions before writing (OTP, lock bytes,
    // dynamic lock bytes, UID): the caller answers them explicitly so nothing is guessed.
    bool start(const std::string& port, const std::string& tool,
               const std::vector<std::string>& args, std::string& error,
               const std::string& stdin_text = std::string());

    bool running() const;

    // Appends new output (ANSI colors stripped, \r progress collapsed) to `chunk`.
    // Returns true once, when the process has finished; `exit_code` is then set.
    bool poll(std::string& chunk, int& exit_code);

    // The line being written right now (no newline yet), e.g. a progress bar.
    const std::string& partial_line() const;

    // Graceful stop: SIGINT, then SIGKILL after 3 s. A second call kills it at once.
    void request_stop();
    bool stopping() const;

    int elapsed_seconds() const;

    // Stops and waits (at most ~1 s): SIGINT then SIGKILL. Used when leaving a screen.
    void cancel();

private:
    void clean_output(std::string& text);

    std::string partial_;
    bool cr_pending_ = false;

    std::chrono::steady_clock::time_point started_{};
    std::chrono::steady_clock::time_point stop_requested_{};
    bool running_ = false;
    bool stopping_ = false;
#if USE_DESKTOP
    std::string mock_output_;
#else
    bool spawn(const std::string& tool_path, const std::string& connstring,
               const std::vector<std::string>& args, const std::string& stdin_text,
               std::string& error);

    int pid_ = -1;
    int fd_ = -1;         // tool stdout + stderr
    int stop_stage_ = 0;  // 0 none, 1 SIGINT sent, 2 SIGKILL sent
#endif
};

} // namespace platform
