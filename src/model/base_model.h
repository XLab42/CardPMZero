/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

namespace model {

enum class AppPage {
    Devices = 0,  // pick the reader hardware
    Presets = 1,  // one-key commands for the selected device
    Settings = 2, // app settings, opened from the bottom of the device list
    Console = 3,  // type your own Proxmark3 commands
    MyCommands = 4, // the operator's saved commands, with Manage
    Flash = 5,      // flash the Proxmark3 firmware, opened from Settings
    Pn532 = 6,      // simple PN532 NFC read / write / copy, opened from the device list
};

class BaseModel {
public:
    const char* app_title() const;

    bool dark_mode() const;
    void set_dark_mode(bool enabled);
    void toggle_dark_mode();

    AppPage current_page() const;
    void set_current_page(AppPage page);

private:
    bool dark_mode_ = true;
    AppPage current_page_ = AppPage::Devices;
};

} // namespace model
