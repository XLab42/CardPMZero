/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

// Unit test for src/platform/pm5_wifi.cpp: the tcp: port helpers and reading the config the
// helper script writes (pm5_wifi.conf), run by CI (see tests/CMakeLists.txt).
#include "pm5_wifi.h"

#include "check.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

using namespace platform;

int main() {
    // Ports.
    CHECK(wifi_port("10.42.0.204") == "tcp:10.42.0.204:18888");
    CHECK(is_wifi_port("tcp:10.42.0.204:18888"));
    CHECK(!is_wifi_port("ble:A0:DD:6C:C7:33:26"));
    CHECK(!is_wifi_port("/dev/ttyACM0"));
    CHECK(!is_wifi_port(""));
    CHECK(wifi_port_address("tcp:10.42.0.204:18888") == "10.42.0.204");
    CHECK(wifi_port_address("tcp:10.42.0.7") == "10.42.0.7");
    CHECK(wifi_port_address("/dev/ttyACM0").empty());

    // Config, in a scratch XDG_CONFIG_HOME.
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "cardpmzero-test-pm5-wifi";
    fs::remove_all(dir);
    fs::create_directories(dir / "cardpmzero");
    setenv("XDG_CONFIG_HOME", dir.string().c_str(), 1);
    CHECK(pm5_wifi_config_path() == (dir / "cardpmzero" / "pm5_wifi.conf").string());

    Pm5WifiConfig config;
    CHECK(!load_pm5_wifi_config(config));  // no file yet
    CHECK(config.ssid.empty() && config.pm5_ip.empty());

    {
        // Hotspot made, PM5 not joined yet: not "set up".
        std::ofstream file(pm5_wifi_config_path());
        file << "ssid=CardPMZero-8C1A\npassword=abcDEF123\n";
    }
    CHECK(!load_pm5_wifi_config(config));
    CHECK(config.ssid == "CardPMZero-8C1A");

    {
        std::ofstream file(pm5_wifi_config_path());
        file << "ssid=CardPMZero-8C1A\r\npassword=abcDEF123\r\npm5_ip=10.42.0.204\r\n"
                "pm5_mac=A0:DD:6C:C7:33:24\r\nunknown=kept quiet\r\n";
    }
    CHECK(load_pm5_wifi_config(config));
    CHECK(config.pm5_ip == "10.42.0.204");
    CHECK(config.pm5_mac == "a0:dd:6c:c7:33:24");  // lower case, as /proc/net/arp prints it

    // Without a neighbour-table entry the saved address is used, and not marked seen.
    Pm5WifiConfig unknown;
    unknown.pm5_ip = "10.42.0.250";
    unknown.pm5_mac = "02:00:00:00:00:01";
    bool seen = true;
    CHECK(pm5_wifi_address(unknown, &seen) == "10.42.0.250");
    CHECK(!seen);

    fs::remove_all(dir);
    return test::report("pm5_wifi");
}
