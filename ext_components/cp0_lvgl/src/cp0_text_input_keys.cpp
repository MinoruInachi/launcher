/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

// Key -> text-field action mapping for cp0::TextInput. No LVGL calls, so the
// cp0_lvgl unit tests cover it directly.

#include "cp0_text_input_keys.hpp"

#include "input_keys.h"

#include <string>

namespace cp0 {
namespace {

char us_layout_character(uint32_t key, bool shifted)
{
    static constexpr char qwerty[] = "qwertyuiop";
    static constexpr char asdf[] = "asdfghjkl";
    static constexpr char zxcv[] = "zxcvbnm";
    static constexpr char digits[] = "1234567890";
    static constexpr char shifted_digits[] = "!@#$%^&*()";
    char letter = 0;
    if (key >= KEY_Q && key <= KEY_P) letter = qwerty[key - KEY_Q];
    if (key >= KEY_A && key <= KEY_L) letter = asdf[key - KEY_A];
    if (key >= KEY_Z && key <= KEY_M) letter = zxcv[key - KEY_Z];
    if (letter) return shifted ? static_cast<char>(letter - 'a' + 'A') : letter;
    if (key >= KEY_1 && key <= KEY_0) return (shifted ? shifted_digits : digits)[key - KEY_1];
    switch (key) {
    case KEY_SPACE: return ' ';
    case KEY_DOT: return shifted ? '>' : '.';
    case KEY_COMMA: return shifted ? '<' : ',';
    case KEY_MINUS: return shifted ? '_' : '-';
    case KEY_EQUAL: return shifted ? '+' : '=';
    case KEY_SLASH: return shifted ? '?' : '/';
    case KEY_SEMICOLON: return shifted ? ':' : ';';
    case KEY_APOSTROPHE: return shifted ? '"' : '\'';
    default: return 0;
    }
}

bool fn_arrow(const key_item &item, TextInputAction &action)
{
    if ((item.mods & KBD_MOD_FN) == 0) return false;
    switch (item.key_code) {
    case KEY_F: action = TextInputAction::Up; return true;
    case KEY_X: action = TextInputAction::Down; return true;
    case KEY_Z: action = TextInputAction::Left; return true;
    case KEY_C: action = TextInputAction::Right; return true;
    default: return false;
    }
}

} // namespace

std::string text_input_key_text(const key_item *item)
{
    if (!item) return {};
    const auto lead = static_cast<unsigned char>(item->utf8[0]);
    if (lead >= 0x20 && lead != 0x7f) return item->utf8;
    if (lead != 0) return {}; // a control character (Enter, Backspace, Esc, ...)
    const char character = us_layout_character(item->key_code, (item->mods & KBD_MOD_SHIFT) != 0);
    return character ? std::string(1, character) : std::string();
}

TextInputAction text_input_action(const key_item *item, bool multiline)
{
    if (!item || item->key_state == KBD_KEY_RELEASED) return TextInputAction::None;
    const bool fresh = item->key_state == KBD_KEY_PRESSED;
    TextInputAction arrow = TextInputAction::None;
    if (fn_arrow(*item, arrow)) return arrow;
    switch (item->key_code) {
    case KEY_ESC: return fresh ? TextInputAction::Cancel : TextInputAction::None;
    case KEY_ENTER:
    case KEY_KPENTER:
        if (multiline) return TextInputAction::Newline;
        return fresh ? TextInputAction::Submit : TextInputAction::None;
    case KEY_BACKSPACE: return TextInputAction::Backspace;
    case KEY_DELETE: return TextInputAction::DeleteForward;
    case KEY_LEFT: return TextInputAction::Left;
    case KEY_RIGHT: return TextInputAction::Right;
    case KEY_UP: return multiline ? TextInputAction::Up : TextInputAction::None;
    case KEY_DOWN: return multiline ? TextInputAction::Down : TextInputAction::None;
    case KEY_HOME: return TextInputAction::Home;
    case KEY_END: return TextInputAction::End;
    case KEY_TAB: return TextInputAction::None;
    default: break;
    }
    if (item->mods & (KBD_MOD_CTRL | KBD_MOD_ALT | KBD_MOD_LOGO)) return TextInputAction::None;
    return text_input_key_text(item).empty() ? TextInputAction::None : TextInputAction::InsertText;
}

} // namespace cp0
