/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#define APP_PAGE_IMPLEMENTATION_UNIT
#include "ui_app_st.hpp"
#include "../model/st_preedit_layout.hpp"

#include <utility>

// Inline IME pre-edit for the CLI terminal, drawn like cp0::TextInput draws it
// in Memo: underlined, the clause being converted on a blue background, with a
// caret. The terminal grid cannot open a gap, so the composition covers the
// cells from the cursor on until it is committed; the shell only ever sees
// the committed text (IME_COMMIT keys through write_key).

namespace {

constexpr uint32_t kPreeditHighlight = 0x3d7eff;
constexpr int kCaretWidth = 2;

} // namespace

void UISTPage::attach_ime_preedit()
{
    if (preedit_handler_set_) return;
    preedit_handler_set_ = true;
    cp0_ime_set_preedit_handler(static_preedit_cb, this);
}

void UISTPage::detach_ime_preedit()
{
    set_preedit(cp0::TextInputPreedit{});
    if (!preedit_handler_set_) return;
    preedit_handler_set_ = false;
    cp0_ime_clear_preedit_handler(this);
}

void UISTPage::static_preedit_cb(const cp0_ime_preedit_segment_t *segments, int count, int cursor,
                                 void *user_data) noexcept
{
    auto *self = static_cast<UISTPage *>(user_data);
    if (!self) return;
    try {
        if (self->preedit_handler_set_)
            self->set_preedit(cp0::TextInputPreedit::from_segments(segments, count, cursor));
    } catch (...) {
        self->recover_callback_failure();
    }
}

void UISTPage::set_preedit(cp0::TextInputPreedit preedit)
{
    if (preedit.empty() && preedit_.empty()) return;
    preedit_ = std::move(preedit);
    rebuild_preedit_overlay();
    update_preedit_position();
    if (!preedit_.empty())
        show_cursor(false); // the overlay draws the caret
    else if (terminal_active_ && cursor_visible_mode_ && !help_visible())
        show_cursor(true);
}

void UISTPage::rebuild_preedit_overlay()
{
    if (preedit_.empty()) {
        if (preedit_box_) lv_obj_add_flag(preedit_box_, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    if (!term_canvas_ || !mono_font_) return;
    if (!preedit_box_) {
        preedit_box_ = lv_obj_create(term_canvas_);
        if (!preedit_box_) return;
        lv_obj_add_event_cb(preedit_box_, static_renderer_delete_cb, LV_EVENT_DELETE, this);
        lv_obj_remove_style_all(preedit_box_);
        lv_obj_set_style_bg_color(preedit_box_, palette(DEFAULT_BG), 0);
        lv_obj_set_style_bg_opa(preedit_box_, LV_OPA_COVER, 0);
        lv_obj_set_size(preedit_box_, LV_SIZE_CONTENT, CHAR_H);
        lv_obj_set_flex_flow(preedit_box_, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(preedit_box_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_clear_flag(preedit_box_,
                          static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    }
    lv_obj_clean(preedit_box_);

    auto add_caret = [this] {
        lv_obj_t *caret = lv_obj_create(preedit_box_);
        if (!caret) return;
        lv_obj_remove_style_all(caret);
        lv_obj_set_size(caret, kCaretWidth, CHAR_H);
        lv_obj_set_style_bg_color(caret, palette(DEFAULT_FG), 0);
        lv_obj_set_style_bg_opa(caret, LV_OPA_COVER, 0);
    };
    const STPreeditRuns layout = st_preedit_runs(preedit_);
    for (size_t index = 0; index < layout.runs.size(); ++index) {
        if (index == layout.caret) add_caret();
        lv_obj_t *label = lv_label_create(preedit_box_);
        if (!label) continue;
        lv_obj_set_style_text_font(label, mono_font_, 0);
        lv_obj_set_style_text_color(label, palette(DEFAULT_FG), 0);
        lv_obj_set_style_pad_all(label, 0, 0);
        lv_obj_set_style_text_letter_space(label, 0, 0);
        lv_obj_set_height(label, CHAR_H);
        // Underline as a bottom border: the FreeType faces carry no underline
        // metrics for LV_TEXT_DECOR_UNDERLINE. 2 px under the clause being
        // converted, 1 px elsewhere, as cp0::TextInput draws it.
        lv_obj_set_style_border_side(label, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_width(label, layout.runs[index].highlight ? 2 : 1, 0);
        lv_obj_set_style_border_color(label, palette(DEFAULT_FG), 0);
        lv_obj_set_style_border_opa(label, LV_OPA_COVER, 0);
        if (layout.runs[index].highlight) {
            lv_obj_set_style_bg_color(label, lv_color_hex(kPreeditHighlight), 0);
            lv_obj_set_style_bg_opa(label, LV_OPA_COVER, 0);
        }
        lv_label_set_text(label, layout.runs[index].text.c_str());
    }
    if (layout.caret >= layout.runs.size()) add_caret();
    lv_obj_clear_flag(preedit_box_, LV_OBJ_FLAG_HIDDEN);
}

void UISTPage::update_preedit_position()
{
    if (!preedit_box_ || preedit_.empty()) return;
    const bool outside_view = big_mode_ &&
        (cursor_.x < viewport_x_ || cursor_.x >= viewport_x_ + visible_cols() ||
         cursor_.y < viewport_y_ || cursor_.y >= viewport_y_ + visible_rows());
    if (scrollback_offset_ > 0 || help_visible() || outside_view) {
        lv_obj_add_flag(preedit_box_, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    const int x = clamp(cursor_.x - (big_mode_ ? viewport_x_ : 0), 0, visible_cols() - 1);
    const int y = clamp(cursor_.y - (big_mode_ ? viewport_y_ : 0), 0, visible_rows() - 1);
    lv_obj_update_layout(preedit_box_);
    const int width = lv_obj_get_width(preedit_box_);
    lv_obj_set_pos(preedit_box_, st_preedit_overlay_x(x * CHAR_W, width, visible_cols() * CHAR_W),
                   y * CHAR_H);
    lv_obj_clear_flag(preedit_box_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(preedit_box_);
}
