/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "cp0_ime.h"
#include "cp0_ime_internal.h"
#include "cp0_text_input_keys.hpp"
#include "input_keys.h"

#include <cassert>
#include <cstdio>

using cp0::TextInputAction;

namespace {

key_item key(uint32_t code, int state = KBD_KEY_PRESSED, const char *utf8 = "", uint32_t mods = 0)
{
    key_item item{};
    item.key_code = code;
    item.key_state = state;
    item.mods = mods;
    std::snprintf(item.utf8, sizeof(item.utf8), "%s", utf8);
    return item;
}

TextInputAction action(key_item item, bool multiline = true)
{
    return cp0::text_input_action(&item, multiline);
}

std::string text(key_item item)
{
    return cp0::text_input_key_text(&item);
}

} // namespace

int main()
{
    // Text, auto-repeat, and IME commits (no physical key, press only).
    assert(action(key(KEY_A, KBD_KEY_PRESSED, "a")) == TextInputAction::InsertText);
    assert(action(key(KEY_A, KBD_KEY_REPEATED, "a")) == TextInputAction::InsertText);
    assert(action(key(KEY_A, KBD_KEY_RELEASED, "a")) == TextInputAction::None);
    assert(action(key(0, KBD_KEY_PRESSED, "\xE6\x97\xA5")) == TextInputAction::InsertText);
    assert(text(key(0, KBD_KEY_PRESSED, "\xE6\x97\xA5")) == "\xE6\x97\xA5");

    // US-layout fallback for keys injected without text.
    assert(text(key(KEY_A)) == "a");
    assert(text(key(KEY_A, KBD_KEY_PRESSED, "", KBD_MOD_SHIFT)) == "A");
    assert(text(key(KEY_1, KBD_KEY_PRESSED, "", KBD_MOD_SHIFT)) == "!");
    assert(text(key(KEY_SPACE)) == " ");
    assert(text(key(KEY_ENTER, KBD_KEY_PRESSED, "\r")).empty());
    assert(text(key(KEY_LEFTSHIFT)).empty());
    assert(cp0::text_input_key_text(nullptr).empty());

    // Enter: newline in multi-line fields, submit (fresh press) in single-line ones.
    assert(action(key(KEY_ENTER, KBD_KEY_PRESSED, "\r")) == TextInputAction::Newline);
    assert(action(key(KEY_ENTER, KBD_KEY_REPEATED, "\r")) == TextInputAction::Newline);
    assert(action(key(KEY_ENTER, KBD_KEY_PRESSED, "\r"), false) == TextInputAction::Submit);
    assert(action(key(KEY_ENTER, KBD_KEY_REPEATED, "\r"), false) == TextInputAction::None);
    assert(action(key(KEY_KPENTER), false) == TextInputAction::Submit);

    // Esc cancels on a fresh press only.
    assert(action(key(KEY_ESC, KBD_KEY_PRESSED, "\x1b")) == TextInputAction::Cancel);
    assert(action(key(KEY_ESC, KBD_KEY_REPEATED, "\x1b")) == TextInputAction::None);
    assert(action(key(KEY_ESC, KBD_KEY_RELEASED, "\x1b")) == TextInputAction::None);

    // Editing and cursor keys.
    assert(action(key(KEY_BACKSPACE, KBD_KEY_REPEATED, "\x7f")) == TextInputAction::Backspace);
    assert(action(key(KEY_DELETE)) == TextInputAction::DeleteForward);
    assert(action(key(KEY_LEFT)) == TextInputAction::Left);
    assert(action(key(KEY_RIGHT)) == TextInputAction::Right);
    assert(action(key(KEY_UP)) == TextInputAction::Up);
    assert(action(key(KEY_DOWN)) == TextInputAction::Down);
    assert(action(key(KEY_UP), false) == TextInputAction::None);
    assert(action(key(KEY_HOME)) == TextInputAction::Home);
    assert(action(key(KEY_END)) == TextInputAction::End);
    assert(action(key(KEY_Z, KBD_KEY_PRESSED, "z", KBD_MOD_FN)) == TextInputAction::Left);
    assert(action(key(KEY_C, KBD_KEY_PRESSED, "c", KBD_MOD_FN)) == TextInputAction::Right);
    assert(action(key(KEY_F, KBD_KEY_PRESSED, "f", KBD_MOD_FN)) == TextInputAction::Up);
    assert(action(key(KEY_X, KBD_KEY_PRESSED, "x", KBD_MOD_FN)) == TextInputAction::Down);

    // Left to the app: Tab, modifier shortcuts (Ctrl+Space toggles fcitx5).
    assert(action(key(KEY_TAB, KBD_KEY_PRESSED, "\t")) == TextInputAction::None);
    assert(action(key(KEY_SPACE, KBD_KEY_PRESSED, " ", KBD_MOD_CTRL)) == TextInputAction::None);
    assert(action(key(KEY_S, KBD_KEY_PRESSED, "s", KBD_MOD_ALT)) == TextInputAction::None);
    assert(cp0::text_input_action(nullptr, true) == TextInputAction::None);

    // "Japanese input" setting values.
    assert(cp0::ime::parse_enabled_value("1", false));
    assert(!cp0::ime::parse_enabled_value("0", true));
    assert(cp0::ime::parse_enabled_value("garbage", true));
    assert(!cp0::ime::parse_enabled_value("", false));
    assert(cp0::ime::enabled_from_config_json("{\"ime_enabled\": 0, \"volume\": 30}", true) == false);
    assert(cp0::ime::enabled_from_config_json("{\"ime_enabled\": 1}", false) == true);
    assert(cp0::ime::enabled_from_config_json("{\"volume\": 30}", true) == true);
    assert(cp0::ime::enabled_from_config_json("not json", true) == true);
    assert(std::string(CP0_IME_CONFIG_KEY) == "ime_enabled");

    std::puts("text input key tests passed");
    return 0;
}
