/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "my_commands_screen.h"

#include "asset_manager.h"
#include "bindings.h"
#include "linux_input.h"
#include "pm3_version.h"
#include "theme.h"

namespace screen {
namespace {

constexpr uint32_t kPollMs = 60;
constexpr int32_t kRowHeight = 20;
constexpr int32_t kHeaderHeight = 16;
constexpr int32_t kScrollStep = 40;
constexpr std::size_t kMaxOutput = 24000;
constexpr std::size_t kMaxEntry = 200;
constexpr const char* kMonoFont = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf";

int32_t content_height() {
    return view::kScreenHeight - view::kTitleBarHeight - view::kNavBarHeight;
}

lv_obj_t* make_overlay(lv_obj_t* parent, viewmodel::BaseViewModel& vm) {
    auto* panel = lv_obj_create(parent);
    lv_obj_remove_style_all(panel);
    lv_obj_set_size(panel, LV_PCT(100), LV_PCT(100));
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    reactive::bind_theme(panel, vm.dark_mode_subject(), reactive::ThemeRole::Surface);
    lv_obj_add_flag(panel, LV_OBJ_FLAG_HIDDEN);
    return panel;
}

} // namespace

MyCommandsScreen::MyCommandsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    commands_.load();
    init();
    platform::set_screen_key_listener(key_cb, this);
}

MyCommandsScreen::~MyCommandsScreen() {
    platform::clear_screen_key_listener(key_cb, this);
    if (timer_) {
        lv_timer_delete(timer_);
        timer_ = nullptr;
    }
    runner_.cancel();
}

void MyCommandsScreen::build_content(lv_obj_t* content) {
    row_font_ = assets().load_standard_font(12);
    if (!row_font_) row_font_ = &lv_font_montserrat_12;
    mono_font_ = assets().load_font(kMonoFont, 11);
    if (!mono_font_) mono_font_ = assets().load_standard_font(11, app::StandardFontWeight::Regular);
    if (!mono_font_) mono_font_ = &lv_font_montserrat_12;
    const auto colors = view::palette(view_model().is_dark_mode());

    list_ = lv_obj_create(content);
    lv_obj_remove_style_all(list_);
    lv_obj_set_size(list_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_flow(list_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(list_, 2, 0);
    lv_obj_set_style_pad_row(list_, 1, 0);
    lv_obj_set_scrollbar_mode(list_, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_dir(list_, LV_DIR_VER);

    // Text entry for a new command.
    entry_panel_ = make_overlay(content, view_model());
    auto* entry_title = lv_label_create(entry_panel_);
    lv_label_set_text(entry_title, "New command  (Enter saves, ESC cancels)");
    lv_obj_set_style_text_font(entry_title, row_font_, 0);
    lv_obj_set_style_text_color(entry_title, colors.primary, 0);
    lv_obj_align(entry_title, LV_ALIGN_TOP_LEFT, 4, 6);
    entry_label_ = lv_label_create(entry_panel_);
    lv_obj_set_width(entry_label_, LV_PCT(100));
    lv_label_set_long_mode(entry_label_, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_pad_hor(entry_label_, 4, 0);
    lv_obj_set_style_text_font(entry_label_, mono_font_, 0);
    lv_obj_align(entry_label_, LV_ALIGN_TOP_LEFT, 0, 30);
    reactive::bind_theme(entry_label_, view_model().dark_mode_subject(), reactive::ThemeRole::Text);

    // Command output.
    output_panel_ = make_overlay(content, view_model());
    output_header_ = lv_label_create(output_panel_);
    lv_label_set_long_mode(output_header_, LV_LABEL_LONG_DOT);
    lv_obj_set_width(output_header_, LV_PCT(100));
    lv_obj_set_style_pad_hor(output_header_, 4, 0);
    lv_obj_set_style_text_font(output_header_, row_font_, 0);
    lv_obj_set_style_text_color(output_header_, colors.primary, 0);
    lv_obj_align(output_header_, LV_ALIGN_TOP_LEFT, 0, 1);
    output_scroll_ = lv_obj_create(output_panel_);
    lv_obj_remove_style_all(output_scroll_);
    lv_obj_set_size(output_scroll_, LV_PCT(100), content_height() - kHeaderHeight);
    lv_obj_align(output_scroll_, LV_ALIGN_TOP_LEFT, 0, kHeaderHeight);
    lv_obj_set_style_pad_hor(output_scroll_, 4, 0);
    lv_obj_set_scroll_dir(output_scroll_, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(output_scroll_, LV_SCROLLBAR_MODE_ACTIVE);
    output_label_ = lv_label_create(output_scroll_);
    lv_obj_set_width(output_label_, LV_PCT(100));
    lv_label_set_long_mode(output_label_, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(output_label_, mono_font_, 0);
    lv_label_set_text(output_label_, "");
    reactive::bind_theme(output_label_, view_model().dark_mode_subject(), reactive::ThemeRole::Text);

    rebuild_rows();
    update_chrome();

    last_back_request_ = lv_subject_get_int(view_model().back_request_subject());
    reactive::observe_obj(content, view_model().back_request_subject(), back_cb, this);
    timer_ = lv_timer_create(timer_cb, kPollMs, this);
}

std::size_t MyCommandsScreen::row_count() const {
    return commands_.items().size() + 1;
}

bool MyCommandsScreen::on_command_row() const {
    return selected_ < commands_.items().size();
}

void MyCommandsScreen::rebuild_rows() {
    lv_obj_clean(list_);
    rows_.clear();
    empty_hint_ = nullptr;
    const auto colors = view::palette(view_model().is_dark_mode());

    const auto& items = commands_.items();
    for (std::size_t i = 0; i < items.size(); ++i) {
        auto* row = lv_obj_create(list_);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, LV_PCT(100), kRowHeight);
        lv_obj_set_style_radius(row, 4, 0);
        lv_obj_set_style_pad_hor(row, 6, 0);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

        auto* number = lv_label_create(row);
        lv_label_set_text(number, std::to_string(i + 1).c_str());
        lv_obj_set_style_text_font(number, row_font_, 0);
        lv_obj_set_style_text_color(number, colors.text_disabled, 0);
        lv_obj_align(number, LV_ALIGN_LEFT_MID, 0, 0);

        auto* label = lv_label_create(row);
        lv_label_set_text(label, items[i].c_str());
        lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
        lv_obj_set_width(label, 270);
        lv_obj_set_style_text_font(label, mono_font_, 0);
        view::set_one_line(label);
        lv_obj_align(label, LV_ALIGN_LEFT_MID, 20, 0);
        reactive::bind_theme(label, view_model().dark_mode_subject(), reactive::ThemeRole::Text);

        rows_.push_back(row);
    }

    if (items.empty() && !managing_) {
        empty_hint_ = lv_label_create(list_);
        lv_label_set_text(empty_hint_, "No commands yet. Open Manage, then press 8 to add one.");
        lv_label_set_long_mode(empty_hint_, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(empty_hint_, LV_PCT(100));
        lv_obj_set_style_pad_all(empty_hint_, 6, 0);
        lv_obj_set_style_text_font(empty_hint_, row_font_, 0);
        lv_obj_set_style_text_color(empty_hint_, colors.text_disabled, 0);
    }

    // Last row: Manage (normal) or Add (while managing).
    auto* last = lv_obj_create(list_);
    lv_obj_remove_style_all(last);
    lv_obj_set_size(last, LV_PCT(100), kRowHeight);
    lv_obj_set_style_radius(last, 4, 0);
    lv_obj_set_style_pad_hor(last, 6, 0);
    lv_obj_clear_flag(last, LV_OBJ_FLAG_SCROLLABLE);
    auto* last_label = lv_label_create(last);
    lv_label_set_text(last_label, managing_ ? "+ Add command" : "Manage");
    lv_obj_set_style_text_font(last_label, row_font_, 0);
    lv_obj_set_style_text_color(last_label, colors.primary, 0);
    lv_obj_align(last_label, LV_ALIGN_LEFT_MID, 0, 0);
    if (!managing_) {
        auto* arrow = lv_label_create(last);
        lv_label_set_text(arrow, ">");
        lv_obj_set_style_text_font(arrow, row_font_, 0);
        lv_obj_set_style_text_color(arrow, colors.primary, 0);
        lv_obj_align(arrow, LV_ALIGN_RIGHT_MID, 0, 0);
    }
    rows_.push_back(last);

    if (selected_ >= row_count()) {
        selected_ = row_count() - 1;
    }
    refresh_selection();
}

void MyCommandsScreen::refresh_selection() {
    const auto colors = view::palette(view_model().is_dark_mode());
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        const bool is_selected = i == selected_;
        const bool deleting = static_cast<int>(i) == pending_delete_;
        const lv_color_t accent = deleting ? colors.error : colors.primary;
        lv_obj_set_style_bg_color(rows_[i], accent, 0);
        lv_obj_set_style_bg_opa(rows_[i], is_selected ? LV_OPA_20 : LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_side(rows_[i], LV_BORDER_SIDE_LEFT, 0);
        lv_obj_set_style_border_color(rows_[i], accent, 0);
        lv_obj_set_style_border_width(rows_[i], is_selected ? 3 : 0, 0);
        if (i < commands_.items().size()) {
            // children: 0 = number, 1 = command; the selected row scrolls long text
            view::set_one_line(lv_obj_get_child(rows_[i], 1), is_selected);
        }
        if (is_selected) {
            lv_obj_scroll_to_view(rows_[i], LV_ANIM_OFF);
        }
    }
}

void MyCommandsScreen::update_chrome() {
    if (entering_) {
        view_model().set_title("My commands - add");
        view_model().set_nav_hints({"", "", "", "", ""});  // number keys type digits
    }
    else if (output_visible_) {
        if (runner_.running()) {
            view_model().set_nav_hints({"Stop", "", "", "", ""});
        }
        else {
            view_model().set_nav_hints({"Close", "", "", "", "Again"});
        }
    }
    else if (managing_) {
        view_model().set_title("My commands - manage");
        view_model().set_nav_hints({"Done", "Move up", "Move dn", "Delete", "Add"});
    }
    else {
        view_model().set_title("My commands");
        view_model().set_nav_hints({"Back", "CLI", "", "Again", "Run"});
    }
}

void MyCommandsScreen::move_selection(int delta) {
    const auto count = static_cast<int>(row_count());
    selected_ = static_cast<std::size_t>((static_cast<int>(selected_) + delta + count) % count);
    pending_delete_ = -1;
    refresh_selection();
}

void MyCommandsScreen::activate() {
    if (managing_) {
        if (!on_command_row()) {
            start_entry();
        }
        else {
            view_model().show_notice("5/6 move it, 7 deletes it", viewmodel::NoticeTone::Info);
        }
        return;
    }
    if (on_command_row()) {
        run(selected_);
        return;
    }
    managing_ = true;
    pending_delete_ = -1;
    rebuild_rows();
    update_chrome();
}

void MyCommandsScreen::run(std::size_t index) {
    const auto& items = commands_.items();
    if (index >= items.size()) {
        return;
    }
    last_run_ = static_cast<int>(index);
    running_command_ = items[index];
    output_text_.clear();
    lv_label_set_text(output_label_, "");
    stop_requested_ = false;

    std::string error;
    if (view_model().selected_port().empty()) {
        show_output(true);
        lv_label_set_text(output_header_, ("> " + running_command_).c_str());
        append_output("[!] No device selected. Pick a Proxmark3 on the first screen.\n");
    }
    else if (runner_.start(view_model().selected_port(), running_command_, error)) {
        show_output(true);
        set_header("> " + running_command_ + "   " + runner_.status_text());
    }
    else {
        show_output(true);
        lv_label_set_text(output_header_, ("> " + running_command_ + "   could not start").c_str());
        append_output(error);
    }
}

void MyCommandsScreen::reorder(int delta) {
    if (!on_command_row()) {
        return;
    }
    if (commands_.move(selected_, delta)) {
        selected_ = static_cast<std::size_t>(static_cast<int>(selected_) + delta);
        persist();
        rebuild_rows();
    }
}

void MyCommandsScreen::delete_selected() {
    if (!on_command_row()) {
        return;
    }
    if (pending_delete_ != static_cast<int>(selected_)) {
        pending_delete_ = static_cast<int>(selected_);
        refresh_selection();
        view_model().show_notice("Press 7 again to delete", viewmodel::NoticeTone::Warning);
        return;
    }
    pending_delete_ = -1;
    commands_.remove(selected_);
    persist();
    rebuild_rows();
    view_model().show_notice("Deleted", viewmodel::NoticeTone::Info);
}

void MyCommandsScreen::start_entry() {
    entering_ = true;
    entry_text_.clear();
    refresh_entry();
    lv_obj_remove_flag(entry_panel_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(entry_panel_);
    update_chrome();
}

void MyCommandsScreen::refresh_entry() {
    lv_label_set_text(entry_label_, ("pm3> " + entry_text_ + "_").c_str());
}

void MyCommandsScreen::finish_entry(bool save) {
    entering_ = false;
    lv_obj_add_flag(entry_panel_, LV_OBJ_FLAG_HIDDEN);
    if (save && commands_.add(entry_text_)) {
        selected_ = commands_.items().size() - 1;
        persist();
        rebuild_rows();
        view_model().show_notice("Added", viewmodel::NoticeTone::Success);
    }
    update_chrome();
}

void MyCommandsScreen::persist() {
    std::string error;
    if (!commands_.save(&error)) {
        view_model().show_notice("Not saved: " + error, viewmodel::NoticeTone::Error);
    }
}

void MyCommandsScreen::show_output(bool visible) {
    output_visible_ = visible;
    if (visible) {
        lv_obj_remove_flag(output_panel_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(output_panel_);
    }
    else {
        lv_obj_add_flag(output_panel_, LV_OBJ_FLAG_HIDDEN);
    }
    update_chrome();
}

void MyCommandsScreen::append_output(const std::string& chunk) {
    if (chunk.empty()) {
        return;
    }
    output_text_ += chunk;
    if (output_text_.size() > kMaxOutput) {
        output_text_.erase(0, output_text_.size() - kMaxOutput);
    }
    lv_label_set_text(output_label_, output_text_.c_str());
    if (runner_.running()) {
        lv_obj_update_layout(output_scroll_);
        lv_obj_scroll_to_y(output_scroll_, LV_COORD_MAX, LV_ANIM_OFF);
    }
}

void MyCommandsScreen::poll() {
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
        set_header("> " + running_command_ +
                   (stop_requested_ ? "   stopped"
                                    : exit_code == 0 ? "   done"
                                                     : "   exit " + std::to_string(exit_code)));
        if (output_visible_) {
            update_chrome();  // hints back to Close / Again
        }
    }
    else {
        set_header("> " + running_command_ + "   " + runner_.status_text());
    }
}

void MyCommandsScreen::set_header(const std::string& text) {
    if (text != lv_label_get_text(output_header_)) {
        lv_label_set_text(output_header_, text.c_str());
    }
}

void MyCommandsScreen::go_back() {
    if (entering_) {
        finish_entry(false);
        return;
    }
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
    if (managing_) {
        managing_ = false;
        pending_delete_ = -1;
        rebuild_rows();
        update_chrome();
        return;
    }
    view_model().show_page(view_model().my_commands_return_page());
}

bool MyCommandsScreen::handle_key(uint32_t key) {
    if (entering_) {
        switch (key) {
            case LV_KEY_ENTER:
                finish_entry(true);
                return true;
            case LV_KEY_BACKSPACE:
                if (!entry_text_.empty()) {
                    entry_text_.pop_back();
                    refresh_entry();
                }
                return true;
            case LV_KEY_DEL:
                entry_text_.clear();
                refresh_entry();
                return true;
            default:
                break;
        }
        if (key >= 32 && key <= 126) {
            if (entry_text_.size() < kMaxEntry) {
                entry_text_.push_back(static_cast<char>(key));
                refresh_entry();
            }
            return true;
        }
        return false;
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
            move_selection(-1);
            return true;
        case 'x':
        case 'X':
        case LV_KEY_DOWN:
            move_selection(1);
            return true;
        case LV_KEY_ENTER:
            activate();
            return true;
        case '4':
            go_back();
            return true;
        default:
            break;
    }

    if (managing_) {
        if (key != '7') {
            pending_delete_ = -1;
        }
        switch (key) {
            case '5':
                reorder(-1);
                return true;
            case '6':
                reorder(1);
                return true;
            case '7':
                delete_selected();
                return true;
            case '8':
                start_entry();
                return true;
            default:
                return false;
        }
    }

    switch (key) {
        case '5':
            view_model().show_console_page();
            return true;
        case '7':
            if (last_run_ >= 0) {
                run(static_cast<std::size_t>(last_run_));
            }
            return true;
        case '8':
            activate();
            return true;
        default:
            return false;
    }
}

bool MyCommandsScreen::key_cb(uint32_t key, void* user_data) {
    auto* self = static_cast<MyCommandsScreen*>(user_data);
    return self && self->handle_key(key);
}

void MyCommandsScreen::timer_cb(lv_timer_t* timer) {
    auto* self = static_cast<MyCommandsScreen*>(lv_timer_get_user_data(timer));
    if (self) {
        self->poll();
    }
}

void MyCommandsScreen::back_cb(lv_observer_t* observer, lv_subject_t* subject) {
    auto* self = static_cast<MyCommandsScreen*>(lv_observer_get_user_data(observer));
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
