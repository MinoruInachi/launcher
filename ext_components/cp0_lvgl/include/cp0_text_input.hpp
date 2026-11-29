/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

// Text entry for cp0_lvgl apps, with Japanese input (fcitx5) built in.
//
// cp0::TextInput binds an lv_textarea to the CP0 keyboard:
//   - activate() switches the keyboard to KBD_INPUT_CONTEXT_TEXT and suppresses
//     the LVGL keypad path; deactivate()/destruction restore what it found
//     (the saves nest, so a TextInput inside a page that saved its own mode works)
//   - typed keys, IME commits (key_code 0, PRESSED only), Enter, Backspace,
//     Delete and the arrow keys edit the text area
//   - fcitx5 attaches automatically while active; options.ime = false keeps it
//     out of raw fields (passwords, host names, PINs)
//
// Typical page:
//
//   cp0::TextInputOptions options;
//   options.multiline = false;
//   options.on_submit = [this] { connect(); };
//   options.on_cancel = [this] { close(); };
//   input_.attach(root_screen_, textarea, options);
//   input_.activate();
//
// While a TextInput is active it owns LV_EVENT_KEYBOARD for its screen: page
// shortcuts go through options.on_key, and the page's own keyboard handler
// should ignore keys while input.active() is true. Keys the field consumes stop
// there (lv_event_stop_processing), so call attach() BEFORE adding the page's
// own LV_EVENT_KEYBOARD callback to the same screen: then the Esc that closes
// the field never reaches the page, and the Enter with which the page opens
// the field is not typed into it.
//
// LVGL thread only.

#pragma once

#include "cp0_text_input_keys.hpp"
#include "keyboard_input.h"
#include "lvgl/lvgl.h"

#include <cstdint>
#include <functional>
#include <string>

namespace cp0 {

struct TextInputOptions
{
    bool multiline = true;  // Enter inserts a newline; false: Enter submits
    bool ime = true;        // false: keep the input method out of this field
    // Runs before the default handling; return true when the key was consumed.
    std::function<bool(const key_item &item)> on_key;
    std::function<void()> on_submit; // Enter in a single-line field
    std::function<void()> on_cancel; // Esc
    std::function<void()> on_change; // the text changed because of a key
};

class TextInput
{
public:
    TextInput() = default;
    ~TextInput();
    TextInput(const TextInput &) = delete;
    TextInput &operator=(const TextInput &) = delete;

    // Listens for LV_EVENT_KEYBOARD on `screen` (the page root) and edits
    // `textarea`. Attach before the page adds its own keyboard callback to
    // `screen`. Does not activate. Returns false on null arguments.
    bool attach(lv_obj_t *screen, lv_obj_t *textarea, TextInputOptions options = {});
    void detach();
    bool attached() const { return textarea_ != nullptr; }

    void activate();
    void deactivate();
    bool active() const { return active_; }

    lv_obj_t *textarea() const { return textarea_; }
    std::string text() const;
    void set_text(const std::string &text);

    // The handling used for LV_EVENT_KEYBOARD; returns true when consumed.
    // Public so pages that dispatch keys themselves can forward them.
    bool handle_key(const key_item &item);

    // A visible bar cursor in `color`, also while the text area is focused.
    static void style_cursor(lv_obj_t *textarea, lv_color_t color);

private:
    static void screen_event_cb(lv_event_t *event) noexcept;
    static void delete_event_cb(lv_event_t *event) noexcept;
    void forget_objects();

    lv_obj_t *screen_ = nullptr;
    lv_obj_t *textarea_ = nullptr;
    TextInputOptions options_;
    bool active_ = false;
    cp0_keyboard_input_context_t saved_context_ = KBD_INPUT_CONTEXT_NAVIGATION;
    int saved_intercept_ = 0;
};

} // namespace cp0
