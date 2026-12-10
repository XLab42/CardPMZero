/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <string>

namespace platform {

// Proxmark 5 over Wi-Fi: the CardputerZero runs a hotspot ("cardpmzero-hotspot", made by
// scripts/pm5-wifi.sh) and the PM5's BWM joins it; the client then connects with
// -p tcp:<PM5 address>:18888. The helper script does every system change; this side only
// reads state, so it is cheap enough for the device list's 1.5 s rescan.

// What the helper saved in ~/.config/cardpmzero/pm5_wifi.conf (empty fields if not yet).
// The password is never read here.
struct Pm5WifiConfig {
    std::string ssid;
    std::string pm5_ip;   // address the PM5 had when it last joined
    std::string pm5_mac;  // its Wi-Fi MAC, to find it again if the address changes
};

std::string pm5_wifi_config_path();
// False when the file is missing or holds no PM5 yet.
bool load_pm5_wifi_config(Pm5WifiConfig& config);

// The helper script (setup / up / down / status), or empty if not installed.
std::string pm5_wifi_helper();

// True while wlan0 carries the hotspot's address (10.42.x.1, NetworkManager's shared mode).
bool hotspot_active();

// The PM5's current address: the one its MAC has in the kernel's neighbour table, else
// the saved one. `seen` is set when the neighbour table knows it (it answered recently).
std::string pm5_wifi_address(const Pm5WifiConfig& config, bool* seen = nullptr);

// Sends one tiny UDP datagram (discard port) so the kernel resolves the PM5's MAC; the
// next pm5_wifi_address() then sees whether it is there. Never touches its TCP server.
void nudge_pm5(const std::string& ip);

// "tcp:<ip>:18888", and the test for it.
std::string wifi_port(const std::string& ip);
bool is_wifi_port(const std::string& port);
// "10.42.0.204" for a Wi-Fi port, empty otherwise.
std::string wifi_port_address(const std::string& port);

} // namespace platform
