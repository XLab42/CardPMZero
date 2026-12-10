/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <chrono>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <sys/types.h>

namespace platform {

struct BleDevice {
    std::string address;  // AA:BB:CC:DD:EE:FF
    std::string name;     // advertised name, e.g. "Proxmark5"
};

// A PM5 with the BWM (battery / wireless module) talks BLE; the Proxmark client opens it
// with -p ble:<address>. Ports of the form "ble:<address>" are passed through as they are.
bool is_ble_port(const std::string& port);
std::string ble_port(const std::string& address);
// Short form for titles: "ttyACM0" for /dev/ttyACM0, "BLE C7:33:26" for a BLE port.
std::string port_label(const std::string& port);
// The BWM advertises as "Proxmark5" by default (hw bwm name can change it).
bool is_proxmark_name(const std::string& name);

// Reads bluetoothctl output and keeps the Proxmarks heard in this scan:
//   "Device <addr> <name>"           known device (bluetoothctl devices), not heard yet
//   "[NEW] Device <addr> <name>"     heard
//   "[CHG] Device <addr> RSSI: ..."  heard again; "Name: x" / "Alias: x" updates the name
//   "[DEL] Device <addr> ..."        gone
// Pure text parsing, no I/O.
class BleScanParser {
public:
    // Returns true when this line made a new Proxmark appear in found().
    bool feed(const std::string& line);
    void clear();

    const std::vector<BleDevice>& found() const { return found_; }
    // bluetoothctl said "Discovery started": the adapter is there and powered.
    bool discovery_started() const { return discovery_started_; }

private:
    std::map<std::string, std::string> names_;  // address -> last name heard
    std::set<std::string> heard_;
    std::vector<BleDevice> found_;
    bool discovery_started_ = false;
};

// Looks for a Proxmark over BLE with bluetoothctl (BlueZ over D-Bus: no root needed; the
// client's own "ble:<name>" lookup needs raw HCI, so it is not used). Stops as soon as
// one is heard, or after kScanSeconds. The desktop simulator finds one after a second.
class BleScanner {
public:
    static constexpr int kScanSeconds = 10;

    BleScanner() = default;
    ~BleScanner();
    BleScanner(const BleScanner&) = delete;
    BleScanner& operator=(const BleScanner&) = delete;

    bool start(std::string& error);
    void poll();  // call from a UI timer; reads output, ends the scan when done
    void stop();

    bool running() const;
    bool finished() const { return finished_; }  // a scan has ended (found or not)
    // Bluetooth looked usable in the last scan (no "no adapter" / "powered off" failure).
    bool bluetooth_ok() const { return parser_.discovery_started(); }
    const std::vector<BleDevice>& found() const { return parser_.found(); }

private:
    void feed_output(const char* data, std::size_t size);
    void reap();

    BleScanParser parser_;
    std::string partial_;
    std::chrono::steady_clock::time_point started_{};
    bool finished_ = false;
    int fd_ = -1;
    pid_t pid_ = -1;
    bool mock_running_ = false;  // desktop simulator only (same layout in every build)
};

} // namespace platform
