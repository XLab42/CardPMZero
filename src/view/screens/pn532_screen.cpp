/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "pn532_screen.h"

#include "asset_manager.h"
#include "bindings.h"
#include "linux_input.h"
#include "pm3_runner.h"  // dumps_dir(): PN532 dumps land with the Proxmark ones
#include "theme.h"

#include <ctime>
#include <fstream>
#include <sstream>

namespace screen {
namespace {

constexpr uint32_t kPollMs = 60;
constexpr int32_t kStatusHeight = 16;
constexpr int32_t kScrollStep = 60;
constexpr std::size_t kMaxLog = 32000;
constexpr const char* kMonoFont = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf";

// MIFARE Classic is read-only here. libnfc 1.8.0 (Debian's, and the latest release) has a bug
// in nfc-mfclassic's write_card(): the whole write sits inside `if (is_first_block(...))`, so
// it writes only the first data block of each sector (never the trailers or the other data
// blocks), yet counts every block as written ("w": "60 of 64"; "W": "64 of 64" on a card that
// is mostly untouched). Its read also stores Key B as 000000000000 in every trailer when it
// authenticates with key A. Re-enabling Classic Write / Copy needs a fixed nfc-mfclassic, a
// 1K / 4K size check against NfcTarget::blocks, and the real Key B in the dump.
constexpr const char* kClassicWriteNote =
    "Writing MIFARE Classic needs the Proxmark:\n"
    "libnfc 1.8.0's nfc-mfclassic writes only\n"
    "one block per sector. Read works here.";

std::string uid_slug(const std::string& uid) {
    std::string out;
    for (const char c : uid) {
        if (c != ' ' && c != '\t') {
            out.push_back(c);
        }
    }
    return out.empty() ? "tag" : out;
}

// The dump to give nfc-mfultralight: a copy with the config pages opened (see
// model::open_ultralight_config), kept next to the dumps as a hidden, reused file.
bool open_config_copy(const std::string& in_path, std::string& out_path, std::string& error) {
    std::ifstream in(in_path, std::ios::binary);
    if (!in) {
        error = "Cannot open the dump:\n" + in_path;
        return false;
    }
    std::ostringstream bytes;
    bytes << in.rdbuf();
    std::string dump = bytes.str();
    model::open_ultralight_config(dump);  // no config pages (plain Ultralight): unchanged
    out_path = platform::Pm3Runner::dumps_dir() + "/.pn532-write.mfd";
    std::ofstream out(out_path, std::ios::binary | std::ios::trunc);
    out.write(dump.data(), static_cast<std::streamsize>(dump.size()));
    out.close();
    if (!out) {
        error = "Cannot write " + out_path;
        return false;
    }
    return true;
}

} // namespace

Pn532Screen::Pn532Screen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
    platform::set_screen_key_listener(key_cb, this);
}

Pn532Screen::~Pn532Screen() {
    platform::clear_screen_key_listener(key_cb, this);
    if (timer_) {
        lv_timer_delete(timer_);
        timer_ = nullptr;
    }
    runner_.cancel();
    if (exit_blocked_) {
        view_model().set_exit_blocked(false);
    }
}

void Pn532Screen::build_content(lv_obj_t* content) {
    view_model().set_title("PN532");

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

    port_ = view_model().selected_port();
    set_state(State::Menu);
}

std::string Pn532Screen::dump_name(const char* tag) const {
    const long long now = static_cast<long long>(std::time(nullptr));
    return platform::Pm3Runner::dumps_dir() + "/pn532-" + tag + "-" + std::to_string(now) + ".mfd";
}

bool Pn532Screen::write_in_progress() const {
    if (state_ != State::Working) {
        return false;
    }
    if (op_ == Op::Write) {
        return phase_ == 1;        // identify done, writing
    }
    if (op_ == Op::Copy) {
        return phase_ == 3;        // swap done, writing the target
    }
    return false;
}

void Pn532Screen::begin_read() {
    op_ = Op::Read;
    phase_ = 0;
    target_ = model::NfcTarget{};
    dump_path_.clear();
    output_.clear();
    log_.clear();
    start_identify();
}

void Pn532Screen::begin_write() {
    if (last_dump_.empty()) {
        view_model().show_notice("Read a tag first; its dump is then ready to write.",
                                 viewmodel::NoticeTone::Warning);
        return;
    }
    op_ = Op::Write;
    phase_ = 0;
    target_ = model::NfcTarget{};
    output_.clear();
    log_.clear();
    if (last_dump_kind_ == model::TagKind::MifareClassic) {
        fail(kClassicWriteNote);
        return;
    }
    start_identify();
}

void Pn532Screen::begin_copy() {
    op_ = Op::Copy;
    phase_ = 0;
    target_ = model::NfcTarget{};
    copy_kind_ = model::TagKind::None;
    dump_path_.clear();
    output_.clear();
    log_.clear();
    start_identify();
}

void Pn532Screen::start_identify() {
    output_.clear();
    std::string error;
    if (!runner_.start(port_, "nfc-list", {"-v"}, error)) {
        fail(error);
        return;
    }
    set_state(State::Working);
}

void Pn532Screen::start_dump(const std::string& out_path) {
    output_.clear();
    dump_path_ = out_path;
    std::string error;
    bool ok = false;
    if (target_.kind == model::TagKind::MifareClassic) {
        ok = runner_.start(port_, "nfc-mfclassic", {"r", "a", "u", out_path}, error);
    }
    else if (target_.kind == model::TagKind::Ultralight) {
        ok = runner_.start(port_, "nfc-mfultralight", {"r", out_path}, error);
    }
    else {
        fail("Reading a dump is only supported for MIFARE Classic\nand NTAG / Ultralight here.");
        return;
    }
    if (!ok) {
        fail(error);
        return;
    }
    set_state(State::Working);
}

void Pn532Screen::start_write(const std::string& in_path, bool include_uid) {
    output_.clear();
    std::string error;
    bool ok = false;
    if (target_.kind == model::TagKind::MifareClassic) {
        // 'W' also writes block 0 (the UID), for a magic card clone; 'w' keeps the card's UID.
        const char* mode = include_uid ? "W" : "w";
        ok = runner_.start(port_, "nfc-mfclassic", {mode, "a", "u", in_path}, error);
    }
    else if (target_.kind == model::TagKind::Ultralight) {
        // nfc-mfultralight asks before it writes the OTP / capability page, the lock bytes,
        // the dynamic lock bytes and the UID: always "no" (spare answers are never read). It
        // still writes the config pages at the end of the tag, so it gets a copy of the dump
        // with those opened: a write never locks the tag or turns on a password.
        std::string write_path;
        if (!open_config_copy(in_path, write_path, error)) {
            fail(error);
            return;
        }
        ok = runner_.start(port_, "nfc-mfultralight", {"w", write_path}, error,
                           "n\nn\nn\nn\nn\nn\n");
    }
    else {
        fail("Writing is only supported for MIFARE Classic\nand NTAG / Ultralight here.");
        return;
    }
    if (!ok) {
        fail(error);
        return;
    }
    set_state(State::Working);
}

void Pn532Screen::advance() {
    // A tool just finished; output_ holds its full output, exit_code_ its status.
    if (model::nfc_no_device(output_)) {
        fail("No PN532 answered on " + port_ +
             ".\nCheck the board is plugged in and is a\nPN532 (UART). Then try again.");
        return;
    }

    switch (op_) {
        case Op::Read:
            if (phase_ == 0) {
                target_ = model::parse_nfc_list(output_);
                if (target_.kind == model::TagKind::None) {
                    fail("No tag on the reader.\nPlace a tag and try Read again.");
                    return;
                }
                if (target_.kind == model::TagKind::Other) {
                    finish(std::string("Found ") + target_.type_name + "\nUID " + target_.uid +
                           "\n\nNo dump for this type here.");
                    return;
                }
                phase_ = 1;
                start_dump(dump_name(uid_slug(target_.uid).c_str()));
                return;
            }
            // phase 1: dump finished.
            if (exit_code_ == 0 && model::nfc_transfer_ok(output_)) {
                keep_dump();
                if (target_.kind == model::TagKind::MifareClassic) {
                    finish("Read " + target_.type_name + "\nUID " + target_.uid +
                               "\nSaved " + dump_path_ +
                               "\n\nlibnfc does not keep Key B: the dump\n"
                               "holds 000000000000 there. To write\n"
                               "MIFARE Classic, use the Proxmark.",
                           /*warns=*/true);
                }
                else {
                    finish("Read " + target_.type_name + "\nUID " + target_.uid +
                           "\nSaved " + dump_path_ + "\n\nWrite can now copy it to another tag.");
                }
            }
            else if (model::nfc_needs_keys(output_)) {
                fail(std::string(target_.type_name) +
                     " uses custom keys.\nThat needs key recovery: use the Proxmark.");
            }
            else {
                fail("Could not read the tag fully. Hold it still\non the reader and try again.");
            }
            return;

        case Op::Write:
            if (phase_ == 0) {
                target_ = model::parse_nfc_list(output_);
                if (target_.kind == model::TagKind::None) {
                    fail("No tag on the reader.\nPlace the target tag and try Write again.");
                    return;
                }
                if (target_.kind != last_dump_kind_) {
                    fail(std::string("The tag on the reader is ") + target_.type_name +
                         ",\nbut the dump is " + model::tag_kind_name(last_dump_kind_) +
                         ". Use the same kind.");
                    return;
                }
                phase_ = 1;
                start_write(last_dump_, /*include_uid=*/false);
                return;
            }
            if (exit_code_ == 0 && model::nfc_transfer_ok(output_)) {
                finish("Wrote the dump to " + std::string(target_.type_name) + "\nUID " +
                       target_.uid + ".");
            }
            else if (model::nfc_size_mismatch(output_)) {
                fail("The tag is a different size from the dump\n(" + last_dump_desc_ +
                     ").\nUse the same type, e.g. NTAG215 to NTAG215.");
            }
            else if (model::nfc_needs_keys(output_)) {
                fail("The target tag uses custom keys.\nUse a blank / default tag, or the Proxmark.");
            }
            else {
                fail("Write did not complete. For MIFARE Classic the\n"
                     "tag must accept the dump's keys (blank / default).");
            }
            return;

        case Op::Copy:
            if (phase_ == 0) {
                target_ = model::parse_nfc_list(output_);
                if (target_.kind == model::TagKind::None) {
                    fail("No source tag on the reader.\nPlace the tag to copy and try again.");
                    return;
                }
                if (target_.kind == model::TagKind::Other) {
                    fail(std::string("Source is ") + target_.type_name +
                         ":\nnot supported for copy here.");
                    return;
                }
                if (target_.kind == model::TagKind::MifareClassic) {
                    fail(kClassicWriteNote);
                    return;
                }
                copy_kind_ = target_.kind;
                phase_ = 1;
                start_dump(dump_name("copy"));
                return;
            }
            if (phase_ == 1) {
                if (exit_code_ == 0 && model::nfc_transfer_ok(output_)) {
                    keep_dump();
                    set_state(State::Swap);
                }
                else if (model::nfc_needs_keys(output_)) {
                    fail(std::string(target_.type_name) +
                         " uses custom keys.\nThat needs key recovery: use the Proxmark.");
                }
                else {
                    fail("Could not read the source tag fully.\nHold it still and try Copy again.");
                }
                return;
            }
            if (phase_ == 2) {
                // Target identified after the swap.
                target_ = model::parse_nfc_list(output_);
                if (target_.kind == model::TagKind::None) {
                    fail("No target tag on the reader.\nPlace the blank / magic tag and press Write.");
                    return;
                }
                if (target_.kind != copy_kind_) {
                    fail(std::string("Target is ") + target_.type_name +
                         ", but the\nsource was " + model::tag_kind_name(copy_kind_) +
                         ". Use the same kind.");
                    return;
                }
                phase_ = 3;
                // Classic: clone the UID too (needs a magic card). Ultralight: UID is fixed.
                start_write(dump_path_, /*include_uid=*/copy_kind_ == model::TagKind::MifareClassic);
                return;
            }
            // phase 3: target write finished.
            if (exit_code_ == 0 && model::nfc_transfer_ok(output_)) {
                finish("Copied to " + std::string(target_.type_name) + "\nUID " + target_.uid + ".");
            }
            else if (model::nfc_size_mismatch(output_)) {
                fail("The target is a different size from the source\n(" + last_dump_desc_ +
                     ").\nUse the same type, e.g. NTAG215 to NTAG215.");
            }
            else if (copy_kind_ == model::TagKind::MifareClassic) {
                fail("Copy did not complete. A full MIFARE Classic\n"
                     "clone (incl. UID) needs a magic card. To copy\n"
                     "data only to a normal tag, use Write instead.");
            }
            else {
                fail("Copy did not complete. Hold the target tag\nstill on the reader and try again.");
            }
            return;

        case Op::None:
            return;
    }
}

void Pn532Screen::keep_dump() {
    // nfc-mfultralight names the exact model ("NTAG215 (504 user bytes)").
    const std::string model_name = model::ultralight_model(output_);
    if (!model_name.empty()) {
        target_.type_name = model_name;
    }
    last_dump_ = dump_path_;
    last_dump_desc_ = target_.type_name + "  " + target_.uid;
    last_dump_kind_ = target_.kind;
}

void Pn532Screen::fail(const std::string& message) {
    exit_code_ = exit_code_ == 0 ? -1 : exit_code_;
    message_ = message;
    message_warns_ = false;
    set_state(State::Failed);
}

void Pn532Screen::finish(const std::string& message, bool warns) {
    message_ = message;
    message_warns_ = warns;
    set_state(State::Done);
}

void Pn532Screen::set_state(State state) {
    state_ = state;
    // Hold-ESC (exit the app) must not cut a tag write short: the writer would be killed
    // with the tag half written. A short ESC is refused in go_back().
    const bool block = write_in_progress();
    if (block != exit_blocked_) {
        exit_blocked_ = block;
        view_model().set_exit_blocked(block);
    }
    switch (state) {
        case State::Menu:
        case State::Done:
        case State::Failed:
            view_model().set_nav_hints({"Back", "Read", "Write", "Copy", ""});
            break;
        case State::Swap:
            view_model().set_nav_hints({"Cancel", "", "", "", "Write"});
            break;
        case State::Working:
            view_model().set_nav_hints(write_in_progress() ? std::array<const char*, 5>{"", "", "", "", ""}
                                                           : std::array<const char*, 5>{"Stop", "", "", "", ""});
            break;
    }
    render();
}

void Pn532Screen::render() {
    const auto colors = view::palette(view_model().is_dark_mode());
    std::string status;
    lv_color_t status_color = colors.info;
    std::string text;
    bool follow_log = false;

    switch (state_) {
        case State::Menu: {
            status = "PN532 on " + (port_.empty() ? std::string("?") : port_);
            text = "Read   identify a tag, save a dump\n"
                   "Write  write the last dump to a tag\n"
                   "Copy   read one tag, swap, write another\n\n"
                   "For tags with default or no keys. NTAG /\n"
                   "Ultralight: all three. MIFARE Classic:\n"
                   "Read only (write it with the Proxmark).\n"
                   "Locked cards: use the Proxmark.\n\n";
            if (last_dump_.empty()) {
                text += "Last dump: none yet.\n";
            }
            else {
                text += "Last dump: " + last_dump_desc_ + "\n";
            }
            break;
        }
        case State::Working: {
            const char* header = "Working...";
            if (op_ == Op::Read) {
                header = phase_ == 0 ? "Reading tag..." : "Saving dump...";
            }
            else if (op_ == Op::Write) {
                header = phase_ == 0 ? "Finding the tag..." : "Writing tag...";
            }
            else if (op_ == Op::Copy) {
                header = phase_ <= 1 ? "Reading source..." : "Writing target...";
            }
            status = header;
            status_color = write_in_progress() ? colors.warning : colors.info;
            text = log_ + runner_.partial_line();
            follow_log = true;
            break;
        }
        case State::Swap:
            status = "Swap tags, then Write";
            status_color = colors.warning;
            text = "Source read OK: " + last_dump_desc_ +
                   "\n\nPut the blank / magic tag on the reader,\n"
                   "then press Write (8). ESC cancels.\n";
            break;
        case State::Done:
            status = message_warns_ ? "Done, see note" : "Done";
            status_color = message_warns_ ? colors.warning : colors.success;
            text = message_ + "\n\n" + log_;
            break;
        case State::Failed:
            status = "Failed";
            status_color = colors.error;
            text = message_ + "\n\n" + log_;
            break;
    }

    lv_label_set_text(status_label_, status.c_str());
    lv_obj_set_style_text_color(status_label_, status_color, 0);
    lv_label_set_text(text_label_, text.c_str());
    lv_obj_update_layout(scroll_);
    lv_obj_scroll_to_y(scroll_, follow_log ? LV_COORD_MAX : 0, LV_ANIM_OFF);
}

void Pn532Screen::poll() {
    if (!runner_.running()) {
        return;
    }
    std::string chunk;
    int exit_code = 0;
    const bool finished = runner_.poll(chunk, exit_code);
    if (!chunk.empty()) {
        output_ += chunk;
        log_ += chunk;
        if (log_.size() > kMaxLog) {
            log_.erase(0, log_.size() - kMaxLog);
        }
    }

    if (finished) {
        exit_code_ = exit_code;
        if (stopped_by_user_) {
            // Partial output: nothing to parse ("no tag" would be wrong).
            stopped_by_user_ = false;
            fail("Stopped.");
            return;
        }
        advance();
        return;
    }
    if (!chunk.empty() || runner_.partial_line().size() != shown_partial_ ||
        runner_.elapsed_seconds() != shown_seconds_) {
        shown_partial_ = runner_.partial_line().size();
        shown_seconds_ = runner_.elapsed_seconds();
        render();
    }
}

void Pn532Screen::stop_by_user() {
    if (!runner_.running()) {
        return;
    }
    stopped_by_user_ = true;
    runner_.request_stop();  // a second press forces it
}

void Pn532Screen::go_back() {
    if (write_in_progress()) {
        view_model().show_notice("Writing the tag. Wait until it finishes.",
                                 viewmodel::NoticeTone::Warning);
        return;
    }
    if (state_ == State::Working) {
        // A short ESC stops a read / identify, like 4; the screen (and the session's last
        // dump) stays. ESC never reaches handle_key: the app takes it and requests "back".
        stop_by_user();
        return;
    }
    if (state_ == State::Swap) {
        runner_.cancel();
        op_ = Op::None;
        set_state(State::Menu);
        return;
    }
    view_model().show_devices_page();
}

void Pn532Screen::scroll(int direction) {
    lv_obj_scroll_by_bounded(scroll_, 0, direction * kScrollStep, LV_ANIM_OFF);
}

bool Pn532Screen::handle_key(uint32_t key) {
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

    if (state_ == State::Working) {
        if (key == '4' && !write_in_progress()) {
            stop_by_user();
        }
        return true;  // swallow everything else while a tool runs
    }

    switch (key) {
        case '4':
            go_back();
            return true;
        case '5':
            if (state_ == State::Menu || state_ == State::Done || state_ == State::Failed) {
                begin_read();
            }
            return true;
        case '6':
            if (state_ == State::Menu || state_ == State::Done || state_ == State::Failed) {
                begin_write();
            }
            return true;
        case '7':
            if (state_ == State::Menu || state_ == State::Done || state_ == State::Failed) {
                begin_copy();
            }
            return true;
        case '8':
        case LV_KEY_ENTER:
            if (state_ == State::Swap) {
                phase_ = 2;
                start_identify();
            }
            return true;
        default:
            return true;  // number keys must not reach the nav bar here
    }
}

bool Pn532Screen::key_cb(uint32_t key, void* user_data) {
    auto* self = static_cast<Pn532Screen*>(user_data);
    return self && self->handle_key(key);
}

void Pn532Screen::timer_cb(lv_timer_t* timer) {
    auto* self = static_cast<Pn532Screen*>(lv_timer_get_user_data(timer));
    if (self) {
        self->poll();
    }
}

void Pn532Screen::back_cb(lv_observer_t* observer, lv_subject_t* subject) {
    auto* self = static_cast<Pn532Screen*>(lv_observer_get_user_data(observer));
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
