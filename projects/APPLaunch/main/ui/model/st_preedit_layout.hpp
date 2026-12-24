/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

// Inline IME pre-edit in the CLI terminal: the composition is drawn over the
// terminal cells from the cursor on (a terminal grid cannot open a gap the way
// a text area does). Pure logic, no LVGL.

#include "cp0_text_input_preedit.hpp"

#include <cstddef>
#include <string>
#include <vector>

struct STPreeditRun
{
    std::string text;
    bool highlight = false; // the clause being converted
};

struct STPreeditRuns
{
    std::vector<STPreeditRun> runs;
    size_t caret = 0; // the caret is drawn before runs[caret] (== runs.size(): at the end)
};

// Splits the pre-edit into runs of equal highlighting, with an extra split at
// the caret so the caret can sit between two runs.
STPreeditRuns st_preedit_runs(const cp0::TextInputPreedit &preedit);

// Left edge, in pixels, of an overlay `width` wide that starts at the cursor
// (`cursor_x`) in an area `area_width` wide. An overlay that would run past
// the right edge moves left to end at it; one wider than the area keeps its
// end (where the caret usually is) visible and starts off-screen (negative).
int st_preedit_overlay_x(int cursor_x, int width, int area_width);
