#include <pebble.h>
#include <message_keys.auto.h>
#include "assets.h"

/* ====================================================================
 * Kani Watchface — taea's design (issue #1), color edition (issue #12)
 *
 * flint (Pebble 2 Duo, 144x168, B/W) — the original layout:
 *   y   0..17  top bar (black): Micro5 date left, battery % + icon right
 *   y  26..63  DSEG7-Bold time bitmaps, 24x38
 *   y  72..101 speech bubble (kogani's latest post, system JP font)
 *   y 108..146 kani pixel art (17x13 dots @3px)
 *   y 129..149 waterside dither
 *   y 150..167 bottom bar (black): Clawd icon + Claude usage (white)
 *
 * emery (Pebble Time 2, 200x228, 64 colors) — same layout, scaled up,
 *   sky -> sea dither gradient behind, a speckled sandy beach in front:
 *   y   0..23  top bar (navy)
 *   y  24..136 sky: PictonBlue -> Celeste (Bayer 4x4 dither), a few clouds
 *   y 137..187 sea: Cobalt at the horizon -> VividCerulean -> ElectricBlue
 *   y  33..85  DSEG7-Bold time bitmaps, 32x53 (navy)
 *   y 100..135 speech bubble (white fill, GOTHIC_18)
 *   y 148..199 red kani (17x13 dots @4px)
 *   y 170..203 shore: sand dither over the sea, solid sand from y188,
 *              speckled with Rajah / Brass / white grains
 *   y 204..227 bottom bar (navy): orange Clawd + usage (tinted by level)
 * ==================================================================== */

#if PBL_DISPLAY_WIDTH >= 200
/* ---- emery ---- */
#define SCR_W        200
#define BAR_H        24
#define TOP_TEXT_Y   7
#define DATE_X       10
#define BATT_X       178
#define BATT_Y       7
#define TIME_Y       33
#define DIGIT_W      LARGE_DIGIT_W
#define DIGIT_H      LARGE_DIGIT_H
#define DIGITS       LARGE_DIGITS
#define DIGIT_X0     15
#define DIGIT_X1     57
#define DIGIT_X2     110
#define DIGIT_X3     152
#define TIME_SHIFT   21          /* re-centering for single-digit hours */
#define COLON_X      96
#define COLON_Y      (TIME_Y + 13)
#define COLON_SQ     7
#define COLON_GAP    21          /* top of 2nd square, relative */
#define BUBBLE_L     8
#define BUBBLE_R     192         /* exclusive */
#define BUBBLE_T     100
#define BUBBLE_B     130         /* exclusive */
#define BUBBLE_TAIL  113
#define BUBBLE_FONT  FONT_KEY_GOTHIC_18
#define BUBBLE_TEXT_Y_ADJ (-1)
#define KANI_Y       148
#define KANI_SCALE   4
#define KANI_MIN_X   36
#define KANI_MAX_X   96
#define KANI_START_X 60
#define KANI_STEP_PX 3
#define HORIZON_Y    137         /* sky above, sea below (color only) */
#define WATER_Y0     170         /* bands start at y0, y1, y2, y3; end at the bar */
#define WATER_Y1     176
#define WATER_Y2     182
#define WATER_Y3     188         /* solid sand from here */
#define BOTTOM_Y     204
#define CLAWD_X      10
#define CLAWD_Y      (BOTTOM_Y + 5)
#define USAGE_Y      (BOTTOM_Y + 7)
#define USAGE_X0     76
#define USAGE_X1     124
#define USAGE_X2     172
#define USAGE_DOT0   99
#define USAGE_DOT1   147
#else
/* ---- flint (and any 144x168 display) ---- */
#define SCR_W        144
#define BAR_H        18
#define TOP_TEXT_Y   4
#define DATE_X       7
#define BATT_X       122
#define BATT_Y       4
#define TIME_Y       26
#define DIGIT_W      BIG_DIGIT_W
#define DIGIT_H      BIG_DIGIT_H
#define DIGITS       BIG_DIGITS
#define DIGIT_X0     7
#define DIGIT_X1     39
#define DIGIT_X2     79
#define DIGIT_X3     111
#define TIME_SHIFT   15
#define COLON_X      70
#define COLON_Y      (TIME_Y + 10)
#define COLON_SQ     5
#define COLON_GAP    15
#define BUBBLE_L     6
#define BUBBLE_R     137
#define BUBBLE_T     72
#define BUBBLE_B     95
#define BUBBLE_TAIL  81
#define BUBBLE_FONT  FONT_KEY_GOTHIC_14
#define BUBBLE_TEXT_Y_ADJ 0
#define KANI_Y       108
#define KANI_SCALE   3
#define KANI_MIN_X   26
#define KANI_MAX_X   64
#define KANI_START_X 44
#define KANI_STEP_PX 2
#define HORIZON_Y    66
#define WATER_Y0     129
#define WATER_Y1     134
#define WATER_Y2     140
#define WATER_Y3     145
#define BOTTOM_Y     150
#define CLAWD_X      ICON_X
#define CLAWD_Y      ICON_Y
#define USAGE_Y      154
#define USAGE_X0     52
#define USAGE_X1     88
#define USAGE_X2     124
#define USAGE_DOT0   69
#define USAGE_DOT1   105
#endif

/* ---- palette: B/W keeps the original black & white ---- */
#define C_BG          PBL_IF_COLOR_ELSE(GColorPictonBlue, GColorWhite)    /* sea */
#define C_BAR         PBL_IF_COLOR_ELSE(GColorOxfordBlue, GColorBlack)
#define C_BAR_FG      GColorWhite
#define C_INK         PBL_IF_COLOR_ELSE(GColorOxfordBlue, GColorBlack)    /* digits, bubble frame */
#define C_BUBBLE_FILL GColorWhite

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
#define KANI_STEPS_PER_MIN 6
#define KANI_STEP_MS 300
static int s_kani_x = KANI_START_X;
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

/* one fill per horizontal run of set bits (same pixels, far fewer calls) */
static void big_digit_draw(GContext *ctx, int x, int y, int d) {
    for (int r = 0; r < DIGIT_H; r++) {
        uint32_t bits = DIGITS[d % 10][r];
        int c = 0;
        while (c < DIGIT_W) {
            if (!(bits & (1u << (DIGIT_W - 1 - c)))) { c++; continue; }
            int start = c;
            while (c < DIGIT_W && (bits & (1u << (DIGIT_W - 1 - c)))) c++;
            graphics_fill_rect(ctx, GRect(x + start, y + r, c - start, 1), 0, GCornerNone);
        }
    }
}

/* ================= Sections ================= */

#ifdef PBL_COLOR
static GColor batt_color(int pct) {
    if (pct <= 20) return GColorRed;
    if (pct <= 40) return GColorChromeYellow;
    return GColorMalachite;
}
#endif

static void draw_top_bar(GContext *ctx) {
    graphics_context_set_fill_color(ctx, C_BAR);
    graphics_fill_rect(ctx, GRect(0, 0, SCR_W, BAR_H), 0, GCornerNone);

    graphics_context_set_fill_color(ctx, C_BAR_FG);
    /* date (Micro5 at 2x -> 10px cap) */
    micro5_draw(ctx, DATE_X, TOP_TEXT_Y, s_date_buf, 2);
    /* battery icon at the right edge, % just left of it.
     * shell = 1px white outline, 1px bar-colored gap, then the level bar, so
     * the outline stays readable even at 100% */
    const int bx = BATT_X;
    const int by = BATT_Y;
    graphics_fill_rect(ctx, GRect(bx, by, 15, 9), 0, GCornerNone);
    graphics_context_set_fill_color(ctx, C_BAR);
    graphics_fill_rect(ctx, GRect(bx + 1, by + 1, 13, 7), 0, GCornerNone);
    graphics_context_set_fill_color(ctx, PBL_IF_COLOR_ELSE(batt_color(s_batt_pct), C_BAR_FG));
    int fill_w = (11 * s_batt_pct + 50) / 100;
    if (fill_w > 0) {
        graphics_fill_rect(ctx, GRect(bx + 2, by + 2, fill_w, 5), 0, GCornerNone);
    }
    graphics_context_set_fill_color(ctx, C_BAR_FG);
    graphics_fill_rect(ctx, GRect(bx + 15, by + 3, 1, 3), 0, GCornerNone);
    char buf[8];
    snprintf(buf, sizeof(buf), "%d%%", s_batt_pct);
    micro5_draw(ctx, bx - 5 - micro5_text_width(buf, 2), TOP_TEXT_Y, buf, 2);
}

/* single-digit hours drop the leading zero (1:30, not 01:30 — issue #6) and the
 * remaining three digits re-center */
#define TIME_DX ((s_hour >= 10) ? 0 : -TIME_SHIFT)

static void draw_time(GContext *ctx) {
    const int16_t Y = TIME_Y;
    const int16_t dx = TIME_DX;
    graphics_context_set_fill_color(ctx, C_INK);
    if (s_hour >= 10) {
        big_digit_draw(ctx, DIGIT_X0, Y, s_hour / 10);
    }
    big_digit_draw(ctx, DIGIT_X1 + dx, Y, s_hour % 10);
    big_digit_draw(ctx, DIGIT_X2 + dx, Y, s_minute / 10);
    big_digit_draw(ctx, DIGIT_X3 + dx, Y, s_minute % 10);
}

/* colon on its own tiny layer so the per-second blink only redraws a few
 * dozen pixels */
static void colon_draw(Layer *layer, GContext *ctx) {
    if (!s_colon_on) return;
    graphics_context_set_fill_color(ctx, C_INK);
    graphics_fill_rect(ctx, GRect(0, 0, COLON_SQ, COLON_SQ), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(0, COLON_GAP, COLON_SQ, COLON_SQ), 0, GCornerNone);
}

static void draw_bubble(GContext *ctx) {
    const int L = BUBBLE_L, R = BUBBLE_R, T = BUBBLE_T, B = BUBBLE_B;
    const int W = R - L, H = B - T, TX = BUBBLE_TAIL;
#ifdef PBL_COLOR
    /* white paper inside the stepped frame (and inside the tail) */
    graphics_context_set_fill_color(ctx, C_BUBBLE_FILL);
    graphics_fill_rect(ctx, GRect(L + 4, T + 2, W - 8, H - 4), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(L + 2, T + 4, W - 4, H - 8), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(TX, B, 4, 2), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(TX, B + 2, 2, 2), 0, GCornerNone);
#endif
    graphics_context_set_fill_color(ctx, C_INK);
    /* frame */
    graphics_fill_rect(ctx, GRect(L + 4, T, W - 8, 2), 0, GCornerNone);      /* top */
    graphics_fill_rect(ctx, GRect(L + 4, B - 2, W - 8, 2), 0, GCornerNone);  /* bottom */
    graphics_fill_rect(ctx, GRect(L, T + 4, 2, H - 8), 0, GCornerNone);      /* left */
    graphics_fill_rect(ctx, GRect(R - 2, T + 4, 2, H - 8), 0, GCornerNone);  /* right */
    /* corner steps */
    graphics_fill_rect(ctx, GRect(L + 2, T + 2, 2, 2), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(R - 4, T + 2, 2, 2), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(L + 2, B - 4, 2, 2), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(R - 4, B - 4, 2, 2), 0, GCornerNone);
    /* tail: open a gap in the bottom border, then step down-left */
    graphics_context_set_fill_color(ctx, C_BUBBLE_FILL);
    graphics_fill_rect(ctx, GRect(TX, B - 3, 4, 3), 0, GCornerNone);
    graphics_context_set_fill_color(ctx, C_INK);
    graphics_fill_rect(ctx, GRect(TX - 2, B - 2, 2, 8), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(TX + 4, B, 2, 2), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(TX + 2, B + 2, 2, 2), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(TX, B + 4, 2, 2), 0, GCornerNone);
}

/* Waterside band pattern: 12.5% / 25% / 50% / 75% dots, thickening down
 * to the beach. */
static bool shore_dot(int x, int y) {
    if (y >= WATER_Y3) return !(((x & 1) == 0) && ((y & 1) == 0)); /* 75% */
    if (y >= WATER_Y2) return ((x + y) & 1) == 0;                  /* 50% */
    if (y >= WATER_Y1) return ((x & 1) == 0) && ((y & 1) == 0);    /* 25% */
    return ((x & 3) == 0) && ((y & 1) == 0);                       /* 12.5% */
}

#ifdef PBL_COLOR
/* ---- color backdrop: sky -> sea dither gradient, then a speckled beach ----
 * Painted straight into the 8-bit framebuffer (one byte per pixel, GColor
 * argb) — tens of thousands of 1px fill_rects would be too slow for the
 * walking animation. */
#define ARGB(r, g, b) ((uint8_t)(0xC0 | ((r) << 4) | ((g) << 2) | (b)))

typedef struct { int16_t y; uint8_t c; } GradStop;

/* the sea's middle stop sits 2/5 of the way from the horizon to the beach */
#define SEA_MID_Y (HORIZON_Y + (WATER_Y3 - HORIZON_Y) * 2 / 5)

/* Between two stops the row is a Bayer-dithered mix of their colors.
 * Two stops 1px apart make a hard edge (the horizon). */
static const GradStop BACKDROP[] = {
    { BAR_H,         ARGB(1, 2, 3) },  /* PictonBlue: high sky */
    { HORIZON_Y - 1, ARGB(2, 3, 3) },  /* Celeste: hazy near the horizon */
    { HORIZON_Y,     ARGB(0, 1, 2) },  /* CobaltBlue: deep sea at the horizon */
    { SEA_MID_Y,     ARGB(0, 2, 3) },  /* VividCerulean */
    { WATER_Y3,      ARGB(1, 3, 3) },  /* ElectricBlue: shallows */
};
#define N_STOPS ((int)(sizeof(BACKDROP) / sizeof(BACKDROP[0])))

static const uint8_t BAYER4[4][4] = {
    {  0,  8,  2, 10 },
    { 12,  4, 14,  6 },
    {  3, 11,  1,  9 },
    { 15,  7, 13,  5 },
};

#define C8_SAND      ARGB(3, 3, 2)  /* PastelYellow: the beach */
#define C8_SAND_DARK ARGB(3, 2, 1)  /* Rajah: grains */
#define C8_SAND_DEEP ARGB(2, 2, 1)  /* Brass: the odd dark grain */
#define C8_SAND_LITE ARGB(3, 3, 3)  /* White: shell bits */

/* Deterministic per-pixel hash, so the grains never shimmer between frames. */
static uint32_t grain_hash(int x, int y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static uint8_t sand_pixel(int x, int y) {
    uint32_t h = grain_hash(x, y) & 63;
    if (h < 5) return C8_SAND_DARK;   /* ~8% */
    if (h < 6) return C8_SAND_DEEP;   /* ~1.5% */
    if (h < 7) return C8_SAND_LITE;   /* ~1.5% */
    return C8_SAND;
}

/* Pixel clouds (16 cols, bit 15 = leftmost), drawn at 2x.
 * '#' = white body, the last row is a pale-blue shadow underneath. */
#define CLOUD_W    16
#define CLOUD_ROWS 6
static const uint16_t CLOUD[CLOUD_ROWS] = {
    0x0780,  /* .....####....... */
    0x1FE0,  /* ...########..... */
    0x3FF6,  /* ..##########.##. */
    0x7FFE,  /* .##############. */
    0xFFFF,  /* ################ */
    0x7FFE,  /* .##############.  (shadow) */
};
#define C8_CLOUD        ARGB(3, 3, 3)
#define C8_CLOUD_SHADOW ARGB(2, 2, 3)  /* BabyBlueEyes */

typedef struct { int16_t x, y; uint8_t s; bool flip; } CloudPos;
static const CloudPos CLOUDS[] = {
    {   0, 76, 3, false },   /* big one low-left, tucked under the time */
    { 140, 82, 3, true  },   /* big one low-right, nudging the last digit */
    {  66, 25, 2, false },   /* smaller one up high, behind the digits */
};

static void draw_cloud(GBitmap *fb, const CloudPos *cp) {
    for (int r = 0; r < CLOUD_ROWS; r++) {
        uint8_t c = (r == CLOUD_ROWS - 1) ? C8_CLOUD_SHADOW : C8_CLOUD;
        for (int dy = 0; dy < cp->s; dy++) {
            int y = cp->y + r * cp->s + dy;
            if (y < BAR_H || y >= HORIZON_Y) continue;
            GBitmapDataRowInfo row = gbitmap_get_data_row_info(fb, y);
            for (int col = 0; col < CLOUD_W; col++) {
                int bit = cp->flip ? col : (CLOUD_W - 1 - col);
                if (!((CLOUD[r] >> bit) & 1)) continue;
                for (int dx = 0; dx < cp->s; dx++) {
                    int x = cp->x + col * cp->s + dx;
                    if (x >= row.min_x && x <= row.max_x) row.data[x] = c;
                }
            }
        }
    }
}

static void draw_backdrop(GContext *ctx) {
    GBitmap *fb = graphics_capture_frame_buffer(ctx);
    if (!fb) return;
    int si = 0;
    for (int y = BAR_H; y < BOTTOM_Y; y++) {
        while (si < N_STOPS - 2 && y >= BACKDROP[si + 1].y) si++;
        const GradStop *a = &BACKDROP[si], *b = &BACKDROP[si + 1];
        int span = b->y - a->y;
        int t = (y >= b->y) ? 16 : (span > 0 ? ((y - a->y) * 16) / span : 16);
        GBitmapDataRowInfo row = gbitmap_get_data_row_info(fb, y);
        const uint8_t *bayer = BAYER4[y & 3];
        for (int x = row.min_x; x <= row.max_x; x++) {
            uint8_t c = (bayer[x & 3] < t) ? b->c : a->c;
            if (y >= WATER_Y3 || (y >= WATER_Y0 && shore_dot(x, y))) {
                c = sand_pixel(x, y);  /* solid sand from WATER_Y3 */
            }
            row.data[x] = c;
        }
    }
    for (unsigned i = 0; i < sizeof(CLOUDS) / sizeof(CLOUDS[0]); i++) {
        draw_cloud(fb, &CLOUDS[i]);
    }
    graphics_release_frame_buffer(ctx, fb);
}
#else
/* B/W: black dots on white fading up from the bottom bar. */
static void draw_water(GContext *ctx) {
    graphics_context_set_fill_color(ctx, GColorBlack);
    for (int y = WATER_Y0; y < BOTTOM_Y; y++) {
        for (int x = 0; x < SCR_W; x++) {
            if (shore_dot(x, y)) {
                graphics_fill_rect(ctx, GRect(x, y, 1, 1), 0, GCornerNone);
            }
        }
    }
}
#endif

#ifdef PBL_COLOR
/* Paint-by-region for the red kani (bitmap rows/cols as in assets.h):
 *   rows 0-4, cols 0-2 / 14-16  claws
 *   rows 1-3, cols 4-6 / 10-12  eyes (black, white in the notch), row 4 = red stalks
 *   rows 5-9                    shell, with a small glint
 *   rows 10-12                  legs, a shade darker */
static GColor kani_color(int r, int c) {
    if (r >= 1 && r <= 3 && ((c >= 4 && c <= 6) || (c >= 10 && c <= 12)))
        return GColorBlack;                                         /* eyes */
    if (r == 6 && c >= 5 && c <= 6) return GColorMelon;             /* glint */
    if (r == 7 && c == 4) return GColorMelon;
    if (r >= 10) return GColorDarkCandyAppleRed;                    /* legs */
    if (r == 9 || (r == 8 && (c <= 3 || c >= 13))) return GColorDarkCandyAppleRed;
    return GColorRed;
}
#endif

/* draw `nrows` kani rows; `row0` = their index in the full bitmap (for color) */
static void draw_kani_rows(GContext *ctx, const uint32_t *rows, int nrows, int row0,
                           int x, int y) {
#ifdef PBL_COLOR
    const int s = KANI_SCALE;
    for (int r = 0; r < nrows; r++) {
        uint32_t bits = rows[r];
        for (int c = 0; c < KANI_COLS; c++) {
            if (bits & (1u << (KANI_COLS - 1 - c))) {
                graphics_context_set_fill_color(ctx, kani_color(row0 + r, c));
                graphics_fill_rect(ctx, GRect(x + c * s, y + r * s, s, s), 0, GCornerNone);
            }
        }
    }
#else
    (void)row0;
    draw_rows(ctx, rows, nrows, KANI_COLS, x, y, KANI_SCALE);
#endif
}

static void draw_kani(GContext *ctx) {
    const int s = KANI_SCALE;
#ifndef PBL_COLOR
    draw_water(ctx);
#endif
    graphics_context_set_fill_color(ctx, GColorBlack);
    bool mid_step = (s_kani_frame & 1);
    /* claws snap shut on every other step (chokichoki); open at rest */
    uint32_t head[2];
    head[0] = mid_step ? 0x08002 : KANI_BITMAP[0];             /* #.# -> .#. */
    head[1] = mid_step ? (KANI_BITMAP[1] | 0x08002) : KANI_BITMAP[1]; /* #.# -> ### */
    draw_kani_rows(ctx, head, 2, 0, s_kani_x, KANI_Y);
    /* body */
    draw_kani_rows(ctx, &KANI_BITMAP[2], KANI_ROWS - 3, 2, s_kani_x, KANI_Y + 2 * s);
#ifdef PBL_COLOR
    /* fill the open notch of each black eye with white (row 2, cols 4 / 10) */
    graphics_context_set_fill_color(ctx, GColorWhite);
    graphics_fill_rect(ctx, GRect(s_kani_x + 4 * s, KANI_Y + 2 * s, s, s), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(s_kani_x + 10 * s, KANI_Y + 2 * s, s, s), 0, GCornerNone);
#endif
    /* last leg row steps sideways one dot while walking */
    int foot_dx = mid_step ? s * s_kani_dir : 0;
    draw_kani_rows(ctx, &KANI_BITMAP[KANI_ROWS - 1], 1, KANI_ROWS - 1,
                   s_kani_x + foot_dx, KANI_Y + (KANI_ROWS - 1) * s);
}

static void draw_usage_value(GContext *ctx, int center_x, int value) {
    char buf[8];
    if (value < 0) {
        snprintf(buf, sizeof(buf), "--%%");
    } else {
        if (value > 100) value = 100;
        snprintf(buf, sizeof(buf), "%d%%", value);
    }
#ifdef PBL_COLOR
    /* tint by how close to the limit we are */
    graphics_context_set_fill_color(ctx,
        (value >= 80) ? GColorMelon : (value >= 50) ? GColorIcterine : C_BAR_FG);
#endif
    int w = micro5_text_width(buf, 2);
    micro5_draw(ctx, center_x - w / 2, USAGE_Y, buf, 2);
}

static void draw_bottom_bar(GContext *ctx) {
    /* bar with a clean straight edge, mirroring the top bar */
    graphics_context_set_fill_color(ctx, C_BAR);
    graphics_fill_rect(ctx, GRect(0, BOTTOM_Y, SCR_W, BAR_H), 0, GCornerNone);
    /* Clawd icon */
    graphics_context_set_fill_color(ctx, PBL_IF_COLOR_ELSE(GColorRajah, C_BAR_FG));
    draw_rows(ctx, CLAWD_ICON, ICON_ROWS, ICON_COLS, CLAWD_X, CLAWD_Y, 1);
    /* usage values (Micro5 @2x), packed tighter to breathe away from Clawd */
    graphics_context_set_fill_color(ctx, C_BAR_FG);
    draw_usage_value(ctx, USAGE_X0, s_usage_5h);
    draw_usage_value(ctx, USAGE_X1, s_usage_week);
    draw_usage_value(ctx, USAGE_X2, s_usage_fable);
    graphics_context_set_fill_color(ctx, C_BAR_FG);
    graphics_fill_rect(ctx, GRect(USAGE_DOT0, USAGE_Y + 4, 2, 2), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(USAGE_DOT1, USAGE_Y + 4, 2, 2), 0, GCornerNone);
}

static void bg_draw(Layer *layer, GContext *ctx) {
#ifdef PBL_COLOR
    draw_backdrop(ctx);
#endif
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
        layer_set_frame(s_colon_layer,
            GRect(COLON_X + TIME_DX, COLON_Y, COLON_SQ, COLON_GAP + COLON_SQ));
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
    window_set_background_color(window, C_BG);

    s_bg_layer = layer_create(bounds);
    layer_set_update_proc(s_bg_layer, bg_draw);
    layer_add_child(window_layer, s_bg_layer);

    s_colon_layer = layer_create(GRect(COLON_X, COLON_Y, COLON_SQ, COLON_GAP + COLON_SQ));
    layer_set_update_proc(s_colon_layer, colon_draw);
    layer_add_child(window_layer, s_colon_layer);

    /* System font: with the Japanese language pack installed on the watch,
     * GOTHIC covers kana/kanji. The emulator (EN firmware) shows tofu. */
    s_bubble_text_layer = text_layer_create(
        GRect(BUBBLE_L + 4, BUBBLE_T + 2 + BUBBLE_TEXT_Y_ADJ,
              BUBBLE_R - BUBBLE_L - 7, BUBBLE_B - BUBBLE_T - 3));
    text_layer_set_background_color(s_bubble_text_layer, GColorClear);
    text_layer_set_text_color(s_bubble_text_layer, GColorBlack);
    text_layer_set_font(s_bubble_text_layer,
                        fonts_get_system_font(BUBBLE_FONT));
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
