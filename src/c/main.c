#include <pebble.h>
#include <message_keys.auto.h>
#include "assets.h"

/* ====================================================================
 * Kani Watchface v11 — taea's new design (issue #1)
 * Layout (144x168):
 *   y   0..17  top bar (black): Micro5 date left, battery % + icon right
 *   y  24..61  DSEG7-Bold time bitmaps, 24x38
 *   y  70..110 speech bubble (kogani's latest post, system JP font)
 *   y 108..146 kani pixel art (17x13 dots @3px)
 *   y 143..146 ground dashes
 *   y 147..167 bottom bar (black): Clawd icon + Claude usage (white)
 * ==================================================================== */

static Window *s_main_window;
static Layer *s_bg_layer;
static Layer *s_colon_layer;
static TextLayer *s_bubble_text_layer;
static bool s_colon_on = true;

static int s_hour = 0;
static int s_minute = 0;
static char s_date_buf[16] = "THU JUL 23";
static int s_batt_pct = 80;

/* kani side-walk: a short scuttle once a minute */
#define KANI_MIN_X 26
#define KANI_MAX_X 64
#define KANI_STEP_PX 2
#define KANI_STEPS_PER_MIN 6
#define KANI_STEP_MS 300
static int s_kani_x = 44;
static int s_kani_dir = 1;
static int s_kani_frame = 0;
static int s_walk_steps_left = 0;
static AppTimer *s_walk_timer = NULL;

/* Live data from the phone (PebbleKit JS); -1 = unknown -> "--%" */
static int s_usage_5h = -1;
static int s_usage_week = -1;
static int s_usage_fable = -1;
static char s_bubble_buf[192] = "...";

/* persist keys */
#define PKEY_BUBBLE 1
#define PKEY_U5H    2
#define PKEY_UWEEK  3
#define PKEY_UFABLE 4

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
#define M5_SPACE 1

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

/* ================= Sections ================= */

static void draw_top_bar(GContext *ctx) {
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_rect(ctx, GRect(0, 0, 144, 18), 0, GCornerNone);

    graphics_context_set_fill_color(ctx, GColorWhite);
    /* date (Micro5 at 2x -> 10px cap) */
    micro5_draw(ctx, 7, 4, s_date_buf, 2);
    /* battery icon at the right edge (nub on x=137), % just left of it.
     * shell = 1px white outline, 1px black gap, then the level bar, so the
     * outline stays readable even at 100% */
    const int bx = 122;
    graphics_fill_rect(ctx, GRect(bx, 4, 15, 9), 0, GCornerNone);
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_rect(ctx, GRect(bx + 1, 5, 13, 7), 0, GCornerNone);
    graphics_context_set_fill_color(ctx, GColorWhite);
    int fill_w = (11 * s_batt_pct + 50) / 100;
    if (fill_w > 0) {
        graphics_fill_rect(ctx, GRect(bx + 2, 6, fill_w, 5), 0, GCornerNone);
    }
    graphics_fill_rect(ctx, GRect(bx + 15, 7, 1, 3), 0, GCornerNone);
    char buf[8];
    snprintf(buf, sizeof(buf), "%d%%", s_batt_pct);
    micro5_draw(ctx, bx - 5 - micro5_text_width(buf, 2), 4, buf, 2);
}

/* single-digit hours drop the leading zero (1:30, not 01:30 — issue #6) and the
 * remaining three digits re-center: the block spans 7..135 -> 24..120 */
#define TIME_DX ((s_hour >= 10) ? 0 : -15)

static void draw_time(GContext *ctx) {
    const int16_t Y = 26;
    const int16_t dx = TIME_DX;
    graphics_context_set_fill_color(ctx, GColorBlack);
    if (s_hour >= 10) {
        big_digit_draw(ctx, 7, Y, s_hour / 10);
    }
    big_digit_draw(ctx,  39 + dx, Y, s_hour % 10);
    big_digit_draw(ctx,  79 + dx, Y, s_minute / 10);
    big_digit_draw(ctx, 111 + dx, Y, s_minute % 10);
}

/* colon on its own tiny 5x20 layer (x=70, or 55 when re-centered) so the
 * per-second blink only redraws these 100 pixels */
static void colon_draw(Layer *layer, GContext *ctx) {
    if (!s_colon_on) return;
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_rect(ctx, GRect(0, 0, 5, 5), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(0, 15, 5, 5), 0, GCornerNone);
}

static void draw_bubble(GContext *ctx) {
    graphics_context_set_fill_color(ctx, GColorBlack);
    /* frame */
    graphics_fill_rect(ctx, GRect(10, 72, 123, 2), 0, GCornerNone);   /* top */
    graphics_fill_rect(ctx, GRect(10, 93, 123, 2), 0, GCornerNone);   /* bottom */
    graphics_fill_rect(ctx, GRect(6, 76, 2, 15), 0, GCornerNone);     /* left */
    graphics_fill_rect(ctx, GRect(135, 76, 2, 15), 0, GCornerNone);   /* right */
    /* corner steps */
    graphics_fill_rect(ctx, GRect(8, 74, 2, 2), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(133, 74, 2, 2), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(8, 91, 2, 2), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(133, 91, 2, 2), 0, GCornerNone);
    /* tail: open a gap in the bottom border, then step down-left */
    graphics_context_set_fill_color(ctx, GColorWhite);
    graphics_fill_rect(ctx, GRect(81, 92, 4, 3), 0, GCornerNone);
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_rect(ctx, GRect(79, 93, 2, 8), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(85, 95, 2, 2), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(83, 97, 2, 2), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(81, 99, 2, 2), 0, GCornerNone);
}

/* Waterside gradient: dither bands fading up from the black bar */
static void draw_water(GContext *ctx) {
    graphics_context_set_fill_color(ctx, GColorBlack);
    for (int y = 129; y < 150; y++) {
        for (int x = 0; x < 144; x++) {
            bool on;
            if (y >= 145) {
                on = !(((x & 1) == 0) && ((y & 1) == 0)); /* 75% */
            } else if (y >= 140) {
                on = ((x + y) & 1) == 0;                  /* 50% */
            } else if (y >= 134) {
                on = ((x & 1) == 0) && ((y & 1) == 0);    /* 25% */
            } else {
                on = ((x & 3) == 0) && ((y & 1) == 0);    /* 12.5% */
            }
            if (on) {
                graphics_fill_rect(ctx, GRect(x, y, 1, 1), 0, GCornerNone);
            }
        }
    }
}

static void draw_kani(GContext *ctx) {
    draw_water(ctx);
    graphics_context_set_fill_color(ctx, GColorBlack);
    bool mid_step = (s_kani_frame & 1);
    /* claws snap shut on every other step (chokichoki); open at rest */
    uint32_t head[2];
    head[0] = mid_step ? 0x08002 : KANI_BITMAP[0];             /* #.# -> .#. */
    head[1] = mid_step ? (KANI_BITMAP[1] | 0x08002) : KANI_BITMAP[1]; /* #.# -> ### */
    draw_rows(ctx, head, 2, KANI_COLS, s_kani_x, 108, 3);
    /* body */
    draw_rows(ctx, &KANI_BITMAP[2], KANI_ROWS - 3, KANI_COLS, s_kani_x, 108 + 2 * 3, 3);
    /* last leg row steps sideways one dot while walking */
    int foot_dx = mid_step ? 3 * s_kani_dir : 0;
    draw_rows(ctx, &KANI_BITMAP[KANI_ROWS - 1], 1, KANI_COLS,
              s_kani_x + foot_dx, 108 + (KANI_ROWS - 1) * 3, 3);
}

static void draw_usage_value(GContext *ctx, int center_x, int value) {
    char buf[8];
    if (value < 0) {
        snprintf(buf, sizeof(buf), "--%%");
    } else {
        if (value > 100) value = 100;
        snprintf(buf, sizeof(buf), "%d%%", value);
    }
    int w = micro5_text_width(buf, 2);
    micro5_draw(ctx, center_x - w / 2, 154, buf, 2);
}

static void draw_bottom_bar(GContext *ctx) {
    /* black bar with a clean straight edge, mirroring the top bar */
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_rect(ctx, GRect(0, 150, 144, 18), 0, GCornerNone);
    /* Clawd icon */
    graphics_context_set_fill_color(ctx, GColorWhite);
    draw_rows(ctx, CLAWD_ICON, ICON_ROWS, ICON_COLS, ICON_X, ICON_Y, 1);
    /* usage values (Micro5 @2x), packed tighter to breathe away from Clawd */
    draw_usage_value(ctx,  52, s_usage_5h);
    draw_usage_value(ctx,  88, s_usage_week);
    draw_usage_value(ctx, 124, s_usage_fable);
    graphics_fill_rect(ctx, GRect(69, 158, 2, 2), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(105, 158, 2, 2), 0, GCornerNone);
}

static void bg_draw(Layer *layer, GContext *ctx) {
    draw_top_bar(ctx);
    draw_time(ctx);
    draw_bubble(ctx);
    draw_kani(ctx);
    draw_bottom_bar(ctx);
}

/* ================= App lifecycle ================= */

static void walk_settle(void *context) {
    /* rest pose: straight legs, open claws */
    s_walk_timer = NULL;
    s_kani_frame = 0;
    layer_mark_dirty(s_bg_layer);
}

static void walk_step(void *context) {
    s_walk_timer = NULL;
    s_kani_x += s_kani_dir * KANI_STEP_PX;
    if (s_kani_x <= KANI_MIN_X || s_kani_x >= KANI_MAX_X) {
        s_kani_dir = -s_kani_dir;
    }
    s_kani_frame++;
    layer_mark_dirty(s_bg_layer);
    if (--s_walk_steps_left > 0) {
        s_walk_timer = app_timer_register(KANI_STEP_MS, walk_step, NULL);
    } else {
        s_walk_timer = app_timer_register(KANI_STEP_MS, walk_settle, NULL);
    }
}

static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
    /* every second: blink the colon (tiny layer only) */
    s_colon_on = ((tick_time->tm_sec & 1) == 0);
    if (s_colon_layer) {
        layer_mark_dirty(s_colon_layer);
    }
    if (!(units_changed & MINUTE_UNIT)) {
        return;
    }

    s_hour = tick_time->tm_hour;
    s_minute = tick_time->tm_min;
    if (!clock_is_24h_style()) {
        s_hour = s_hour % 12;
        if (s_hour == 0) s_hour = 12;
    }
    /* the colon rides along when the block re-centers (see TIME_DX) */
    if (s_colon_layer) {
        layer_set_frame(s_colon_layer, GRect(70 + TIME_DX, 36, 5, 20));
    }

    strftime(s_date_buf, sizeof(s_date_buf), "%a %b %d", tick_time);
    for (char *p = s_date_buf; *p; p++) {
        if (*p >= 'a' && *p <= 'z') *p -= 32;
    }

    BatteryChargeState battery = battery_state_service_peek();
    s_batt_pct = battery.charge_percent;

    /* start this minute's scuttle: first step right on the tick.
     * If a timer is somehow still pending, cancel it — self-healing. */
    if (s_walk_timer) {
        app_timer_cancel(s_walk_timer);
        s_walk_timer = NULL;
    }
    s_walk_steps_left = KANI_STEPS_PER_MIN;
    walk_step(NULL);

    layer_mark_dirty(s_bg_layer);
}

static void battery_handler(BatteryChargeState state) {
    s_batt_pct = state.charge_percent;
    layer_mark_dirty(s_bg_layer);
}

static void inbox_received(DictionaryIterator *iter, void *context) {
    Tuple *t;
    bool bar_dirty = false;

    t = dict_find(iter, MESSAGE_KEY_BUBBLE_TEXT);
    if (t) {
        strncpy(s_bubble_buf, t->value->cstring, sizeof(s_bubble_buf) - 1);
        s_bubble_buf[sizeof(s_bubble_buf) - 1] = '\0';
        persist_write_string(PKEY_BUBBLE, s_bubble_buf);
        if (s_bubble_text_layer) {
            text_layer_set_text(s_bubble_text_layer, s_bubble_buf);
        }
    }
    t = dict_find(iter, MESSAGE_KEY_U5H);
    if (t) { s_usage_5h = t->value->int32; persist_write_int(PKEY_U5H, s_usage_5h); bar_dirty = true; }
    t = dict_find(iter, MESSAGE_KEY_UWEEK);
    if (t) { s_usage_week = t->value->int32; persist_write_int(PKEY_UWEEK, s_usage_week); bar_dirty = true; }
    t = dict_find(iter, MESSAGE_KEY_UFABLE);
    if (t) { s_usage_fable = t->value->int32; persist_write_int(PKEY_UFABLE, s_usage_fable); bar_dirty = true; }

    if (bar_dirty) {
        layer_mark_dirty(s_bg_layer);
    }
}

static void load_persisted(void) {
    if (persist_exists(PKEY_BUBBLE)) {
        persist_read_string(PKEY_BUBBLE, s_bubble_buf, sizeof(s_bubble_buf));
    }
    if (persist_exists(PKEY_U5H))    s_usage_5h    = persist_read_int(PKEY_U5H);
    if (persist_exists(PKEY_UWEEK))  s_usage_week  = persist_read_int(PKEY_UWEEK);
    if (persist_exists(PKEY_UFABLE)) s_usage_fable = persist_read_int(PKEY_UFABLE);
}

static void main_window_load(Window *window) {
    Layer *window_layer = window_get_root_layer(window);
    GRect bounds = layer_get_bounds(window_layer);
    window_set_background_color(window, GColorWhite);

    s_bg_layer = layer_create(bounds);
    layer_set_update_proc(s_bg_layer, bg_draw);
    layer_add_child(window_layer, s_bg_layer);

    s_colon_layer = layer_create(GRect(70, 36, 5, 20));
    layer_set_update_proc(s_colon_layer, colon_draw);
    layer_add_child(window_layer, s_colon_layer);

    /* System font: with the Japanese language pack installed on the watch,
     * GOTHIC covers kana/kanji. The emulator (EN firmware) shows tofu. */
    s_bubble_text_layer = text_layer_create(GRect(10, 74, 124, 20));
    text_layer_set_background_color(s_bubble_text_layer, GColorClear);
    text_layer_set_text_color(s_bubble_text_layer, GColorBlack);
    text_layer_set_font(s_bubble_text_layer,
                        fonts_get_system_font(FONT_KEY_GOTHIC_14));
    text_layer_set_text_alignment(s_bubble_text_layer, GTextAlignmentCenter);
    text_layer_set_overflow_mode(s_bubble_text_layer, GTextOverflowModeTrailingEllipsis);
    text_layer_set_text(s_bubble_text_layer, s_bubble_buf);
    layer_add_child(window_layer, text_layer_get_layer(s_bubble_text_layer));
}

static void main_window_unload(Window *window) {
    text_layer_destroy(s_bubble_text_layer);
    layer_destroy(s_colon_layer);
    s_colon_layer = NULL;
    layer_destroy(s_bg_layer);
}

static void init(void) {
    load_persisted();
    s_main_window = window_create();
    window_set_window_handlers(s_main_window, (WindowHandlers) {
        .load = main_window_load,
        .unload = main_window_unload,
    });
    window_stack_push(s_main_window, true);
    app_message_register_inbox_received(inbox_received);
    app_message_open(512, 64);
    tick_timer_service_subscribe(SECOND_UNIT, tick_handler);
    battery_state_service_subscribe(battery_handler);
    time_t now = time(NULL);
    struct tm *tick_time = localtime(&now);
    tick_handler(tick_time, MINUTE_UNIT);
}

static void deinit(void) {
    if (s_walk_timer) {
        app_timer_cancel(s_walk_timer);
        s_walk_timer = NULL;
    }
    battery_state_service_unsubscribe();
    tick_timer_service_unsubscribe();
    window_destroy(s_main_window);
}

int main(void) {
    init();
    app_event_loop();
    deinit();
}
