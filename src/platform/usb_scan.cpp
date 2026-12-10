/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "usb_scan.h"

#include <algorithm>

#if !USE_DESKTOP
#include <filesystem>
#include <fstream>
#include <system_error>
#endif

namespace platform {
namespace {

#if !USE_DESKTOP
std::string read_line(const std::filesystem::path& path) {
    std::ifstream in(path);
    std::string line;
    std::getline(in, line);
    return line;
}

uint16_t read_hex(const std::filesystem::path& path) {
    const auto text = read_line(path);
    try {
        return static_cast<uint16_t>(std::stoul(text, nullptr, 16));
    } catch (...) {
        return 0;
    }
}
#endif

struct UsbId {
    uint16_t vid;
    uint16_t pid;
};

constexpr UsbId kSerialBridges[] = {
    {0x1a86, 0x7523},  // CH340
    {0x1a86, 0x55d4},  // CH9102
    {0x10c4, 0xea60},  // CP210x
    {0x0403, 0x6001},  // FT232R
    {0x0403, 0x6015},  // FT231X
    {0x067b, 0x2303},  // PL2303
};

} // namespace

UsbPortKind classify(const UsbSerialPort& port) {
    if (port.vid == 0x9ac4 && port.pid == 0x4b8f) {
        return UsbPortKind::Proxmark3;
    }
    if (port.vid == 0x2d2d && port.pid == 0x504d) {
        return UsbPortKind::Proxmark3Legacy;
    }
    for (const auto& id : kSerialBridges) {
        if (port.vid == id.vid && port.pid == id.pid) {
            return UsbPortKind::SerialBridge;
        }
    }
    return UsbPortKind::Other;
}

bool is_proxmark(UsbPortKind kind) {
    return kind == UsbPortKind::Proxmark3 || kind == UsbPortKind::Proxmark3Legacy;
}

std::vector<UsbSerialPort> scan_usb_serial_ports() {
    std::vector<UsbSerialPort> ports;

#if USE_DESKTOP
    ports.push_back({"/dev/ttyACM0", 0x9ac4, 0x4b8f, "proxmark3 (simulated)", "proxmark.org", "iceman"});
#else
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::directory_iterator it("/sys/class/tty", ec);
    const fs::directory_iterator end;
    for (; !ec && it != end; it.increment(ec)) {
        const auto name = it->path().filename().string();
        if (name.rfind("ttyACM", 0) != 0 && name.rfind("ttyUSB", 0) != 0) {
            continue;
        }

        std::error_code link_ec;
        auto dev = fs::canonical(it->path() / "device", link_ec);
        if (link_ec) {
            continue;
        }

        // ttyACM: device -> USB interface; ttyUSB: device -> port -> interface.
        // Walk up to the USB device directory that carries idVendor/idProduct.
        for (int depth = 0; depth < 4 && !dev.empty(); ++depth) {
            std::error_code exists_ec;
            if (fs::exists(dev / "idVendor", exists_ec)) {
                UsbSerialPort port;
                port.path = "/dev/" + name;
                port.vid = read_hex(dev / "idVendor");
                port.pid = read_hex(dev / "idProduct");
                port.product = read_line(dev / "product");
                port.manufacturer = read_line(dev / "manufacturer");
                port.serial = read_line(dev / "serial");
                ports.push_back(std::move(port));
                break;
            }
            dev = dev.parent_path();
        }
    }
#endif

    std::sort(ports.begin(), ports.end(), [](const UsbSerialPort& a, const UsbSerialPort& b) {
        return a.path < b.path;
    });
    return ports;
}

std::string usb_serial_of(const std::string& path) {
    for (const auto& port : scan_usb_serial_ports()) {
        if (port.path == path) {
            return port.serial;
        }
    }
    return {};
}

std::string find_proxmark_port(const std::string& preferred) {
    const auto ports = scan_usb_serial_ports();
    if (!preferred.empty()) {
        for (const auto& port : ports) {
            if (port.path == preferred && is_proxmark(classify(port))) {
                return preferred;
            }
        }
    }
    for (const auto& port : ports) {
        if (is_proxmark(classify(port))) {
            return port.path;
        }
    }
    return {};
}

} // namespace platform
