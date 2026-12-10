/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "presets_screen.h"

#include "asset_manager.h"
#include "ble_scan.h"
#include "bindings.h"
#include "catalog.h"
#include "linux_input.h"
#include "output_summary.h"
#include "pm3_version.h"
#include "pm5_wifi.h"
#include "theme.h"

namespace screen {
namespace {

constexpr uint32_t kPollMs = 60;
constexpr int32_t kRowHeight = 20;
constexpr int32_t kHeaderHeight = 16;
constexpr int32_t kScrollStep = 40;
constexpr std::size_t kMaxOutput = 24000;

} // namespace

PresetsScreen::PresetsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
    platform::set_screen_key_listener(key_cb, this);
}

PresetsScreen::~PresetsScreen() {
    platform::clear_screen_key_listener(key_cb, this);
    if (timer_) {
        lv_timer_delete(timer_);
        timer_ = nullptr;
    }
    runner_.cancel();
}

void PresetsScreen::build_content(lv_obj_t* content) {
    const auto& profiles = model::device_profiles();
    const auto profile_index = view_model().selected_profile();
    const char* device = profile_index < profiles.size() ? profiles[profile_index].short_name : "Device";
    presets_ = model::presets_for(profile_index < profiles.size() ? profiles[profile_index].kind
                                                                  : model::DeviceKind::Proxmark3);
    view_model().set_title(std::string(device) + "  " + platform::port_label(view_model().selected_port()));

    const lv_font_t* label_font = assets().load_standard_font(12);
    const lv_font_t* small_font = assets().load_standard_font(11, app::StandardFontWeight::Regular);
    if (!label_font) label_font = &lv_font_montserrat_12;
    if (!small_font) small_font = &lv_font_montserrat_12;
    const auto colors = view::palette(view_model().is_dark_mode());

    // Preset list
    auto* list = lv_obj_create(content);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(list, 2, 0);
    lv_obj_set_style_pad_row(list, 1, 0);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);

    for (const auto& preset : presets_) {
        const bool app_action = preset.action != model::PresetAction::ClientCommand;
        auto* row = lv_obj_create(list);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, LV_PCT(100), kRowHeight);
        lv_obj_set_style_radius(row, 4, 0);
        lv_obj_set_style_pad_hor(row, 6, 0);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

        auto* label = lv_label_create(row);
        lv_label_set_text(label, preset.label);
        lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
        lv_obj_set_width(label, 150);
        lv_obj_set_style_text_font(label, label_font, 0);
        view::set_one_line(label);
        lv_obj_align(label, LV_ALIGN_LEFT_MID, 0, 0);
        if (app_action) {
            // The app's own setup steps stand out from the client commands.
            lv_obj_set_style_text_color(label, colors.primary, 0);
        }
        else {
            reactive::bind_theme(label, view_model().dark_mode_subject(), reactive::ThemeRole::Text);
        }

        auto* command = lv_label_create(row);
        lv_label_set_text(command, preset.command);
        lv_label_set_long_mode(command, LV_LABEL_LONG_DOT);
        lv_obj_set_width(command, 140);
        lv_obj_set_style_text_align(command, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_style_text_font(command, small_font, 0);
        lv_obj_set_style_text_color(command, colors.text_disabled, 0);
        view::set_one_line(command);
        lv_obj_align(command, LV_ALIGN_RIGHT_MID, 0, 0);

        rows_.push_back(row);
    }

    // Output view, drawn over the list while open
    output_panel_ = lv_obj_create(content);
    lv_obj_remove_style_all(output_panel_);
    lv_obj_set_size(output_panel_, LV_PCT(100), LV_PCT(100));
    lv_obj_clear_flag(output_panel_, LV_OBJ_FLAG_SCROLLABLE);
    reactive::bind_theme(output_panel_, view_model().dark_mode_subject(), reactive::ThemeRole::Surface);

    output_header_ = lv_label_create(output_panel_);
    lv_label_set_long_mode(output_header_, LV_LABEL_LONG_DOT);
    lv_obj_set_width(output_header_, LV_PCT(100));
    lv_obj_set_style_pad_hor(output_header_, 4, 0);
    lv_obj_set_style_text_font(output_header_, label_font, 0);
    lv_obj_set_style_text_color(output_header_, colors.primary, 0);
    lv_obj_align(output_header_, LV_ALIGN_TOP_LEFT, 0, 1);

    output_scroll_ = lv_obj_create(output_panel_);
    lv_obj_remove_style_all(output_scroll_);
    lv_obj_set_size(output_scroll_, LV_PCT(100), view::kScreenHeight - view::kTitleBarHeight -
                                                     view::kNavBarHeight - kHeaderHeight);
    lv_obj_align(output_scroll_, LV_ALIGN_TOP_LEFT, 0, kHeaderHeight);
    lv_obj_set_style_pad_hor(output_scroll_, 4, 0);
    lv_obj_set_scroll_dir(output_scroll_, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(output_scroll_, LV_SCROLLBAR_MODE_ACTIVE);

    output_label_ = lv_label_create(output_scroll_);
    lv_obj_set_width(output_label_, LV_PCT(100));
    lv_label_set_long_mode(output_label_, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(output_label_, small_font, 0);
    lv_label_set_text(output_label_, "");
    reactive::bind_theme(output_label_, view_model().dark_mode_subject(), reactive::ThemeRole::Text);

    show_output(false);
    refresh_selection();

    // Ignore the current value: LVGL calls observers once when they are added.
    last_back_request_ = lv_subject_get_int(view_model().back_request_subject());
    reactive::observe_obj(content, view_model().back_request_subject(), back_cb, this);

    timer_ = lv_timer_create(timer_cb, kPollMs, this);
}

void PresetsScreen::refresh_selection() {
    const auto colors = view::palette(view_model().is_dark_mode());
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        const bool is_selected = i == selected_;
        // children: 0 = name, 1 = command; the selected row scrolls long text
        view::set_one_line(lv_obj_get_child(rows_[i], 0), is_selected);
        view::set_one_line(lv_obj_get_child(rows_[i], 1), is_selected);
        lv_obj_set_style_bg_color(rows_[i], colors.primary, 0);
        lv_obj_set_style_bg_opa(rows_[i], is_selected ? LV_OPA_20 : LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_side(rows_[i], LV_BORDER_SIDE_LEFT, 0);
        lv_obj_set_style_border_color(rows_[i], colors.primary, 0);
        lv_obj_set_style_border_width(rows_[i], is_selected ? 3 : 0, 0);
    }
    if (selected_ < rows_.size()) {
        lv_obj_scroll_to_view(rows_[selected_], LV_ANIM_OFF);
    }
}

void PresetsScreen::move(int delta) {
    if (rows_.empty()) {
        return;
    }
    const auto count = static_cast<int>(rows_.size());
    selected_ = static_cast<std::size_t>((static_cast<int>(selected_) + delta + count) % count);
    refresh_selection();
}

void PresetsScreen::run(std::size_t index) {
    if (index >= presets_.size()) {
        return;
    }
    const auto& preset = presets_[index];
    const bool app_action = preset.action != model::PresetAction::ClientCommand;
    last_run_ = static_cast<int>(index);
    running_action_ = preset.action;
    running_command_ = app_action ? preset.label : preset.command;

    output_text_.clear();
    raw_view_ = app_action;  // the helper prints plain progress lines: show them all
    stop_requested_ = false;

    std::string error;
    const bool started = app_action
                             ? start_action(preset.action, error)
                             : runner_.start(view_model().selected_port(), running_command_, error);
    show_output(true);
    render_output();
    if (started) {
        set_header("> " + running_command_ + "   " + runner_.status_text());
    }
    else {
        set_header("> " + running_command_ + "   could not start");
        append_output(error);
    }
}

bool PresetsScreen::start_action(model::PresetAction action, std::string& error) {
    const std::string helper = platform::pm5_wifi_helper();
    if (helper.empty()) {
        error = "The PM5 Wi-Fi helper is not installed\n(/usr/share/cardpmzero/scripts/pm5-wifi.sh).";
        return false;
    }
    std::vector<std::string> args;
    switch (action) {
        case model::PresetAction::Pm5WifiSetup: {
            // The PM5 learns the hotspot over the link it is selected on (BLE here).
            const std::string client = platform::Pm3Runner::find_client();
            if (client.empty()) {
                error = "Proxmark3 client not found.";
                return false;
            }
            args = {"setup", client, view_model().selected_port()};
            break;
        }
        case model::PresetAction::HotspotOn:
            args = {"up"};
            break;
        case model::PresetAction::HotspotOff:
            args = {"down"};
            break;
        case model::PresetAction::WifiStatus:
            args = {"status"};
            break;
        case model::PresetAction::ClientCommand:
            return false;
    }
    return runner_.start_program(helper, args, error);
}

void PresetsScreen::finish_action(int exit_code) {
    if (exit_code != 0 || stop_requested_) {
        return;
    }
    switch (running_action_) {
        case model::PresetAction::Pm5WifiSetup:
            view_model().show_notice("PM5 on Wi-Fi: pick Proxmark 5 (Wi-Fi)",
                                     viewmodel::NoticeTone::Success);
            break;
        case model::PresetAction::HotspotOn:
            view_model().show_notice("Hotspot on: the PM5 rejoins in ~15 s",
                                     viewmodel::NoticeTone::Success);
            break;
        case model::PresetAction::HotspotOff:
            view_model().show_notice("Hotspot off", viewmodel::NoticeTone::Info);
            break;
        default:
            break;
    }
}

void PresetsScreen::show_output(bool visible) {
    output_visible_ = visible;
    if (visible) {
        lv_obj_remove_flag(output_panel_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(output_panel_);
        update_output_hints();
    }
    else {
        lv_obj_add_flag(output_panel_, LV_OBJ_FLAG_HIDDEN);
        view_model().set_nav_hints({"Back", "CLI", "My cmds", "Again", "Run"});
    }
}

void PresetsScreen::update_output_hints() {
    const char* view_key = raw_view_ ? "Clean" : "Raw";
    if (runner_.running()) {
        view_model().set_nav_hints({"Stop", "CLI", "My cmds", view_key, ""});
    }
    else {
        view_model().set_nav_hints({"Close", "CLI", "My cmds", view_key, "Again"});
    }
}

void PresetsScreen::set_header(const std::string& text) {
    if (text == lv_label_get_text(output_header_)) {
        return;
    }
    lv_label_set_text(output_header_, text.c_str());
}

void PresetsScreen::append_output(const std::string& chunk) {
    if (chunk.empty()) {
        return;
    }
    output_text_ += chunk;
    if (output_text_.size() > kMaxOutput) {
        output_text_.erase(0, output_text_.size() - kMaxOutput);
    }
    render_output();
}

void PresetsScreen::render_output() {
    if (raw_view_) {
        lv_label_set_text(output_label_, output_text_.c_str());
        if (runner_.running()) {
            // Follow the log while the command is still printing.
            lv_obj_update_layout(output_scroll_);
            lv_obj_scroll_to_y(output_scroll_, LV_COORD_MAX, LV_ANIM_OFF);
        }
        return;
    }
    // Clean view: only what was found, warnings and hints (a quick sanity check).
    const std::string summary = model::summarize_output(output_text_, !runner_.running());
    if (summary != lv_label_get_text(output_label_)) {
        lv_label_set_text(output_label_, summary.c_str());
    }
}

void PresetsScreen::poll() {
    if (!runner_.running()) {
        return;
    }
    std::string chunk;
    int exit_code = 0;
    const bool finished = runner_.poll(chunk, exit_code);
    append_output(chunk);
    if (!mismatch_hinted_ && model::firmware_mismatch(chunk)) {
        mismatch_hinted_ = true;
        view_model().show_notice(model::kMismatchHint, viewmodel::NoticeTone::Warning);
    }
    if (finished) {
        mismatch_hinted_ = false;
        if (running_action_ != model::PresetAction::ClientCommand) {
            finish_action(exit_code);
        }
        set_header("> " + running_command_ +
                   (stop_requested_ ? "   stopped"
                                    : exit_code == 0 ? "   done"
                                                     : "   exit " + std::to_string(exit_code)));
        render_output();
        if (output_visible_) {
            update_output_hints();  // back to Close / Again
        }
    }
    else {
        set_header("> " + running_command_ + "   " + runner_.status_text());
    }
}

void PresetsScreen::go_back() {
    if (output_visible_) {
        if (runner_.running()) {
            stop_requested_ = true;
            runner_.request_stop();  // pressed again while stopping: force
            set_header("> " + running_command_ + "   " + runner_.status_text());
            return;
        }
        show_output(false);
        return;
    }
    view_model().show_devices_page();
}

bool PresetsScreen::handle_key(uint32_t key) {
    if (key == '5') {
        view_model().show_console_page();
        return true;
    }
    if (key == '6') {
        view_model().show_my_commands_page();
        return true;
    }

    if (output_visible_) {
        switch (key) {
            case 'f':
            case 'F':
            case LV_KEY_UP:
                lv_obj_scroll_by_bounded(output_scroll_, 0, kScrollStep, LV_ANIM_OFF);
                return true;
            case 'x':
            case 'X':
            case LV_KEY_DOWN:
                lv_obj_scroll_by_bounded(output_scroll_, 0, -kScrollStep, LV_ANIM_OFF);
                return true;
            case LV_KEY_LEFT:  // same as the CLI, so output scroll feels the same everywhere
                lv_obj_scroll_by_bounded(output_scroll_, 0, kScrollStep, LV_ANIM_OFF);
                return true;
            case LV_KEY_RIGHT:
                lv_obj_scroll_by_bounded(output_scroll_, 0, -kScrollStep, LV_ANIM_OFF);
                return true;
            case '7':
                raw_view_ = !raw_view_;
                render_output();
                lv_obj_update_layout(output_scroll_);
                lv_obj_scroll_to_y(output_scroll_, raw_view_ ? LV_COORD_MAX : 0, LV_ANIM_OFF);
                update_output_hints();
                return true;
            case '8':
            case LV_KEY_ENTER:
                if (runner_.running()) {
                    view_model().show_notice("Still running. ESC stops it.",
                                             viewmodel::NoticeTone::Info);
                }
                else if (last_run_ >= 0) {
                    run(static_cast<std::size_t>(last_run_));
                }
                return true;
            case '4':
                go_back();
                return true;
            default:
                return false;
        }
    }

    switch (key) {
        case 'f':
        case 'F':
        case LV_KEY_UP:
            move(-1);
            return true;
        case 'x':
        case 'X':
        case LV_KEY_DOWN:
            move(1);
            return true;
        case '8':
        case LV_KEY_ENTER:
            run(selected_);
            return true;
        case '7':
            if (last_run_ >= 0) {
                run(static_cast<std::size_t>(last_run_));
            }
            return true;
        case '4':
            go_back();
            return true;
        default:
            return false;
    }
}

bool PresetsScreen::key_cb(uint32_t key, void* user_data) {
    auto* self = static_cast<PresetsScreen*>(user_data);
    return self && self->handle_key(key);
}

void PresetsScreen::timer_cb(lv_timer_t* timer) {
    auto* self = static_cast<PresetsScreen*>(lv_timer_get_user_data(timer));
    if (self) {
        self->poll();
    }
}

void PresetsScreen::back_cb(lv_observer_t* observer, lv_subject_t* subject) {
    auto* self = static_cast<PresetsScreen*>(lv_observer_get_user_data(observer));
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
