/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "ble_scan.h"

#include "pm5_wifi.h"

#include <algorithm>
#include <cctype>

#if !USE_DESKTOP
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace platform {
namespace {

constexpr const char* kBlePrefix = "ble:";
// Seen in practice: the PM5 shows up about 0.5 s into a scan.
constexpr auto kScanLimit = std::chrono::seconds(BleScanner::kScanSeconds + 3);

// "AA:BB:CC:DD:EE:FF"
bool is_address(const std::string& text) {
    if (text.size() != 17) {
        return false;
    }
    for (std::size_t i = 0; i < text.size(); ++i) {
        const bool colon_slot = i % 3 == 2;
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (colon_slot ? c != ':' : !std::isxdigit(c)) {
            return false;
        }
    }
    return true;
}

// Removes ANSI color codes (bluetoothctl colors its output even into a pipe) and CR.
std::string strip_ansi(const std::string& line) {
    std::string out;
    out.reserve(line.size());
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (c == '\x1b' && i + 1 < line.size() && line[i + 1] == '[') {
            i += 2;
            while (i < line.size() && !std::isalpha(static_cast<unsigned char>(line[i]))) {
                ++i;
            }
            continue;
        }
        if (c == '\r') {
            continue;
        }
        out.push_back(c);
    }
    return out;
}

std::string after_prefix(const std::string& text, const char* prefix) {
    const std::string p(prefix);
    return text.compare(0, p.size(), p) == 0 ? text.substr(p.size()) : std::string();
}

} // namespace

bool is_ble_port(const std::string& port) {
    return port.compare(0, 4, kBlePrefix) == 0;
}

std::string ble_port(const std::string& address) {
    return kBlePrefix + address;
}

std::string port_label(const std::string& port) {
    if (is_ble_port(port)) {
        const std::string address = port.substr(4);
        return "BLE " + (address.size() > 8 ? address.substr(address.size() - 8) : address);
    }
    if (is_wifi_port(port)) {
        return "Wi-Fi " + wifi_port_address(port);
    }
    const auto slash = port.find_last_of('/');
    return slash == std::string::npos ? port : port.substr(slash + 1);
}

bool is_proxmark_name(const std::string& name) {
    std::string lower(name);
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower.find("proxmark") != std::string::npos;
}

bool BleScanParser::feed(const std::string& raw) {
    const std::string line = strip_ansi(raw);
    if (line.find("Discovery started") != std::string::npos) {
        discovery_started_ = true;
        return false;
    }

    const auto device_at = line.find("Device ");
    if (device_at == std::string::npos) {
        return false;
    }
    const std::string tag = line.substr(0, device_at);
    const bool is_new = tag.find("[NEW]") != std::string::npos;
    const bool is_chg = tag.find("[CHG]") != std::string::npos;
    const bool is_del = tag.find("[DEL]") != std::string::npos;
    // Untagged lines only count as "known device" when they start the line.
    if (!is_new && !is_chg && !is_del && device_at != 0) {
        return false;
    }

    const std::size_t address_at = device_at + 7;
    if (line.size() < address_at + 17) {
        return false;
    }
    const std::string address = line.substr(address_at, 17);
    if (!is_address(address)) {
        return false;
    }
    std::string rest = line.size() > address_at + 18 ? line.substr(address_at + 18) : "";

    if (is_del) {
        heard_.erase(address);
        found_.erase(std::remove_if(found_.begin(), found_.end(),
                                    [&](const BleDevice& d) { return d.address == address; }),
                     found_.end());
        return false;
    }

    if (is_chg) {
        std::string name = after_prefix(rest, "Name: ");
        if (name.empty()) {
            name = after_prefix(rest, "Alias: ");
        }
        if (!name.empty()) {
            names_[address] = name;
        }
    }
    else if (!rest.empty()) {
        names_[address] = rest;  // "[NEW] Device <addr> <name>" or a known device
    }

    if (is_new || is_chg) {
        heard_.insert(address);
    }

    const auto name_it = names_.find(address);
    if (!heard_.count(address) || name_it == names_.end() || !is_proxmark_name(name_it->second)) {
        return false;
    }
    for (auto& device : found_) {
        if (device.address == address) {
            device.name = name_it->second;
            return false;
        }
    }
    found_.push_back({address, name_it->second});
    return true;
}

void BleScanParser::clear() {
    names_.clear();
    heard_.clear();
    found_.clear();
    discovery_started_ = false;
}

BleScanner::~BleScanner() {
    stop();
}

void BleScanner::feed_output(const char* data, std::size_t size) {
    partial_.append(data, size);
    std::size_t newline;
    while ((newline = partial_.find('\n')) != std::string::npos) {
        parser_.feed(partial_.substr(0, newline));
        partial_.erase(0, newline + 1);
    }
}

#if USE_DESKTOP

bool BleScanner::start(std::string&) {
    parser_.clear();
    partial_.clear();
    finished_ = false;
    started_ = std::chrono::steady_clock::now();
    mock_running_ = true;
    return true;
}

void BleScanner::poll() {
    if (mock_running_ && std::chrono::steady_clock::now() - started_ > std::chrono::seconds(1)) {
        parser_.feed("Discovery started");
        parser_.feed("[NEW] Device A0:DD:6C:C7:33:26 Proxmark5");
        mock_running_ = false;
        finished_ = true;
    }
}

void BleScanner::stop() {
    if (mock_running_) {
        mock_running_ = false;
        finished_ = true;
    }
}

bool BleScanner::running() const {
    return mock_running_;
}

void BleScanner::reap() {}

#else

bool BleScanner::start(std::string& error) {
    stop();
    parser_.clear();
    partial_.clear();
    finished_ = false;

    // Same reasons as Pm3Runner: keep exit codes, survive writes to a closed pipe.
    signal(SIGCHLD, SIG_DFL);
    signal(SIGPIPE, SIG_IGN);

    int fds[2];
    if (pipe2(fds, O_CLOEXEC) != 0) {
        error = std::string("pipe failed: ") + std::strerror(errno);
        return false;
    }
    const pid_t pid = fork();
    if (pid < 0) {
        error = std::string("fork failed: ") + std::strerror(errno);
        close(fds[0]);
        close(fds[1]);
        return false;
    }
    if (pid == 0) {
        // Child: own process group (stop() signals the group), output into the pipe.
        setpgid(0, 0);
        const int null_fd = open("/dev/null", O_RDONLY);
        if (null_fd >= 0) {
            dup2(null_fd, STDIN_FILENO);
        }
        dup2(fds[1], STDOUT_FILENO);
        dup2(fds[1], STDERR_FILENO);
        // Known devices first (for names a scan only reports as [CHG]), then the scan.
        execl("/bin/sh", "sh", "-c",
              "bluetoothctl devices; exec bluetoothctl --timeout 10 scan le", nullptr);
        _exit(127);
    }

    close(fds[1]);
    fcntl(fds[0], F_SETFL, fcntl(fds[0], F_GETFL) | O_NONBLOCK);
    fd_ = fds[0];
    pid_ = pid;
    started_ = std::chrono::steady_clock::now();
    return true;
}

void BleScanner::poll() {
    if (pid_ <= 0) {
        return;
    }
    char buffer[2048];
    bool eof = false;
    for (;;) {
        const ssize_t n = read(fd_, buffer, sizeof(buffer));
        if (n > 0) {
            feed_output(buffer, static_cast<std::size_t>(n));
            continue;
        }
        if (n == 0) {
            eof = true;
        }
        else if (errno == EINTR) {
            continue;
        }
        break;  // EAGAIN: nothing more for now
    }

    // Done as soon as a Proxmark is heard, when bluetoothctl ends, or at the time limit.
    if (!parser_.found().empty() || eof ||
        std::chrono::steady_clock::now() - started_ > kScanLimit) {
        stop();
    }
}

void BleScanner::stop() {
    if (pid_ <= 0) {
        return;
    }
    // SIGTERM ends bluetoothctl cleanly: BlueZ stops discovery for it.
    killpg(pid_, SIGTERM);
    reap();
    finished_ = true;
}

void BleScanner::reap() {
    int status = 0;
    for (int i = 0; i < 20; ++i) {  // up to 1 s
        const pid_t r = waitpid(pid_, &status, WNOHANG);
        if (r == pid_ || (r < 0 && errno != EINTR)) {
            break;
        }
        if (i == 19) {
            killpg(pid_, SIGKILL);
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
}

bool BleScanner::running() const {
    return pid_ > 0;
}

#endif

} // namespace platform
