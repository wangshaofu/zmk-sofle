/* SPDX-License-Identifier: MIT
 * One-way, bounded diagnostic channel. No HID or key-position events.
 * This is the board's existing CDC interface, separate from Studio.
 */
#include <zephyr/drivers/uart.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/printk.h>
#include <nrfx.h>
#include "report.h"
BUILD_ASSERT(IS_ENABLED(CONFIG_CLOCK_CONTROL_NRF_K32SRC_XTAL));
BUILD_ASSERT(CONFIG_CLOCK_CONTROL_NRF_ACCURACY == 500);
BUILD_ASSERT(!DT_SAME_NODE(DT_NODELABEL(cdc_acm_uart), DT_CHOSEN(zmk_studio_rpc_uart)));
static const struct device *const port = DEVICE_DT_GET(DT_NODELABEL(cdc_acm_uart));
struct log_item {
    uint32_t ms;
    enum sofle_event event;
    int value, extra;
    struct sofle_status right;
};
K_MSGQ_DEFINE(sofle_events, sizeof(struct log_item), 24, 4);
static atomic_t lost;
static atomic_t connected;

static void enqueue(struct log_item *item) {
    if (k_msgq_put(&sofle_events, item, K_NO_WAIT)) atomic_inc(&lost);
}

void sofle_log_event(enum sofle_event id, int value, int extra) {
    if (id == LINK_UP) atomic_set(&connected, 1);
    if (id == LINK_DOWN) atomic_clear(&connected);
    struct log_item item = {.ms = k_uptime_get_32(), .event = id, .value = value, .extra = extra};
    enqueue(&item);
}

void sofle_log_sample(const void *sample) {
    struct log_item item = {.ms = k_uptime_get_32(), .event = RIGHT_SAMPLE};
    memcpy(&item.right, sample, sizeof(item.right));
    enqueue(&item);
}

static void reporter(void *a, void *b, void *c) {
    struct log_item item;
    static const char *const names[] = {
        "alive", "up", "down", "scan_err", "stop_err", "create_err", "connect_err",
        "subscribe_err", "discover_err", "read_err", "params", "right", "scan_resumed"
    };
    BUILD_ASSERT(ARRAY_SIZE(names) == SCAN_RESUMED + 1);
    while (true) {
        if (k_msgq_get(&sofle_events, &item, K_SECONDS(5))) {
            item.ms = k_uptime_get_32();
            item.event = HEARTBEAT;
            item.value = atomic_get(&connected);
            item.extra = atomic_get(&lost);
        }
        uint32_t dtr = 0;
        if (!device_is_ready(port) || uart_line_ctrl_get(port, UART_LINE_CTRL_DTR, &dtr) || !dtr)
            continue;
        char line[156];
        int n;
        if (item.event == RIGHT_SAMPLE) {
            const struct sofle_status *s = &item.right;
            n = snprintk(line, sizeof(line),
                         "SL1,%u,right,%u,%u,%d,%d,%d,%u,%u,%u,%u,%d,%u,%u\r\n",
                         item.ms, sys_get_le24(s->uptime_s), s->millivolts, s->ppm, s->min_ppm,
                         s->max_ppm, s->disconnects, s->reason, s->adv_attempts, s->adv_failures,
                         s->last_error, s->slow_starts, s->notify_failures);
        } else {
            n = snprintk(line, sizeof(line), "SL1,%u,%s,%d,%d\r\n",
                         item.ms, names[item.event], item.value, item.extra);
        }
        if (n > 0 && n < sizeof(line)) {
            for (int i = 0; i < n; ++i) uart_poll_out(port, line[i]);
        }
        /* V2. Read the active LF clock source, not the requested source.
         * 0 = RC, 1 = crystal, 2 = synthesized, -1 = not running.
         * The second number is the declared sleep clock tolerance in ppm. */
        if (item.event == HEARTBEAT) {
            uint32_t lf = NRF_CLOCK->LFCLKSTAT;
            int src = (lf & BIT(16)) ? (int)(lf & 3U) : -1;
            n = snprintk(line, sizeof(line), "SL1,%u,clock,%d,%d\r\n",
                         item.ms, src, CONFIG_CLOCK_CONTROL_NRF_ACCURACY);
            if (n > 0 && n < sizeof(line)) {
                for (int i = 0; i < n; ++i) uart_poll_out(port, line[i]);
            }
        }
    }
}
K_THREAD_DEFINE(sofle_reporter, 1536, reporter, NULL, NULL, NULL, K_LOWEST_APPLICATION_THREAD_PRIO,
                0, 0);
