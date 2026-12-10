/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "console_screen.h"

#include "asset_manager.h"
#include "ble_scan.h"
#include "bindings.h"
#include "linux_input.h"
#include "pm3_version.h"
#include "theme.h"

namespace screen {
namespace {

constexpr uint32_t kPollMs = 60;
constexpr int32_t kPromptHeight = 16;
constexpr int32_t kScrollStep = 60;
constexpr std::size_t kMaxOutput = 32000;
constexpr std::size_t kMaxInput = 200;
constexpr std::size_t kMaxHistory = 50;
// Debian package fonts-dejavu-core (a package dependency): columns line up.
constexpr const char* kMonoFont = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf";

std::string trim(const std::string& text) {
    const auto first = text.find_first_not_of(' ');
    if (first == std::string::npos) {
        return {};
    }
    const auto last = text.find_last_not_of(' ');
    return text.substr(first, last - first + 1);
}

} // namespace

ConsoleScreen::ConsoleScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
    platform::set_screen_key_listener(key_cb, this);
}

ConsoleScreen::~ConsoleScreen() {
    platform::clear_screen_key_listener(key_cb, this);
    if (timer_) {
        lv_timer_delete(timer_);
        timer_ = nullptr;
    }
    runner_.cancel();
}

void ConsoleScreen::build_content(lv_obj_t* content) {
    const auto& port = view_model().selected_port();
    view_model().set_title("CLI  " + (port.empty() ? std::string("no device") : platform::port_label(port)));
    // Number keys type digits here, so the key bar stays empty.
    view_model().set_nav_hints({"", "", "", "", ""});

    const lv_font_t* mono = assets().load_font(kMonoFont, 11);
    if (!mono) mono = assets().load_standard_font(11, app::StandardFontWeight::Regular);
    if (!mono) mono = &lv_font_montserrat_12;
    const auto colors = view::palette(view_model().is_dark_mode());

    output_scroll_ = lv_obj_create(content);
    lv_obj_remove_style_all(output_scroll_);
    lv_obj_set_size(output_scroll_, LV_PCT(100),
                    view::kScreenHeight - view::kTitleBarHeight - view::kNavBarHeight - kPromptHeight);
    lv_obj_align(output_scroll_, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_set_style_pad_hor(output_scroll_, 3, 0);
    lv_obj_set_scroll_dir(output_scroll_, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(output_scroll_, LV_SCROLLBAR_MODE_ACTIVE);

    output_label_ = lv_label_create(output_scroll_);
    lv_obj_set_width(output_label_, LV_PCT(100));
    lv_label_set_long_mode(output_label_, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(output_label_, mono, 0);
    reactive::bind_theme(output_label_, view_model().dark_mode_subject(), reactive::ThemeRole::Text);

    // Prompt line, with a thin rule above it.
    auto* prompt_bar = lv_obj_create(content);
    lv_obj_remove_style_all(prompt_bar);
    lv_obj_set_size(prompt_bar, LV_PCT(100), kPromptHeight);
    lv_obj_align(prompt_bar, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_set_style_border_side(prompt_bar, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_width(prompt_bar, 1, 0);
    lv_obj_set_style_border_color(prompt_bar, colors.border, 0);
    lv_obj_clear_flag(prompt_bar, LV_OBJ_FLAG_SCROLLABLE);

    prompt_label_ = lv_label_create(prompt_bar);
    lv_obj_set_width(prompt_label_, LV_PCT(100));
    lv_label_set_long_mode(prompt_label_, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_pad_hor(prompt_label_, 3, 0);
    lv_obj_set_style_text_font(prompt_label_, mono, 0);
    lv_obj_set_style_text_color(prompt_label_, colors.primary, 0);
    lv_obj_align(prompt_label_, LV_ALIGN_LEFT_MID, 0, 1);

    append_output(
        "Type a Proxmark3 command, Enter runs it.\n"
        "Up/Down: history  Left/Right: scroll\n"
        "Del: clear line  'clear': clear screen\n"
        "ESC: stop / back  e.g. hw version, hf search\n");
    refresh_prompt();

    last_back_request_ = lv_subject_get_int(view_model().back_request_subject());
    reactive::observe_obj(content, view_model().back_request_subject(), back_cb, this);
    timer_ = lv_timer_create(timer_cb, kPollMs, this);
}

void ConsoleScreen::refresh_prompt() {
    std::string text = runner_.running()
                           ? "[" + runner_.status_text() + "] "
                           : std::string("pm3> ");
    text += input_;
    text += "_";
    // Keep the end of a long line visible (the label clips on the right).
    constexpr std::size_t kVisible = 48;
    if (text.size() > kVisible) {
        text = "<" + text.substr(text.size() - (kVisible - 1));
    }
    lv_label_set_text(prompt_label_, text.c_str());
}

void ConsoleScreen::append_output(const std::string& text) {
    if (text.empty()) {
        return;
    }
    output_text_ += text;
    if (output_text_.size() > kMaxOutput) {
        output_text_.erase(0, output_text_.size() - kMaxOutput);
    }
    lv_label_set_text(output_label_, output_text_.c_str());
    lv_obj_update_layout(output_scroll_);
    lv_obj_scroll_to_y(output_scroll_, LV_COORD_MAX, LV_ANIM_OFF);
}

void ConsoleScreen::clear_output() {
    output_text_.clear();
    lv_label_set_text(output_label_, "");
    lv_obj_scroll_to_y(output_scroll_, 0, LV_ANIM_OFF);
}

void ConsoleScreen::submit() {
    const std::string command = trim(input_);
    if (command.empty()) {
        return;
    }
    if (runner_.running()) {
        view_model().show_notice("Still running. ESC stops it.", viewmodel::NoticeTone::Warning);
        return;
    }

    if (history_.empty() || history_.back() != command) {
        history_.push_back(command);
        if (history_.size() > kMaxHistory) {
            history_.erase(history_.begin());
        }
    }
    history_pos_ = history_.size();
    input_.clear();

    if (command == "clear" || command == "cls") {
        clear_output();
        refresh_prompt();
        return;
    }
    if (command == "exit" || command == "quit" || command == "q") {
        go_back();
        return;
    }

    append_output("pm3> " + command + "\n");
    std::string error;
    if (view_model().selected_port().empty()) {
        append_output("[!] No device selected. Pick a Proxmark3 first.\n");
    }
    else if (!runner_.start(view_model().selected_port(), command, error)) {
        append_output(error + "\n");
    }
    refresh_prompt();
}

void ConsoleScreen::recall_history(int delta) {
    if (history_.empty()) {
        return;
    }
    const int next = static_cast<int>(history_pos_) + delta;
    if (next < 0) {
        return;
    }
    if (next >= static_cast<int>(history_.size())) {
        history_pos_ = history_.size();
        input_.clear();
    }
    else {
        history_pos_ = static_cast<std::size_t>(next);
        input_ = history_[history_pos_];
    }
    refresh_prompt();
}

void ConsoleScreen::poll() {
    if (!runner_.running()) {
        return;
    }
    std::string chunk;
    int exit_code = 0;
    const bool finished = runner_.poll(chunk, exit_code);
    append_output(chunk);
    if (!mismatch_hinted_ && model::firmware_mismatch(chunk)) {
        mismatch_hinted_ = true;
        append_output(std::string("[app] ") + model::kMismatchHint + "\n");
        view_model().show_notice(model::kMismatchHint, viewmodel::NoticeTone::Warning);
    }
    if (finished) {
        mismatch_hinted_ = false;
        if (exit_code != 0 && !stop_requested_) {
            append_output("[exit " + std::to_string(exit_code) + "]\n");
        }
        stop_requested_ = false;
        refresh_prompt();
    }
    else if (runner_.elapsed_seconds() != shown_seconds_ || runner_.stopping() != shown_stopping_) {
        shown_seconds_ = runner_.elapsed_seconds();
        shown_stopping_ = runner_.stopping();
        refresh_prompt();  // elapsed time in the prompt
    }
}

void ConsoleScreen::go_back() {
    if (runner_.running()) {
        if (!stop_requested_) {
            append_output("[stopping... ESC again to force]\n");
        }
        stop_requested_ = true;
        runner_.request_stop();  // pressed again while stopping: force
        refresh_prompt();
        return;
    }
    view_model().show_page(view_model().console_return_page());
}

bool ConsoleScreen::handle_key(uint32_t key) {
    switch (key) {
        case LV_KEY_ENTER:
            submit();
            return true;
        case LV_KEY_BACKSPACE:
            if (!input_.empty()) {
                input_.pop_back();
                refresh_prompt();
            }
            return true;
        case LV_KEY_DEL:
            input_.clear();
            history_pos_ = history_.size();
            refresh_prompt();
            return true;
        case LV_KEY_UP:
            recall_history(-1);
            return true;
        case LV_KEY_DOWN:
            recall_history(1);
            return true;
        case LV_KEY_LEFT:
            lv_obj_scroll_by_bounded(output_scroll_, 0, kScrollStep, LV_ANIM_OFF);
            return true;
        case LV_KEY_RIGHT:
            lv_obj_scroll_by_bounded(output_scroll_, 0, -kScrollStep, LV_ANIM_OFF);
            return true;
        default:
            break;
    }
    if (key >= 32 && key <= 126) {
        if (input_.size() < kMaxInput) {
            input_.push_back(static_cast<char>(key));
            refresh_prompt();
        }
        return true;
    }
    return false;
}

bool ConsoleScreen::key_cb(uint32_t key, void* user_data) {
    auto* self = static_cast<ConsoleScreen*>(user_data);
    return self && self->handle_key(key);
}

void ConsoleScreen::timer_cb(lv_timer_t* timer) {
    auto* self = static_cast<ConsoleScreen*>(lv_timer_get_user_data(timer));
    if (self) {
        self->poll();
    }
}

void ConsoleScreen::back_cb(lv_observer_t* observer, lv_subject_t* subject) {
    auto* self = static_cast<ConsoleScreen*>(lv_observer_get_user_data(observer));
    if (!self) {
        return;
    }
    const int32_t value = lv_subject_get_int(subject);
    if (value == self->last_back_request_) {
        return;
    }
    self->last_back_request_ = value;
    self->go_back();
}

} // namespace screen
