/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "../main/ui/model/st_preedit_layout.hpp"

#include <cassert>
#include <cstdio>

namespace {

cp0::TextInputPreedit preedit(std::initializer_list<cp0_ime_preedit_segment_t> segments, int cursor)
{
    return cp0::TextInputPreedit::from_segments(segments.begin(), static_cast<int>(segments.size()),
                                                cursor);
}

} // namespace

int main()
{
    // No pre-edit: no runs, caret at the start.
    auto none = st_preedit_runs(cp0::TextInputPreedit{});
    assert(none.runs.empty() && none.caret == 0);

    // Plain kana, caret at the end.
    auto kana = st_preedit_runs(preedit({{"にほんご", 0}}, -1));
    assert(kana.runs.size() == 1 && kana.runs[0].text == "にほんご" && !kana.runs[0].highlight);
    assert(kana.caret == 1);

    // Caret inside plain text splits the run.
    auto middle = st_preedit_runs(preedit({{"にほんご", 0}}, 6));
    assert(middle.runs.size() == 2);
    assert(middle.runs[0].text == "にほ" && middle.runs[1].text == "んご");
    assert(middle.caret == 1);

    // Caret at the start.
    auto start = st_preedit_runs(preedit({{"かな", 0}}, 0));
    assert(start.runs.size() == 1 && start.caret == 0);

    // Clauses: highlighted clause, caret after it, rest plain.
    auto clauses = st_preedit_runs(preedit({{"日本語", 1}, {"を", 0}, {"かく", 0}}, 9));
    assert(clauses.runs.size() == 2);
    assert(clauses.runs[0].text == "日本語" && clauses.runs[0].highlight);
    assert(clauses.runs[1].text == "をかく" && !clauses.runs[1].highlight);
    assert(clauses.caret == 1);

    // Caret inside the highlighted clause.
    auto inside = st_preedit_runs(preedit({{"日本語", 1}, {"を", 0}}, 3));
    assert(inside.runs.size() == 3);
    assert(inside.runs[0].text == "日" && inside.runs[0].highlight);
    assert(inside.runs[1].text == "本語" && inside.runs[1].highlight);
    assert(inside.runs[2].text == "を" && !inside.runs[2].highlight);
    assert(inside.caret == 1);

    // Overlay placement on a 320 px terminal.
    assert(st_preedit_overlay_x(70, 56, 320) == 70);   // fits after the cursor
    assert(st_preedit_overlay_x(280, 56, 320) == 264); // moves left to end at the edge
    assert(st_preedit_overlay_x(0, 400, 320) == -80);  // wider: keep the end visible
    assert(st_preedit_overlay_x(-5, 10, 320) == 0);

    std::puts("st preedit layout tests passed");
    return 0;
}
