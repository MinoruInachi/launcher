/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "cp0_text_input_preedit.hpp"

namespace cp0 {

namespace {

bool is_continuation(unsigned char byte)
{
    return (byte & 0xc0) == 0x80;
}

// Code points that start in text[0, bytes); a character cut by `bytes` counts.
uint32_t code_points_before(const std::string &text, size_t bytes)
{
    uint32_t count = 0;
    for (size_t i = 0; i < bytes && i < text.size(); ++i)
        if (!is_continuation(static_cast<unsigned char>(text[i])) || i == 0) ++count;
    return count;
}

} // namespace

uint32_t utf8_length(const std::string &text)
{
    return code_points_before(text, text.size());
}

size_t utf8_byte_offset(const std::string &text, uint32_t index)
{
    size_t offset = 0;
    for (uint32_t seen = 0; offset < text.size() && seen < index; ++seen) {
        ++offset;
        while (offset < text.size() && is_continuation(static_cast<unsigned char>(text[offset])))
            ++offset;
    }
    return offset;
}

std::string utf8_erase(const std::string &text, uint32_t start, uint32_t length)
{
    const size_t first = utf8_byte_offset(text, start);
    const size_t last = utf8_byte_offset(text, start + length);
    std::string result = text;
    result.erase(first, last - first);
    return result;
}

TextInputPreedit TextInputPreedit::from_segments(const cp0_ime_preedit_segment_t *segments,
                                                 int count, int cursor)
{
    TextInputPreedit preedit;
    for (int i = 0; segments && i < count; ++i) {
        const std::string piece = segments[i].text ? segments[i].text : "";
        if (piece.empty()) continue;
        const uint32_t start = utf8_length(preedit.text);
        preedit.text += piece;
        if (segments[i].highlight) preedit.highlights.push_back({start, utf8_length(piece)});
    }
    preedit.length = utf8_length(preedit.text);
    if (cursor < 0 || static_cast<size_t>(cursor) >= preedit.text.size())
        preedit.caret = preedit.length;
    else
        preedit.caret = code_points_before(preedit.text, static_cast<size_t>(cursor));
    return preedit;
}

} // namespace cp0
