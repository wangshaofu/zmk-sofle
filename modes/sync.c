/* SPDX-License-Identifier: MIT */
#include <zephyr/kernel.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include "mode.h"

/* One encrypted, acknowledged, absolute value. Replaying a write is harmless. */
#define SERVICE_UUID BT_UUID_128_ENCODE(0x7c6101a0, 0x36fc, 0x4079, 0x8ec0, 0x5ded9c16b6dc)
#define MODE_UUID BT_UUID_128_ENCODE(0x7c6101a1, 0x36fc, 0x4079, 0x8ec0, 0x5ded9c16b6dc)

#ifndef CONFIG_ZMK_SPLIT_ROLE_CENTRAL
static ssize_t set_remote(struct bt_conn *conn, const struct bt_gatt_attr *attr, const void *buf,
                          uint16_t len, uint16_t offset, uint8_t flags) {
    if (offset) return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
    if (len != 1) return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
    uint8_t ms = *(const uint8_t *)buf;
    if (!valid_mode(ms)) return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
    sofle_set_mode(ms);
    return len;
}
BT_GATT_SERVICE_DEFINE(zz_sofle_mode,
    BT_GATT_PRIMARY_SERVICE(BT_UUID_DECLARE_128(SERVICE_UUID)),
    BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_128(MODE_UUID), BT_GATT_CHRC_WRITE,
                           BT_GATT_PERM_WRITE_ENCRYPT, NULL, set_remote, NULL));
#else
BUILD_ASSERT(CONFIG_ZMK_SPLIT_BLE_CENTRAL_PERIPHERALS == 1);
static const struct bt_uuid_128 mode_uuid = BT_UUID_INIT_128(MODE_UUID);
static struct bt_gatt_discover_params discover;
static struct bt_gatt_write_params update;
static atomic_t revision = ATOMIC_INIT(1), confirmed, busy, failures;
static atomic_val_t sent_revision;
static uint8_t value;
static void sync_work(struct k_work *w);
static K_WORK_DELAYABLE_DEFINE(send_work, sync_work);

bool sofle_synced(void) { return atomic_get(&revision) == atomic_get(&confirmed); }

static bool is_split(struct bt_conn *conn) {
    struct bt_conn_info info;
    return bt_conn_get_info(conn, &info) == 0 &&
           info.type == BT_CONN_TYPE_LE && info.role == BT_CONN_ROLE_CENTRAL;
}

static void request_sync(int delay_ms) {
    atomic_inc(&revision);
    atomic_clear(&failures);
    k_work_reschedule(&send_work, K_MSEC(delay_ms));
}
void sofle_sync_mode(void) { request_sync(0); }

static void finished(bool delivered) {
    if (delivered) atomic_set(&confirmed, sent_revision);
    bool stale = sent_revision != atomic_get(&revision);
    atomic_clear(&busy);
    if (stale) {
        k_work_reschedule(&send_work, K_MSEC(100));
    } else if (!delivered && atomic_inc(&failures) < 5) {
        k_work_reschedule(&send_work, K_MSEC(850));
    }
    sofle_show_mode();
}

static void changed(struct bt_conn *conn, uint8_t err, struct bt_gatt_write_params *params) {
    finished(err == 0);
}

static uint8_t found(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                     struct bt_gatt_discover_params *params) {
    if (!attr || sent_revision != atomic_get(&revision)) {
        finished(false);
        return BT_GATT_ITER_STOP;
    }
    const struct bt_gatt_chrc *ch = attr->user_data;
    if (!ch || bt_uuid_cmp(ch->uuid, &mode_uuid.uuid) || !(ch->properties & BT_GATT_CHRC_WRITE)) {
        finished(false);
        return BT_GATT_ITER_STOP;
    }
    update = (struct bt_gatt_write_params){
        .func = changed, .handle = ch->value_handle, .data = &value, .length = 1,
    };
    if (bt_gatt_write(conn, &update)) finished(false);
    return BT_GATT_ITER_STOP;
}

static void try_peer(struct bt_conn *conn, void *user) {
    if (!is_split(conn) || bt_conn_get_security(conn) < BT_SECURITY_L2 ||
        !atomic_cas(&busy, 0, 1)) return;
    sent_revision = atomic_get(&revision);
    value = sofle_press_ms();
    discover = (struct bt_gatt_discover_params){
        .uuid = &mode_uuid.uuid, .func = found, .start_handle = 1, .end_handle = 0xffff,
        .type = BT_GATT_DISCOVER_CHARACTERISTIC,
    };
    if (bt_gatt_discover(conn, &discover)) finished(false);
}

static void sync_work(struct k_work *w) {
    /* Only on a mode change or new encrypted connection. No periodic polling. */
    if (!sofle_synced()) bt_conn_foreach(BT_CONN_TYPE_LE, try_peer, NULL);
}

static void connected(struct bt_conn *conn, uint8_t err) {
    if (!err && is_split(conn)) {
        request_sync(1200);
        sofle_show_mode();
    }
}
static void secured(struct bt_conn *conn, bt_security_t level, enum bt_security_err err) {
    if (!err && level >= BT_SECURITY_L2 && is_split(conn)) request_sync(750);
}
static void disconnected(struct bt_conn *conn, uint8_t reason) {
    if (is_split(conn)) {
        atomic_inc(&revision);
        k_work_cancel_delayable(&send_work);
        sofle_show_mode();
    }
}
BT_CONN_CB_DEFINE(sofle_mode_link) = {
    .connected = connected, .disconnected = disconnected, .security_changed = secured,
};
#endif
