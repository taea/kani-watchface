#include <pebble.h>
#include "assets.h"

/* ====================================================================
 * Kani Watchface v10 — taea's new design (issue #1)
 * Layout (144x168):
 *   y   0..17  top bar (black): date left, battery icon + % right
 *   y  24..62  DSEG7 time, W=24 H=39
 *   y  70..110 speech bubble (kogani's latest post, DotGothic16)
 *   y 108..146 kani pixel art (17x13 dots @3px)
 *   y 143..146 ground dashes
 *   y 147..167 bottom bar (gray): Clawd icon + Claude usage
 * ==================================================================== */

static Window *s_main_window;
static Layer *s_bg_layer;
static TextLayer *s_bubble_text_layer;
static GFont s_dot_font;

static int s_hour = 0;
static int s_minute = 0;
static char s_date_buf[16] = "THU JUL 23";
static int s_batt_pct = 80;

/* Claude usage placeholders — wired to real data in a later phase */
static int s_usage_5h = 38;
static int s_usage_week = 38;
static int s_usage_fable = 38;
static char s_bubble_buf[64] = "1を押してください";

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

static void draw_colon(GContext *ctx, int16_t cx, int16_t y, int16_t h) {
    int16_t s = seg_scale(88, h, SEG_FUY);
    if (s < 4) s = 4;
    int16_t half = s / 2;
    graphics_fill_rect(ctx, GRect(cx - half, y + seg_scale(307, h, SEG_FUY) - half, s, s),
                       0, GCornerNone);
    graphics_fill_rect(ctx, GRect(cx - half, y + seg_scale(719, h, SEG_FUY) - half, s, s),
                       0, GCornerNone);
}

/* ================= Generic bitmap-row renderer ================= */

static void draw_rows(GContext *ctx, const uint32_t *rows, int nrows, int ncols,
                      int x, int y, int scale) {
    for (int r = 0; r < nrows; r++) {
        uint32_t bits = rows[r];
        for (int c = 0; c < ncols; c++) {
            if (bits & (1u << (ncols - 1 - c))) {
                graphics_fill_rect(ctx,
                    GRect(x + c * scale, y + r * scale, scale, scale),
                    0, GCornerNone);
            }
        }
    }
}

/* ================= LECO bitmap text ================= */

#define LECO_TRACK 1
#define LECO_SPACE 4

static int leco_text_width(const char *s) {
    int w = 0;
    for (; *s; s++) {
        if (*s == ' ') { w += LECO_SPACE + LECO_TRACK; continue; }
        int i = leco12_index(*s);
        if (i >= 0) w += LECO12[i].w + LECO_TRACK;
    }
    return (w > 0) ? w - LECO_TRACK : 0;
}

static void leco_draw(GContext *ctx, int x, int y, const char *s) {
    for (; *s; s++) {
        if (*s == ' ') { x += LECO_SPACE + LECO_TRACK; continue; }
        int i = leco12_index(*s);
        if (i < 0) continue;
        const LecoGlyph *g = &LECO12[i];
        for (int r = 0; r < g->h && r < 10; r++) {
            uint16_t bits = g->rows[r];
            for (int c = 0; c < g->w; c++) {
                if (bits & (1u << (g->w - 1 - c))) {
                    graphics_fill_rect(ctx, GRect(x + c, y + r, 1, 1), 0, GCornerNone);
                }
            }
        }
        x += g->w + LECO_TRACK;
    }
}

/* ================= 3x5 micro font (bottom bar labels) ================= */

typedef struct { char ch; uint8_t w; uint8_t rows[5]; } MicroGlyph;

static const MicroGlyph MICRO[] = {
    { '5', 3, { 0x7, 0x4, 0x7, 0x1, 0x7 } },
    { 'H', 3, { 0x5, 0x5, 0x7, 0x5, 0x5 } },
    { 'W', 5, { 0x15, 0x15, 0x15, 0x15, 0x0A } },
    { 'E', 3, { 0x7, 0x4, 0x7, 0x4, 0x7 } },
    { 'K', 3, { 0x5, 0x5, 0x6, 0x5, 0x5 } },
    { 'F', 3, { 0x7, 0x4, 0x7, 0x4, 0x4 } },
    { 'A', 3, { 0x7, 0x5, 0x7, 0x5, 0x5 } },
    { 'B', 3, { 0x6, 0x5, 0x6, 0x5, 0x6 } },
    { 'L', 3, { 0x4, 0x4, 0x4, 0x4, 0x7 } },
    { '%', 3, { 0x5, 0x1, 0x2, 0x4, 0x5 } },
};

static void micro_draw(GContext *ctx, int x, int y, const char *s) {
    for (; *s; s++) {
        const MicroGlyph *g = NULL;
        for (unsigned i = 0; i < sizeof(MICRO) / sizeof(MICRO[0]); i++) {
            if (MICRO[i].ch == *s) { g = &MICRO[i]; break; }
        }
        if (!g) { x += 4; continue; }
        for (int r = 0; r < 5; r++) {
            for (int c = 0; c < g->w; c++) {
                if (g->rows[r] & (1u << (g->w - 1 - c))) {
                    graphics_fill_rect(ctx, GRect(x + c, y + r, 1, 1), 0, GCornerNone);
                }
            }
        }
        x += g->w + 1;
    }
}

/* ================= Sections ================= */

static void draw_top_bar(GContext *ctx) {
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_rect(ctx, GRect(0, 0, 144, 18), 0, GCornerNone);

    graphics_context_set_fill_color(ctx, GColorWhite);
    /* date */
    leco_draw(ctx, 7, 4, s_date_buf);
    /* battery % right-aligned to x=137, icon placed just left of it */
    char buf[8];
    snprintf(buf, sizeof(buf), "%d%%", s_batt_pct);
    int text_x = 137 - leco_text_width(buf);
    int bx = text_x - 21;
    /* battery icon: shell / window / fill / nub */
    graphics_fill_rect(ctx, GRect(bx, 3, 17, 11), 0, GCornerNone);
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_rect(ctx, GRect(bx + 1, 4, 15, 9), 0, GCornerNone);
    graphics_context_set_fill_color(ctx, GColorWhite);
    int fill_w = (15 * s_batt_pct + 50) / 100;
    if (fill_w > 0) {
        graphics_fill_rect(ctx, GRect(bx + 1, 4, fill_w, 9), 0, GCornerNone);
    }
    graphics_fill_rect(ctx, GRect(bx + 17, 7, 2, 4), 0, GCornerNone);
    leco_draw(ctx, text_x, 4, buf);
}

static void draw_time(GContext *ctx) {
    const int16_t W = 24, H = 39, Y = 24;
    graphics_context_set_fill_color(ctx, GColorBlack);
    draw_digit(ctx,   7, Y, W, H, s_hour / 10);
    draw_digit(ctx,  39, Y, W, H, s_hour % 10);
    draw_colon(ctx,  72, Y, H);
    draw_digit(ctx,  79, Y, W, H, s_minute / 10);
    draw_digit(ctx, 111, Y, W, H, s_minute % 10);
}

static void draw_bubble(GContext *ctx) {
    graphics_context_set_fill_color(ctx, GColorBlack);
    /* frame */
    graphics_fill_rect(ctx, GRect(10, 70, 123, 2), 0, GCornerNone);   /* top */
    graphics_fill_rect(ctx, GRect(10, 94, 123, 2), 0, GCornerNone);   /* bottom */
    graphics_fill_rect(ctx, GRect(6, 74, 2, 18), 0, GCornerNone);     /* left */
    graphics_fill_rect(ctx, GRect(135, 74, 2, 18), 0, GCornerNone);   /* right */
    /* corner steps */
    graphics_fill_rect(ctx, GRect(8, 72, 2, 2), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(133, 72, 2, 2), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(8, 92, 2, 2), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(133, 92, 2, 2), 0, GCornerNone);
    /* tail: open a gap in the bottom border, then step down-left */
    graphics_context_set_fill_color(ctx, GColorWhite);
    graphics_fill_rect(ctx, GRect(81, 93, 4, 3), 0, GCornerNone);
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_rect(ctx, GRect(79, 94, 2, 8), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(85, 96, 2, 2), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(83, 98, 2, 2), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(81, 100, 2, 2), 0, GCornerNone);
}

static void draw_kani(GContext *ctx) {
    graphics_context_set_fill_color(ctx, GColorBlack);
    /* ground dashes (behind the feet) */
    static const int16_t dash_x[] = { 45, 55, 61, 74, 81, 91 };
    for (unsigned i = 0; i < sizeof(dash_x) / sizeof(dash_x[0]); i++) {
        graphics_fill_rect(ctx, GRect(dash_x[i], 143, 3, 4), 0, GCornerNone);
    }
    draw_rows(ctx, KANI_BITMAP, KANI_ROWS, KANI_COLS, 44, 108, 3);
}

static void mini_digit_draw(GContext *ctx, int x, int y, int d) {
    for (int r = 0; r < MINI_DIGIT_H; r++) {
        uint16_t bits = MINI_DIGITS[d % 10][r];
        for (int c = 0; c < MINI_DIGIT_W; c++) {
            if (bits & (1u << (MINI_DIGIT_W - 1 - c))) {
                graphics_fill_rect(ctx, GRect(x + c, y + r, 1, 1), 0, GCornerNone);
            }
        }
    }
}

static void draw_usage_group(GContext *ctx, const char *label, int label_x,
                             int digits_x, int value) {
    /* clear plate so digits stay legible over the dither */
    graphics_context_set_fill_color(ctx, GColorWhite);
    graphics_fill_rect(ctx, GRect(label_x - 1, 153, (digits_x + 22) - label_x + 2, 14),
                       0, GCornerNone);
    graphics_context_set_fill_color(ctx, GColorBlack);
    micro_draw(ctx, label_x, 160, label);
    if (value > 99) value = 99;
    mini_digit_draw(ctx, digits_x, 154, value / 10);
    mini_digit_draw(ctx, digits_x + 9, 154, value % 10);
    micro_draw(ctx, digits_x + 19, 160, "%");
}

/* Sparse 25% dot dither: reads as light gray on the 1-bit e-paper */
static void dither_fill(GContext *ctx, GRect area) {
    graphics_context_set_fill_color(ctx, GColorBlack);
    for (int y = area.origin.y; y < area.origin.y + area.size.h; y++) {
        if (y & 1) continue;
        for (int x = area.origin.x; x < area.origin.x + area.size.w; x++) {
            if (x & 1) continue;
            graphics_fill_rect(ctx, GRect(x, y, 1, 1), 0, GCornerNone);
        }
    }
}

static void draw_bottom_bar(GContext *ctx) {
    /* gray bar as sparse dither */
    dither_fill(ctx, GRect(0, 150, 144, 18));
    /* ragged top edge blocks */
    static const int16_t edge_x[] = {
        0, 7, 11, 18, 28, 32, 35, 43, 50, 54, 61, 71, 75, 78,
        85, 92, 96, 103, 113, 117, 120, 128, 135, 141
    };
    for (unsigned i = 0; i < sizeof(edge_x) / sizeof(edge_x[0]); i++) {
        dither_fill(ctx, GRect(edge_x[i], 147, 3, 3));
    }
    /* Clawd icon on a clear plate */
    graphics_context_set_fill_color(ctx, GColorWhite);
    graphics_fill_rect(ctx, GRect(ICON_X - 1, ICON_Y - 1, ICON_COLS + 2, ICON_ROWS + 2),
                       0, GCornerNone);
    graphics_context_set_fill_color(ctx, GColorBlack);
    draw_rows(ctx, CLAWD_ICON, ICON_ROWS, ICON_COLS, ICON_X, ICON_Y, 1);
    /* separators */
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_rect(ctx, GRect(59, 155, 1, 11), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(101, 155, 1, 11), 0, GCornerNone);
    /* usage groups */
    draw_usage_group(ctx, "5H",    24,  32, s_usage_5h);
    draw_usage_group(ctx, "WEEK",  62,  78, s_usage_week);
    draw_usage_group(ctx, "FABLE", 103, 121, s_usage_fable);
}

static void bg_draw(Layer *layer, GContext *ctx) {
    draw_top_bar(ctx);
    draw_time(ctx);
    draw_bubble(ctx);
    draw_kani(ctx);
    draw_bottom_bar(ctx);
}

/* ================= App lifecycle ================= */

static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
    s_hour = tick_time->tm_hour;
    s_minute = tick_time->tm_min;
    if (!clock_is_24h_style()) {
        s_hour = s_hour % 12;
        if (s_hour == 0) s_hour = 12;
    }

    strftime(s_date_buf, sizeof(s_date_buf), "%a %b %d", tick_time);
    for (char *p = s_date_buf; *p; p++) {
        if (*p >= 'a' && *p <= 'z') *p -= 32;
    }

    BatteryChargeState battery = battery_state_service_peek();
    s_batt_pct = battery.charge_percent;

    layer_mark_dirty(s_bg_layer);
}

static void battery_handler(BatteryChargeState state) {
    s_batt_pct = state.charge_percent;
    layer_mark_dirty(s_bg_layer);
}

static void main_window_load(Window *window) {
    Layer *window_layer = window_get_root_layer(window);
    GRect bounds = layer_get_bounds(window_layer);
    window_set_background_color(window, GColorWhite);

    s_bg_layer = layer_create(bounds);
    layer_set_update_proc(s_bg_layer, bg_draw);
    layer_add_child(window_layer, s_bg_layer);

    s_dot_font = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_DOT_11));
    s_bubble_text_layer = text_layer_create(GRect(10, 74, 124, 18));
    text_layer_set_background_color(s_bubble_text_layer, GColorClear);
    text_layer_set_text_color(s_bubble_text_layer, GColorBlack);
    text_layer_set_font(s_bubble_text_layer, s_dot_font);
    text_layer_set_text_alignment(s_bubble_text_layer, GTextAlignmentCenter);
    text_layer_set_text(s_bubble_text_layer, s_bubble_buf);
    layer_add_child(window_layer, text_layer_get_layer(s_bubble_text_layer));
}

static void main_window_unload(Window *window) {
    text_layer_destroy(s_bubble_text_layer);
    fonts_unload_custom_font(s_dot_font);
    layer_destroy(s_bg_layer);
}

static void init(void) {
    s_main_window = window_create();
    window_set_window_handlers(s_main_window, (WindowHandlers) {
        .load = main_window_load,
        .unload = main_window_unload,
    });
    window_stack_push(s_main_window, true);
    tick_timer_service_subscribe(MINUTE_UNIT, tick_handler);
    battery_state_service_subscribe(battery_handler);
    time_t now = time(NULL);
    struct tm *tick_time = localtime(&now);
    tick_handler(tick_time, MINUTE_UNIT);
}

static void deinit(void) {
    battery_state_service_unsubscribe();
    tick_timer_service_unsubscribe();
    window_destroy(s_main_window);
}

int main(void) {
    init();
    app_event_loop();
    deinit();
}
