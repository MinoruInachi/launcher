/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

// Drives the real CLI terminal page (UISTPage on the real AppPage shell and
// LVGL) against a fake PTY and checks the inline IME pre-edit: it is drawn
// over the cells at the cursor, follows the cursor, hides the block cursor,
// and only committed text ever reaches the shell.

#define APP_PAGE_IMPLEMENTATION_UNIT
#include "../../main/ui/page_app/ui_app_st.hpp"

#include "cp0_filesystem_api.hpp"
#include "cp0_resource_path_policy.hpp"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>

decltype(cp0_signal_filesystem_api) cp0_signal_filesystem_api;
decltype(cp0_signal_pty_api) cp0_signal_pty_api;
volatile uint32_t LV_EVENT_KEYBOARD = 0;
uint32_t lv_c_event[2 * CP0_C_EVENT_END];
static cp0_keyboard_input_context_t input_context = KBD_INPUT_CONTEXT_NAVIGATION;
extern "C" void cp0_keyboard_set_input_context(cp0_keyboard_input_context_t value) { input_context = value; }
extern "C" cp0_keyboard_input_context_t cp0_keyboard_get_input_context() { return input_context; }
extern "C" bool cp0_keyboard_take_discarded_shift(void) { return false; }
extern "C" int cp0_esc_state_read(void) { return 0; }
extern "C" void cp0_time_str(char *out, int size)
{
    std::snprintf(out, static_cast<size_t>(size), "12:00");
}
extern "C" int cp0_wifi_status_read(cp0_wifi_status_t *status)
{
    *status = {};
    return -1;
}
extern "C" cp0_battery_info_t cp0_battery_read(void) { return {}; }

// The inline pre-edit handler, as the fcitx5 bridge keeps it.
static cp0_ime_preedit_handler_t preedit_handler = nullptr;
static void *preedit_user = nullptr;
extern "C" void cp0_ime_set_preedit_handler(cp0_ime_preedit_handler_t handler, void *user_data)
{
    if (preedit_handler) preedit_handler(nullptr, 0, -1, preedit_user);
    preedit_handler = handler;
    preedit_user = handler ? user_data : nullptr;
}
extern "C" void cp0_ime_clear_preedit_handler(void *user_data)
{
    if (preedit_user != user_data) return;
    preedit_handler = nullptr;
    preedit_user = nullptr;
}

namespace {

std::string pty_output;  // what the shell prints next
std::string pty_written; // what the page sent to the shell
bool pty_open = false;

void snapshot(const char *name)
{
    const char *directory = std::getenv("ST_PREEDIT_UI_SNAPSHOT_DIR");
    if (!directory) return;
    lv_obj_update_layout(lv_screen_active());
    auto *buffer = lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_RGB888);
    assert(buffer);
    auto *file = std::fopen((std::string(directory) + "/" + name + ".ppm").c_str(), "wb");
    assert(file);
    std::fprintf(file, "P6\n%u %u\n255\n", buffer->header.w, buffer->header.h);
    for (unsigned y = 0; y < buffer->header.h; ++y) {
        const auto *row = buffer->data + y * buffer->header.stride;
        for (unsigned x = 0; x < buffer->header.w; ++x) {
            const unsigned char rgb[] = {row[x * 3 + 2], row[x * 3 + 1], row[x * 3]};
            std::fwrite(rgb, 1, 3, file);
        }
    }
    std::fclose(file);
    lv_draw_buf_destroy(buffer);
}

void shell_prints(UISTPage &page, const std::string &text)
{
    pty_output += text;
    page.poll_cb();
}

void ime_preedit(std::initializer_list<cp0_ime_preedit_segment_t> segments, int cursor = -1)
{
    assert(preedit_handler);
    preedit_handler(segments.begin(), static_cast<int>(segments.size()), cursor, preedit_user);
}

// What the bridge does on a commit: end the pre-edit, then one IME_COMMIT
// press per code point.
void ime_commit(std::initializer_list<const char *> code_points)
{
    ime_preedit({});
    for (const char *code_point : code_points) {
        key_item item{};
        item.key_state = KBD_KEY_PRESSED;
        item.input_context = input_context;
        std::snprintf(item.utf8, sizeof(item.utf8), "%s", code_point);
        std::snprintf(item.sym_name, sizeof(item.sym_name), "IME_COMMIT");
        lv_obj_send_event(lv_screen_active(), static_cast<lv_event_code_t>(LV_EVENT_KEYBOARD), &item);
    }
}

lv_obj_t *plain_help(lv_obj_t *parent)
{
    return lv_obj_create(parent);
}

bool visible(lv_obj_t *object)
{
    return object && !lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN);
}

// Laid-out position of the overlay inside the terminal canvas.
lv_point_t overlay_at(UISTPage &page)
{
    lv_obj_update_layout(lv_screen_active());
    return {lv_obj_get_x(page.preedit_box_), lv_obj_get_y(page.preedit_box_)};
}

} // namespace

int main(int argc, char **argv)
{
    assert(argc == 2); // share/font directory
    const std::string font_dir = argv[1];

    cp0_filesystem_api::Operations operations;
    operations.resolve_path = [&](const std::string &name) {
        return cp0::filesystem::classify_resource(name) == cp0::filesystem::ResourceKind::font
                   ? font_dir + "/" + name
                   : std::string();
    };
    cp0_signal_filesystem_api.append([&](std::list<std::string> args, auto done) {
        cp0_filesystem_api::dispatch(args, operations, std::move(done));
    });
    cp0_signal_pty_api.append([](std::list<std::string> args, std::function<void(int, std::string)> done) {
        const std::string command = args.empty() ? std::string() : args.front();
        if (command == "Open") {
            pty_open = true;
            if (done) done(0, "pty-1");
        } else if (command == "Read") {
            std::string chunk;
            chunk.swap(pty_output);
            if (done) done(0, chunk);
        } else if (command == "Write") {
            pty_written += *std::next(args.begin(), 2);
            if (done) done(0, std::string());
        } else if (command == "Close") {
            pty_open = false;
            if (done) done(0, std::string());
        } else if (done) {
            done(0, std::string()); // CheckChild: still running
        }
    });

    lv_init();
    lv_display_create(320, 170);
    LV_EVENT_KEYBOARD = lv_event_register_id();

    {
        UISTPage page(plain_help);
        lv_screen_load(page.screen());
        assert(pty_open && page.terminal_active_);
        // A running shell owns the keyboard as a text field: the pre-edit
        // handler belongs to the page.
        assert(input_context == KBD_INPUT_CONTEXT_TEXT);
        assert(preedit_handler && preedit_user == &page);

        shell_prints(page, "$ ");
        assert(page.cursor_.x == 2 && page.cursor_.y == 0);
        assert(!visible(page.preedit_box_));

        // Composing: the overlay starts at the cursor cell, the block cursor
        // gives way to the overlay's caret, the shell has seen nothing.
        ime_preedit({{"にほんご", 0}});
        assert(visible(page.preedit_box_));
        assert(overlay_at(page).x == 2 * 7 && overlay_at(page).y == 0);
        assert(!visible(page.cursor_label_));
        page.cursor_cb(); // the blink timer must not bring the block cursor back
        page.cursor_cb();
        assert(!visible(page.cursor_label_));
        assert(pty_written.empty());
        snapshot("st-01-preedit");

        // Converting: highlighted clause + plain rest + caret = 3 children.
        ime_preedit({{"日本語", 1}, {"を", 0}}, 9);
        assert(lv_obj_get_child_count(page.preedit_box_) == 3);
        snapshot("st-02-converting");

        // Output moving the cursor moves the overlay with it.
        shell_prints(page, "\r\n$ ");
        assert(page.cursor_.y == 1);
        assert(overlay_at(page).y == 15 && overlay_at(page).x == 2 * 7);

        // A composition near the right edge stays on screen.
        shell_prints(page, std::string(40, 'x'));
        ime_preedit({{"ながいよみがな", 0}});
        assert(overlay_at(page).x + lv_obj_get_width(page.preedit_box_) <= 320);
        assert(overlay_at(page).x < page.cursor_.x * 7); // moved left to fit

        // Commit: the overlay disappears, the shell gets exactly the text.
        ime_commit({"長", "い"});
        assert(!visible(page.preedit_box_));
        assert(pty_written == "長い");
        assert(visible(page.cursor_label_)); // the block cursor is back at once

        // The help overlay takes the keyboard out of text mode: the handler
        // and any composition go with it, and come back after.
        ime_preedit({{"へるぷ", 0}});
        page.show_help();
        assert(!preedit_handler && page.preedit_.empty() && !visible(page.preedit_box_));
        page.hide_help();
        assert(preedit_handler && preedit_user == &page);

        // The shell exits mid-composition: the pre-edit is dropped with the
        // text mode.
        ime_preedit({{"おわり", 0}});
        page.terminal_active_ = false;
        page.waiting_key_to_exit_ = true;
        page.sync_text_input_context();
        assert(!preedit_handler && page.preedit_.empty());
        assert(input_context == KBD_INPUT_CONTEXT_NAVIGATION);
        lv_screen_load(lv_obj_create(nullptr));
    }
    assert(!preedit_handler);

    std::puts("st preedit ui tests passed");
    return 0;
}
