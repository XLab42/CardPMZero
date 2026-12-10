/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "base_screen.h"

#include <cstdint>
#include <string>
#include <vector>

namespace screen {

// App settings, opened from the last row of the device list.
// Add a new setting by appending to Item and filling in value_text()/activate().
class SettingsScreen final : public BaseScreen {
public:
    SettingsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    ~SettingsScreen() override;

protected:
    void build_content(lv_obj_t* content) override;

private:
    enum class Item {
        DarkMode,
        Pm3Client,
        Firmware,
        Credits,
        About,
    };

    struct Row {
        Item item;
        lv_obj_t* box{nullptr};
        lv_obj_t* name{nullptr};
        lv_obj_t* value{nullptr};
    };

    std::string value_text(Item item);
    void refresh();
    void move(int delta);
    void activate();
    bool handle_key(uint32_t key);

    static bool key_cb(uint32_t key, void* user_data);
    static void back_cb(lv_observer_t* observer, lv_subject_t* subject);

    std::vector<Row> rows_;
    std::size_t selected_ = 0;
    std::string client_path_;
    std::string firmware_version_;  // bundled firmware image, empty if none
    int32_t last_back_request_ = 0;
};

} // namespace screen
