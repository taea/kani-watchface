#include <pebble.h>
#include "assets.h"

/* ====================================================================
 * Kani Watchface v11 — taea's new design (issue #1)
 * Layout (144x168):
 *   y   0..17  top bar (black): Micro5 date left, battery icon + % right
 *   y  24..61  DSEG7-Bold time bitmaps, 24x38
 *   y  70..110 speech bubble (kogani's latest post, system JP font)
 *   y 108..146 kani pixel art (17x13 dots @3px)
 *   y 143..146 ground dashes
 *   y 147..167 bottom bar (black): Clawd icon + Claude usage (white)
 * ==================================================================== */

static Window *s_main_window;
static Layer *s_bg_layer;
static TextLayer *s_bubble_text_layer;

static int s_hour = 0;
static int s_minute = 0;
static char s_date_buf[16] = "THU JUL 23";
static int s_batt_pct = 80;

/* Claude usage placeholders — wired to real data in a later phase */
static int s_usage_5h = 38;
static int s_usage_week = 38;
static int s_usage_fable = 38;
static char s_bubble_buf[64] = "1を押してください";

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

/* ================= Micro 5 text (scale 1 = 5px cap, scale 2 = 10px cap) ===== */

#define M5_TRACK 1
#define M5_SPACE 2

static int micro5_text_width(const char *s, int scale) {
    int w = 0;
    for (; *s; s++) {
        if (*s == ' ') { w += (M5_SPACE + M5_TRACK) * scale; continue; }
        int i = micro5_index(*s);
        if (i >= 0) w += (MICRO5[i].w + M5_TRACK) * scale;
    }
    return (w > 0) ? w - M5_TRACK * scale : 0;
}

static void micro5_draw(GContext *ctx, int x, int y, const char *s, int scale) {
    for (; *s; s++) {
        if (*s == ' ') { x += (M5_SPACE + M5_TRACK) * scale; continue; }
        int i = micro5_index(*s);
        if (i < 0) continue;
        const M5Glyph *g = &MICRO5[i];
        for (int r = 0; r < g->h && r < 6; r++) {
            uint8_t bits = g->rows[r];
            for (int c = 0; c < g->w; c++) {
                if (bits & (1u << (g->w - 1 - c))) {
                    graphics_fill_rect(ctx,
                        GRect(x + c * scale, y + (r + g->yoff) * scale, scale, scale),
                        0, GCornerNone);
                }
            }
        }
        x += (g->w + M5_TRACK) * scale;
    }
}

/* ================= DSEG7 digit bitmaps ================= */

static void big_digit_draw(GContext *ctx, int x, int y, int d) {
    for (int r = 0; r < BIG_DIGIT_H; r++) {
        uint32_t bits = BIG_DIGITS[d % 10][r];
        for (int c = 0; c < BIG_DIGIT_W; c++) {
            if (bits & (1u << (BIG_DIGIT_W - 1 - c))) {
                graphics_fill_rect(ctx, GRect(x + c, y + r, 1, 1), 0, GCornerNone);
            }
        }
    }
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

/* ================= Sections ================= */

static void draw_top_bar(GContext *ctx) {
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_rect(ctx, GRect(0, 0, 144, 18), 0, GCornerNone);

    graphics_context_set_fill_color(ctx, GColorWhite);
    /* date (Micro5 at 2x -> 10px cap) */
    micro5_draw(ctx, 7, 4, s_date_buf, 2);
    /* battery % right-aligned to x=137, icon just left of it */
    char buf[8];
    snprintf(buf, sizeof(buf), "%d%%", s_batt_pct);
    int text_x = 137 - micro5_text_width(buf, 2);
    int bx = text_x - 21;
    graphics_fill_rect(ctx, GRect(bx, 3, 17, 11), 0, GCornerNone);
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_rect(ctx, GRect(bx + 1, 4, 15, 9), 0, GCornerNone);
    graphics_context_set_fill_color(ctx, GColorWhite);
    int fill_w = (15 * s_batt_pct + 50) / 100;
    if (fill_w > 0) {
        graphics_fill_rect(ctx, GRect(bx + 1, 4, fill_w, 9), 0, GCornerNone);
    }
    graphics_fill_rect(ctx, GRect(bx + 17, 7, 2, 4), 0, GCornerNone);
    micro5_draw(ctx, text_x, 4, buf, 2);
}

static void draw_time(GContext *ctx) {
    const int16_t Y = 24;
    graphics_context_set_fill_color(ctx, GColorBlack);
    big_digit_draw(ctx,   7, Y, s_hour / 10);
    big_digit_draw(ctx,  39, Y, s_hour % 10);
    draw_rows(ctx, BIG_COLON, BIG_COLON_H, BIG_COLON_W, 70, Y + BIG_COLON_YOFF, 1);
    big_digit_draw(ctx,  79, Y, s_minute / 10);
    big_digit_draw(ctx, 111, Y, s_minute % 10);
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

static void draw_usage_group(GContext *ctx, const char *label, int label_x,
                             int digits_x, int value) {
    graphics_context_set_fill_color(ctx, GColorWhite);
    micro5_draw(ctx, label_x, 160, label, 1);
    if (value > 99) value = 99;
    mini_digit_draw(ctx, digits_x, 154, value / 10);
    mini_digit_draw(ctx, digits_x + 9, 154, value % 10);
    micro5_draw(ctx, digits_x + 18, 160, "%", 1);
}

static void draw_bottom_bar(GContext *ctx) {
    /* black bar, mirroring the top bar */
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_rect(ctx, GRect(0, 150, 144, 18), 0, GCornerNone);
    /* ragged top edge blocks (ground silhouette) */
    static const int16_t edge_x[] = {
        0, 7, 11, 18, 28, 32, 35, 43, 50, 54, 61, 71, 75, 78,
        85, 92, 96, 103, 113, 117, 120, 128, 135, 141
    };
    for (unsigned i = 0; i < sizeof(edge_x) / sizeof(edge_x[0]); i++) {
        graphics_fill_rect(ctx, GRect(edge_x[i], 147, 3, 3), 0, GCornerNone);
    }
    /* Clawd icon */
    graphics_context_set_fill_color(ctx, GColorWhite);
    draw_rows(ctx, CLAWD_ICON, ICON_ROWS, ICON_COLS, ICON_X, ICON_Y, 1);
    /* separators */
    graphics_fill_rect(ctx, GRect(59, 155, 1, 11), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(102, 155, 1, 11), 0, GCornerNone);
    /* usage groups */
    draw_usage_group(ctx, "5H",    24,  32, s_usage_5h);
    draw_usage_group(ctx, "WEEK",  62,  78, s_usage_week);
    draw_usage_group(ctx, "FABLE", 103, 120, s_usage_fable);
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

    /* System font: with the Japanese language pack installed on the watch,
     * GOTHIC covers kana/kanji. The emulator (EN firmware) shows tofu. */
    s_bubble_text_layer = text_layer_create(GRect(10, 72, 124, 20));
    text_layer_set_background_color(s_bubble_text_layer, GColorClear);
    text_layer_set_text_color(s_bubble_text_layer, GColorBlack);
    text_layer_set_font(s_bubble_text_layer,
                        fonts_get_system_font(FONT_KEY_GOTHIC_14));
    text_layer_set_text_alignment(s_bubble_text_layer, GTextAlignmentCenter);
    text_layer_set_text(s_bubble_text_layer, s_bubble_buf);
    layer_add_child(window_layer, text_layer_get_layer(s_bubble_text_layer));
}

static void main_window_unload(Window *window) {
    text_layer_destroy(s_bubble_text_layer);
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
