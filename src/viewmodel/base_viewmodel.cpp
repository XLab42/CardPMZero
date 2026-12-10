/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "base_viewmodel.h"

namespace viewmodel {

BaseViewModel::BaseViewModel()
    : title_subject_(model_.app_title()),
      dark_mode_subject_(model_.dark_mode()),
      current_page_subject_(static_cast<int32_t>(model_.current_page())),
      quit_requested_subject_(false),
      nav_revision_subject_(0),
      back_request_subject_(0),
      notice_revision_subject_(0) {}

BaseViewModel::~BaseViewModel() = default;

lv_subject_t* BaseViewModel::title_subject() {
    return title_subject_.native();
}

lv_subject_t* BaseViewModel::dark_mode_subject() {
    return dark_mode_subject_.native();
}

lv_subject_t* BaseViewModel::current_page_subject() {
    return current_page_subject_.native();
}

lv_subject_t* BaseViewModel::quit_requested_subject() {
    return quit_requested_subject_.native();
}

lv_subject_t* BaseViewModel::nav_revision_subject() {
    return nav_revision_subject_.native();
}

lv_subject_t* BaseViewModel::back_request_subject() {
    return back_request_subject_.native();
}

lv_subject_t* BaseViewModel::notice_revision_subject() {
    return notice_revision_subject_.native();
}

bool BaseViewModel::is_dark_mode() const {
    return model_.dark_mode();
}

void BaseViewModel::set_dark_mode(bool enabled) {
    model_.set_dark_mode(enabled);
    dark_mode_subject_.set(model_.dark_mode());
}

void BaseViewModel::toggle_dark_mode() {
    model_.toggle_dark_mode();
    dark_mode_subject_.set(model_.dark_mode());
}

model::AppPage BaseViewModel::current_page() const {
    return model_.current_page();
}

void BaseViewModel::set_page(model::AppPage page) {
    model_.set_current_page(page);
    current_page_subject_.set(static_cast<int32_t>(page));
}

void BaseViewModel::show_devices_page() {
    set_page(model::AppPage::Devices);
}

void BaseViewModel::show_presets_page() {
    set_page(model::AppPage::Presets);
}

void BaseViewModel::show_settings_page() {
    set_page(model::AppPage::Settings);
}

void BaseViewModel::show_console_page() {
    if (model_.current_page() != model::AppPage::Console) {
        console_return_page_ = model_.current_page();
    }
    set_page(model::AppPage::Console);
}

model::AppPage BaseViewModel::console_return_page() const {
    return console_return_page_;
}

void BaseViewModel::show_my_commands_page() {
    const auto current = model_.current_page();
    // Coming back from the console keeps the original return page.
    if (current != model::AppPage::MyCommands && current != model::AppPage::Console) {
        my_commands_return_page_ = current;
    }
    set_page(model::AppPage::MyCommands);
}

model::AppPage BaseViewModel::my_commands_return_page() const {
    return my_commands_return_page_;
}

void BaseViewModel::show_flash_page() {
    set_page(model::AppPage::Flash);
}

void BaseViewModel::show_pn532_page() {
    set_page(model::AppPage::Pn532);
}

void BaseViewModel::show_page(model::AppPage page) {
    set_page(page);
}

void BaseViewModel::set_exit_blocked(bool blocked) {
    exit_blocked_ = blocked;
}

bool BaseViewModel::exit_blocked() const {
    return exit_blocked_;
}

void BaseViewModel::request_back() {
    back_request_subject_.set(back_request_subject_.value() + 1);
}

void BaseViewModel::request_quit() {
    quit_requested_subject_.set(true);
}

void BaseViewModel::set_title(const std::string& title) {
    title_subject_.set(title.c_str());
}

void BaseViewModel::set_nav_hints(const std::array<const char*, kNavSlots>& hints) {
    for (std::size_t i = 0; i < kNavSlots; ++i) {
        nav_hints_[i] = hints[i] ? hints[i] : "";
    }
    nav_revision_subject_.set(nav_revision_subject_.value() + 1);
}

const std::array<std::string, BaseViewModel::kNavSlots>& BaseViewModel::nav_hints() const {
    return nav_hints_;
}

void BaseViewModel::show_notice(const std::string& text, NoticeTone tone) {
    notice_text_ = text;
    notice_tone_ = tone;
    notice_revision_subject_.set(notice_revision_subject_.value() + 1);
}

const std::string& BaseViewModel::notice_text() const {
    return notice_text_;
}

NoticeTone BaseViewModel::notice_tone() const {
    return notice_tone_;
}

void BaseViewModel::select_device(std::size_t profile_index, const std::string& port) {
    selected_profile_ = profile_index;
    selected_port_ = port;
}

std::size_t BaseViewModel::selected_profile() const {
    return selected_profile_;
}

const std::string& BaseViewModel::selected_port() const {
    return selected_port_;
}

} // namespace viewmodel
