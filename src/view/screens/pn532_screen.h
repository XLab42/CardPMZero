/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "base_screen.h"
#include "nfc_runner.h"
#include "nfc_target.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace screen {

// Simple PN532 NFC front end, opened from the device list. Three actions, driven by the
// standard libnfc tools (nfc-list, nfc-mfclassic, nfc-mfultralight):
//   Read   identify the tag and save a dump
//   Write  write the last dump to a tag
//   Copy   read one tag, swap, write another
// Scope: tags with default or no keys (blank / magic MIFARE Classic, NTAG / Ultralight).
// A tag locked with custom keys is reported as such; key recovery belongs on the Proxmark.
class Pn532Screen final : public BaseScreen {
public:
    Pn532Screen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    ~Pn532Screen() override;

protected:
    void build_content(lv_obj_t* content) override;

private:
    enum class State { Menu, Working, Swap, Done, Failed };
    enum class Op { None, Read, Write, Copy };

    void begin_read();
    void begin_write();
    void begin_copy();
    void start_identify();                  // nfc-list -v for the current op/phase
    void start_dump(const std::string& out_path);   // read tag -> file
    void start_write(const std::string& in_path, bool include_uid);  // file -> tag
    void advance();                         // a tool finished: decide the next step
    void keep_dump();                       // a dump read OK: it becomes the last dump
    void fail(const std::string& message);
    void finish(const std::string& message, bool warns = false);

    bool write_in_progress() const;         // a tool is writing a tag (do not interrupt)
    void stop_by_user();                    // stop a read / identify; the screen stays
    std::string dump_name(const char* tag) const;

    void set_state(State state);
    void render();
    void poll();
    void go_back();
    void scroll(int direction);
    bool handle_key(uint32_t key);

    static bool key_cb(uint32_t key, void* user_data);
    static void timer_cb(lv_timer_t* timer);
    static void back_cb(lv_observer_t* observer, lv_subject_t* subject);

    platform::Pn532Runner runner_;
    State state_ = State::Menu;
    Op op_ = Op::None;
    int phase_ = 0;
    model::NfcTarget target_;        // last identify result (current op)
    model::TagKind copy_kind_ = model::TagKind::None;  // source family during Copy
    std::string port_;
    std::string dump_path_;          // dump for the current op
    std::string last_dump_;          // last dump read this session (source for Write)
    std::string last_dump_desc_;
    model::TagKind last_dump_kind_ = model::TagKind::None;
    std::string output_;             // output of the running tool, for parsing
    std::string log_;                // shown below the status
    std::string message_;            // result line for Done / Failed
    bool message_warns_ = false;
    bool stopped_by_user_ = false;   // the running tool was stopped with ESC / 4
    bool exit_blocked_ = false;      // this screen blocks hold-ESC exit (a tag write runs)
    int exit_code_ = 0;
    int shown_seconds_ = -1;
    std::size_t shown_partial_ = 0;

    lv_obj_t* status_label_{nullptr};
    lv_obj_t* scroll_{nullptr};
    lv_obj_t* text_label_{nullptr};
    lv_timer_t* timer_{nullptr};
    int32_t last_back_request_ = 0;
};

} // namespace screen
