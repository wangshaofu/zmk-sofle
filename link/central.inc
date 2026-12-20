/* SPDX-License-Identifier: MIT
 * Included by the v0.3.0 split central, after its slot definitions.
 */
#include "report.h"
struct peripheral_slot *peripheral_slot_for_conn(struct bt_conn *conn);

static unsigned int scan_failures;
static void scan_retry_cb(struct k_work *work) { start_scanning(); }
static K_WORK_DELAYABLE_DEFINE(scan_retry, scan_retry_cb);
static void schedule_scan_retry(void) {
    if (!is_enabled) return;
    unsigned int step = MIN(scan_failures, 4U);
    ++scan_failures;
    k_work_reschedule(&scan_retry, K_MSEC(250U << step));
}

/* No cached characteristic handles and no new subscriptions. Reads start after
 * discovery. On a stock right, "attribute not found" stops polling until next link. */
static const struct bt_uuid_128 status_uuid = BT_UUID_INIT_128(SOFLE_STATUS_ID);
static struct bt_gatt_read_params status_read;
static atomic_t reading, unavailable;
static uint8_t status_received(struct bt_conn *conn, uint8_t err,
                               struct bt_gatt_read_params *params, const void *data,
                               uint16_t length) {
    if (err || !data || length != sizeof(struct sofle_status) ||
        ((const uint8_t *)data)[0] != SOFLE_VERSION) {
        if (err == BT_ATT_ERR_ATTRIBUTE_NOT_FOUND) atomic_set(&unavailable, 1);
        sofle_log_event(READ_ERROR, err, length);
    } else {
        sofle_log_sample(data);
    }
    atomic_clear(&reading);
    return BT_GATT_ITER_STOP;
}

static void poll_connected_right(struct bt_conn *conn, void *unused) {
    struct peripheral_slot *slot = peripheral_slot_for_conn(conn);
    if (!slot || slot->state != PERIPHERAL_SLOT_STATE_CONNECTED ||
        !slot->subscribe_params.value_handle || bt_conn_get_security(conn) < BT_SECURITY_L2 ||
        !atomic_cas(&reading, 0, 1)) return;
    status_read = (struct bt_gatt_read_params){
        .func = status_received, .handle_count = 0,
        .by_uuid = {.start_handle = 1, .end_handle = 0xffff, .uuid = &status_uuid.uuid},
    };
    int rc = bt_gatt_read(conn, &status_read);
    if (rc) {
        atomic_clear(&reading);
        sofle_log_event(READ_ERROR, rc, 0);
    }
}

static void poll_cb(struct k_work *w);
static K_WORK_DELAYABLE_DEFINE(poll_right, poll_cb);
static void poll_cb(struct k_work *w) {
    if (!is_enabled || atomic_get(&unavailable) ||
        peripherals[0].state != PERIPHERAL_SLOT_STATE_CONNECTED) return;
    bt_conn_foreach(BT_CONN_TYPE_LE, poll_connected_right, NULL);
    k_work_schedule(&poll_right, K_SECONDS(25));
}
