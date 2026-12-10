/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "subjects.h"
#include "base_model.h"

#include "lvgl.h"

#include <array>
#include <cstddef>
#include <string>

namespace viewmodel {

enum class NoticeTone {
    Info = 0,
    Success = 1,
    Warning = 2,
    Error = 3,
};

class BaseViewModel {
public:
    static constexpr std::size_t kNavSlots = 5;  // keys 4..8 under the screen

    BaseViewModel();
    ~BaseViewModel();

    BaseViewModel(const BaseViewModel&) = delete;
    BaseViewModel& operator=(const BaseViewModel&) = delete;

    lv_subject_t* title_subject();
    lv_subject_t* dark_mode_subject();
    lv_subject_t* current_page_subject();
    lv_subject_t* quit_requested_subject();
    // Incremented whenever nav_hints() changes.
    lv_subject_t* nav_revision_subject();
    // Incremented on a short ESC press outside the home page.
    lv_subject_t* back_request_subject();
    // Incremented whenever notice_text()/notice_tone() changes.
    lv_subject_t* notice_revision_subject();

    bool is_dark_mode() const;
    void set_dark_mode(bool enabled);
    void toggle_dark_mode();

    model::AppPage current_page() const;
    void show_devices_page();
    void show_presets_page();
    void show_settings_page();
    // Opens the console for the selected device; ESC returns to the current page.
    void show_console_page();
    model::AppPage console_return_page() const;
    // Opens My commands; ESC returns to the current page.
    void show_my_commands_page();
    model::AppPage my_commands_return_page() const;
    // Flash the Proxmark3 firmware; ESC returns to Settings.
    void show_flash_page();
    // Simple PN532 NFC screen; ESC returns to the device list.
    void show_pn532_page();
    // Goes to `page` (used by screens returning to where they were opened from).
    void show_page(model::AppPage page);
    void request_back();
    void request_quit();

    // While set (during a firmware flash), holding ESC does not exit the app.
    void set_exit_blocked(bool blocked);
    bool exit_blocked() const;

    void set_title(const std::string& title);

    void set_nav_hints(const std::array<const char*, kNavSlots>& hints);
    const std::array<std::string, kNavSlots>& nav_hints() const;

    void show_notice(const std::string& text, NoticeTone tone = NoticeTone::Info);
    const std::string& notice_text() const;
    NoticeTone notice_tone() const;

    void select_device(std::size_t profile_index, const std::string& port);
    std::size_t selected_profile() const;
    const std::string& selected_port() const;

private:
    void set_page(model::AppPage page);

    model::BaseModel model_;
    reactive::StringSubject<48> title_subject_;
    reactive::BoolSubject dark_mode_subject_;
    reactive::IntSubject current_page_subject_;
    reactive::BoolSubject quit_requested_subject_;
    reactive::IntSubject nav_revision_subject_;
    reactive::IntSubject back_request_subject_;
    reactive::IntSubject notice_revision_subject_;

    std::array<std::string, kNavSlots> nav_hints_{};
    std::string notice_text_;
    NoticeTone notice_tone_ = NoticeTone::Info;
    model::AppPage console_return_page_ = model::AppPage::Devices;
    model::AppPage my_commands_return_page_ = model::AppPage::Devices;
    std::size_t selected_profile_ = 0;
    std::string selected_port_;
    bool exit_blocked_ = false;
};

} // namespace viewmodel
