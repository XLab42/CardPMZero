/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "base_screen.h"
#include "ble_scan.h"
#include "pm5_wifi.h"
#include "usb_scan.h"

#include <cstdint>
#include <string>
#include <vector>

namespace screen {

// First screen: every supported reader with a live "found / not found" status.
// USB is rescanned every 1.5 s, so plugging a Proxmark in updates the list. BLE (PM5) is
// scanned when the screen opens and on Rescan; the scan ends once a Proxmark is heard.
class DevicesScreen final : public BaseScreen {
public:
    DevicesScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    ~DevicesScreen() override;

protected:
    void build_content(lv_obj_t* content) override;

private:
    struct Row {
        lv_obj_t* box{nullptr};
        lv_obj_t* dot{nullptr};
        lv_obj_t* name{nullptr};
        lv_obj_t* link{nullptr};
        lv_obj_t* status{nullptr};
    };

    void rescan();
    // PM5 Wi-Fi: saved setup, hotspot state and whether the PM5 is on it (cheap reads).
    void refresh_wifi();
    void start_ble_scan();
    void refresh_rows();
    void move(int delta);
    void activate();
    void open_console();
    void open_my_commands();
    // Index of a row that drives the Proxmark3 client (USB, BLE or Wi-Fi) and has a port:
    // the `preferred` row if it qualifies, else the first one that is found, else
    // row_ports_.size() (none). Keeps the console and My commands off the PN532 and other
    // readers.
    std::size_t proxmark_row(std::size_t preferred) const;
    bool handle_key(uint32_t key);

    static bool key_cb(uint32_t key, void* user_data);
    static void timer_cb(lv_timer_t* timer);

    void highlight_selection();

    std::vector<Row> rows_;   // one per device profile
    Row settings_row_;        // last row, opens app settings
    std::vector<std::string> row_ports_;
    std::vector<bool> row_legacy_;
    std::vector<bool> row_found_;  // the device is there now (FOUND / USB SEEN)
    std::vector<platform::UsbSerialPort> ports_;
    platform::BleScanner ble_;
    platform::Pm5WifiConfig wifi_config_;
    bool wifi_configured_ = false;
    bool hotspot_on_ = false;
    bool wifi_seen_ = false;
    std::string wifi_ip_;
    unsigned tick_ = 0;
    std::size_t selected_ = 0;
    bool selection_initialized_ = false;
    lv_timer_t* timer_{nullptr};
};

} // namespace screen
