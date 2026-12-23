/* SPDX-License-Identifier: MIT */
#define DT_DRV_COMPAT zmk_behavior_sofle_debounce
#include <zephyr/kernel.h>
#include <string.h>
#include <zephyr/settings/settings.h>
#include <zmk/debounce.h>
#include "mode.h"

BUILD_ASSERT(CONFIG_ZMK_KSCAN_DEBOUNCE_PRESS_MS == NORMAL_MS);
BUILD_ASSERT(CONFIG_ZMK_KSCAN_DEBOUNCE_RELEASE_MS == 5);
BUILD_ASSERT(IS_ENABLED(CONFIG_ZMK_KSCAN_GPIO_MATRIX) && IS_ENABLED(CONFIG_SETTINGS));
static atomic_t press_ms = ATOMIC_INIT(NORMAL_MS);
static atomic_t stored_ms = ATOMIC_INIT(NORMAL_MS);

uint8_t sofle_press_ms(void) { return (uint8_t)atomic_get(&press_ms); }

void __real_zmk_debounce_update(struct zmk_debounce_state *, bool, int,
                                const struct zmk_debounce_config *);

void __wrap_zmk_debounce_update(struct zmk_debounce_state *state, bool active, int elapsed,
                                const struct zmk_debounce_config *cfg) {
    /* Leave the original accumulator, press history and release threshold intact. */
    if (!state->pressed && active && sofle_press_ms() == GAMING_MS) {
        struct zmk_debounce_config fast = *cfg;
        fast.debounce_press_ms = GAMING_MS;
        __real_zmk_debounce_update(state, active, elapsed, &fast);
        return;
    }
    __real_zmk_debounce_update(state, active, elapsed, cfg);
}

static int read_mode(const char *name, size_t len, settings_read_cb read_cb, void *arg) {
    if (strcmp(name, "ms") != 0) return -ENOENT;
    uint8_t ms;
    if (len == sizeof(ms) && read_cb(arg, &ms, sizeof(ms)) == sizeof(ms) && valid_mode(ms)) {
        atomic_set(&press_ms, ms);
        atomic_set(&stored_ms, ms);
    }
    return 0;
}
SETTINGS_STATIC_HANDLER_DEFINE(sofle_mode, "sofle_mode", NULL, read_mode, NULL, NULL);

static void save(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(save_work, save);
static unsigned retries;
static void save(struct k_work *work) {
    uint8_t ms = sofle_press_ms();
    if (ms == atomic_get(&stored_ms)) return;
    if (!settings_save_one("sofle_mode/ms", &ms, sizeof(ms))) {
        atomic_set(&stored_ms, ms);
        retries = 0;
    } else if (++retries <= 3) {
        k_work_reschedule(&save_work, K_SECONDS(1));
    } else {
        retries = 0;
    }
}

void sofle_set_mode(uint8_t ms) {
    if (!valid_mode(ms) || atomic_set(&press_ms, ms) == ms) return;
    /* Never write flash in the scanner or Bluetooth receive callback. */
    k_work_reschedule(&save_work, K_MSEC(450));
#ifdef CONFIG_ZMK_SPLIT_ROLE_CENTRAL
    sofle_sync_mode();
    sofle_show_mode();
#endif
}

#ifdef CONFIG_ZMK_SPLIT_ROLE_CENTRAL
#include <drivers/behavior.h>
#include <zmk/behavior.h>

static int toggle(struct zmk_behavior_binding *binding, struct zmk_behavior_binding_event event) {
    static int64_t last = -350;
    int64_t now = k_uptime_get();
    if (now - last >= 350) {
        last = now;
        sofle_set_mode(sofle_press_ms() == NORMAL_MS ? GAMING_MS : NORMAL_MS);
    }
    return ZMK_BEHAVIOR_OPAQUE;
}
static int release(struct zmk_behavior_binding *binding, struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}
static const struct behavior_driver_api mode_api = {
    .binding_pressed = toggle,
    .binding_released = release,
    .locality = BEHAVIOR_LOCALITY_CENTRAL,
#ifdef CONFIG_ZMK_BEHAVIOR_METADATA
    .get_parameter_metadata = zmk_behavior_get_empty_param_metadata,
#endif
};
BEHAVIOR_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT,
                        &mode_api);
#endif
