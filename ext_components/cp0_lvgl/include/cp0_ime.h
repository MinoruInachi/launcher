/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

/* Input method (IME) bridge to fcitx5.
 *
 * When CONFIG_CP0_LVGL_IME_FCITX5 is enabled, cp0_lvgl talks to a running
 * fcitx5 daemon over the D-Bus session bus. While the keyboard input context
 * is KBD_INPUT_CONTEXT_TEXT, key events are offered to fcitx5 first; keys
 * fcitx5 consumes never reach the page, and committed text is delivered to the
 * page as ordinary LV_EVENT_KEYBOARD items (key_code 0, key_state PRESSED,
 * utf8 = one code point, sym_name "IME_COMMIT"). Pre-edit text and candidates
 * are drawn by cp0_lvgl in a panel on lv_layer_top(), unless the focused text
 * field draws the pre-edit inline (cp0_ime_set_preedit_handler; cp0::TextInput
 * does this): then the panel keeps only the candidates.
 *
 * Pages need no changes. Optional calls below let a page opt out (password
 * fields) or show the current mode.
 *
 * All functions must be called from the LVGL thread. */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

struct key_item;

typedef enum {
    CP0_IME_STATE_UNAVAILABLE = 0, /* feature off, or fcitx5 not running */
    CP0_IME_STATE_DIRECT = 1,      /* fcitx5 ready, keyboard (Latin) mode */
    CP0_IME_STATE_COMPOSING = 2,   /* fcitx5 ready, an input method is active */
} cp0_ime_state_t;

/* Called by the keyboard layer. Safe to call when the feature is compiled out. */
void cp0_ime_init(void);
void cp0_ime_deinit(void);
/* Returns non-zero when the IME consumed the key. */
int cp0_ime_filter_key(const struct key_item *item);

/* Nesting counter: while > 0 the IME is detached from text fields, for example
 * on password or hex-only inputs. */
void cp0_ime_push_suppress(void);
void cp0_ime_pop_suppress(void);

cp0_ime_state_t cp0_ime_get_state(void);

/* Inline pre-edit (on-the-spot composition).
 *
 * A text field that draws the composition at its own cursor registers a
 * handler while it has the keyboard. The bridge then calls it whenever the
 * pre-edit changes, and no longer draws the pre-edit in its panel (the
 * candidate list stays there). `segments` are the pre-edit pieces in order;
 * `cursor` is the caret as a byte offset into their concatenated text, or -1
 * for the end. count == 0 means there is no pre-edit any more: the field must
 * remove what it showed. The bridge also clears the pre-edit, before the
 * committed text arrives as IME_COMMIT keys, and when the field loses the IME.
 *
 * One handler at a time: setting a new one first clears the old one's pre-edit.
 * cp0_ime_clear_preedit_handler only clears when `user_data` still owns it, so
 * a field that already lost the handler cannot remove a newer field's. Handlers run on the LVGL thread and must not
 * call back into cp0_ime_*. */
typedef struct {
    const char *text; /* UTF-8, never NULL */
    int highlight;    /* non-zero: the clause being converted */
} cp0_ime_preedit_segment_t;

typedef void (*cp0_ime_preedit_handler_t)(const cp0_ime_preedit_segment_t *segments, int count,
                                          int cursor, void *user_data);

void cp0_ime_set_preedit_handler(cp0_ime_preedit_handler_t handler, void *user_data);
void cp0_ime_clear_preedit_handler(void *user_data);

/* User setting "Japanese input" (Settings -> Keyboard), shared by every app
 * through the config key below (1 = on, 0 = off; missing means on). Apps read
 * it once at start-up; the environment variable CP0_IME=0 still forces off. */
#define CP0_IME_CONFIG_KEY "ime_enabled"

/* Non-zero when the user setting allows the IME in this process. Independent
 * of whether fcitx5 is running (see cp0_ime_get_state for that). */
int cp0_ime_get_enabled(void);

/* Applies the setting immediately and stores it through the config service
 * (cp0_signal_config_api SetInt + Save). Returns 0 when it was stored, -1 when
 * it only changed this process (no config service, or the save failed). */
int cp0_ime_set_enabled(int enabled);

/* Non-zero when this build contains the fcitx5 bridge. */
int cp0_ime_supported(void);

#ifdef __cplusplus
}
#endif
