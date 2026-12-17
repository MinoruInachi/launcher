/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

/* No-op IME API used when CONFIG_CP0_LVGL_IME_FCITX5 is disabled, so apps
 * can call cp0_ime_* unconditionally. */

#include "cp0_ime.h"
#include "cp0_ime_internal.h"

#if !defined(CP0_LVGL_IME_FCITX5) || !CP0_LVGL_IME_FCITX5

void cp0_ime_init(void) {}
void cp0_ime_deinit(void) {}
int cp0_ime_filter_key(const struct key_item *item)
{
    (void)item;
    return 0;
}
void cp0_ime_push_suppress(void) {}
void cp0_ime_pop_suppress(void) {}
cp0_ime_state_t cp0_ime_get_state(void) { return CP0_IME_STATE_UNAVAILABLE; }
void cp0_ime_set_preedit_handler(cp0_ime_preedit_handler_t handler, void *user_data)
{
    (void)handler;
    (void)user_data;
}
void cp0_ime_clear_preedit_handler(void *user_data) { (void)user_data; }
void cp0_ime_apply_enabled(int enabled) { (void)enabled; }
int cp0_ime_supported(void) { return 0; }

#endif
