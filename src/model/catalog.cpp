/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "catalog.h"

namespace model {

const std::vector<DeviceProfile>& device_profiles() {
    static const std::vector<DeviceProfile> profiles = {
        // Easy, RDV4 and the PM5 (Iceman firmware) share one USB interface (9ac4:4b8f)
        // and client, so all of them show up here. The model only matters for flashing
        // and is read from `hw version`. The link is in the name; the column shows the port.
        {"Proxmark 3/5 (USB)", "PM3/5", "", DeviceKind::Proxmark3, true},
        // The PM5 over its BWM (ESP32-C2, BLE only): found by name ("Proxmark5"),
        // opened with -p ble:<address>. The column shows the end of the address.
        {"Proxmark 5 (BLE)", "PM5", "", DeviceKind::Proxmark5Ble, true},
        // The PM5 on the CardputerZero's own hotspot (set up once from the BLE row's
        // presets). Far faster and steadier than BLE; the column shows its address.
        {"Proxmark 5 (Wi-Fi)", "PM5", "Wi-Fi", DeviceKind::Proxmark5Wifi, true},
        // Simple read / write / copy via the libnfc tools. Not "available" (we can't tell a
        // PN532 from any USB-serial bridge until libnfc probes it), but the row opens when a
        // bridge is seen: NOT FOUND until then, USB SEEN once a bridge is plugged in.
        {"PN532", "PN532", "USB-C", DeviceKind::Pn532, false},
        {"Cardputer NFC", "CP0 NFC", "Cap / Grove", DeviceKind::CardputerNfc, false},
    };
    return profiles;
}

const std::vector<Preset>& proxmark_presets() {
    static const std::vector<Preset> presets = {
        {"Device info", "hw version"},
        {"Device status", "hw status"},
        {"Antenna tune", "hw tune"},
        {"Auto identify", "auto"},
        {"LF search", "lf search"},
        {"HF search", "hf search"},
        {"HF 14a info", "hf 14a info"},
        {"EM410x read", "lf em 410x reader"},
        {"HID Prox read", "lf hid reader"},
        {"MIFARE Classic info", "hf mf info"},
        {"MIFARE Classic autopwn (keys + dump)", "hf mf autopwn"},
        {"MIFARE Ultralight info", "hf mfu info"},
        {"iCLASS read", "hf iclass reader"},
    };
    return presets;
}

std::vector<Preset> presets_for(DeviceKind kind) {
    std::vector<Preset> list;
    if (kind == DeviceKind::Proxmark5Ble) {
        list.push_back({"Set up & connect Wi-Fi", "hotspot + PM5 joins", PresetAction::Pm5WifiSetup});
    }
    else if (kind == DeviceKind::Proxmark5Wifi) {
        list.push_back({"Hotspot on", "PM5 rejoins by itself", PresetAction::HotspotOn});
        list.push_back({"Hotspot off", "home Wi-Fi back", PresetAction::HotspotOff});
        list.push_back({"Wi-Fi status", "hotspot + PM5", PresetAction::WifiStatus});
    }
    const auto& commands = proxmark_presets();
    list.insert(list.end(), commands.begin(), commands.end());
    return list;
}

} // namespace model
