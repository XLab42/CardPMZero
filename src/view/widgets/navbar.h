/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "base_widget.h"
#include "base_viewmodel.h"

#include <array>

namespace app {
class AssetManager;
}

namespace view::widgets {

// Bottom bar: one short label above each of the number keys 4..8, as the
// CardputerZero key guidelines recommend. Screens set the labels through
// BaseViewModel::set_nav_hints(); the screen itself handles the keys.
class NavBar : public BaseWidgets {
public:
    NavBar(lv_obj_t* parent, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    void build() override;

private:
    void refresh();
    static void changed_cb(lv_observer_t* observer, lv_subject_t* subject);

    viewmodel::BaseViewModel& view_model_;
    app::AssetManager& assets_;
    std::array<lv_obj_t*, viewmodel::BaseViewModel::kNavSlots> items_{};
    std::array<lv_obj_t*, viewmodel::BaseViewModel::kNavSlots> labels_{};
    std::array<lv_obj_t*, viewmodel::BaseViewModel::kNavSlots> ticks_{};
};

} // namespace view::widgets
