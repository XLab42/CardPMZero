/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <vector>

namespace model {

// How the app finds a device of this profile.
enum class DeviceKind {
    Proxmark3,     // Proxmark3 USB CDC (Iceman firmware)
    Proxmark5Ble,  // PM5 with the BWM over BLE (bluetoothctl scan, client -p ble:<address>)
    Proxmark5Wifi, // PM5 on the CardputerZero's hotspot (client -p tcp:<address>:18888)
    Pn532,         // PN532 behind a USB-serial bridge or UART
    CardputerNfc,  // Cap CC1101 NFC / M5 NFC units
};

struct DeviceProfile {
    const char* name;       // shown in the list
    const char* short_name; // shown in the title bar
    const char* link;       // how it connects
    DeviceKind kind;
    bool available;         // usable in this version
};

// Order is the order shown on the device screen.
const std::vector<DeviceProfile>& device_profiles();

// What a preset runs: a client command, or one of the app's own setup steps (shown first,
// in colour, and run through the PM5 Wi-Fi helper script instead of the client).
enum class PresetAction {
    ClientCommand,
    Pm5WifiSetup,  // hotspot on + tell the PM5 (over the selected link) to join it
    HotspotOn,
    HotspotOff,
    WifiStatus,
};

struct Preset {
    // A constructor, not an aggregate: two-field lists stay valid without
    // -Wmissing-field-initializers noise.
    constexpr Preset(const char* label_text, const char* command_text,
                     PresetAction preset_action = PresetAction::ClientCommand)
        : label(label_text), command(command_text), action(preset_action) {}

    const char* label;
    const char* command;  // client command, or a short description for an app action
    PresetAction action;
};

// One-key Proxmark3 client commands (Iceman client syntax).
const std::vector<Preset>& proxmark_presets();

// The list for a device: app actions for that link first (PM5 BLE: Wi-Fi setup; PM5 Wi-Fi:
// hotspot on/off/status), then the client commands.
std::vector<Preset> presets_for(DeviceKind kind);

} // namespace model
