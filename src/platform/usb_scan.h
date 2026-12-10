/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace platform {

struct UsbSerialPort {
    std::string path;          // e.g. /dev/ttyACM0
    uint16_t vid = 0;
    uint16_t pid = 0;
    std::string product;
    std::string manufacturer;
    // Iceman firmware: "iceman" on a generic PM3 (Easy), "iceman__<id>" on devices with
    // external flash (RDV4, PM5).
    std::string serial;
};

enum class UsbPortKind {
    Other,
    Proxmark3,        // Iceman firmware / bootloader (9ac4:4b8f)
    Proxmark3Legacy,  // old official firmware (2d2d:504d)
    SerialBridge,     // CH340 / CP210x / FTDI / PL2303: maybe a PN532 board
};

UsbPortKind classify(const UsbSerialPort& port);

// True for a port that enumerates as a Proxmark (Iceman/bootloader or old official firmware).
bool is_proxmark(UsbPortKind kind);

// Lists USB CDC-ACM and USB-serial ports (/dev/ttyACM*, /dev/ttyUSB*) via sysfs.
// The desktop simulator returns one simulated Proxmark3.
std::vector<UsbSerialPort> scan_usb_serial_ports();

// USB serial number of the port at `path` (e.g. /dev/ttyACM0), or empty if not found.
std::string usb_serial_of(const std::string& path);

// Picks a port that enumerates as a Proxmark, for actions that must not touch another
// reader (the Proxmark console, My commands, firmware flashing). Returns `preferred` when
// it is itself a Proxmark, otherwise the first Proxmark on USB, otherwise an empty string.
std::string find_proxmark_port(const std::string& preferred = std::string());

} // namespace platform
