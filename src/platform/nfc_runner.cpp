/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "nfc_runner.h"

#include "pm3_runner.h"  // dumps_dir(): libnfc dumps land with the Proxmark ones
#include "terminal_text.h"

#include <cstdlib>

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

constexpr auto kKillAfter = std::chrono::seconds(3);

} // namespace

Pn532Runner::~Pn532Runner() {
    cancel();
}

std::string Pn532Runner::connstring(const std::string& port) {
    return "pn532_uart:" + port;
}

std::string Pn532Runner::find_tool(const std::string& name, std::string* searched) {
    std::vector<std::string> dirs = {"/usr/bin", "/usr/local/bin", "/bin"};
    if (const char* path = std::getenv("PATH")) {
        std::string p(path);
        std::size_t start = 0;
        while (start <= p.size()) {
            const auto colon = p.find(':', start);
            const auto end = colon == std::string::npos ? p.size() : colon;
            if (end > start) {
                dirs.push_back(p.substr(start, end - start));
            }
            if (colon == std::string::npos) {
                break;
            }
            start = colon + 1;
        }
    }
    if (searched) {
        searched->clear();
    }
#if USE_DESKTOP
    (void)dirs;
    return name + " (simulated)";
#else
    for (const auto& dir : dirs) {
        const std::string candidate = dir + "/" + name;
        if (searched) {
            *searched += "  " + candidate + "\n";
        }
        if (access(candidate.c_str(), X_OK) == 0) {
            return candidate;
        }
    }
    return {};
#endif
}

bool Pn532Runner::running() const {
    return running_;
}

const std::string& Pn532Runner::partial_line() const {
    return partial_;
}

bool Pn532Runner::stopping() const {
    return running_ && stopping_;
}

int Pn532Runner::elapsed_seconds() const {
    if (!running_) {
        return 0;
    }
    return static_cast<int>(std::chrono::duration_cast<std::chrono::seconds>(
                                std::chrono::steady_clock::now() - started_)
                                .count());
}

void Pn532Runner::clean_output(std::string& text) {
    clean_terminal_chunk(text, partial_, cr_pending_);
}

#if USE_DESKTOP

bool Pn532Runner::start(const std::string& port, const std::string& tool,
                        const std::vector<std::string>& args, std::string&, const std::string&) {
    started_ = std::chrono::steady_clock::now();
    running_ = true;
    stopping_ = false;
    partial_.clear();
    cr_pending_ = false;
    mock_output_ = "NFC reader: pn532_uart:" + port + " opened\n";
    if (tool.find("nfc-list") != std::string::npos) {
        mock_output_ +=
            "1 ISO14443A passive target(s) found:\n"
            "ISO/IEC 14443A (106 kbps) target:\n"
            "    ATQA (SENS_RES): 00  04\n"
            "       UID (NFCID1): de ad be ef\n"
            "      SAK (SEL_RES): 08\n";
    }
    else if (!args.empty() && (args[0] == "r" || args[0] == "R")) {
        mock_output_ += "Reading out 64 blocks |";
        mock_output_ += std::string(64, '.') + "|\nDone, 64 of 64 blocks read.\n";
    }
    else {
        mock_output_ += "Writing 64 blocks |";
        mock_output_ += std::string(64, '.') + "|\nDone, 64 of 64 blocks written.\n";
    }
    return true;
}

bool Pn532Runner::poll(std::string& chunk, int& exit_code) {
    if (!running_) {
        return false;
    }
    chunk += stopping_ ? "\n[=] Stopped.\n" : mock_output_;
    mock_output_.clear();
    running_ = false;
    stopping_ = false;
    exit_code = 0;
    return true;
}

void Pn532Runner::request_stop() {
    if (running_) {
        stopping_ = true;
    }
}

void Pn532Runner::cancel() {
    running_ = false;
    stopping_ = false;
    mock_output_.clear();
}

#else

bool Pn532Runner::start(const std::string& port, const std::string& tool,
                        const std::vector<std::string>& args, std::string& error,
                        const std::string& stdin_text) {
    std::string searched;
    const std::string tool_path = find_tool(tool, &searched);
    if (tool_path.empty()) {
        error = tool + " not found. Install the libnfc tools:\n"
                "  sudo apt install libnfc-bin libnfc-examples\nLooked in:\n" + searched;
        return false;
    }
    return spawn(tool_path, connstring(port), args, stdin_text, error);
}

bool Pn532Runner::spawn(const std::string& tool_path, const std::string& conn,
                        const std::vector<std::string>& args, const std::string& stdin_text,
                        std::string& error) {
    cancel();

    signal(SIGCHLD, SIG_DFL);
    signal(SIGPIPE, SIG_IGN);

    const std::string work_dir = Pm3Runner::dumps_dir();
    make_dirs(work_dir);

    std::vector<std::string> argv_store{tool_path};
    argv_store.insert(argv_store.end(), args.begin(), args.end());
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
    int in_fds[2] = {-1, -1};
    if (!stdin_text.empty() && pipe2(in_fds, O_CLOEXEC) != 0) {
        error = std::string("pipe failed: ") + std::strerror(errno);
        close(out_fds[0]);
        close(out_fds[1]);
        return false;
    }

    const pid_t pid = fork();
    if (pid < 0) {
        error = std::string("fork failed: ") + std::strerror(errno);
        for (const int fd : {out_fds[0], out_fds[1], in_fds[0], in_fds[1]}) {
            if (fd >= 0) {
                close(fd);
            }
        }
        return false;
    }

    if (pid == 0) {
        // Child: stdout+stderr into the pipe, stdin = the given answers (else /dev/null),
        // own process group.
        dup2(out_fds[1], STDOUT_FILENO);
        dup2(out_fds[1], STDERR_FILENO);
        if (in_fds[0] >= 0) {
            dup2(in_fds[0], STDIN_FILENO);
        }
        else {
            const int null_fd = open("/dev/null", O_RDONLY);
            if (null_fd >= 0) {
                dup2(null_fd, STDIN_FILENO);
            }
        }
        setpgid(0, 0);
        if (chdir(work_dir.c_str()) != 0) {
            // Still run; files then land in the launcher's directory.
        }
        setenv("LIBNFC_DEFAULT_DEVICE", conn.c_str(), 1);
        setenv("TERM", "dumb", 1);
        execv(tool_path.c_str(), argv.data());
        _exit(127);
    }

    close(out_fds[1]);
    if (in_fds[0] >= 0) {
        close(in_fds[0]);
        // A few bytes fit the pipe buffer, so this never blocks; closing gives the tool EOF.
        // (SIGPIPE is ignored: a tool that already exited only makes write() fail.)
        const ssize_t written = write(in_fds[1], stdin_text.data(), stdin_text.size());
        (void)written;
        close(in_fds[1]);
    }
    fd_ = out_fds[0];
    fcntl(fd_, F_SETFL, fcntl(fd_, F_GETFL) | O_NONBLOCK);
    pid_ = pid;
    stop_stage_ = 0;
    partial_.clear();
    cr_pending_ = false;
    stopping_ = false;
    running_ = true;
    started_ = std::chrono::steady_clock::now();
    return true;
}

void Pn532Runner::request_stop() {
    if (!running_ || pid_ <= 0) {
        return;
    }
    if (!stopping_) {
        stopping_ = true;
        stop_requested_ = std::chrono::steady_clock::now();
        stop_stage_ = 1;
        kill(-pid_, SIGINT);
        return;
    }
    kill(-pid_, SIGKILL);
    stop_stage_ = 2;
}

bool Pn532Runner::poll(std::string& chunk, int& exit_code) {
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
                eof = true;
            }
            break;
        }
    };
    drain();

    if (stopping_ && stop_stage_ == 1 &&
        std::chrono::steady_clock::now() - stop_requested_ > kKillAfter) {
        kill(-pid_, SIGKILL);
        stop_stage_ = 2;
    }

    int status = 0;
    const pid_t result = waitpid(pid_, &status, WNOHANG);
    const bool finished = result == pid_ || (result < 0 && eof);
    if (finished) {
        drain();
        close(fd_);
        fd_ = -1;
        pid_ = -1;
        running_ = false;
        if (result > 0 && WIFEXITED(status)) {
            exit_code = WEXITSTATUS(status);
            if (exit_code == 127) {
                raw += "\n[!] Could not start the libnfc tool.\n";
            }
        }
        else if (result > 0 && WIFSIGNALED(status)) {
            exit_code = 128 + WTERMSIG(status);
        }
        else {
            exit_code = eof ? 0 : -1;
        }
        clean_output(raw);
        if (!partial_.empty()) {
            raw += partial_;
            raw += '\n';
            partial_.clear();
        }
        cr_pending_ = false;
        chunk += raw;
        stopping_ = false;
        return true;
    }

    clean_output(raw);
    chunk += raw;
    return false;
}

void Pn532Runner::cancel() {
    if (!running_ || pid_ <= 0) {
        if (fd_ >= 0) {
            close(fd_);
            fd_ = -1;
        }
        running_ = false;
        stopping_ = false;
        return;
    }
    kill(-pid_, SIGINT);
    for (int i = 0; i < 20; ++i) {  // up to ~1 s
        int status = 0;
        const pid_t r = waitpid(pid_, &status, WNOHANG);
        if (r == pid_ || (r < 0 && errno != EINTR)) {
            break;
        }
        if (i == 19) {
            kill(-pid_, SIGKILL);
            waitpid(pid_, &status, 0);
            break;
        }
        usleep(50 * 1000);
    }
    if (fd_ >= 0) {
        close(fd_);
        fd_ = -1;
    }
    pid_ = -1;
    running_ = false;
    stopping_ = false;
}

#endif

} // namespace platform
