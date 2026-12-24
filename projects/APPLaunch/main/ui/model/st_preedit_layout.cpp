/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "st_preedit_layout.hpp"

#include <cstdint>

namespace {

bool highlighted(const cp0::TextInputPreedit &preedit, uint32_t index)
{
    for (const auto &range : preedit.highlights)
        if (index >= range.start && index < range.start + range.length) return true;
    return false;
}

} // namespace

STPreeditRuns st_preedit_runs(const cp0::TextInputPreedit &preedit)
{
    STPreeditRuns result;
    const uint32_t caret = preedit.caret > preedit.length ? preedit.length : preedit.caret;
    bool caret_placed = false;
    for (uint32_t index = 0; index < preedit.length; ++index) {
        const bool highlight = highlighted(preedit, index);
        if (index == caret) {
            // The caret opens a new run, whatever the highlighting.
            result.caret = result.runs.size();
            caret_placed = true;
            result.runs.push_back({std::string(), highlight});
        } else if (result.runs.empty() || result.runs.back().highlight != highlight) {
            result.runs.push_back({std::string(), highlight});
        }
        const size_t from = cp0::utf8_byte_offset(preedit.text, index);
        const size_t to = cp0::utf8_byte_offset(preedit.text, index + 1);
        result.runs.back().text.append(preedit.text, from, to - from);
    }
    if (!caret_placed) result.caret = result.runs.size();
    return result;
}

int st_preedit_overlay_x(int cursor_x, int width, int area_width)
{
    if (cursor_x < 0) cursor_x = 0;
    if (cursor_x + width <= area_width) return cursor_x;
    return area_width - width;
}
