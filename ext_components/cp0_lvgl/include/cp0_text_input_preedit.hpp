/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

// The input method's pre-edit as cp0::TextInput shows it inline: the text to
// splice in at the cursor, the caret inside it and the clause being converted,
// all counted in code points (what lv_textarea and lv_label index by).
// Pure logic, no LVGL.

#pragma once

#include "cp0_ime.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace cp0 {

struct TextInputPreedit
{
    struct Range
    {
        uint32_t start = 0;  // code points from the start of the pre-edit
        uint32_t length = 0; // code points
    };

    std::string text;             // the segments joined, UTF-8
    uint32_t length = 0;          // code points in `text`
    uint32_t caret = 0;           // code points before the caret
    std::vector<Range> highlights; // clauses being converted

    bool empty() const { return text.empty(); }

    // From the cp0_ime_preedit_handler_t arguments. `cursor` is a byte offset
    // into the joined text (-1 or out of range: the end); a cursor inside a
    // multi-byte character moves to that character's end.
    static TextInputPreedit from_segments(const cp0_ime_preedit_segment_t *segments, int count,
                                          int cursor);
};

// Code points in `text` (UTF-8; stray continuation bytes join the character before).
uint32_t utf8_length(const std::string &text);
// Byte offset of code point `index` in `text`, clamped to text.size().
size_t utf8_byte_offset(const std::string &text, uint32_t index);
// `text` without the `length` code points that start at code point `start`.
std::string utf8_erase(const std::string &text, uint32_t start, uint32_t length);

} // namespace cp0
