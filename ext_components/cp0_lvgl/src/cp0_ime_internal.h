/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "cp0_ime.h"

#ifdef __cplusplus
#include "cp0_config_json.h"

#include <string>
#include <utility>
#include <vector>
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Implemented by the fcitx5 bridge (or the stub): applies the user setting to
 * the running bridge without storing it. LVGL thread only. */
void cp0_ime_apply_enabled(int enabled);

#ifdef __cplusplus
}

namespace cp0::ime {

// "1"/"0" (also "true"/"false"); anything else keeps `fallback`.
inline bool parse_enabled_value(const std::string &value, bool fallback)
{
    if (value == "1" || value == "true") return true;
    if (value == "0" || value == "false") return false;
    return fallback;
}

// Reads CP0_IME_CONFIG_KEY from a config.json document; `fallback` when the
// key is missing or the document does not parse.
inline bool enabled_from_config_json(const std::string &json, bool fallback)
{
    std::vector<std::pair<std::string, std::string>> entries;
    if (!cp0cfg::from_json(json, entries)) return fallback;
    for (const auto &entry : entries)
        if (entry.first == CP0_IME_CONFIG_KEY) return parse_enabled_value(entry.second, fallback);
    return fallback;
}

} // namespace cp0::ime
#endif
