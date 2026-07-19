#include <pebble.h>

static Window *s_main_window;
static TextLayer *s_status_layer;
static TextLayer *s_kani_title_layer;
static Layer *s_time_layer;
static Layer *s_kani_layer;
static int s_frame = 0;
static int s_hour = 0;
static int s_minute = 0;

/* ================= DSEG7-style 7-segment rendering ================= */

#define SEG_FUX 618
#define SEG_FUY 1000

static const int16_t SEG_H_TOP[6 * 2] = {
   45,  31,    76,   0,   542,   0,   573,  31,   480, 124,   138, 124,
};
static const int16_t SEG_H_MID[6 * 2] = {
  138, 438,   480, 438,   542, 500,   480, 562,   138, 562,    76, 500,
};
static const int16_t SEG_V_TL[7 * 2] = {
    0,  76,    31,  45,   124, 138,   124, 424,    62, 485,    58, 490,     0, 490,
};

static int16_t seg_scale(int32_t v, int32_t size_px, int32_t denom) {
    return (int16_t)((v * size_px + denom / 2) / denom);
}

static void seg_fill(GContext *ctx, const int16_t *pts_fu, uint32_t num,
                     int16_t x, int16_t y, int16_t w, int16_t h,
                     bool mirror_x, bool mirror_y) {
    GPoint pts[7];
    for (uint32_t i = 0; i < num; i++) {
        int32_t fx = pts_fu[i * 2];
        int32_t fy = pts_fu[i * 2 + 1];
        if (mirror_x) fx = SEG_FUX - fx;
        if (mirror_y) fy = SEG_FUY - fy;
        pts[i].x = (int16_t)(x + seg_scale(fx, w, SEG_FUX));
        pts[i].y = (int16_t)(y + seg_scale(fy, h, SEG_FUY));
    }
    GPathInfo info = { .num_points = num, .points = pts };
    GPath *path = gpath_create(&info);
    gpath_draw_filled(ctx, path);
    gpath_destroy(path);
}

static void draw_seg_h(GContext *ctx, int16_t x, int16_t y,
                       int16_t w, int16_t h, int which) {
    if (which == 1) {
        seg_fill(ctx, SEG_H_MID, 6, x, y, w, h, false, false);
    } else {
        seg_fill(ctx, SEG_H_TOP, 6, x, y, w, h, false, (which == 2));
    }
}

static void draw_seg_v(GContext *ctx, int16_t x, int16_t y,
                       int16_t w, int16_t h, bool right, bool bottom) {
    seg_fill(ctx, SEG_V_TL, 7, x, y, w, h, right, bottom);
}

static const uint8_t DIGIT_SEGS[10] = {
    0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F,
};

static void draw_digit(GContext *ctx, int16_t x, int16_t y,
                       int16_t w, int16_t h, int digit) {
    uint8_t m = DIGIT_SEGS[digit % 10];
    if (m & 0x01) draw_seg_h(ctx, x, y, w, h, 0);
    if (m & 0x40) draw_seg_h(ctx, x, y, w, h, 1);
    if (m & 0x08) draw_seg_h(ctx, x, y, w, h, 2);
    if (m & 0x20) draw_seg_v(ctx, x, y, w, h, false, false);
    if (m & 0x10) draw_seg_v(ctx, x, y, w, h, false, true);
    if (m & 0x02) draw_seg_v(ctx, x, y, w, h, true,  false);
    if (m & 0x04) draw_seg_v(ctx, x, y, w, h, true,  true);
}

/* Square colon dots */
static void draw_colon(GContext *ctx, int16_t cx, int16_t y, int16_t h) {
    int16_t s = seg_scale(88, h, SEG_FUY);
    if (s < 4) s = 4;
    int16_t half = s / 2;
    graphics_fill_rect(ctx, GRect(cx - half, y + seg_scale(307, h, SEG_FUY) - half, s, s),
                       0, GCornerNone);
    graphics_fill_rect(ctx, GRect(cx - half, y + seg_scale(719, h, SEG_FUY) - half, s, s),
                       0, GCornerNone);
}

/* Draw HH:MM — corrected aspect ratio 29/47 = 0.617 ≈ DSEG7 */
static void time_draw(Layer *layer, GContext *ctx) {
    const int16_t W = 29;
    const int16_t H = 47;
    const int16_t GAP = 4;
    const int16_t COLON_W = 12;

    GRect bounds = layer_get_bounds(layer);
    graphics_context_set_fill_color(ctx, GColorBlack);

    int16_t total = (int16_t)(4 * W + 2 * GAP + COLON_W);
    int16_t x = (int16_t)((bounds.size.w - total) / 2);
    int16_t y = (int16_t)((bounds.size.h - H) / 2);

    draw_digit(ctx, x, y, W, H, s_hour / 10);
    x += W + GAP;
    draw_digit(ctx, x, y, W, H, s_hour % 10);
    x += W;
    draw_colon(ctx, (int16_t)(x + COLON_W / 2), y, H);
    x += COLON_W;
    draw_digit(ctx, x, y, W, H, s_minute / 10);
    x += W + GAP;
    draw_digit(ctx, x, y, W, H, s_minute % 10);
}

/* ================= Pixel-art crab (taea's design) ================= */

/* 17x17 bitmap: taea's hand-drawn pixel crab from SVG.
 * Each uint32_t is one row, bit 16 = leftmost column. */
static const uint32_t KANI_BITMAP[17] = {
    0x00000, /* Row 0:  . . . . . . . . . . . . . . . . . */
    0x00000, /* Row 1:  . . . . . . . . . . . . . . . . . */
    0x14005, /* Row 2:  # . # . . . . . . . . . . . # . # */
    0x1571D, /* Row 3:  # . # . # # # . . . # # # . # . # */
    0x1C63D, /* Row 4:  # # # . . # # . . . . # # . # # # */
    0x1D73D, /* Row 5:  # # # . # # # . . . # # # . # # # */
    0x1C43D, /* Row 6:  # # # . . # . . . . . # . . # # # */
    0x09FF2, /* Row 7:  . # . . # # # # # # # # # . . # . */
    0x0FFFE, /* Row 8:  . # # # # # # # # # # # # # # # . */
    0x07FFC, /* Row 9:  . . # # # # # # # # # # # # # . . */
    0x03FF8, /* Row 10: . . . # # # # # # # # # # # . . . */
    0x0FFFE, /* Row 11: . # # # # # # # # # # # # # # # . */
    0x09FF2, /* Row 12: . # . . # # # # # # # # # . . # . */
    0x09292, /* Row 13: . # . . # . # . . . # . # . . # . */
    0x09292, /* Row 14: . # . . # . # . . . # . # . . # . */
    0x00000, /* Row 15: . . . . . . . . . . . . . . . . . */
    0x00000, /* Row 16: . . . . . . . . . . . . . . . . . */
};

static void kani_draw(Layer *layer, GContext *ctx) {
    GRect bounds = layer_get_bounds(layer);
    graphics_context_set_fill_color(ctx, GColorBlack);

    int pixel = 3;  /* 1 dot = 3x3 pixels */
    int kani_w = 17 * pixel;
    int kani_h = 17 * pixel;
    int ox = (bounds.size.w - kani_w) / 2;
    int oy = (bounds.size.h - kani_h) / 2;

    for (int row = 0; row < 17; row++) {
        uint32_t bits = KANI_BITMAP[row];
        for (int col = 0; col < 17; col++) {
            if (bits & (1 << (16 - col))) {
                graphics_fill_rect(ctx,
                    GRect(ox + col * pixel, oy + row * pixel, pixel, pixel),
                    0, GCornerNone);
            }
        }
    }
}

/* ================= App lifecycle ================= */

static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
    static char status_buf[32];

    s_hour = tick_time->tm_hour;
    s_minute = tick_time->tm_min;
    if (!clock_is_24h_style()) {
        s_hour = s_hour % 12;
        if (s_hour == 0) s_hour = 12;
    }

    BatteryChargeState battery = battery_state_service_peek();
    char date_buf[12];
    strftime(date_buf, sizeof(date_buf), "%a %b %d", tick_time);
    snprintf(status_buf, sizeof(status_buf), "%d%%  %s", battery.charge_percent, date_buf);
    text_layer_set_text(s_status_layer, status_buf);

    s_frame++;
    layer_mark_dirty(s_time_layer);
    layer_mark_dirty(s_kani_layer);
}

static void main_window_load(Window *window) {
    Layer *window_layer = window_get_root_layer(window);
    GRect bounds = layer_get_bounds(window_layer);
    window_set_background_color(window, GColorWhite);

    /* Status bar */
    s_status_layer = text_layer_create(GRect(0, 0, bounds.size.w, 18));
    text_layer_set_background_color(s_status_layer, GColorBlack);
    text_layer_set_text_color(s_status_layer, GColorWhite);
    text_layer_set_font(s_status_layer, fonts_get_system_font(FONT_KEY_GOTHIC_14));
    text_layer_set_text_alignment(s_status_layer, GTextAlignmentCenter);
    layer_add_child(window_layer, text_layer_get_layer(s_status_layer));

    /* Time (DSEG7) */
    s_time_layer = layer_create(GRect(0, 18, bounds.size.w, 56));
    layer_set_update_proc(s_time_layer, time_draw);
    layer_add_child(window_layer, s_time_layer);

    /* Kani pixel art */
    s_kani_layer = layer_create(GRect(0, 74, bounds.size.w, 72));
    layer_set_update_proc(s_kani_layer, kani_draw);
    layer_add_child(window_layer, s_kani_layer);

    /* Title bar */
    s_kani_title_layer = text_layer_create(GRect(2, 148, bounds.size.w - 4, 18));
    text_layer_set_background_color(s_kani_title_layer, GColorBlack);
    text_layer_set_text_color(s_kani_title_layer, GColorWhite);
    text_layer_set_font(s_kani_title_layer, fonts_get_system_font(FONT_KEY_GOTHIC_14));
    text_layer_set_text_alignment(s_kani_title_layer, GTextAlignmentCenter);
    text_layer_set_text(s_kani_title_layer, "> tekisuto yatai");
    layer_add_child(window_layer, text_layer_get_layer(s_kani_title_layer));
}

static void main_window_unload(Window *window) {
    text_layer_destroy(s_status_layer);
    text_layer_destroy(s_kani_title_layer);
    layer_destroy(s_time_layer);
    layer_destroy(s_kani_layer);
}

static void init(void) {
    s_main_window = window_create();
    window_set_window_handlers(s_main_window, (WindowHandlers) {
        .load = main_window_load,
        .unload = main_window_unload,
    });
    window_stack_push(s_main_window, true);
    tick_timer_service_subscribe(MINUTE_UNIT, tick_handler);
    time_t now = time(NULL);
    struct tm *tick_time = localtime(&now);
    tick_handler(tick_time, MINUTE_UNIT);
}

static void deinit(void) {
    window_destroy(s_main_window);
}

int main(void) {
    init();
    app_event_loop();
    deinit();
}
