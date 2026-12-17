/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "cp0_text_input_preedit.hpp"

#include <cassert>
#include <cstdio>

using cp0::TextInputPreedit;

int main()
{
    // UTF-8 helpers count code points, as lv_textarea and lv_label do.
    assert(cp0::utf8_length("") == 0);
    assert(cp0::utf8_length("abc") == 3);
    assert(cp0::utf8_length("日本語") == 3);
    assert(cp0::utf8_length("aあb") == 3);
    assert(cp0::utf8_byte_offset("aあb", 0) == 0);
    assert(cp0::utf8_byte_offset("aあb", 1) == 1);
    assert(cp0::utf8_byte_offset("aあb", 2) == 4);
    assert(cp0::utf8_byte_offset("aあb", 3) == 5);
    assert(cp0::utf8_byte_offset("aあb", 9) == 5);
    assert(cp0::utf8_erase("買うにほんごもの", 2, 4) == "買うもの");
    assert(cp0::utf8_erase("abc", 3, 2) == "abc");
    assert(cp0::utf8_erase("abc", 1, 9) == "a");

    // No segments, or only empty ones: no pre-edit.
    assert(TextInputPreedit::from_segments(nullptr, 0, -1).empty());
    const cp0_ime_preedit_segment_t blank[] = {{"", 0}, {"", 1}};
    assert(TextInputPreedit::from_segments(blank, 2, 0).empty());

    // Plain composition, caret at the end by default (fcitx5 sends -1 or bytes).
    const cp0_ime_preedit_segment_t kana[] = {{"にほんご", 0}};
    auto plain = TextInputPreedit::from_segments(kana, 1, -1);
    assert(plain.text == "にほんご" && plain.length == 4 && plain.caret == 4);
    assert(plain.highlights.empty());
    assert(TextInputPreedit::from_segments(kana, 1, 12).caret == 4);
    assert(TextInputPreedit::from_segments(kana, 1, 99).caret == 4);
    assert(TextInputPreedit::from_segments(kana, 1, 0).caret == 0);
    // The cursor is a byte offset: 6 bytes = 2 kana.
    assert(TextInputPreedit::from_segments(kana, 1, 6).caret == 2);
    // Inside a character: the caret goes after it.
    assert(TextInputPreedit::from_segments(kana, 1, 4).caret == 2);

    // Clause conversion: the highlighted clause is a code point range.
    const cp0_ime_preedit_segment_t clauses[] = {{"日本語", 1}, {"", 0}, {"を", 0}, {"か", 1}};
    auto converting = TextInputPreedit::from_segments(clauses, 4, 9);
    assert(converting.text == "日本語をか");
    assert(converting.length == 5);
    assert(converting.caret == 3);
    assert(converting.highlights.size() == 2);
    assert(converting.highlights[0].start == 0 && converting.highlights[0].length == 3);
    assert(converting.highlights[1].start == 4 && converting.highlights[1].length == 1);

    // A null segment text is treated as empty.
    const cp0_ime_preedit_segment_t with_null[] = {{nullptr, 1}, {"a", 0}};
    auto tolerant = TextInputPreedit::from_segments(with_null, 2, -1);
    assert(tolerant.text == "a" && tolerant.highlights.empty());

    std::puts("text input preedit tests passed");
    return 0;
}
