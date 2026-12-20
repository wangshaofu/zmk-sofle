/* SPDX-License-Identifier: MIT */
#pragma once
#include <zephyr/kernel.h>
#include <zephyr/bluetooth/gatt.h>

/* Encrypted, read-only. Fits one ATT Read By Type response at MTU 23. */
#define SOFLE_STATUS_ID BT_UUID_128_ENCODE(0x719ffa72,0x9635,0x4c26,0xb656,0x88593fd78439)
#define SOFLE_VERSION 1
#define NO_CLOCK_SAMPLE INT16_MIN
struct sofle_status {
    uint8_t version;
    uint8_t uptime_s[3];
    uint16_t millivolts;
    int16_t ppm, min_ppm, max_ppm;
    uint8_t disconnects, reason, adv_attempts, adv_failures;
    int8_t last_error;
    uint8_t slow_starts, notify_failures;
} __packed;
BUILD_ASSERT(sizeof(struct sofle_status) == 19);

#if IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
enum sofle_event {
    HEARTBEAT, LINK_UP, LINK_DOWN, SCAN_ERROR, STOP_ERROR, CREATE_ERROR,
    CONNECT_ERROR, SUBSCRIBE_ERROR, DISCOVERY_ERROR, READ_ERROR, LINK_PARAMS, RIGHT_SAMPLE,
    SCAN_RESUMED
};
void sofle_log_event(enum sofle_event id, int value, int extra);
void sofle_log_sample(const void *sample);
#else
void sofle_adv_result(bool slow, int err);
void sofle_link_down(uint8_t reason);
void sofle_notify_failed(void);
void sofle_sample(int ppm);
void sofle_snapshot(struct sofle_status *out);
ssize_t sofle_read_status(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
                          uint16_t len, uint16_t offset);
#endif
