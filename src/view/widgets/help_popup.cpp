/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "help_popup.h"

#include "asset_manager.h"
#include "base_viewmodel.h"
#include "theme.h"

#include <array>
#include <cstddef>

namespace view::widgets {
namespace {

struct HelpRow {
    const char* key;
    const char* action;
};

constexpr std::array<HelpRow, 5> kDevicesRows = {{
    {"ENTER / 8", "Use device / Settings"},
    {"5", "Proxmark3 CLI"},
    {"6", "My commands"},
    {"7", "Rescan USB and BLE"},
    {"4 / HOLD ESC", "Exit"},
}};

constexpr std::array<HelpRow, 5> kPresetsRows = {{
    {"F / X  arrows", "Move / scroll output"},
    {"ENTER / 8", "Run command"},
    {"5 / 6", "CLI / My commands"},
    {"7", "Again / output: Clean-Raw"},
    {"ESC / 4", "Stop running, close, back"},
}};

constexpr std::array<HelpRow, 5> kMyCommandsRows = {{
    {"ENTER / 8", "Run / open Manage"},
    {"Manage: 5 / 6", "Move up / down"},
    {"Manage: 7", "Delete (press twice)"},
    {"Manage: 8", "Add a command"},
    {"ESC / 4", "Back"},
}};

constexpr std::array<HelpRow, 4> kSettingsRows = {{
    {"F / X  arrows", "Move"},
    {"ENTER / 8", "Change / show details"},
    {"ESC / 4", "Back to devices"},
    {"HOLD ESC", "Exit"},
}};

constexpr std::array<HelpRow, 5> kConsoleRows = {{
    {"ENTER", "Run the typed command"},
    {"UP / DOWN", "Command history"},
    {"LEFT / RIGHT", "Scroll output"},
    {"DEL", "Clear the line"},
    {"ESC", "Stop (twice: force), back"},
}};

constexpr std::array<HelpRow, 5> kFlashRows = {{
    {"ENTER / 8", "Flash (asks to confirm)"},
    {"7", "Read the Proxmark3 again"},
    {"F / X  arrows", "Scroll"},
    {"ESC / 4", "Back (not while flashing)"},
    {"No answer?", "Hold PM3 button, replug"},
}};

constexpr std::array<HelpRow, 5> kPn532Rows = {{
    {"5", "Read a tag, save a dump"},
    {"6", "Write last dump to a tag"},
    {"7", "Copy: read, swap, write"},
    {"F / X  arrows", "Scroll output"},
    {"ESC / 4", "Stop / back"},
}};

} // namespace

HelpPopup::HelpPopup(lv_obj_t* parent,
                     viewmodel::BaseViewModel& view_model,
                     app::AssetManager& assets)
    : BaseWidgets(parent), view_model_(view_model), assets_(assets) {}

void HelpPopup::build() {
    if (core_obj_ || !parent_) {
        return;
    }

    core_obj_ = lv_obj_create(parent_);
    lv_obj_remove_style_all(core_obj_);
    lv_obj_set_size(core_obj_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(core_obj_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(core_obj_, LV_OPA_50, 0);
    lv_obj_add_flag(core_obj_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(core_obj_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(core_obj_, backdrop_clicked_cb, LV_EVENT_CLICKED, this);

    panel_ = lv_obj_create(core_obj_);
    lv_obj_remove_style_all(panel_);
    lv_obj_set_size(panel_, 292, 146);
    lv_obj_center(panel_);
    lv_obj_set_style_radius(panel_, 6, 0);
    lv_obj_set_style_bg_opa(panel_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(panel_, 1, 0);
    lv_obj_set_style_shadow_width(panel_, 14, 0);
    lv_obj_set_style_shadow_opa(panel_, LV_OPA_20, 0);
    lv_obj_set_style_pad_all(panel_, 0, 0);
    lv_obj_clear_flag(panel_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(panel_, LV_OBJ_FLAG_CLICKABLE);

    title_ = lv_label_create(panel_);
    lv_label_set_text(title_, "Keyboard help");
    auto* title_font = assets_.load_standard_font(15);
    lv_obj_set_style_text_font(title_, title_font ? title_font : &lv_font_montserrat_14, 0);
    lv_obj_align(title_, LV_ALIGN_TOP_LEFT, 12, 9);

    page_badge_ = lv_label_create(panel_);
    auto* badge_font = assets_.load_standard_font(11);
    lv_obj_set_style_text_font(page_badge_, badge_font ? badge_font : &lv_font_montserrat_12, 0);
    lv_obj_set_style_radius(page_badge_, 3, 0);
    lv_obj_set_style_pad_hor(page_badge_, 6, 0);
    lv_obj_set_style_pad_ver(page_badge_, 2, 0);
    lv_obj_align(page_badge_, LV_ALIGN_TOP_RIGHT, -10, 7);

    auto* rows = lv_obj_create(panel_);
    lv_obj_remove_style_all(rows);
    lv_obj_set_size(rows, 268, 88);
    lv_obj_align(rows, LV_ALIGN_TOP_MID, 0, 35);
    lv_obj_set_flex_flow(rows, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(rows, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(rows, 1, 0);
    lv_obj_clear_flag(rows, LV_OBJ_FLAG_SCROLLABLE);

    auto* key_font = assets_.load_standard_font(11);
    auto* action_font = assets_.load_standard_font(12, app::StandardFontWeight::Regular);
    for (auto& widgets : rows_) {
        widgets.row = lv_obj_create(rows);
        lv_obj_remove_style_all(widgets.row);
        lv_obj_set_size(widgets.row, LV_PCT(100), 16);
        lv_obj_clear_flag(widgets.row, LV_OBJ_FLAG_SCROLLABLE);

        widgets.key = lv_label_create(widgets.row);
        lv_obj_set_width(widgets.key, 82);
        lv_obj_set_style_text_font(widgets.key, key_font ? key_font : &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_align(widgets.key, LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_align(widgets.key, LV_ALIGN_LEFT_MID, 0, 0);

        widgets.action = lv_label_create(widgets.row);
        lv_obj_set_width(widgets.action, 176);
        lv_obj_set_style_text_font(widgets.action,
                                   action_font ? action_font : &lv_font_montserrat_12,
                                   0);
        lv_obj_align(widgets.action, LV_ALIGN_RIGHT_MID, 0, 0);
    }

    footer_ = lv_label_create(panel_);
    lv_label_set_text(footer_, "HELP / ESC  Close   PRSC  Screenshot");
    lv_label_set_long_mode(footer_, LV_LABEL_LONG_CLIP);
    auto* footer_font = assets_.load_standard_font(10);
    lv_obj_set_style_text_font(footer_, footer_font ? footer_font : &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_align(footer_, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_size(footer_, LV_SIZE_CONTENT, 12);
    lv_obj_align(footer_, LV_ALIGN_BOTTOM_LEFT, 12, -7);

    lv_subject_add_observer_obj(view_model_.dark_mode_subject(),
                                theme_observer_cb,
                                core_obj_,
                                this);
    apply_theme();
    hide();
}

void HelpPopup::show(model::AppPage page) {
    if (!core_obj_) {
        build();
    }
    if (!core_obj_) {
        return;
    }
    update_rows(page);
    apply_theme();
    lv_obj_move_foreground(core_obj_);
    lv_obj_remove_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
}

void HelpPopup::hide() {
    if (core_obj_ && lv_obj_is_valid(core_obj_)) {
        lv_obj_add_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
    }
}

bool HelpPopup::visible() const {
    return core_obj_ && lv_obj_is_valid(core_obj_) &&
           !lv_obj_has_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
}

void HelpPopup::update_rows(model::AppPage page) {
    const HelpRow* rows = kDevicesRows.data();
    std::size_t row_count = kDevicesRows.size();
    const char* badge = "DEVICES";
    if (page == model::AppPage::Presets) {
        rows = kPresetsRows.data();
        row_count = kPresetsRows.size();
        badge = "PRESETS";
    }
    else if (page == model::AppPage::Settings) {
        rows = kSettingsRows.data();
        row_count = kSettingsRows.size();
        badge = "SETTINGS";
    }
    else if (page == model::AppPage::Console) {
        rows = kConsoleRows.data();
        row_count = kConsoleRows.size();
        badge = "CLI";
    }
    else if (page == model::AppPage::MyCommands) {
        rows = kMyCommandsRows.data();
        row_count = kMyCommandsRows.size();
        badge = "MY COMMANDS";
    }
    else if (page == model::AppPage::Flash) {
        rows = kFlashRows.data();
        row_count = kFlashRows.size();
        badge = "FIRMWARE";
    }
    else if (page == model::AppPage::Pn532) {
        rows = kPn532Rows.data();
        row_count = kPn532Rows.size();
        badge = "PN532";
    }
    lv_label_set_text(page_badge_, badge);
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        if (i >= row_count) {
            lv_obj_add_flag(rows_[i].row, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(rows_[i].row, LV_OBJ_FLAG_HIDDEN);
        const auto& row = rows[i];
        lv_label_set_text(rows_[i].key, row.key);
        lv_label_set_text(rows_[i].action, row.action);
    }
}

void HelpPopup::apply_theme() {
    if (!panel_) {
        return;
    }
    const auto colors = view::palette(view_model_.is_dark_mode());
    lv_obj_set_style_bg_color(panel_, colors.surface, 0);
    lv_obj_set_style_border_color(panel_, colors.border, 0);
    lv_obj_set_style_shadow_color(panel_, lv_color_black(), 0);
    lv_obj_set_style_text_color(title_, colors.text, 0);
    lv_obj_set_style_bg_color(page_badge_, colors.primary, 0);
    lv_obj_set_style_bg_opa(page_badge_, LV_OPA_20, 0);
    lv_obj_set_style_text_color(page_badge_, colors.primary, 0);
    lv_obj_set_style_text_color(footer_, colors.text_disabled, 0);
    for (auto& row : rows_) {
        lv_obj_set_style_text_color(row.key, colors.primary, 0);
        lv_obj_set_style_text_color(row.action, colors.text, 0);
    }
}

void HelpPopup::backdrop_clicked_cb(lv_event_t* event) {
    auto* popup = static_cast<HelpPopup*>(lv_event_get_user_data(event));
    if (popup && lv_event_get_target(event) == popup->core_obj_) {
        popup->hide();
    }
}

void HelpPopup::theme_observer_cb(lv_observer_t* observer, lv_subject_t*) {
    auto* popup = static_cast<HelpPopup*>(lv_observer_get_user_data(observer));
    if (popup) {
        popup->apply_theme();
    }
}

} // namespace view::widgets
