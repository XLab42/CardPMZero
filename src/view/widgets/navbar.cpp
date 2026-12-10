/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "navbar.h"

#include "asset_manager.h"
#include "bindings.h"
#include "theme.h"

namespace view::widgets {
namespace {

// Recommended centers of the five key hints (CardputerZero Key Specifications).
constexpr std::array<int32_t, viewmodel::BaseViewModel::kNavSlots> kCentersX = {49, 105, 161, 217, 273};
constexpr int32_t kItemWidth = 54;

} // namespace

NavBar::NavBar(lv_obj_t* parent, viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseWidgets(parent), view_model_(view_model), assets_(assets) {}

void NavBar::build() {
    if (core_obj_) {
        return;
    }

    core_obj_ = lv_obj_create(parent_);
    lv_obj_remove_style_all(core_obj_);
    lv_obj_set_size(core_obj_, LV_PCT(100), kNavBarHeight);
    lv_obj_align(core_obj_, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_clear_flag(core_obj_, LV_OBJ_FLAG_SCROLLABLE);
    reactive::bind_theme(core_obj_, view_model_.dark_mode_subject(), reactive::ThemeRole::Bar);

    const lv_font_t* font = assets_.load_standard_font(12);
    if (!font) {
        font = &lv_font_montserrat_12;
    }

    for (std::size_t i = 0; i < items_.size(); ++i) {
        auto* item = lv_obj_create(core_obj_);
        lv_obj_remove_style_all(item);
        lv_obj_set_size(item, kItemWidth, kNavBarHeight);
        lv_obj_set_pos(item, kCentersX[i] - kItemWidth / 2, 0);
        lv_obj_clear_flag(item, LV_OBJ_FLAG_SCROLLABLE);
        items_[i] = item;

        auto* label = lv_label_create(item);
        lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
        lv_obj_set_width(label, kItemWidth);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(label, font, 0);
        lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 6);
        reactive::bind_theme(label, view_model_.dark_mode_subject(), reactive::ThemeRole::Text);
        labels_[i] = label;

        // Short line pointing down at the physical key.
        auto* tick = lv_obj_create(item);
        lv_obj_remove_style_all(tick);
        lv_obj_set_size(tick, 2, 5);
        lv_obj_set_style_bg_opa(tick, LV_OPA_COVER, 0);
        lv_obj_align(tick, LV_ALIGN_BOTTOM_MID, 0, 0);
        ticks_[i] = tick;
    }

    reactive::observe_obj(core_obj_, view_model_.nav_revision_subject(), changed_cb, this);
    reactive::observe_obj(core_obj_, view_model_.dark_mode_subject(), changed_cb, this);
    refresh();
}

void NavBar::refresh() {
    const auto colors = view::palette(view_model_.is_dark_mode());
    const auto& hints = view_model_.nav_hints();
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (!items_[i]) {
            continue;
        }
        const bool visible = !hints[i].empty();
        lv_label_set_text(labels_[i], hints[i].c_str());
        lv_obj_set_style_bg_color(ticks_[i], colors.primary, 0);
        if (visible) {
            lv_obj_remove_flag(items_[i], LV_OBJ_FLAG_HIDDEN);
        }
        else {
            lv_obj_add_flag(items_[i], LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void NavBar::changed_cb(lv_observer_t* observer, lv_subject_t*) {
    auto* nav_bar = static_cast<NavBar*>(lv_observer_get_user_data(observer));
    if (nav_bar) {
        nav_bar->refresh();
    }
}

} // namespace view::widgets
