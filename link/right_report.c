/* SPDX-License-Identifier: MIT */
#include <zephyr/drivers/sensor.h>
#include <zephyr/sys/byteorder.h>
#include "report.h"

/* RAM only. Counter rollover is intentional. The collector detects resets by uptime. */
static struct k_spinlock guard;
static struct sofle_status stats = {
    .version = SOFLE_VERSION, .ppm = NO_CLOCK_SAMPLE,
    .min_ppm = NO_CLOCK_SAMPLE, .max_ppm = NO_CLOCK_SAMPLE,
};

void sofle_link_down(uint8_t reason) {
    k_spinlock_key_t key = k_spin_lock(&guard);
    stats.disconnects++;
    stats.reason = reason;
    k_spin_unlock(&guard, key);
}

void sofle_adv_result(bool slow, int err) {
    k_spinlock_key_t key = k_spin_lock(&guard);
    stats.adv_attempts++;
    if (slow) stats.slow_starts++;
    if (err < 0 && err != -EALREADY) {
        stats.adv_failures++;
        stats.last_error = MAX(err, -127);
    }
    k_spin_unlock(&guard, key);
}

void sofle_notify_failed(void) {
    k_spinlock_key_t key = k_spin_lock(&guard);
    stats.notify_failures++;
    k_spin_unlock(&guard, key);
}

void sofle_sample(int ppm) {
    ppm = CLAMP(ppm, -32767, 32767);
    k_spinlock_key_t key = k_spin_lock(&guard);
    if (stats.ppm == NO_CLOCK_SAMPLE || ppm < stats.min_ppm) stats.min_ppm = ppm;
    if (stats.ppm == NO_CLOCK_SAMPLE || ppm > stats.max_ppm) stats.max_ppm = ppm;
    stats.ppm = ppm;
    k_spin_unlock(&guard, key);
}

void sofle_snapshot(struct sofle_status *out) {
    k_spinlock_key_t key = k_spin_lock(&guard);
    *out = stats;
    k_spin_unlock(&guard, key);
    sys_put_le24((uint32_t)(k_uptime_get() / 1000), out->uptime_s);
    /* Use ZMK's cached sensor reading, never start an ADC conversion in a BT callback. */
    const struct device *bat = DEVICE_DT_GET(DT_CHOSEN(zmk_battery));
    struct sensor_value v;
    if (device_is_ready(bat) && !sensor_channel_get(bat, SENSOR_CHAN_GAUGE_VOLTAGE, &v)) {
        out->millivolts = v.val1 * 1000 + v.val2 / 1000;
    }
}

ssize_t sofle_read_status(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
                          uint16_t len, uint16_t offset) {
    struct sofle_status sample;
    sofle_snapshot(&sample);
    return bt_gatt_attr_read(conn, attr, buf, len, offset, &sample, sizeof(sample));
}
