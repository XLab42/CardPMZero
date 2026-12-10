/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "base_screen.h"
#include "pm3_runner.h"
#include "pm3_version.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>

namespace screen {

// Flashes the Proxmark3 firmware bundled with the app (built from the same Iceman
// commit as the bundled client), opened from Settings.
//   1. Check:   `hw version` reads the model and the running firmware (read-only).
//   2. Ready:   shows both versions; ENTER, then ENTER again to confirm.
//   3. Flash:   proxmark3 --flash --image fullimage.elf (OS only, never the bootloader).
//               Nothing can interrupt it: ESC and holding ESC are ignored until it ends.
//   4. Verify:  `hw version` again, and compares with the image version.
// Only flashes an image built for the model the Proxmark reports (PM3GENERIC, ...).
class FlashScreen final : public BaseScreen {
public:
    FlashScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    ~FlashScreen() override;

protected:
    void build_content(lv_obj_t* content) override;

private:
    enum class State {
        NoDevice,   // no Proxmark3 selected on the device list
        Checking,   // hw version running
        Ready,      // model known, matching image bundled
        NoImage,    // no image for this model
        NoAnswer,   // hw version failed: unplugged, or the firmware is broken
        Confirm,    // waiting for the second ENTER
        Flashing,
        Settling,   // flash done; give the Proxmark a moment to come back on USB
        Verifying,  // hw version after the flash
        Done,
        Failed,
    };

    void start_check();
    void start_flash();
    void start_verify();
    void finish_check();
    void finish_verify();
    void set_state(State state);
    void render();
    void poll();
    void go_back();
    void scroll(int direction);
    bool can_flash();
    bool handle_key(uint32_t key);

    std::string device_block();

    static bool key_cb(uint32_t key, void* user_data);
    static void timer_cb(lv_timer_t* timer);
    static void back_cb(lv_observer_t* observer, lv_subject_t* subject);

    platform::Pm3Runner runner_;
    State state_ = State::Checking;
    State before_confirm_ = State::Ready;
    model::Pm3Info info_;
    std::string image_path_;
    std::string image_version_;
    std::string image_platform_;
    std::string output_;   // output of the running check / verify
    std::string log_;      // flash output, shown below the text
    std::string message_;  // result line for Done / Failed
    bool message_warns_ = false;
    // The USB serial carries an external-flash id ("iceman__<id>": RDV4, PM5, iCopy-X,
    // Ultimate). The bundled generic image is never offered to such a board.
    bool flash_id_serial_ = false;
    // The selected port, USB only: empty when a BLE device is selected (no flashing over BLE).
    std::string port_;
    bool ble_selected_ = false;
    int exit_code_ = 0;
    int shown_seconds_ = -1;
    std::size_t shown_partial_ = 0;
    std::chrono::steady_clock::time_point settle_started_{};

    lv_obj_t* status_label_{nullptr};
    lv_obj_t* scroll_{nullptr};
    lv_obj_t* text_label_{nullptr};
    lv_timer_t* timer_{nullptr};
    int32_t last_back_request_ = 0;
};

} // namespace screen
