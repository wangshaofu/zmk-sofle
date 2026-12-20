/* SPDX-License-Identifier: MIT
 * The inverted nice_view_battery peripheral has a blank 28 x 68 pixel strip.
 * Place the last failure there so it remains readable without the split link.
 */
#include <lvgl.h>
#include <zephyr/init.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/byteorder.h>
#include <zmk/display.h>
#include "report.h"

#if IS_ENABLED(CONFIG_NICE_VIEW_WIDGET_INVERTED)
static lv_obj_t *canvas;
static lv_color_t pixels[28 * 68];
/* Five columns, least significant bit at the top. */
static const char glyphs[] = "0123456789ABCDEFHMPUV+- ";
static const uint8_t glyph[][5] = {
    {62,65,65,65,62},{0,66,127,64,0},{98,81,73,73,70},{34,65,73,73,54},
    {24,20,18,127,16},{39,69,69,69,57},{62,73,73,73,50},{1,113,9,5,3},
    {54,73,73,73,54},{38,73,73,73,62},{126,9,9,9,126},{127,73,73,73,54},
    {62,65,65,65,34},{127,65,65,65,62},{127,73,73,73,65},{127,9,9,9,1},
    {127,8,8,8,127},{127,2,12,2,127},{127,9,9,9,6},{63,64,64,64,63},
    {31,32,64,32,31},{8,8,62,8,8},{8,8,8,8,8},{0,0,0,0,0}
};
BUILD_ASSERT(ARRAY_SIZE(glyph) + 1 == sizeof(glyphs));
static void draw_row(uint8_t row, const char *text) {
    for (int i = 0; i < 11 && text[i]; ++i) {
        const char *g = strchr(glyphs, text[i]);
        if (!g) continue;
        for (int x = 0; x < 5; ++x) {
            uint8_t bits = glyph[g - glyphs][x];
            for (int y = 0; y < 7; ++y) {
                if (bits & BIT(y)) pixels[(1 + 6 * i + x) * 28 + 26 - 9 * row - y] = lv_color_white();
            }
        }
    }
}

static void refresh(struct k_work *work) {
    if (!zmk_display_is_initialized() || !lv_disp_get_default()) return;
    if (!canvas) {
        if (lv_disp_get_hor_res(NULL) != 160 || lv_disp_get_ver_res(NULL) != 68) return;
        canvas = lv_canvas_create(lv_scr_act());
        if (!canvas) return;
        lv_canvas_set_buffer(canvas, pixels, 28, 68, LV_IMG_CF_TRUE_COLOR);
        lv_obj_align(canvas, LV_ALIGN_TOP_LEFT, 0, 0);
    }
    struct sofle_status s;
    sofle_snapshot(&s);
    char line[16];
    memset(pixels, 0, sizeof(pixels));
    snprintk(line, sizeof(line), "D%02X H%02X A%02X", s.disconnects, s.reason, s.adv_failures);
    draw_row(0, line);
    if (s.ppm == NO_CLOCK_SAMPLE)
        snprintk(line, sizeof(line), "P---- E%03u", (unsigned)-s.last_error);
    else
        snprintk(line, sizeof(line), "P%c%03d E%03u", s.ppm < 0 ? '-' : '+',
                 MIN(999, s.ppm < 0 ? -s.ppm : s.ppm), (unsigned)-s.last_error);
    draw_row(1, line);
    snprintk(line, sizeof(line), "U%04u V%04u", sys_get_le24(s.uptime_s) / 60 % 10000,
             s.millivolts);
    draw_row(2, line);
    lv_obj_invalidate(canvas);
}
static K_WORK_DEFINE(draw_work, refresh);
static void tick(struct k_timer *timer) {
    if (zmk_display_is_initialized()) k_work_submit_to_queue(zmk_display_work_q(), &draw_work);
}
static K_TIMER_DEFINE(status_tick, tick, NULL);
static int start_view(void) {
    k_timer_start(&status_tick, K_SECONDS(3), K_SECONDS(5));
    return 0;
}
SYS_INIT(start_view, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
#endif
