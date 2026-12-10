/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "devices_screen.h"

#include "asset_manager.h"
#include "bindings.h"
#include "catalog.h"
#include "linux_input.h"
#include "pm5_wifi.h"
#include "theme.h"

namespace screen {
namespace {

// The timer ticks fast enough to show a BLE find promptly; USB is rescanned every 3rd tick.
constexpr uint32_t kTickMs = 500;
constexpr unsigned kUsbEveryTicks = 3;
constexpr int32_t kRowHeight = 21;

} // namespace

DevicesScreen::DevicesScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
    platform::set_screen_key_listener(key_cb, this);
}

DevicesScreen::~DevicesScreen() {
    platform::clear_screen_key_listener(key_cb, this);
    if (timer_) {
        lv_timer_delete(timer_);
        timer_ = nullptr;
    }
}

void DevicesScreen::build_content(lv_obj_t* content) {
    view_model().set_title("Select hardware");
    view_model().set_nav_hints({"Exit", "CLI", "My cmds", "Rescan", "Select"});

    auto* list = lv_obj_create(content);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(list, 2, 0);
    lv_obj_set_style_pad_row(list, 1, 0);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);

    const lv_font_t* name_font = assets().load_standard_font(13);
    const lv_font_t* small_font = assets().load_standard_font(11, app::StandardFontWeight::Regular);
    const lv_font_t* status_font = assets().load_standard_font(11);
    if (!name_font) name_font = &lv_font_montserrat_14;
    if (!small_font) small_font = &lv_font_montserrat_12;
    if (!status_font) status_font = &lv_font_montserrat_12;

    const auto& profiles = model::device_profiles();
    rows_.resize(profiles.size());
    row_ports_.assign(profiles.size(), "");
    row_legacy_.assign(profiles.size(), false);
    row_found_.assign(profiles.size(), false);

    for (std::size_t i = 0; i < profiles.size(); ++i) {
        Row& row = rows_[i];
        row.box = lv_obj_create(list);
        lv_obj_remove_style_all(row.box);
        lv_obj_set_size(row.box, LV_PCT(100), kRowHeight);
        lv_obj_set_style_radius(row.box, 4, 0);
        lv_obj_set_style_pad_hor(row.box, 6, 0);
        lv_obj_clear_flag(row.box, LV_OBJ_FLAG_SCROLLABLE);

        row.dot = lv_obj_create(row.box);
        lv_obj_remove_style_all(row.dot);
        lv_obj_set_size(row.dot, 8, 8);
        lv_obj_set_style_radius(row.dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(row.dot, LV_OPA_COVER, 0);
        lv_obj_align(row.dot, LV_ALIGN_LEFT_MID, 0, 0);

        row.name = lv_label_create(row.box);
        lv_label_set_text(row.name, profiles[i].name);
        lv_label_set_long_mode(row.name, LV_LABEL_LONG_DOT);
        lv_obj_set_width(row.name, 128);
        lv_obj_set_style_text_font(row.name, name_font, 0);
        view::set_one_line(row.name);
        lv_obj_align(row.name, LV_ALIGN_LEFT_MID, 14, 0);
        reactive::bind_theme(row.name, view_model().dark_mode_subject(), reactive::ThemeRole::Text);

        row.link = lv_label_create(row.box);
        lv_label_set_long_mode(row.link, LV_LABEL_LONG_DOT);
        lv_obj_set_width(row.link, 76);
        lv_obj_set_style_text_font(row.link, small_font, 0);
        view::set_one_line(row.link);
        lv_obj_align(row.link, LV_ALIGN_LEFT_MID, 146, 0);

        row.status = lv_label_create(row.box);
        lv_label_set_long_mode(row.status, LV_LABEL_LONG_CLIP);
        lv_obj_set_width(row.status, 74);
        lv_obj_set_style_text_align(row.status, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_style_text_font(row.status, status_font, 0);
        lv_obj_align(row.status, LV_ALIGN_RIGHT_MID, 0, 0);
    }

    // Settings, always the last row.
    settings_row_.box = lv_obj_create(list);
    lv_obj_remove_style_all(settings_row_.box);
    lv_obj_set_size(settings_row_.box, LV_PCT(100), kRowHeight);
    lv_obj_set_style_radius(settings_row_.box, 4, 0);
    lv_obj_set_style_pad_hor(settings_row_.box, 6, 0);
    lv_obj_clear_flag(settings_row_.box, LV_OBJ_FLAG_SCROLLABLE);

    settings_row_.name = lv_label_create(settings_row_.box);
    lv_label_set_text(settings_row_.name, "Settings");
    lv_obj_set_style_text_font(settings_row_.name, name_font, 0);
    lv_obj_align(settings_row_.name, LV_ALIGN_LEFT_MID, 0, 0);
    reactive::bind_theme(settings_row_.name, view_model().dark_mode_subject(), reactive::ThemeRole::Text);

    settings_row_.status = lv_label_create(settings_row_.box);
    lv_label_set_text(settings_row_.status, ">");
    lv_obj_set_style_text_font(settings_row_.status, status_font, 0);
    lv_obj_align(settings_row_.status, LV_ALIGN_RIGHT_MID, 0, 0);
    reactive::bind_theme(settings_row_.status, view_model().dark_mode_subject(), reactive::ThemeRole::Text);

    rescan();
    start_ble_scan();
    timer_ = lv_timer_create(timer_cb, kTickMs, this);
}

void DevicesScreen::start_ble_scan() {
    std::string error;
    if (!ble_.start(error)) {
        view_model().show_notice("BLE scan: " + error, viewmodel::NoticeTone::Warning);
    }
    refresh_rows();
}

void DevicesScreen::rescan() {
    ports_ = platform::scan_usb_serial_ports();
    refresh_wifi();
    refresh_rows();
}

void DevicesScreen::refresh_wifi() {
    wifi_configured_ = platform::load_pm5_wifi_config(wifi_config_);
    hotspot_on_ = wifi_configured_ && platform::hotspot_active();
    wifi_seen_ = false;
    wifi_ip_.clear();
    if (!wifi_configured_) {
        return;
    }
    wifi_ip_ = platform::pm5_wifi_address(wifi_config_, &wifi_seen_);
    wifi_seen_ = wifi_seen_ && hotspot_on_;
    if (hotspot_on_) {
        // Keeps the neighbour table fresh, so the next rescan sees the PM5 come and go.
        platform::nudge_pm5(wifi_ip_);
    }
}

void DevicesScreen::refresh_rows() {
    const auto colors = view::palette(view_model().is_dark_mode());
    const auto& profiles = model::device_profiles();

    for (std::size_t i = 0; i < rows_.size(); ++i) {
        const auto& profile = profiles[i];
        std::string port;
        bool legacy = false;

        for (const auto& candidate : ports_) {
            const auto kind = platform::classify(candidate);
            if (profile.kind == model::DeviceKind::Proxmark3 &&
                (kind == platform::UsbPortKind::Proxmark3 ||
                 kind == platform::UsbPortKind::Proxmark3Legacy)) {
                port = candidate.path;
                legacy = kind == platform::UsbPortKind::Proxmark3Legacy;
                break;
            }
            if (profile.kind == model::DeviceKind::Pn532 &&
                kind == platform::UsbPortKind::SerialBridge) {
                port = candidate.path;
                break;
            }
        }

        // PM5 over BLE: the first Proxmark heard in the last scan.
        bool ble_scanning = false;
        bool ble_off = false;
        if (profile.kind == model::DeviceKind::Proxmark5Ble) {
            if (!ble_.found().empty()) {
                port = platform::ble_port(ble_.found().front().address);
            }
            ble_scanning = port.empty() && ble_.running();
            ble_off = port.empty() && ble_.finished() && !ble_.bluetooth_ok();
        }

        // PM5 over Wi-Fi: its saved address, once set up (also while the hotspot is off, so
        // its presets can switch the hotspot on).
        if (profile.kind == model::DeviceKind::Proxmark5Wifi && wifi_configured_ &&
            !wifi_ip_.empty()) {
            port = platform::wifi_port(wifi_ip_);
        }

        const char* status = "NOT FOUND";
        lv_color_t status_color = colors.text_disabled;
        lv_color_t dot_color = colors.text_disabled;
        bool found = !port.empty();

        if (profile.kind == model::DeviceKind::Proxmark5Wifi) {
            found = hotspot_on_ && wifi_seen_;
            if (!wifi_configured_) {
                status = "NOT SET UP";
            }
            else if (!hotspot_on_) {
                status = "HOTSPOT OFF";
                status_color = colors.warning;
                dot_color = status_color;
            }
            else if (found) {
                status = "FOUND";
                status_color = colors.success;
                dot_color = status_color;
            }
        }
        else if (profile.kind == model::DeviceKind::Pn532) {
            // The PN532 works (its own read/write/copy screen), but we only say "USB SEEN"
            // for a serial bridge since the chip can't be confirmed from the port alone.
            if (!port.empty()) {
                status = "USB SEEN";
                status_color = colors.info;
                dot_color = status_color;
            }
        }
        else if (!profile.available) {
            // Still to come. "SOON™" (U+2122 in UTF-8; Noto Sans CJK has the glyph).
            // A nod for those in the know.
            status = "SOON\xE2\x84\xA2";
            port.clear();
        }
        else if (!port.empty()) {
            status = legacy ? "OLD FW" : "FOUND";
            status_color = legacy ? colors.warning : colors.success;
            dot_color = status_color;
        }
        else if (ble_scanning) {
            status = "SCANNING";
            status_color = colors.info;
            dot_color = status_color;
        }
        else if (ble_off) {
            status = "BT OFF";
            status_color = colors.warning;
            dot_color = status_color;
        }

        // Keep the seen bridge port for PN532 too (its row stays "USB SEEN", not FOUND),
        // so the PN532 screen can open on it.
        row_ports_[i] =
            (profile.available || profile.kind == model::DeviceKind::Pn532) ? port : std::string();
        row_legacy_[i] = legacy;
        row_found_[i] = !row_ports_[i].empty() && found;

        // "ttyACM0" for USB; "BLE <end of address>" for BLE and the address for Wi-Fi (the
        // name already says which).
        std::string link = port.empty() ? profile.link : platform::port_label(port);
        if (platform::is_ble_port(port)) {
            link = port.size() > 8 ? port.substr(port.size() - 8) : port;
        }
        else if (platform::is_wifi_port(port)) {
            link = platform::wifi_port_address(port);
        }
        lv_label_set_text(rows_[i].link, link.c_str());
        lv_obj_set_style_text_color(rows_[i].link, colors.text_disabled, 0);
        lv_label_set_text(rows_[i].status, status);
        lv_obj_set_style_text_color(rows_[i].status, status_color, 0);
        lv_obj_set_style_bg_color(rows_[i].dot, dot_color, 0);
    }

    // Start on the first usable device that is plugged in.
    if (!selection_initialized_) {
        selection_initialized_ = true;
        for (std::size_t i = 0; i < row_found_.size(); ++i) {
            if (row_found_[i]) {
                selected_ = i;
                break;
            }
        }
    }

    highlight_selection();
}

void DevicesScreen::highlight_selection() {
    const auto colors = view::palette(view_model().is_dark_mode());
    // Index rows_.size() is the Settings row.
    for (std::size_t i = 0; i <= rows_.size(); ++i) {
        lv_obj_t* box = i < rows_.size() ? rows_[i].box : settings_row_.box;
        if (!box) {
            continue;
        }
        const bool is_selected = i == selected_;
        lv_obj_set_style_bg_color(box, colors.primary, 0);
        lv_obj_set_style_bg_opa(box, is_selected ? LV_OPA_20 : LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_side(box, LV_BORDER_SIDE_LEFT, 0);
        lv_obj_set_style_border_color(box, colors.primary, 0);
        lv_obj_set_style_border_width(box, is_selected ? 3 : 0, 0);
        if (is_selected) {
            lv_obj_scroll_to_view(box, LV_ANIM_OFF);
        }
    }
}

void DevicesScreen::move(int delta) {
    const auto count = static_cast<int>(rows_.size() + 1);  // + Settings
    const int next = (static_cast<int>(selected_) + delta + count) % count;
    selected_ = static_cast<std::size_t>(next);
    highlight_selection();
}

void DevicesScreen::activate() {
    const auto& profiles = model::device_profiles();
    if (selected_ == rows_.size()) {
        view_model().show_settings_page();
        return;
    }
    if (selected_ >= profiles.size()) {
        return;
    }
    const auto& profile = profiles[selected_];

    // PN532 is a simple read/write/copy backend; it opens on a seen USB-serial bridge.
    if (profile.kind == model::DeviceKind::Pn532) {
        if (row_ports_[selected_].empty()) {
            view_model().show_notice("No PN532 seen. Plug the board into USB-C, then 7.",
                                     viewmodel::NoticeTone::Warning);
            return;
        }
        view_model().select_device(selected_, row_ports_[selected_]);
        view_model().show_pn532_page();
        return;
    }

    if (!profile.available) {
        view_model().show_notice(std::string(profile.name) + ": coming in a later version",
                                 viewmodel::NoticeTone::Warning);
        return;
    }
    if (profile.kind == model::DeviceKind::Proxmark5Wifi) {
        if (row_ports_[selected_].empty()) {
            view_model().show_notice("Set it up first: Proxmark 5 (BLE) > Set up & connect Wi-Fi",
                                     viewmodel::NoticeTone::Warning);
            return;
        }
        if (!hotspot_on_) {
            view_model().show_notice("Hotspot is off: run Hotspot on (first preset)",
                                     viewmodel::NoticeTone::Info);
        }
        else if (!row_found_[selected_]) {
            view_model().show_notice("PM5 not seen on the hotspot yet. Is it on?",
                                     viewmodel::NoticeTone::Info);
        }
        view_model().select_device(selected_, row_ports_[selected_]);
        view_model().show_presets_page();
        return;
    }
    if (row_ports_[selected_].empty()) {
        if (profile.kind == model::DeviceKind::Proxmark5Ble) {
            if (ble_.running()) {
                view_model().show_notice("Looking for the Proxmark 5 over BLE...",
                                         viewmodel::NoticeTone::Info);
            }
            else if (ble_.finished() && !ble_.bluetooth_ok()) {
                view_model().show_notice("Bluetooth is off or missing on this device",
                                         viewmodel::NoticeTone::Warning);
            }
            else {
                view_model().show_notice("No Proxmark 5 heard. Wake it (button), then 7.",
                                         viewmodel::NoticeTone::Warning);
            }
            return;
        }
        view_model().show_notice("No Proxmark3 found. Plug it in via USB.",
                                 viewmodel::NoticeTone::Warning);
        return;
    }
    if (row_legacy_[selected_]) {
        view_model().show_notice("Old firmware: update to Iceman for full support",
                                 viewmodel::NoticeTone::Warning);
    }

    view_model().select_device(selected_, row_ports_[selected_]);
    view_model().show_presets_page();
}

std::size_t DevicesScreen::proxmark_row(std::size_t preferred) const {
    const auto& profiles = model::device_profiles();
    const auto drives_client = [&](std::size_t i) {
        return i < profiles.size() && i < row_ports_.size() && !row_ports_[i].empty() &&
               (profiles[i].kind == model::DeviceKind::Proxmark3 ||
                profiles[i].kind == model::DeviceKind::Proxmark5Ble ||
                profiles[i].kind == model::DeviceKind::Proxmark5Wifi);
    };
    if (drives_client(preferred)) {
        return preferred;
    }
    // Not the highlighted row: only one that is actually there (the Wi-Fi row keeps its
    // saved address while the hotspot is off).
    for (std::size_t i = 0; i < row_ports_.size(); ++i) {
        if (drives_client(i) && row_found_[i]) {
            return i;
        }
    }
    return row_ports_.size();
}

void DevicesScreen::open_my_commands() {
    // Use a plugged-in Proxmark if there is one (never the PN532); managing the list works
    // without one. Clear the port otherwise, so saved commands don't run on another reader.
    const std::size_t index = proxmark_row(selected_);
    if (index < row_ports_.size()) {
        view_model().select_device(index, row_ports_[index]);
    }
    else {
        view_model().select_device(selected_, "");
    }
    view_model().show_my_commands_page();
}

void DevicesScreen::open_console() {
    // The highlighted Proxmark if it is plugged in, otherwise the first one found. The console
    // drives the Proxmark client, so it never opens on the PN532 or another non-Proxmark reader.
    const std::size_t index = proxmark_row(selected_);
    if (index >= row_ports_.size()) {
        view_model().show_notice("No Proxmark found (USB, BLE or Wi-Fi)",
                                 viewmodel::NoticeTone::Warning);
        return;
    }
    view_model().select_device(index, row_ports_[index]);
    view_model().show_console_page();
}

bool DevicesScreen::handle_key(uint32_t key) {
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
        case '5':
            open_console();
            return true;
        case '6':
            open_my_commands();
            return true;
        case '7':
            rescan();
            start_ble_scan();
            view_model().show_notice("Rescanning USB and BLE", viewmodel::NoticeTone::Info);
            return true;
        case '8':
        case LV_KEY_ENTER:
            activate();
            return true;
        case '4':
            view_model().request_quit();
            return true;
        default:
            return false;
    }
}

bool DevicesScreen::key_cb(uint32_t key, void* user_data) {
    auto* self = static_cast<DevicesScreen*>(user_data);
    return self && self->handle_key(key);
}

void DevicesScreen::timer_cb(lv_timer_t* timer) {
    auto* self = static_cast<DevicesScreen*>(lv_timer_get_user_data(timer));
    if (!self) {
        return;
    }
    self->ble_.poll();
    if (++self->tick_ % kUsbEveryTicks == 0) {
        self->rescan();
    }
    else {
        self->refresh_rows();
    }
}

} // namespace screen
