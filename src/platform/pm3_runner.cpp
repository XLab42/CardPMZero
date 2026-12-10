/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "pm3_runner.h"

#include "terminal_text.h"

#include <cstdlib>
#include <fstream>
#include <utility>
#include <vector>

#if !USE_DESKTOP
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace platform {
namespace {

// Stop escalation after request_stop(): Enter first, then SIGINT, then SIGKILL.
constexpr auto kInterruptAfter = std::chrono::seconds(3);
constexpr auto kKillAfter = std::chrono::seconds(6);
// cancel() waits this long for a running flash (one takes well under a minute).
constexpr int kFlashWaitMs = 180 * 1000;

[[maybe_unused]] std::string firmware_dir() {
    if (const char* env = std::getenv("PM3_FIRMWARE_DIR")) {
        if (env[0] != '\0') {
            return env;
        }
    }
    return "/usr/share/cardpmzero/pm3/firmware";  // bundled, next to the client
}

std::vector<std::string> client_candidates() {
    std::vector<std::string> candidates;
    if (const char* env = std::getenv("PM3_CLIENT")) {
        if (env[0] != '\0') {
            candidates.emplace_back(env);
        }
    }
    candidates.emplace_back("/usr/share/cardpmzero/pm3/bin/proxmark3");  // bundled
    candidates.emplace_back("/usr/local/bin/proxmark3");                 // make install
    candidates.emplace_back("/usr/bin/proxmark3");
    if (const char* home = std::getenv("HOME")) {
        candidates.emplace_back(std::string(home) + "/proxmark3/client/proxmark3");  // source build
    }
    return candidates;
}

} // namespace

Pm3Runner::~Pm3Runner() {
    cancel();
}

std::string Pm3Runner::find_client(std::string* searched) {
    const auto candidates = client_candidates();
    if (searched) {
        searched->clear();
        for (const auto& path : candidates) {
            *searched += "  " + path + "\n";
        }
    }
#if USE_DESKTOP
    return "proxmark3 (simulated)";
#else
    for (const auto& path : candidates) {
        if (access(path.c_str(), X_OK) == 0) {
            return path;
        }
    }
    return {};
#endif
}

std::string Pm3Runner::dumps_dir() {
    const char* home = std::getenv("HOME");
    return std::string(home && home[0] != '\0' ? home : "/tmp") + "/cardpmzero/dumps";
}

std::string Pm3Runner::find_firmware(const std::string& platform, std::string* version) {
    if (version) {
        version->clear();
    }
    if (platform.empty()) {
        return {};
    }
#if USE_DESKTOP
    if (version) {
        *version = "v4.23346-1153-g85287c5ae";
    }
    return "fullimage.elf (simulated)";
#else
    const std::string dir = firmware_dir();
    const std::string image = dir + "/" + platform + "/fullimage.elf";
    if (access(image.c_str(), R_OK) != 0) {
        return {};
    }
    if (version) {
        std::ifstream file(dir + "/VERSION.txt");
        std::getline(file, *version);
        while (!version->empty() && (version->back() == '\r' || version->back() == ' ')) {
            version->pop_back();
        }
    }
    return image;
#endif
}

bool Pm3Runner::running() const {
    return running_;
}

bool Pm3Runner::flashing() const {
    return running_ && flashing_;
}

const std::string& Pm3Runner::partial_line() const {
    return partial_;
}

bool Pm3Runner::stopping() const {
    return running_ && stopping_;
}

int Pm3Runner::elapsed_seconds() const {
    if (!running_) {
        return 0;
    }
    return static_cast<int>(std::chrono::duration_cast<std::chrono::seconds>(
                                std::chrono::steady_clock::now() - started_)
                                .count());
}

std::string Pm3Runner::status_text() const {
    if (!running_) {
        return {};
    }
    if (stopping_) {
        return "stopping...";
    }
    const int s = elapsed_seconds();
    const std::string time = s < 60 ? std::to_string(s) + "s"
                                    : std::to_string(s / 60) + "m" + (s % 60 < 10 ? "0" : "") +
                                          std::to_string(s % 60) + "s";
    if (flashing_) {
        return "flashing " + time + "  don't unplug";
    }
    return "running " + time + "  ESC stops";
}

void Pm3Runner::clean_output(std::string& text) {
    clean_terminal_chunk(text, partial_, cr_pending_);
}

void Pm3Runner::flush_partial(std::string& text) {
    if (!partial_.empty()) {
        text += partial_;
        text += '\n';
    }
    partial_.clear();
    cr_pending_ = false;
}

#if USE_DESKTOP

bool Pm3Runner::start(const std::string& port, const std::string& command, std::string&, bool) {
    started_ = std::chrono::steady_clock::now();
    running_ = true;
    stopping_ = false;
    flashing_ = false;
    mock_output_ =
        "[=] Session log simulated\n"
        "[+] Using UART port " + port + "\n"
        "[+] Communicating with PM3 over USB-CDC\n"
        "[usb] pm3 --> " + command + "\n\n";
    if (command == "hw version") {
        mock_output_ +=
            " [ Model ]\n"
            "  Firmware.................. PM3 GENERIC\n\n"
            " [ ARM ]\n"
            "  Bootrom.... Iceman/master/v4.23346-1153-g85287c5ae-suspect 2026-11-27\n"
            "  OS......... Iceman/master/v4.23346-1153-g85287c5ae-suspect 2026-11-27\n";
    }
    else {
        mock_output_ +=
            "[#] (desktop simulator: no real Proxmark3 attached)\n"
            "[+] Command finished.\n";
    }
    return true;
}

bool Pm3Runner::start_flash(const std::string& port, const std::string& image, std::string&) {
    started_ = std::chrono::steady_clock::now();
    running_ = true;
    stopping_ = false;
    flashing_ = true;
    mock_output_ =
        "[+] About to use the following file:\n"
        "[+]    " + image + "\n"
        "[+] Waiting for Proxmark3 to appear on " + port + "\n"
        "[+] Entering bootloader...\n"
        "[+] Flashing...\n"
        "[+]  0x00102000..0x0015944f [0x57450 / 698 blocks]\n"
        "................................ ok\n"
        "[+] All done\n"
        "[=] (desktop simulator: nothing was written)\n";
    return true;
}

bool Pm3Runner::start_program(const std::string& program, const std::vector<std::string>& args,
                              std::string&) {
    started_ = std::chrono::steady_clock::now();
    running_ = true;
    stopping_ = false;
    flashing_ = false;
    mock_output_ = "[=] " + program;
    for (const auto& arg : args) {
        mock_output_ += " " + arg;
    }
    mock_output_ += "\n[+] (desktop simulator: nothing was changed)\n";
    return true;
}

bool Pm3Runner::poll(std::string& chunk, int& exit_code) {
    if (!running_) {
        return false;
    }
    if (!stopping_ && std::chrono::steady_clock::now() - started_ < std::chrono::milliseconds(600)) {
        return false;
    }
    chunk += stopping_ ? "\n[=] Stopped.\n" : mock_output_;
    mock_output_.clear();
    running_ = false;
    stopping_ = false;
    flashing_ = false;
    exit_code = 0;
    return true;
}

void Pm3Runner::request_stop() {
    if (running_ && !flashing_) {
        stopping_ = true;
        stop_requested_ = std::chrono::steady_clock::now();
    }
}

void Pm3Runner::cancel() {
    running_ = false;
    stopping_ = false;
    flashing_ = false;
    mock_output_.clear();
}

#else

bool Pm3Runner::start(const std::string& port, const std::string& command, std::string& error,
                      bool wait_for_port) {
    std::vector<std::string> args;
    if (wait_for_port) {
        args.emplace_back("-w");
    }
    args.insert(args.end(), {"-f", "-c", command});
    return spawn(port, args, error);
}

bool Pm3Runner::start_flash(const std::string& port, const std::string& image, std::string& error) {
    // OS image only: no --unlock-bootloader, so the bootloader area is never written.
    if (!spawn(port, {"--flash", "--image", image, "-f"}, error)) {
        return false;
    }
    flashing_ = true;
    return true;
}

bool Pm3Runner::start_program(const std::string& program, const std::vector<std::string>& args,
                              std::string& error) {
    if (program.empty() || access(program.c_str(), X_OK) != 0) {
        error = "Helper not found or not executable: " + (program.empty() ? "?" : program);
        return false;
    }
    std::vector<std::string> argv_store{program};
    argv_store.insert(argv_store.end(), args.begin(), args.end());
    return spawn_argv(std::move(argv_store), error);
}

bool Pm3Runner::spawn(const std::string& port, const std::vector<std::string>& args,
                      std::string& error) {
    std::string searched;
    const auto client = find_client(&searched);
    if (client.empty()) {
        cancel();
        error = "Proxmark3 client not found.\nLooked in:\n" + searched +
                "Set PM3_CLIENT to its path, or install the client.";
        return false;
    }
    std::vector<std::string> argv_store{client, "-p", port};
    argv_store.insert(argv_store.end(), args.begin(), args.end());
    return spawn_argv(std::move(argv_store), error);
}

bool Pm3Runner::spawn_argv(std::vector<std::string> argv_store, std::string& error) {
    cancel();

    // The launcher may start us with SIGCHLD ignored, which makes the kernel reap the
    // client by itself: waitpid() then fails and the exit code is lost.
    signal(SIGCHLD, SIG_DFL);
    // Writing Enter to a client that just exited must not kill the app.
    signal(SIGPIPE, SIG_IGN);

    const std::string work_dir = dumps_dir();
    make_dirs(work_dir);

    // argv is built before fork(): the child only calls exec.
    const std::string program = argv_store.front();
    std::vector<char*> argv;
    argv.reserve(argv_store.size() + 1);
    for (auto& arg : argv_store) {
        argv.push_back(arg.data());
    }
    argv.push_back(nullptr);

    int out_fds[2];
    if (pipe2(out_fds, O_CLOEXEC) != 0) {
        error = std::string("pipe failed: ") + std::strerror(errno);
        return false;
    }
    int in_fds[2];
    if (pipe2(in_fds, O_CLOEXEC) != 0) {
        error = std::string("pipe failed: ") + std::strerror(errno);
        close(out_fds[0]);
        close(out_fds[1]);
        return false;
    }

    const pid_t pid = fork();
    if (pid < 0) {
        error = std::string("fork failed: ") + std::strerror(errno);
        for (const int fd : {out_fds[0], out_fds[1], in_fds[0], in_fds[1]}) {
            close(fd);
        }
        return false;
    }

    if (pid == 0) {
        // Child: stdout+stderr into one pipe, stdin from another (Enter = abort), no colors.
        dup2(out_fds[1], STDOUT_FILENO);
        dup2(out_fds[1], STDERR_FILENO);
        dup2(in_fds[0], STDIN_FILENO);
        // Own process group, so a stop signal reaches only the client.
        setpgid(0, 0);
        if (chdir(work_dir.c_str()) != 0) {
            // Still run; files then land in the launcher's directory.
        }
        setenv("TERM", "dumb", 1);
        execv(program.c_str(), argv.data());
        _exit(127);
    }

    close(out_fds[1]);
    close(in_fds[0]);
    fd_ = out_fds[0];
    in_fd_ = in_fds[1];
    fcntl(fd_, F_SETFL, fcntl(fd_, F_GETFL) | O_NONBLOCK);
    fcntl(in_fd_, F_SETFL, fcntl(in_fd_, F_GETFL) | O_NONBLOCK);
    pid_ = pid;
    stop_stage_ = 0;
    partial_.clear();
    cr_pending_ = false;
    stopping_ = false;
    flashing_ = false;  // start_flash() sets it
    running_ = true;
    started_ = std::chrono::steady_clock::now();
    return true;
}

void Pm3Runner::send_enter() {
    if (in_fd_ >= 0) {
        const ssize_t written = write(in_fd_, "\n", 1);
        (void)written;  // a full pipe or a gone client is fine here
    }
}

void Pm3Runner::request_stop() {
    // A flash cut short leaves the Proxmark without an OS: it always runs to the end.
    if (!running_ || pid_ <= 0 || flashing_) {
        return;
    }
    if (!stopping_) {
        stopping_ = true;
        stop_requested_ = std::chrono::steady_clock::now();
        stop_stage_ = 1;
        send_enter();
        return;
    }
    // Asked again while stopping: don't wait any longer.
    kill(pid_, SIGKILL);
    stop_stage_ = 3;
}

bool Pm3Runner::poll(std::string& chunk, int& exit_code) {
    if (!running_) {
        return false;
    }

    std::string raw;
    bool eof = false;
    const auto drain = [&]() {
        char buffer[4096];
        while (true) {
            const ssize_t n = read(fd_, buffer, sizeof(buffer));
            if (n > 0) {
                raw.append(buffer, static_cast<std::size_t>(n));
                continue;
            }
            if (n == 0) {
                eof = true;  // client closed its output
            }
            break;
        }
    };
    drain();

    if (stopping_) {
        const auto waited = std::chrono::steady_clock::now() - stop_requested_;
        if (stop_stage_ == 1 && waited > kInterruptAfter) {
            kill(pid_, SIGINT);
            stop_stage_ = 2;
        }
        else if (stop_stage_ == 2 && waited > kKillAfter) {
            kill(pid_, SIGKILL);
            stop_stage_ = 3;
        }
    }

    int status = 0;
    const pid_t result = waitpid(pid_, &status, WNOHANG);
    // If the status is lost (already reaped), finish only once all output has arrived.
    const bool finished = result == pid_ || (result < 0 && eof);
    if (finished) {
        drain();
        close(fd_);
        fd_ = -1;
        if (in_fd_ >= 0) {
            close(in_fd_);
            in_fd_ = -1;
        }
        pid_ = -1;
        running_ = false;
        // pid_ is reset above; result still holds the child's pid when the status is known.
        if (result > 0 && WIFEXITED(status)) {
            exit_code = WEXITSTATUS(status);
            if (exit_code == 127) {
                raw += "\n[!] Could not start the Proxmark3 client.\n";
            }
        }
        else if (result > 0 && WIFSIGNALED(status)) {
            exit_code = 128 + WTERMSIG(status);
            if (stop_stage_ >= 2) {
                raw += "\n[=] Stopped. If the Proxmark still looks busy, press its button.\n";
            }
            else {
                raw += "\n[!] Client stopped by signal " + std::to_string(WTERMSIG(status)) + ".\n";
            }
        }
        else {
            exit_code = -1;
        }
        if (stopping_ && stop_stage_ == 1) {
            raw += "\n[=] Stopped.\n";
        }
        stopping_ = false;
        stop_stage_ = 0;
        flashing_ = false;
    }

    clean_output(raw);
    if (finished) {
        flush_partial(raw);
    }
    chunk += raw;
    return finished;
}

void Pm3Runner::cancel() {
    if (pid_ > 0 && flashing_) {
        // Never interrupt a flash. Wait for it to finish, reading its output so the
        // client never blocks on a full pipe. If it takes far too long, leave it
        // running on its own (it ignores SIGPIPE, inherited from us) rather than kill it.
        for (int waited = 0; waited < kFlashWaitMs; waited += 100) {
            if (waitpid(pid_, nullptr, WNOHANG) != 0) {
                break;
            }
            char buffer[4096];
            while (fd_ >= 0 && read(fd_, buffer, sizeof(buffer)) > 0) {
            }
            usleep(100 * 1000);
        }
        pid_ = -1;
    }
    else if (pid_ > 0) {
        // Same order as request_stop(), but waiting here, briefly.
        const auto wait_for_exit = [this](int ms) {
            for (int waited = 0; waited < ms; waited += 50) {
                if (waitpid(pid_, nullptr, WNOHANG) != 0) {
                    return true;
                }
                usleep(50 * 1000);
            }
            return false;
        };
        send_enter();
        if (!wait_for_exit(1000)) {
            kill(pid_, SIGINT);
            if (!wait_for_exit(500)) {
                kill(pid_, SIGKILL);
                waitpid(pid_, nullptr, 0);
            }
        }
        pid_ = -1;
    }
    for (int* fd : {&fd_, &in_fd_}) {
        if (*fd >= 0) {
            close(*fd);
            *fd = -1;
        }
    }
    running_ = false;
    stopping_ = false;
    stop_stage_ = 0;
    flashing_ = false;
}

#endif

} // namespace platform
