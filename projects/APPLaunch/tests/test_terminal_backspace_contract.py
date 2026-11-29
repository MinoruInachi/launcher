# SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
#
# SPDX-License-Identifier: MIT

"""Backspace in the CLI terminal moves exactly one column.

Shells (readline, zle) count display columns: deleting one wide character
such as "あ" sends "\\b\\b\\x1b[K".  If BS skipped the wide character's
continuation cell, those two BS moved four columns and the screen lost two
characters while the command line still held one of them.  xterm and st move
one column, and from the pending-wrap position land on the second to last.
"""

import re
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PARSER = (ROOT / "main/ui/page_app/ui_app_st_parser.cpp").read_text()

match = re.search(r"case '\\b':(.*?)break;", PARSER, re.S)
assert match, "control_code() must handle '\\b'"
body = re.sub(r"//[^\n]*", "", match.group(1))
assert "continuation" not in body, "BS must not skip a wide character's continuation cell"
assert "term_cols_ - 1" in body, "BS from the pending-wrap column must land on cols - 2"
print("terminal backspace contract passed")
