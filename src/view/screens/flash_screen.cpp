/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "flash_screen.h"

#include "asset_manager.h"
#include "bindings.h"
#include "linux_input.h"
#include "theme.h"
#include "ble_scan.h"
#include "pm5_wifi.h"
#include "usb_scan.h"

namespace screen {
namespace {

constexpr uint32_t kPollMs = 60;
constexpr int32_t kStatusHeight = 16;
constexpr int32_t kScrollStep = 60;
constexpr std::size_t kMaxLog = 32000;
// After a flash the Proxmark reboots and comes back on USB; the client then waits for
// the port by itself (-w), this only avoids catching it mid-reboot.
constexpr auto kSettleTime = std::chrono::milliseconds(1500);
// The only image this app bundles (PM3 Easy / generic); also the one a recovery flash uses.
constexpr const char* kGenericPlatform = "PM3GENERIC";
constexpr const char* kMonoFont = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf";

} // namespace

FlashScreen::FlashScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
    platform::set_screen_key_listener(key_cb, this);
}

FlashScreen::~FlashScreen() {
    platform::clear_screen_key_listener(key_cb, this);
    if (timer_) {
        lv_timer_delete(timer_);
        timer_ = nullptr;
    }
    // Waits for a running flash instead of stopping it (see Pm3Runner::cancel).
    runner_.cancel();
    view_model().set_exit_blocked(false);
}

void FlashScreen::build_content(lv_obj_t* content) {
    view_model().set_title("Proxmark3 firmware");

    const lv_font_t* mono = assets().load_font(kMonoFont, 11);
    if (!mono) mono = assets().load_standard_font(11, app::StandardFontWeight::Regular);
    if (!mono) mono = &lv_font_montserrat_12;
    const lv_font_t* status_font = assets().load_standard_font(13);
    if (!status_font) status_font = &lv_font_montserrat_14;

    status_label_ = lv_label_create(content);
    lv_obj_set_size(status_label_, LV_PCT(100), kStatusHeight);
    lv_label_set_long_mode(status_label_, LV_LABEL_LONG_DOT);
    lv_obj_set_style_pad_hor(status_label_, 3, 0);
    lv_obj_set_style_text_font(status_label_, status_font, 0);
    lv_obj_align(status_label_, LV_ALIGN_TOP_LEFT, 0, 0);

    scroll_ = lv_obj_create(content);
    lv_obj_remove_style_all(scroll_);
    lv_obj_set_size(scroll_, LV_PCT(100),
                    view::kScreenHeight - view::kTitleBarHeight - view::kNavBarHeight - kStatusHeight);
    lv_obj_align(scroll_, LV_ALIGN_TOP_LEFT, 0, kStatusHeight);
    lv_obj_set_style_pad_hor(scroll_, 3, 0);
    lv_obj_set_scroll_dir(scroll_, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(scroll_, LV_SCROLLBAR_MODE_ACTIVE);

    text_label_ = lv_label_create(scroll_);
    lv_obj_set_width(text_label_, LV_PCT(100));
    lv_label_set_long_mode(text_label_, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(text_label_, mono, 0);
    reactive::bind_theme(text_label_, view_model().dark_mode_subject(), reactive::ThemeRole::Text);

    last_back_request_ = lv_subject_get_int(view_model().back_request_subject());
    reactive::observe_obj(content, view_model().back_request_subject(), back_cb, this);
    timer_ = lv_timer_create(timer_cb, kPollMs, this);

    // Flashing is USB only (a BLE or Wi-Fi link drops too easily for a flash) and only ever to
    // a real Proxmark: use the selected device if it is one, otherwise fall back to the first
    // Proxmark on USB. This keeps `hw version` and a flash off a PN532 or any other reader.
    ble_selected_ = platform::is_ble_port(view_model().selected_port()) ||
                    platform::is_wifi_port(view_model().selected_port());
    const std::string preferred = ble_selected_ ? std::string() : view_model().selected_port();
    port_ = platform::find_proxmark_port(preferred);
    if (port_.empty()) {
        set_state(State::NoDevice);
    }
    else {
        start_check();
    }
}

std::string FlashScreen::device_block() {
    std::string text;
    text += "Proxmark3  " + (info_.model.empty() ? std::string("?") : info_.model) + " on " +
            platform::port_label(port_) + "\n";
    text += "Running    " + (info_.os_version.empty() ? std::string("?") : info_.os_version) + "\n";
    text += "This app   " + (image_version_.empty() ? std::string("-") : image_version_);
    if (!image_platform_.empty()) {
        text += " (" + image_platform_ + ")";
    }
    text += "\n";
    return text;
}

bool FlashScreen::can_flash() {
    return !image_path_.empty() && !port_.empty();
}

void FlashScreen::start_check() {
    output_.clear();
    log_.clear();
    info_ = model::Pm3Info{};
    image_path_.clear();
    image_version_.clear();
    image_platform_.clear();
    flash_id_serial_ = false;
    std::string error;
    if (!runner_.start(port_, "hw version", error)) {
        log_ = error + "\n";
        set_state(State::NoAnswer);
        return;
    }
    set_state(State::Checking);
}

void FlashScreen::finish_check() {
    const bool answered = model::parse_hw_version(output_, info_);
    // An "iceman__<id>" USB serial means a board with external flash (RDV4, PM5, iCopy-X,
    // Ultimate), never a plain generic one: the generic image is not offered to it either way.
    flash_id_serial_ = model::serial_has_flash_id(platform::usb_serial_of(port_));
    if (!answered) {
        // Maybe the firmware is broken: offer the bundled image for a recovery flash, but
        // only to what may be a generic PM3.
        log_ = output_;
        if (!flash_id_serial_) {
            image_platform_ = kGenericPlatform;
            image_path_ = platform::Pm3Runner::find_firmware(image_platform_, &image_version_);
        }
        set_state(State::NoAnswer);
        return;
    }
    image_platform_ = info_.platform;
    if (flash_id_serial_ && image_platform_ == kGenericPlatform) {
        image_platform_.clear();  // says PM3 GENERIC, but has external flash: not that board
    }
    image_path_ = platform::Pm3Runner::find_firmware(image_platform_, &image_version_);
    set_state(image_path_.empty() ? State::NoImage : State::Ready);
}

void FlashScreen::start_flash() {
    if (!can_flash()) {
        return;
    }
    // The port may hold another board by now (the recovery steps replug it). If its serial
    // shows external flash, read it again instead: the check decides what may be offered.
    if (image_platform_ == kGenericPlatform &&
        model::serial_has_flash_id(platform::usb_serial_of(port_))) {
        view_model().show_notice("The Proxmark changed: checking it again.",
                                 viewmodel::NoticeTone::Warning);
        start_check();
        return;
    }
    log_.clear();
    message_.clear();
    std::string error;
    if (!runner_.start_flash(port_, image_path_, error)) {
        log_ = error + "\n";
        exit_code_ = -1;
        message_ = "Could not start the flash.";
        set_state(State::Failed);
        return;
    }
    view_model().set_exit_blocked(true);
    set_state(State::Flashing);
}

void FlashScreen::start_verify() {
    output_.clear();
    std::string error;
    // -w: the client waits for the port to come back after the reboot.
    if (!runner_.start(port_, "hw version", error, true)) {
        message_ = "Flashed. Could not check it: " + error;
        message_warns_ = true;
        set_state(State::Done);
        return;
    }
    set_state(State::Verifying);
}

void FlashScreen::finish_verify() {
    model::Pm3Info after;
    if (!model::parse_hw_version(output_, after)) {
        message_ = "Flashed. The Proxmark3 did not answer yet:\nreplug it, then press 7 to check.";
        message_warns_ = true;
    }
    else if (!image_version_.empty() && !model::same_firmware(after.os_version, image_version_)) {
        message_ = "Flashed, but the Proxmark3 reports\n" + after.os_version + ".";
        message_warns_ = true;
        info_ = after;
    }
    else {
        message_ = "The Proxmark3 now runs\n" + after.os_version + ".";
        message_warns_ = false;
        info_ = after;
    }
    set_state(State::Done);
}

void FlashScreen::set_state(State state) {
    state_ = state;
    switch (state) {
        case State::Ready:
        case State::NoAnswer:
            view_model().set_nav_hints({"Back", "", "", "Check", can_flash() ? "Flash" : ""});
            break;
        case State::NoImage:
        case State::Done:
            view_model().set_nav_hints({"Back", "", "", "Check", ""});
            break;
        case State::Failed:
            view_model().set_nav_hints({"Back", "", "", "Check", can_flash() ? "Retry" : ""});
            break;
        case State::Confirm:
            view_model().set_nav_hints({"Cancel", "", "", "", "Confirm"});
            break;
        case State::Flashing:
        case State::Settling:
        case State::Verifying:
            view_model().set_nav_hints({"", "", "", "", ""});
            break;
        case State::NoDevice:
        case State::Checking:
            view_model().set_nav_hints({"Back", "", "", "", ""});
            break;
    }
    render();
}

void FlashScreen::render() {
    const auto colors = view::palette(view_model().is_dark_mode());
    std::string status;
    lv_color_t status_color = colors.info;
    std::string text;
    bool follow_log = false;  // keep the end of the log in view

    switch (state_) {
        case State::NoDevice:
            status = ble_selected_ ? "Flashing needs USB" : "No Proxmark on USB";
            status_color = colors.warning;
            text = ble_selected_ ? "A wireless device is selected. Plug the\n"
                                   "Proxmark in by cable, pick it under\n"
                                   "Proxmark 3/5 (USB), then come back here.\n"
                                 : "No Proxmark3 was found on USB. Plug one\n"
                                   "in by cable (any selected reader that is\n"
                                   "not a Proxmark is ignored here).\n";
            break;
        case State::Checking:
            status = "Reading the Proxmark3...";
            text = "Asking for its model and firmware\nversion (hw version).\n";
            break;
        case State::Ready: {
            const bool same = model::same_firmware(info_.os_version, image_version_);
            status = same ? "Same version as this app" : "Firmware differs from this app";
            status_color = same ? colors.success : colors.warning;
            text = device_block() + "\n";
            if (same) {
                text += "It already runs this version: flashing\nre-installs it.\n\n";
            }
            text += "ENTER flashes the OS (the bootloader is\n"
                    "not touched). Keep the Proxmark plugged\n"
                    "in and the Cardputer on until Done.\n"
                    "7 checks again.\n";
            break;
        }
        case State::NoImage:
            status = "No firmware for this model";
            status_color = colors.warning;
            if (info_.fpga_mismatch) {
                // "PM3 GENERIC" by name, but not the FPGA the bundled image is built for.
                text = device_block() + "\n" +
                       "Its FPGA does not match this app's\n"
                       "image (the client reports a chip\n"
                       "mismatch: iCopy-X or PM3 Ultimate?).\n"
                       "Flash it from a computer instead.\n";
            }
            else if (flash_id_serial_ && info_.platform == kGenericPlatform) {
                // "PM3 GENERIC" by name, but a firmware built with external flash.
                text = device_block() + "\n" +
                       "Its USB serial shows external flash,\n"
                       "so it is not a plain generic board.\n"
                       "Flash it from a computer instead.\n";
            }
            else {
                text = device_block() + "\n" + "This app has no firmware for " +
                       (info_.platform.empty() ? info_.model : info_.platform) +
                       ".\nFlash it from a computer instead.\n";
            }
            break;
        case State::NoAnswer:
            status = "The Proxmark3 did not answer";
            status_color = colors.error;
            text = "Check the cable and that the right\ndevice is selected, then press 7.\n\n";
            if (flash_id_serial_) {
                text += "Its USB serial shows external flash\n"
                        "(RDV4, PM5, iCopy-X, Ultimate): this\n"
                        "app has no recovery firmware for it.\n"
                        "Use a computer.\n";
            }
            else if (can_flash()) {
                // A device that does not answer cannot be identified: iCopy-X / PM3 Ultimate
                // firmware older than the client looks the same here, and this image carries
                // the wrong FPGA bitstream for them. Only the person can tell.
                text += "Broken firmware? Recovery flash (" + image_platform_ +
                        ",\nProxmark3 Easy / generic only, never\n"
                        "an iCopy-X or PM3 Ultimate):\n"
                        "1. Unplug the Proxmark3.\n"
                        "2. Hold its button, plug it back in.\n"
                        "3. Keep holding; press ENTER twice.\n"
                        "4. Release the button when Done.\n";
            }
            text += "\n" + log_;
            break;
        case State::Confirm:
            status = "Flash now?";
            status_color = colors.warning;
            text = device_block() + "\n" + "ENTER again flashes " + image_version_ +
                   "\nto the Proxmark3. ESC cancels.\n";
            break;
        case State::Flashing:
            status = runner_.status_text();
            status_color = colors.warning;
            text = log_ + runner_.partial_line();
            follow_log = true;
            break;
        case State::Settling:
        case State::Verifying:
            status = "Checking the new firmware...";
            text = log_;
            follow_log = true;
            break;
        case State::Done:
            status = message_warns_ ? "Done, see below" : "Done";
            status_color = message_warns_ ? colors.warning : colors.success;
            text = message_ + "\n\n" + log_;
            break;
        case State::Failed:
            status = "Flash failed (exit " + std::to_string(exit_code_) + ")";
            status_color = colors.error;
            text = (message_.empty() ? std::string() : message_ + "\n") +
                   "The log is below. If the Proxmark3 no\n"
                   "longer answers: unplug it, hold its\n"
                   "button, plug it back in, keep holding,\n"
                   "press ENTER twice.\n\n" + log_;
            break;
    }

    lv_label_set_text(status_label_, status.c_str());
    lv_obj_set_style_text_color(status_label_, status_color, 0);
    lv_label_set_text(text_label_, text.c_str());
    lv_obj_update_layout(scroll_);
    lv_obj_scroll_to_y(scroll_, follow_log ? LV_COORD_MAX : 0, LV_ANIM_OFF);
}

void FlashScreen::poll() {
    if (state_ == State::Settling) {
        if (std::chrono::steady_clock::now() - settle_started_ >= kSettleTime) {
            start_verify();
        }
        return;
    }
    if (!runner_.running()) {
        return;
    }

    std::string chunk;
    int exit_code = 0;
    const bool finished = runner_.poll(chunk, exit_code);

    switch (state_) {
        case State::Checking:
            output_ += chunk;
            if (finished) {
                finish_check();
            }
            return;
        case State::Verifying:
            output_ += chunk;
            if (finished) {
                finish_verify();
            }
            return;
        case State::Flashing:
            log_ += chunk;
            if (log_.size() > kMaxLog) {
                log_.erase(0, log_.size() - kMaxLog);
            }
            if (finished) {
                view_model().set_exit_blocked(false);
                exit_code_ = exit_code;
                if (exit_code == 0) {
                    settle_started_ = std::chrono::steady_clock::now();
                    set_state(State::Settling);
                }
                else {
                    set_state(State::Failed);
                }
                return;
            }
            // Repaint for new lines, growing progress dots, or the elapsed time.
            if (!chunk.empty() || runner_.partial_line().size() != shown_partial_ ||
                runner_.elapsed_seconds() != shown_seconds_) {
                shown_partial_ = runner_.partial_line().size();
                shown_seconds_ = runner_.elapsed_seconds();
                render();
            }
            return;
        default:
            return;
    }
}

void FlashScreen::go_back() {
    switch (state_) {
        case State::Flashing:
            view_model().show_notice("Flashing. Don't unplug; it ends by itself.",
                                     viewmodel::NoticeTone::Warning);
            return;
        case State::Confirm:
            set_state(before_confirm_);
            return;
        default:
            break;
    }
    view_model().show_settings_page();
}

void FlashScreen::scroll(int direction) {
    lv_obj_scroll_by_bounded(scroll_, 0, direction * kScrollStep, LV_ANIM_OFF);
}

bool FlashScreen::handle_key(uint32_t key) {
    // Arrows (and F / X) scroll the text in every state, like the CLI.
    switch (key) {
        case 'f':
        case 'F':
        case LV_KEY_UP:
        case LV_KEY_LEFT:
            scroll(1);
            return true;
        case 'x':
        case 'X':
        case LV_KEY_DOWN:
        case LV_KEY_RIGHT:
            scroll(-1);
            return true;
        default:
            break;
    }

    if (state_ == State::Flashing) {
        return true;  // nothing interrupts a flash
    }

    switch (key) {
        case '4':
            go_back();
            return true;
        case '7':
            if ((state_ == State::Ready || state_ == State::NoImage || state_ == State::NoAnswer ||
                 state_ == State::Done || state_ == State::Failed) &&
                !port_.empty()) {
                start_check();
            }
            return true;
        case '8':
        case LV_KEY_ENTER:
            if (state_ == State::Confirm) {
                start_flash();
            }
            else if ((state_ == State::Ready || state_ == State::NoAnswer || state_ == State::Failed) &&
                     can_flash()) {
                before_confirm_ = state_;
                set_state(State::Confirm);
            }
            return true;
        default:
            return true;  // number keys must not reach the nav bar here
    }
}

bool FlashScreen::key_cb(uint32_t key, void* user_data) {
    auto* self = static_cast<FlashScreen*>(user_data);
    return self && self->handle_key(key);
}

void FlashScreen::timer_cb(lv_timer_t* timer) {
    auto* self = static_cast<FlashScreen*>(lv_timer_get_user_data(timer));
    if (self) {
        self->poll();
    }
}

void FlashScreen::back_cb(lv_observer_t* observer, lv_subject_t* subject) {
    auto* self = static_cast<FlashScreen*>(lv_observer_get_user_data(observer));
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
