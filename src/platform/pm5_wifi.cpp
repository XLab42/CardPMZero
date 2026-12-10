/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "pm5_wifi.h"

#include <cstdlib>
#include <fstream>
#include <sstream>

#if !USE_DESKTOP
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace platform {
namespace {

constexpr const char* kWifiPrefix = "tcp:";
constexpr const char* kPm5TcpPort = "18888";
constexpr const char* kHotspotIface = "wlan0";

std::string config_dir() {
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME")) {
        if (xdg[0] != '\0') {
            return std::string(xdg) + "/cardpmzero";
        }
    }
    const char* home = std::getenv("HOME");
    return std::string(home && home[0] != '\0' ? home : "/tmp") + "/.config/cardpmzero";
}

std::string lower(std::string text) {
    for (auto& c : text) {
        if (c >= 'A' && c <= 'F') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return text;
}

} // namespace

std::string pm5_wifi_config_path() {
    return config_dir() + "/pm5_wifi.conf";
}

bool load_pm5_wifi_config(Pm5WifiConfig& config) {
    config = {};
    std::ifstream file(pm5_wifi_config_path());
    std::string line;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const auto eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = line.substr(0, eq);
        const std::string value = line.substr(eq + 1);
        if (key == "ssid") {
            config.ssid = value;
        }
        else if (key == "pm5_ip") {
            config.pm5_ip = value;
        }
        else if (key == "pm5_mac") {
            config.pm5_mac = lower(value);
        }
    }
    return !config.pm5_ip.empty();
}

std::string pm5_wifi_helper() {
    if (const char* env = std::getenv("CARDPMZERO_PM5_WIFI")) {
        if (env[0] != '\0') {
            return env;
        }
    }
#if USE_DESKTOP
    return "pm5-wifi.sh (simulated)";
#else
    const std::string bundled = "/usr/share/cardpmzero/scripts/pm5-wifi.sh";
    return access(bundled.c_str(), X_OK) == 0 ? bundled : std::string();
#endif
}

bool hotspot_active() {
#if USE_DESKTOP
    return false;
#else
    ifaddrs* list = nullptr;
    if (getifaddrs(&list) != 0) {
        return false;
    }
    bool active = false;
    for (ifaddrs* entry = list; entry; entry = entry->ifa_next) {
        if (!entry->ifa_addr || entry->ifa_addr->sa_family != AF_INET ||
            std::string(entry->ifa_name) != kHotspotIface) {
            continue;
        }
        char text[INET_ADDRSTRLEN] = {};
        const auto* addr = reinterpret_cast<const sockaddr_in*>(entry->ifa_addr);
        inet_ntop(AF_INET, &addr->sin_addr, text, sizeof(text));
        const std::string ip = text;
        // NetworkManager's shared mode: 10.42.<n>.1/24.
        if (ip.compare(0, 6, "10.42.") == 0 && ip.size() > 2 &&
            ip.compare(ip.size() - 2, 2, ".1") == 0) {
            active = true;
            break;
        }
    }
    freeifaddrs(list);
    return active;
#endif
}

std::string pm5_wifi_address(const Pm5WifiConfig& config, bool* seen) {
    if (seen) {
        *seen = false;
    }
    // /proc/net/arp: IP address, HW type, Flags, HW address, Mask, Device. Flags 0x2 = complete.
    std::ifstream arp("/proc/net/arp");
    std::string line;
    std::getline(arp, line);  // header
    std::string by_mac;
    bool saved_seen = false;
    while (std::getline(arp, line)) {
        std::istringstream fields(line);
        std::string ip, type, flags, mac, mask, device;
        if (!(fields >> ip >> type >> flags >> mac >> mask >> device) || device != kHotspotIface ||
            flags == "0x0") {
            continue;
        }
        if (!config.pm5_mac.empty() && lower(mac) == config.pm5_mac) {
            by_mac = ip;
        }
        if (ip == config.pm5_ip) {
            saved_seen = true;
        }
    }
    if (!by_mac.empty()) {
        if (seen) {
            *seen = true;
        }
        return by_mac;
    }
    if (seen) {
        *seen = saved_seen;
    }
    return config.pm5_ip;
}

void nudge_pm5(const std::string& ip) {
#if !USE_DESKTOP
    if (ip.empty()) {
        return;
    }
    sockaddr_in target{};
    target.sin_family = AF_INET;
    target.sin_port = htons(9);  // discard
    if (inet_pton(AF_INET, ip.c_str(), &target.sin_addr) != 1) {
        return;
    }
    const int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0) {
        return;
    }
    const char byte = 0;
    const ssize_t sent =
        sendto(fd, &byte, 1, 0, reinterpret_cast<const sockaddr*>(&target), sizeof(target));
    (void)sent;  // unreachable is fine: the neighbour table then shows it is not there
    close(fd);
#else
    (void)ip;
#endif
}

std::string wifi_port(const std::string& ip) {
    return std::string(kWifiPrefix) + ip + ":" + kPm5TcpPort;
}

bool is_wifi_port(const std::string& port) {
    return port.compare(0, 4, kWifiPrefix) == 0;
}

std::string wifi_port_address(const std::string& port) {
    if (!is_wifi_port(port)) {
        return {};
    }
    std::string rest = port.substr(4);
    const auto colon = rest.find(':');
    return colon == std::string::npos ? rest : rest.substr(0, colon);
}

} // namespace platform
