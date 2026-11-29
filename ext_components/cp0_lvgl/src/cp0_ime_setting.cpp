/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

// The "Japanese input" user setting. Built in every configuration (with or
// without the fcitx5 bridge) so apps and the Settings page can always read and
// change it.

#include "cp0_ime.h"
#include "cp0_ime_internal.h"

#include "cp0_sync_signal.hpp"
#include "hal_lvgl_bsp.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace {

int enabled_cache = -1;

// Apps without the config service (CONFIG_CP0_LVGL_INIT_CONFIG off, e.g. ZClaw)
// still honour the setting the launcher stored in the device config file.
bool read_config_file(bool fallback)
{
#if defined(HAL_PLATFORM_SDL)
    return fallback;
#else
    const char *home = std::getenv("HOME");
    const std::string path =
        std::string(home && home[0] ? home : "/root") + "/.config/cardputerzero/config.json";
    FILE *file = std::fopen(path.c_str(), "rb");
    if (!file) return fallback;
    std::string text;
    char buffer[4096];
    size_t count = 0;
    while ((count = std::fread(buffer, 1, sizeof(buffer), file)) > 0 && text.size() < 256 * 1024)
        text.append(buffer, count);
    std::fclose(file);
    return cp0::ime::enabled_from_config_json(text, fallback);
#endif
}

bool read_setting()
{
    bool answered = false;
    bool enabled = true;
    cp0::signal::invoke_noexcept([&] {
        cp0_signal_config_api({"GetInt", CP0_IME_CONFIG_KEY, "1"}, [&](int code, std::string data) {
            if (code != 0) return;
            answered = true;
            enabled = cp0::ime::parse_enabled_value(data, true);
        });
    });
    return answered ? enabled : read_config_file(true);
}

bool store_setting(bool enabled)
{
    bool stored = false;
    cp0::signal::invoke_noexcept([&] {
        cp0_signal_config_api({"SetInt", CP0_IME_CONFIG_KEY, enabled ? "1" : "0"},
                              [&](int code, std::string) { stored = code == 0; });
    });
    if (!stored) return false;
    bool saved = false;
    cp0::signal::invoke_noexcept([&] {
        cp0_signal_config_api({"Save"}, [&](int code, std::string) { saved = code == 0; });
    });
    return saved;
}

} // namespace

extern "C" int cp0_ime_get_enabled(void)
{
    if (enabled_cache < 0) enabled_cache = read_setting() ? 1 : 0;
    return enabled_cache;
}

extern "C" int cp0_ime_set_enabled(int enabled)
{
    enabled_cache = enabled ? 1 : 0;
    cp0_ime_apply_enabled(enabled_cache);
    return store_setting(enabled_cache != 0) ? 0 : -1;
}
