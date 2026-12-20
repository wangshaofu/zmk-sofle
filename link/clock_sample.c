/* SPDX-License-Identifier: MIT
 * nRF52840 only. Sample the LF RTC against the external HF crystal. No IRQ,
 * PPI, radio register or RTC ownership changes. TIMER4 is otherwise unused.
 */
#include <zephyr/drivers/clock_control/nrf_clock_control.h>
#include <zephyr/sys/onoff.h>
#include <zmk/activity.h>
#include <nrfx.h>
#include "report.h"
#include "clock_math.h"

BUILD_ASSERT(CONFIG_SYS_CLOCK_HW_CYCLES_PER_SEC == 32768);
BUILD_ASSERT(IS_ENABLED(CONFIG_NRF_RTC_TIMER));
BUILD_ASSERT(!DT_NODE_HAS_STATUS(DT_NODELABEL(timer4), okay));
BUILD_ASSERT(!IS_ENABLED(CONFIG_NRFX_TIMER4));

struct instant { uint32_t lf, hf; };

static bool snapshot(struct instant *t) {
    /* Nordic nRF52840 HFCLKSTAT and LFCLKSTAT bit 16 = running, source 1 = XTAL. */
    if ((NRF_CLOCK->HFCLKSTAT & 0x10001UL) != 0x10001UL ||
        (NRF_CLOCK->LFCLKSTAT & 0x10003UL) != 0x10001UL) return false;
    for (int i = 0; i < 6; ++i) {
        NRF_TIMER4->TASKS_CAPTURE[0] = 1;
        uint32_t before = NRF_TIMER4->CC[0];
        uint32_t lf = k_cycle_get_32();
        NRF_TIMER4->TASKS_CAPTURE[1] = 1;
        uint32_t elapsed = NRF_TIMER4->CC[1] - before;
        if (elapsed <= 64) {
            t->hf = before + elapsed / 2;
            t->lf = lf;
            return true;
        }
    }
    return false;
}

static void sample_once(void) {
    struct onoff_manager *mgr = z_nrf_clock_control_get_onoff(CLOCK_CONTROL_NRF_SUBSYS_HF);
    struct onoff_client client = {0};
    sys_notify_init_spinwait(&client.notify);
    if (!mgr || onoff_request(mgr, &client) < 0) return;
    int result = -1;
    for (int tries = 0; tries < 30; ++tries) {
        if (!sys_notify_fetch_result(&client.notify, &result)) break;
        k_msleep(1);
    }
    if (result != 0) {
        onoff_cancel_or_release(mgr, &client);
        return;
    }
    NRF_TIMER4->MODE = TIMER_MODE_MODE_Timer;
    NRF_TIMER4->BITMODE = TIMER_BITMODE_BITMODE_32Bit;
    NRF_TIMER4->PRESCALER = 0;
    NRF_TIMER4->TASKS_CLEAR = 1;
    NRF_TIMER4->TASKS_START = 1;
    struct instant a, b;
    int ppm;
    if (snapshot(&a)) {
        k_sleep(K_SECONDS(4));
        if (snapshot(&b) && relative_ppm(b.lf - a.lf, b.hf - a.hf, &ppm))
            sofle_sample(ppm);
    }
    NRF_TIMER4->TASKS_STOP = 1;
    NRF_TIMER4->TASKS_SHUTDOWN = 1;
    onoff_release(mgr);
}

static void measure(void *a, void *b, void *c) {
    /* Active use only. The first sample is available about 12 s after boot. */
    while (true) {
        if (zmk_activity_get_state() == ZMK_ACTIVITY_ACTIVE) sample_once();
        k_sleep(K_SECONDS(116));
    }
}
K_THREAD_DEFINE(sofle_clock, 1280, measure, NULL, NULL, NULL, K_LOWEST_APPLICATION_THREAD_PRIO,
                0, 8000);
