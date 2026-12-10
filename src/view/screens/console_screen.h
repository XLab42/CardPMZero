/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "base_screen.h"
#include "pm3_runner.h"

#include <cstdint>
#include <string>
#include <vector>

namespace screen {

// Proxmark3 console: type any client command, Enter runs it on the selected
// device and the output scrolls above the prompt.
// Each command runs `proxmark3 -p <port> -f -c "<command>"` (one connection per command).
class ConsoleScreen final : public BaseScreen {
public:
    ConsoleScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    ~ConsoleScreen() override;

protected:
    void build_content(lv_obj_t* content) override;

private:
    void submit();
    void append_output(const std::string& text);
    void clear_output();
    void refresh_prompt();
    void recall_history(int delta);
    void poll();
    void go_back();
    bool handle_key(uint32_t key);

    static bool key_cb(uint32_t key, void* user_data);
    static void timer_cb(lv_timer_t* timer);
    static void back_cb(lv_observer_t* observer, lv_subject_t* subject);

    platform::Pm3Runner runner_;
    lv_obj_t* output_scroll_{nullptr};
    lv_obj_t* output_label_{nullptr};
    lv_obj_t* prompt_label_{nullptr};
    std::string output_text_;
    std::string input_;
    std::vector<std::string> history_;
    std::size_t history_pos_ = 0;  // == history_.size() means "new line"
    bool stop_requested_ = false;
    bool mismatch_hinted_ = false;  // client/firmware hint shown for this run
    int shown_seconds_ = -1;
    bool shown_stopping_ = false;
    lv_timer_t* timer_{nullptr};
    int32_t last_back_request_ = 0;
};

} // namespace screen
