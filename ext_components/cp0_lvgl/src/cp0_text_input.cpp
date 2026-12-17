/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "cp0_text_input.hpp"

#include "cp0_ime.h"

#include <utility>

namespace cp0 {

namespace {

// The pre-edit is display only: splicing it in or out must not be cut by the
// field's character limit or filter (the committed text still is), and with a
// limit lv_textarea_set_text would add the text one character at a time.
class UnlimitedTextArea
{
public:
    explicit UnlimitedTextArea(lv_obj_t *textarea)
        : textarea_(textarea), max_length_(lv_textarea_get_max_length(textarea)),
          accepted_(lv_textarea_get_accepted_chars(textarea))
    {
        lv_textarea_set_max_length(textarea_, 0);
        lv_textarea_set_accepted_chars(textarea_, nullptr);
    }
    ~UnlimitedTextArea()
    {
        lv_textarea_set_accepted_chars(textarea_, accepted_);
        lv_textarea_set_max_length(textarea_, max_length_);
    }
    UnlimitedTextArea(const UnlimitedTextArea &) = delete;
    UnlimitedTextArea &operator=(const UnlimitedTextArea &) = delete;

private:
    lv_obj_t *textarea_;
    uint32_t max_length_;
    const char *accepted_;
};

} // namespace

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
    label_ = lv_textarea_get_label(textarea_);
    lv_textarea_set_one_line(textarea_, !options_.multiline);
    lv_obj_add_event_cb(screen_, screen_event_cb, LV_EVENT_ALL, this);
    lv_obj_add_event_cb(textarea_, delete_event_cb, LV_EVENT_DELETE, this);
    if (label_) {
        lv_obj_add_event_cb(label_, label_draw_cb, LV_EVENT_DRAW_MAIN_BEGIN, this);
        lv_obj_add_event_cb(label_, label_draw_cb, LV_EVENT_DRAW_MAIN_END, this);
    }
    return true;
}

void TextInput::detach()
{
    deactivate();
    if (screen_) lv_obj_remove_event_cb_with_user_data(screen_, screen_event_cb, this);
    if (textarea_) lv_obj_remove_event_cb_with_user_data(textarea_, delete_event_cb, this);
    if (label_) lv_obj_remove_event_cb_with_user_data(label_, label_draw_cb, this);
    screen_ = nullptr;
    textarea_ = nullptr;
    label_ = nullptr;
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
    // Last: registering may hand over a pre-edit at once, which needs active_.
    if (options_.ime) cp0_ime_set_preedit_handler(preedit_cb, this);
}

void TextInput::deactivate()
{
    if (!active_) return;
    active_ = false;
    hide_preedit();
    if (options_.ime)
        cp0_ime_clear_preedit_handler(this);
    else
        cp0_ime_pop_suppress();
    cp0_keyboard_set_input_context(saved_context_);
    cp0_keyboard_set_lvgl_keypad_intercept(saved_intercept_);
    if (textarea_) lv_obj_remove_state(textarea_, LV_STATE_FOCUSED);
}

std::string TextInput::text() const
{
    const char *value = textarea_ ? lv_textarea_get_text(textarea_) : nullptr;
    const std::string shown = value ? value : "";
    return preedit_.empty() ? shown : utf8_erase(shown, preedit_start_, preedit_.length);
}

void TextInput::set_text(const std::string &text)
{
    if (!textarea_) return;
    // The new text replaces any pre-edit on screen; the input method shows
    // its composition again with its next update.
    preedit_ = TextInputPreedit{};
    preedit_boxes_.clear();
    lv_textarea_set_text(textarea_, text.c_str());
    lv_textarea_set_cursor_pos(textarea_, LV_TEXTAREA_CURSOR_LAST);
}

bool TextInput::handle_key(const key_item &item)
{
    if (!active_ || !textarea_) return false;
    if (preedit_.empty()) {
        bool unused = false;
        return handle_key_without_preedit(item, unused);
    }
    // A key that reaches the field while the input method composes (a key it
    // forwarded, or one let through while fcitx5 resyncs) edits the real text:
    // take the pre-edit out, apply the key, then put the pre-edit back.
    TextInputPreedit preedit = preedit_;
    hide_preedit();
    bool restore = true;
    const bool consumed = handle_key_without_preedit(item, restore);
    if (restore && active_ && textarea_ && preedit_.empty()) show_preedit(std::move(preedit));
    return consumed;
}

bool TextInput::handle_key_without_preedit(const key_item &item, bool &may_restore)
{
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
        may_restore = false;
        if (options_.on_submit) options_.on_submit();
        return true;
    case TextInputAction::Cancel:
        if (!options_.on_cancel) return false;
        may_restore = false;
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

void TextInput::show_preedit(TextInputPreedit preedit)
{
    hide_preedit();
    if (preedit.empty() || !textarea_) return;
    const uint32_t start = lv_textarea_get_cursor_pos(textarea_);
    {
        UnlimitedTextArea unlimited(textarea_);
        lv_textarea_add_text(textarea_, preedit.text.c_str());
    }
    preedit_ = std::move(preedit);
    preedit_start_ = start;
    preedit_boxes_.clear();
    lv_textarea_set_cursor_pos(textarea_, static_cast<int32_t>(start + preedit_.caret));
    if (label_) lv_obj_invalidate(label_);
}

void TextInput::hide_preedit()
{
    if (preedit_.empty()) return;
    const uint32_t length = preedit_.length;
    preedit_ = TextInputPreedit{};
    preedit_boxes_.clear();
    if (!textarea_) return;
    const char *value = lv_textarea_get_text(textarea_);
    const std::string text = utf8_erase(value ? value : "", preedit_start_, length);
    {
        UnlimitedTextArea unlimited(textarea_);
        lv_textarea_set_text(textarea_, text.c_str());
    }
    lv_textarea_set_cursor_pos(textarea_, static_cast<int32_t>(preedit_start_));
}

void TextInput::draw_preedit(lv_event_t *event)
{
    if (preedit_.empty() || !label_) return;
    lv_layer_t *layer = lv_event_get_layer(event);
    const lv_font_t *font = lv_obj_get_style_text_font(label_, LV_PART_MAIN);
    if (!layer || !font) return;

    if (preedit_boxes_.empty()) {
        // One box per code point, relative to the label (as the text area
        // places its cursor). A code point that ends a wrapped line has no
        // right neighbour on its line: measure its glyph instead.
        const char *raw = lv_label_get_text(label_);
        const std::string all = raw ? raw : "";
        const int32_t line_height = lv_font_get_line_height(font);
        const int32_t letter_space = lv_obj_get_style_text_letter_space(label_, LV_PART_MAIN);
        std::vector<lv_point_t> at(preedit_.length + 1);
        for (uint32_t i = 0; i <= preedit_.length; ++i)
            lv_label_get_letter_pos(label_, preedit_start_ + i, &at[i]);
        for (uint32_t i = 0; i < preedit_.length; ++i) {
            int32_t width = at[i + 1].x - at[i].x;
            if (at[i + 1].y != at[i].y || width <= 0) {
                const size_t from = utf8_byte_offset(all, preedit_start_ + i);
                const size_t to = utf8_byte_offset(all, preedit_start_ + i + 1);
                lv_point_t size{};
                lv_text_get_size(&size, all.substr(from, to - from).c_str(), font, letter_space, 0,
                                 LV_COORD_MAX, LV_TEXT_FLAG_NONE);
                width = size.x;
            }
            preedit_boxes_.push_back(
                {at[i].x, at[i].y, at[i].x + width - 1, at[i].y + line_height - 1});
        }
    }

    lv_area_t origin{};
    lv_obj_get_coords(label_, &origin);
    auto highlighted = [this](uint32_t index) {
        for (const auto &range : preedit_.highlights)
            if (index >= range.start && index < range.start + range.length) return true;
        return false;
    };
    lv_draw_fill_dsc_t fill;
    lv_draw_fill_dsc_init(&fill);
    fill.opa = LV_OPA_COVER;
    const bool behind_text = lv_event_get_code(event) == LV_EVENT_DRAW_MAIN_BEGIN;
    fill.color = behind_text ? options_.preedit_highlight
                             : lv_obj_get_style_text_color_filtered(label_, LV_PART_MAIN);
    for (uint32_t i = 0; i < preedit_boxes_.size(); ++i) {
        const lv_area_t &box = preedit_boxes_[i];
        if (box.x2 < box.x1) continue;
        lv_area_t area = {origin.x1 + box.x1, origin.y1 + box.y1, origin.x1 + box.x2,
                          origin.y1 + box.y2};
        if (behind_text) {
            if (!highlighted(i)) continue; // the clause being converted
        } else {
            // Underline: 2 px under the clause being converted, 1 px elsewhere.
            area.y1 = area.y2 - (highlighted(i) ? 1 : 0);
        }
        lv_draw_fill(layer, &fill, &area);
    }
}

void TextInput::forget_objects()
{
    // The objects are being deleted: restore the keyboard, drop the pointers
    // without touching the objects (or their callbacks) again.
    preedit_ = TextInputPreedit{};
    preedit_boxes_.clear();
    deactivate();
    if (screen_) lv_obj_remove_event_cb_with_user_data(screen_, screen_event_cb, this);
    screen_ = nullptr;
    textarea_ = nullptr;
    label_ = nullptr;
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

void TextInput::preedit_cb(const cp0_ime_preedit_segment_t *segments, int count, int cursor,
                           void *user_data) noexcept
{
    try {
        auto *self = static_cast<TextInput *>(user_data);
        if (!self || !self->active_ || !self->textarea_) return;
        self->show_preedit(TextInputPreedit::from_segments(segments, count, cursor));
    } catch (...) {
    }
}

void TextInput::label_draw_cb(lv_event_t *event) noexcept
{
    try {
        auto *self = static_cast<TextInput *>(lv_event_get_user_data(event));
        if (self && lv_event_get_current_target(event) == self->label_) self->draw_preedit(event);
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
