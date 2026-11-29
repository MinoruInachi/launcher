/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

// Key -> text-field action mapping used by cp0::TextInput (cp0_text_input.hpp).
// Free of LVGL so apps and tests can use it on its own.

#pragma once

#include "keyboard_input.h"

#include <string>

namespace cp0 {

enum class TextInputAction {
    None,
    InsertText,
    Newline,
    Submit,
    Backspace,
    DeleteForward,
    Left,
    Right,
    Up,
    Down,
    Home,
    End,
    Cancel,
};

// What `item` does to a text field. Releases do nothing (IME commits come as
// presses without a release); Submit and Cancel act on a fresh press only,
// editing keys also on auto-repeat. Tab and Ctrl/Alt/Super combinations are
// left to the app. Fn+F/X/Z/C act as the arrow keys.
TextInputAction text_input_action(const key_item *item, bool multiline);

// Printable UTF-8 carried by `item` (falls back to the US layout for injected
// keys without text), "" for control keys.
std::string text_input_key_text(const key_item *item);

} // namespace cp0
