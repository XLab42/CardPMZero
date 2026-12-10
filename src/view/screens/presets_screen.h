/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "base_screen.h"
#include "catalog.h"
#include "pm3_runner.h"

#include <cstdint>
#include <string>
#include <vector>

namespace screen {

// One-key Proxmark3 commands for the selected device, with a scrollable
// output view. ESC closes the output, a second ESC goes back to the device list.
class PresetsScreen final : public BaseScreen {
public:
    PresetsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    ~PresetsScreen() override;

protected:
    void build_content(lv_obj_t* content) override;

private:
    void refresh_selection();
    void move(int delta);
    void run(std::size_t index);
    // An app action (PM5 Wi-Fi setup, hotspot on/off/status): runs the helper script.
    bool start_action(model::PresetAction action, std::string& error);
    void finish_action(int exit_code);
    void show_output(bool visible);
    void set_header(const std::string& text);
    void append_output(const std::string& chunk);
    void render_output();
    void update_output_hints();
    void poll();
    void go_back();
    bool handle_key(uint32_t key);

    static bool key_cb(uint32_t key, void* user_data);
    static void timer_cb(lv_timer_t* timer);
    static void back_cb(lv_observer_t* observer, lv_subject_t* subject);

    platform::Pm3Runner runner_;
    std::vector<model::Preset> presets_;  // for the selected device: app actions first
    model::PresetAction running_action_ = model::PresetAction::ClientCommand;
    std::vector<lv_obj_t*> rows_;
    std::size_t selected_ = 0;
    int last_run_ = -1;
    std::string running_command_;
    bool stop_requested_ = false;
    bool mismatch_hinted_ = false;  // client/firmware hint shown for this run

    lv_obj_t* output_panel_{nullptr};
    lv_obj_t* output_header_{nullptr};
    lv_obj_t* output_scroll_{nullptr};
    lv_obj_t* output_label_{nullptr};
    std::string output_text_;  // always the full client log
    bool output_visible_ = false;
    bool raw_view_ = false;    // false: clean summary (default), true: full log (key 7)

    lv_timer_t* timer_{nullptr};
    int32_t last_back_request_ = 0;
};

} // namespace screen
