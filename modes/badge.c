/* SPDX-License-Identifier: MIT */
#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <lvgl.h>
#include <zmk/display.h>
#include "mode.h"

BUILD_ASSERT(IS_ENABLED(CONFIG_NICE_VIEW_WIDGET_INVERTED));
BUILD_ASSERT(IS_ENABLED(CONFIG_ZMK_DISPLAY_WORK_QUEUE_DEDICATED));
/* Free area next to the shield's 22 x 22 USB/BT icon. Logical 42 x 22,
 * rotated 90 degrees to match the status screen on this Sofle. */
enum { WIDTH = 42, HEIGHT = 22 };
static lv_color_t pixels[WIDTH * HEIGHT];
static lv_obj_t *badge;
static const uint8_t font5[][5] = {
    ['A'-'0']={126,9,9,9,126}, ['E'-'0']={127,73,73,73,65},
    ['G'-'0']={62,65,73,73,122}, ['I'-'0']={0,65,127,65,0},
    ['L'-'0']={127,64,64,64,64}, ['M'-'0']={127,2,12,2,127},
    ['N'-'0']={127,4,8,16,127}, ['O'-'0']={62,65,65,65,62},
    ['R'-'0']={127,9,25,41,70}, ['S'-'0']={38,73,73,73,50},
    ['1'-'0']={0,66,127,64,0}, ['5'-'0']={39,69,69,69,57},
};
static void pixel(int x, int y, bool light) {
    pixels[x * HEIGHT + HEIGHT - 1 - y] = light ? lv_color_white() : lv_color_black();
}
static void text_at(int x, int y, const char *s, bool light) {
    for (; *s; ++s, x += 6) {
        if (*s == ' ') continue;
        for (int c = 0; c < 5; ++c)
            for (int r = 0; r < 7; ++r)
                if (font5[*s-'0'][c] & BIT(r)) pixel(x+c,y+r,light);
    }
}
static void paint(bool game, bool synced) {
    for (int y = 0; y < HEIGHT; ++y) {
        for (int x = 0; x < WIDTH; ++x) {
            bool corner = (x < 2 || x >= WIDTH-2) && (y == 0 || y == 10);
            pixel(x, y, game && y < 11 && !corner);
        }
    }
    text_at(3, 2, game ? "GAMING" : "NORMAL", !game);
    text_at(game ? 9 : 6, 14, game ? "1 MS" : "15 MS", true);
    if (!synced)
        for (int y = 16; y <= 18; ++y)
            for (int x = 37; x <= 39; ++x) pixel(x, y, true);
}
static void render(struct k_work *work) {
    if (!lv_disp_get_default() || lv_disp_get_hor_res(NULL) != 160 ||
        lv_disp_get_ver_res(NULL) != 68) return;
    if (!badge) {
        badge = lv_canvas_create(lv_scr_act());
        if (!badge) return;
        lv_canvas_set_buffer(badge, pixels, HEIGHT, WIDTH, LV_IMG_CF_TRUE_COLOR);
        lv_obj_align(badge, LV_ALIGN_TOP_RIGHT, 0, 26);
    }
    paint(sofle_mode_id() == MODE_GAMING, sofle_synced());
    lv_obj_invalidate(badge);
}
static K_WORK_DEFINE(render_work, render);
void sofle_show_mode(void) {
    if (zmk_display_is_initialized())
        k_work_submit_to_queue(zmk_display_work_q(), &render_work);
}
static void boot_draw(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(start_work, boot_draw);
static void boot_draw(struct k_work *work) {
    if (!zmk_display_is_initialized() && k_uptime_get() < 15000) {
        k_work_reschedule(&start_work, K_MSEC(500));
    } else sofle_show_mode();
}
static int init_badge(void) {
    k_work_schedule(&start_work, K_MSEC(500));
    return 0;
}
SYS_INIT(init_badge, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
