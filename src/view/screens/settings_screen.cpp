/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "settings_screen.h"

#include "asset_manager.h"
#include "bindings.h"
#include "linux_input.h"
#include "pm3_runner.h"
#include "theme.h"

#ifndef APP_VERSION
#define APP_VERSION "dev"
#endif

namespace screen {
namespace {

constexpr int32_t kRowHeight = 22;

const char* item_name(int index) {
    static const char* const kNames[] = {"Dark mode", "Proxmark3 client", "Proxmark3 firmware",
                                         "Credits", "About"};
    return kNames[index];
}

} // namespace

SettingsScreen::SettingsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
    platform::set_screen_key_listener(key_cb, this);
}

SettingsScreen::~SettingsScreen() {
    platform::clear_screen_key_listener(key_cb, this);
}

void SettingsScreen::build_content(lv_obj_t* content) {
    view_model().set_title("Settings");
    view_model().set_nav_hints({"Back", "", "", "", "Change"});
    client_path_ = platform::Pm3Runner::find_client();
    // The image bundled today; the flash screen picks the one for the device's model.
    if (platform::Pm3Runner::find_firmware("PM3GENERIC", &firmware_version_).empty()) {
        firmware_version_.clear();
    }
    else if (firmware_version_.empty()) {
        firmware_version_ = "Bundled";
    }

    auto* list = lv_obj_create(content);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(list, 2, 0);
    lv_obj_set_style_pad_row(list, 1, 0);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);

    const lv_font_t* name_font = assets().load_standard_font(13);
    const lv_font_t* value_font = assets().load_standard_font(12, app::StandardFontWeight::Regular);
    if (!name_font) name_font = &lv_font_montserrat_14;
    if (!value_font) value_font = &lv_font_montserrat_12;

    const Item items[] = {Item::DarkMode, Item::Pm3Client, Item::Firmware, Item::Credits,
                          Item::About};
    for (const Item item : items) {
        Row row{item};
        row.box = lv_obj_create(list);
        lv_obj_remove_style_all(row.box);
        lv_obj_set_size(row.box, LV_PCT(100), kRowHeight);
        lv_obj_set_style_radius(row.box, 4, 0);
        lv_obj_set_style_pad_hor(row.box, 6, 0);
        lv_obj_clear_flag(row.box, LV_OBJ_FLAG_SCROLLABLE);

        row.name = lv_label_create(row.box);
        lv_label_set_text(row.name, item_name(static_cast<int>(item)));
        lv_obj_set_style_text_font(row.name, name_font, 0);
        lv_obj_align(row.name, LV_ALIGN_LEFT_MID, 0, 0);
        reactive::bind_theme(row.name, view_model().dark_mode_subject(), reactive::ThemeRole::Text);

        row.value = lv_label_create(row.box);
        lv_label_set_long_mode(row.value, LV_LABEL_LONG_DOT);
        lv_obj_set_width(row.value, 150);
        lv_obj_set_style_text_align(row.value, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_style_text_font(row.value, value_font, 0);
        lv_obj_align(row.value, LV_ALIGN_RIGHT_MID, 0, 0);

        rows_.push_back(row);
    }

    refresh();

    // Ignore the current value: LVGL calls observers once when they are added.
    last_back_request_ = lv_subject_get_int(view_model().back_request_subject());
    reactive::observe_obj(content, view_model().back_request_subject(), back_cb, this);
}

std::string SettingsScreen::value_text(Item item) {
    switch (item) {
        case Item::DarkMode:
            return view_model().is_dark_mode() ? "On" : "Off";
        case Item::Pm3Client:
            if (client_path_.empty()) {
                return "Not found";
            }
            if (client_path_.rfind("/usr/share/cardpmzero/", 0) == 0) {
                return "Bundled (Iceman)";
            }
            return client_path_;
        case Item::Firmware:
            return firmware_version_.empty() ? "Not in this build" : firmware_version_;
        case Item::Credits:
            return "Iceman & RRG team";
        case Item::About:
            return std::string("v") + APP_VERSION + "  XEMON at XLab42";
    }
    return {};
}

void SettingsScreen::refresh() {
    const auto colors = view::palette(view_model().is_dark_mode());
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        auto& row = rows_[i];
        const bool is_selected = i == selected_;
        lv_label_set_text(row.value, value_text(row.item).c_str());

        lv_color_t value_color = colors.text_disabled;
        if (row.item == Item::DarkMode) {
            value_color = colors.primary;
        }
        else if (row.item == Item::Pm3Client) {
            value_color = client_path_.empty() ? colors.warning : colors.success;
        }
        else if (row.item == Item::Firmware) {
            value_color = firmware_version_.empty() ? colors.warning : colors.primary;
        }
        lv_obj_set_style_text_color(row.value, value_color, 0);

        lv_obj_set_style_bg_color(row.box, colors.primary, 0);
        lv_obj_set_style_bg_opa(row.box, is_selected ? LV_OPA_20 : LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_side(row.box, LV_BORDER_SIDE_LEFT, 0);
        lv_obj_set_style_border_color(row.box, colors.primary, 0);
        lv_obj_set_style_border_width(row.box, is_selected ? 3 : 0, 0);
    }
    if (selected_ < rows_.size()) {
        lv_obj_scroll_to_view(rows_[selected_].box, LV_ANIM_OFF);
    }
}

void SettingsScreen::move(int delta) {
    if (rows_.empty()) {
        return;
    }
    const auto count = static_cast<int>(rows_.size());
    selected_ = static_cast<std::size_t>((static_cast<int>(selected_) + delta + count) % count);
    refresh();
}

void SettingsScreen::activate() {
    if (selected_ >= rows_.size()) {
        return;
    }
    switch (rows_[selected_].item) {
        case Item::DarkMode:
            // Saved to ~/.config/cardpmzero/ by the app's dark mode observer.
            view_model().toggle_dark_mode();
            refresh();
            break;
        case Item::Pm3Client:
            client_path_ = platform::Pm3Runner::find_client();
            refresh();
            view_model().show_notice(client_path_.empty() ? "Proxmark3 client not found"
                                                          : client_path_,
                                     client_path_.empty() ? viewmodel::NoticeTone::Warning
                                                          : viewmodel::NoticeTone::Info);
            break;
        case Item::Firmware:
            if (firmware_version_.empty()) {
                view_model().show_notice("This build has no Proxmark3 firmware image",
                                         viewmodel::NoticeTone::Warning);
            }
            else {
                view_model().show_flash_page();
            }
            break;
        case Item::Credits:
            view_model().show_notice("Proxmark3 software by Iceman & the RRG team\n"
                                     "github.com/RfidResearchGroup/proxmark3",
                                     viewmodel::NoticeTone::Info);
            break;
        case Item::About:
            view_model().show_notice("Card_PM_Zero, MIT license", viewmodel::NoticeTone::Info);
            break;
    }
}

bool SettingsScreen::handle_key(uint32_t key) {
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
            activate();
            return true;
        case '4':
            view_model().show_devices_page();
            return true;
        default:
            return false;
    }
}

bool SettingsScreen::key_cb(uint32_t key, void* user_data) {
    auto* self = static_cast<SettingsScreen*>(user_data);
    return self && self->handle_key(key);
}

void SettingsScreen::back_cb(lv_observer_t* observer, lv_subject_t* subject) {
    auto* self = static_cast<SettingsScreen*>(lv_observer_get_user_data(observer));
    if (!self) {
        return;
    }
    const int32_t value = lv_subject_get_int(subject);
    if (value == self->last_back_request_) {
        return;
    }
    self->last_back_request_ = value;
    self->view_model().show_devices_page();
}

} // namespace screen
