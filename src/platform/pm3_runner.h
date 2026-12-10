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

// Runs one Proxmark3 client command in the background:
//   proxmark3 -p <port> -f -c "<command>"
// Output is collected without blocking the UI; call poll() from an LVGL timer.
// Commands run as long as they need (autopwn, sniff, sim); request_stop() ends them.
// The client runs in dumps_dir(), so every file it saves lands in one place.
// The desktop simulator returns canned output instead of starting a process.
class Pm3Runner {
public:
    Pm3Runner() = default;
    ~Pm3Runner();

    Pm3Runner(const Pm3Runner&) = delete;
    Pm3Runner& operator=(const Pm3Runner&) = delete;

    // Path of the client binary, or empty. `searched` receives the places tried.
    static std::string find_client(std::string* searched = nullptr);

    // Where the client saves dumps, traces and keys: ~/cardpmzero/dumps (created on start).
    static std::string dumps_dir();

    // Firmware OS image bundled for `platform` (e.g. "PM3GENERIC"), built from the same
    // commit as the bundled client, or empty. `version` receives that commit's version.
    static std::string find_firmware(const std::string& platform, std::string* version = nullptr);

    // `wait_for_port`: let the client wait up to 20 s for the port (after a flash the
    // Proxmark reboots and comes back on USB).
    bool start(const std::string& port, const std::string& command, std::string& error,
               bool wait_for_port = false);

    // Flashes a firmware OS image: proxmark3 -p <port> --flash --image <image>
    // The client reboots the Proxmark into its bootloader, writes the image and reboots it.
    // The bootloader itself is never written. A flash is never interrupted: request_stop()
    // does nothing and cancel() waits for it to finish instead of killing it.
    bool start_flash(const std::string& port, const std::string& image, std::string& error);
    bool flashing() const;

    // Runs a helper program instead of the client (e.g. the PM5 Wi-Fi script), with the same
    // output handling and stop behaviour: <program> <args...>, in dumps_dir().
    bool start_program(const std::string& program, const std::vector<std::string>& args,
                       std::string& error);

    bool running() const;

    // Appends new output (ANSI colors stripped) to `chunk`.
    // Returns true once, when the process has finished; `exit_code` is then set.
    bool poll(std::string& chunk, int& exit_code);

    // The line being written right now (no newline yet), e.g. flash progress dots.
    const std::string& partial_line() const;

    // Graceful stop, without blocking: sends Enter (the client's own abort key, which
    // also tells the Proxmark to leave sniff/sim loops), then SIGINT after 3 s and
    // SIGKILL after 6 s if it is still running. A second call kills it right away.
    void request_stop();
    bool stopping() const;

    // Seconds since start, for "running 12s".
    int elapsed_seconds() const;
    // Short status for headers: "running 12s  ESC stops", "stopping...", or "".
    std::string status_text() const;

    // Stops and waits (at most ~1.5 s): Enter, SIGINT, then SIGKILL. Used when leaving a screen.
    void cancel();

private:
    // Strips ANSI colors and applies carriage returns the way a terminal does: a
    // spinner line rewritten with \r shows only its last state. Emits whole lines;
    // an unfinished line waits in partial_ until its newline or the end.
    void clean_output(std::string& text);
    void flush_partial(std::string& text);

    std::string partial_;
    bool cr_pending_ = false;

    std::chrono::steady_clock::time_point started_{};
    std::chrono::steady_clock::time_point stop_requested_{};
    bool running_ = false;
    bool stopping_ = false;
    bool flashing_ = false;
#if USE_DESKTOP
    std::string mock_output_;
#else
    // Starts `client -p <port> <args...>` with the pipes, process group and work dir.
    bool spawn(const std::string& port, const std::vector<std::string>& args, std::string& error);
    // Starts argv[0] with argv (the client or a helper), as above.
    bool spawn_argv(std::vector<std::string> argv_store, std::string& error);
    void send_enter();

    int pid_ = -1;
    int fd_ = -1;         // client stdout + stderr
    int in_fd_ = -1;      // client stdin
    int stop_stage_ = 0;  // 0 none, 1 Enter sent, 2 SIGINT sent, 3 SIGKILL sent
#endif
};

} // namespace platform
