/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "base_screen.h"
#include "my_commands.h"
#include "pm3_runner.h"

#include <cstdint>
#include <string>
#include <vector>

namespace screen {

// The operator's saved commands (key 6). Enter runs one; the last row opens
// Manage, where keys 5/6 reorder, 7 deletes (press twice) and 8 adds a command.
class MyCommandsScreen final : public BaseScreen {
public:
    MyCommandsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    ~MyCommandsScreen() override;

protected:
    void build_content(lv_obj_t* content) override;

private:
    void rebuild_rows();
    void refresh_selection();
    void update_chrome();
    void move_selection(int delta);
    void activate();
    void run(std::size_t index);
    void reorder(int delta);
    void delete_selected();
    void start_entry();
    void finish_entry(bool save);
    void refresh_entry();
    void persist();
    void show_output(bool visible);
    void append_output(const std::string& chunk);
    void set_header(const std::string& text);
    void poll();
    void go_back();
    bool handle_key(uint32_t key);

    std::size_t row_count() const;  // commands + the Manage / Add row
    bool on_command_row() const;

    static bool key_cb(uint32_t key, void* user_data);
    static void timer_cb(lv_timer_t* timer);
    static void back_cb(lv_observer_t* observer, lv_subject_t* subject);

    model::MyCommands commands_;
    platform::Pm3Runner runner_;

    lv_obj_t* list_{nullptr};
    std::vector<lv_obj_t*> rows_;
    lv_obj_t* empty_hint_{nullptr};
    std::size_t selected_ = 0;
    bool managing_ = false;
    int pending_delete_ = -1;

    lv_obj_t* entry_panel_{nullptr};
    lv_obj_t* entry_label_{nullptr};
    std::string entry_text_;
    bool entering_ = false;

    lv_obj_t* output_panel_{nullptr};
    lv_obj_t* output_header_{nullptr};
    lv_obj_t* output_scroll_{nullptr};
    lv_obj_t* output_label_{nullptr};
    std::string output_text_;
    std::string running_command_;
    int last_run_ = -1;
    bool stop_requested_ = false;
    bool mismatch_hinted_ = false;  // client/firmware hint shown for this run
    bool output_visible_ = false;

    const lv_font_t* row_font_{nullptr};
    const lv_font_t* mono_font_{nullptr};
    lv_timer_t* timer_{nullptr};
    int32_t last_back_request_ = 0;
};

} // namespace screen
