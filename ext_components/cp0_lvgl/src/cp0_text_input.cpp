/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "cp0_text_input.hpp"

#include "cp0_ime.h"

#include <utility>

namespace cp0 {

TextInput::~TextInput()
{
    detach();
}

bool TextInput::attach(lv_obj_t *screen, lv_obj_t *textarea, TextInputOptions options)
{
    detach();
    if (!screen || !textarea) return false;
    screen_ = screen;
    textarea_ = textarea;
    options_ = std::move(options);
    lv_textarea_set_one_line(textarea_, !options_.multiline);
    lv_obj_add_event_cb(screen_, screen_event_cb, LV_EVENT_ALL, this);
    lv_obj_add_event_cb(textarea_, delete_event_cb, LV_EVENT_DELETE, this);
    return true;
}

void TextInput::detach()
{
    deactivate();
    if (screen_) lv_obj_remove_event_cb_with_user_data(screen_, screen_event_cb, this);
    if (textarea_) lv_obj_remove_event_cb_with_user_data(textarea_, delete_event_cb, this);
    screen_ = nullptr;
    textarea_ = nullptr;
    options_ = TextInputOptions{};
}

void TextInput::activate()
{
    if (active_ || !textarea_) return;
    saved_context_ = cp0_keyboard_get_input_context();
    saved_intercept_ = cp0_keyboard_get_lvgl_keypad_intercept();
    cp0_keyboard_set_input_context(KBD_INPUT_CONTEXT_TEXT);
    cp0_keyboard_set_lvgl_keypad_intercept(1);
    if (!options_.ime) cp0_ime_push_suppress();
    active_ = true;
    lv_obj_add_state(textarea_, LV_STATE_FOCUSED);
}

void TextInput::deactivate()
{
    if (!active_) return;
    active_ = false;
    if (!options_.ime) cp0_ime_pop_suppress();
    cp0_keyboard_set_input_context(saved_context_);
    cp0_keyboard_set_lvgl_keypad_intercept(saved_intercept_);
    if (textarea_) lv_obj_remove_state(textarea_, LV_STATE_FOCUSED);
}

std::string TextInput::text() const
{
    const char *value = textarea_ ? lv_textarea_get_text(textarea_) : nullptr;
    return value ? value : "";
}

void TextInput::set_text(const std::string &text)
{
    if (!textarea_) return;
    lv_textarea_set_text(textarea_, text.c_str());
    lv_textarea_set_cursor_pos(textarea_, LV_TEXTAREA_CURSOR_LAST);
}

bool TextInput::handle_key(const key_item &item)
{
    if (!active_ || !textarea_) return false;
    if (options_.on_key && options_.on_key(item)) return true;
    if (!active_ || !textarea_) return true; // on_key closed the field

    const std::string before = text();
    switch (text_input_action(&item, options_.multiline)) {
    case TextInputAction::None: return false;
    case TextInputAction::InsertText: {
        const std::string insert = text_input_key_text(&item);
        lv_textarea_add_text(textarea_, insert.c_str());
        break;
    }
    case TextInputAction::Newline: lv_textarea_add_char(textarea_, '\n'); break;
    case TextInputAction::Backspace: lv_textarea_delete_char(textarea_); break;
    case TextInputAction::DeleteForward: lv_textarea_delete_char_forward(textarea_); break;
    case TextInputAction::Left: lv_textarea_cursor_left(textarea_); break;
    case TextInputAction::Right: lv_textarea_cursor_right(textarea_); break;
    case TextInputAction::Up: lv_textarea_cursor_up(textarea_); break;
    case TextInputAction::Down: lv_textarea_cursor_down(textarea_); break;
    case TextInputAction::Home: lv_textarea_set_cursor_pos(textarea_, 0); break;
    case TextInputAction::End: lv_textarea_set_cursor_pos(textarea_, LV_TEXTAREA_CURSOR_LAST); break;
    case TextInputAction::Submit:
        // The callback may detach or destroy this object: touch nothing after.
        if (options_.on_submit) options_.on_submit();
        return true;
    case TextInputAction::Cancel:
        if (!options_.on_cancel) return false;
        options_.on_cancel();
        return true;
    }
    if (options_.on_change && text() != before) options_.on_change();
    return true;
}

void TextInput::style_cursor(lv_obj_t *textarea, lv_color_t color)
{
    if (!textarea) return;
    // The default theme styles the focused cursor, so set both selectors.
    for (const lv_style_selector_t cursor :
         {static_cast<lv_style_selector_t>(LV_PART_CURSOR),
          static_cast<lv_style_selector_t>(LV_PART_CURSOR | LV_STATE_FOCUSED)}) {
        lv_obj_set_style_bg_opa(textarea, LV_OPA_TRANSP, cursor);
        lv_obj_set_style_border_side(textarea, LV_BORDER_SIDE_LEFT, cursor);
        lv_obj_set_style_border_width(textarea, 2, cursor);
        lv_obj_set_style_border_color(textarea, color, cursor);
        lv_obj_set_style_border_opa(textarea, LV_OPA_COVER, cursor);
        lv_obj_set_style_anim_duration(textarea, 500, cursor);
    }
}

void TextInput::forget_objects()
{
    // The objects are being deleted: restore the keyboard, drop the pointers
    // without touching the objects' callbacks again.
    deactivate();
    if (screen_) lv_obj_remove_event_cb_with_user_data(screen_, screen_event_cb, this);
    screen_ = nullptr;
    textarea_ = nullptr;
}

void TextInput::screen_event_cb(lv_event_t *event) noexcept
{
    try {
        auto *self = static_cast<TextInput *>(lv_event_get_user_data(event));
        if (!self || lv_event_get_current_target(event) != self->screen_) return;
        const lv_event_code_t code = lv_event_get_code(event);
        if (code == LV_EVENT_DELETE) {
            if (lv_event_get_target(event) == self->screen_) {
                if (self->textarea_)
                    lv_obj_remove_event_cb_with_user_data(self->textarea_, delete_event_cb, self);
                self->forget_objects();
            }
            return;
        }
        if (LV_EVENT_KEYBOARD == 0 || code != static_cast<lv_event_code_t>(LV_EVENT_KEYBOARD)) return;
        const auto *item = static_cast<const key_item *>(lv_event_get_param(event));
        // A consumed key must not also reach the page's own handler (for
        // example the Esc that closed the field must not leave the page too).
        // `self` may be gone after handle_key; only `event` is used below.
        if (item && self->handle_key(*item)) lv_event_stop_processing(event);
    } catch (...) {
    }
}

void TextInput::delete_event_cb(lv_event_t *event) noexcept
{
    auto *self = static_cast<TextInput *>(lv_event_get_user_data(event));
    if (!self || lv_event_get_target(event) != self->textarea_) return;
    self->forget_objects();
}

} // namespace cp0
