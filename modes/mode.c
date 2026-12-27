/* SPDX-License-Identifier: MIT */
#define DT_DRV_COMPAT zmk_behavior_sofle_debounce
#include <zephyr/kernel.h>
#include <string.h>
#include <zephyr/settings/settings.h>
#include <zmk/debounce.h>
#include "mode.h"

BUILD_ASSERT(CONFIG_ZMK_KSCAN_DEBOUNCE_PRESS_MS == 10);
BUILD_ASSERT(CONFIG_ZMK_KSCAN_DEBOUNCE_RELEASE_MS == 10);
BUILD_ASSERT(IS_ENABLED(CONFIG_ZMK_KSCAN_GPIO_MATRIX) && IS_ENABLED(CONFIG_SETTINGS));
static atomic_t mode_id = ATOMIC_INIT(MODE_NORMAL);
static atomic_t stored_id = ATOMIC_INIT(MODE_NORMAL);
static const struct zmk_debounce_config gaming = {
    .debounce_press_ms = 1,
    .debounce_release_ms = 1,
};

uint8_t sofle_mode_id(void) { return (uint8_t)atomic_get(&mode_id); }

void __real_zmk_debounce_update(struct zmk_debounce_state *, bool, int,
                                const struct zmk_debounce_config *);

void __wrap_zmk_debounce_update(struct zmk_debounce_state *state, bool active, int elapsed,
                                const struct zmk_debounce_config *cfg) {
    /* Only transitions use the thresholds. Keep ZMK's per-key history intact. */
    if (state->pressed != active && sofle_mode_id() == MODE_GAMING) {
        cfg = &gaming;
    }
    __real_zmk_debounce_update(state, active, elapsed, cfg);
}

static int read_mode(const char *name, size_t len, settings_read_cb read_cb, void *arg) {
    if (strcmp(name, "ms") != 0) return -ENOENT;
    uint8_t id;
    if (len == sizeof(id) && read_cb(arg, &id, sizeof(id)) == sizeof(id) && valid_mode(id)) {
        atomic_set(&mode_id, id);
        atomic_set(&stored_id, id);
    }
    return 0;
}
SETTINGS_STATIC_HANDLER_DEFINE(sofle_mode, "sofle_mode", NULL, read_mode, NULL, NULL);

static void save(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(save_work, save);
static unsigned retries;
static void save(struct k_work *work) {
    uint8_t id = sofle_mode_id();
    if (id == atomic_get(&stored_id)) return;
    if (!settings_save_one("sofle_mode/ms", &id, sizeof(id))) {
        atomic_set(&stored_id, id);
        retries = 0;
    } else if (++retries <= 3) {
        k_work_reschedule(&save_work, K_SECONDS(1));
    } else {
        retries = 0;
    }
}

void sofle_set_mode(uint8_t id) {
    if (!valid_mode(id) || atomic_set(&mode_id, id) == id) return;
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
        sofle_set_mode(sofle_mode_id() == MODE_NORMAL ? MODE_GAMING : MODE_NORMAL);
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
