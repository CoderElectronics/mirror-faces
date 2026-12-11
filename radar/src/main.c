/**
 * Radar face for Mirror OS
 *
 * Inspired by the Bell & Ross BR 03-92 "Radar" limited editions: a square
 * case with four bezel screws, a round dial, and no conventional hands.
 *
 *   - Outer disc : an airliner flies once around the dial every 12 hours.
 *   - Inner disc : a fighter flies once around the dial every hour.
 *   - Scales     : hour index on the outside, minute index on the inner ring.
 *   - Radar sweep: a seconds hand with a fading, dotted trail.
 *
 * The real watch is famously hard to read at a glance, so the centre of the
 * dial carries a bold digital time and a date window.
 *
 * Everything is drawn once, then lcd_update() is called a single time, so the
 * panel never shows a half-drawn frame.
 */

#include "mirror_target.h"
#include "mirror_bindings.h"
#include "stdint_target.h"

#define SCREEN_W        128
#define SCREEN_H        128
#define CX              64
#define CY              64

// ---- Look & feel options -------------------------------------------------
#define DIAL_DARK       1   // 1: dark dial / light marks (Bell & Ross style)
#define SHOW_SECONDS    1   // radar sweep hand at the seconds value of launch
#define SHOW_DATE       1   // date window under the time
#define SHOW_SWEEP_TAIL 1   // dotted trail behind the sweep hand

#if DIAL_DARK
#define BG              0
#define FG              1
#else
#define BG              1
#define FG              0
#endif

// ---- Dial geometry (pixels, measured from the centre pixel) --------------
#define R_DIAL          62  // dial edge; leaves the square corners for screws

#define R_HOUR_OUT      61  // hour index ticks
#define R_HOUR_IN       57

#define R_PLANE_HOUR    50  // airliner flight path (occupies ~45..55)
#define R_PLANE_MIN     33  // fighter flight path  (occupies ~29..37)

#define R_MIN_OUT       43  // minute index ticks
#define R_MIN_IN        41
#define R_MIN_IN_FIVE   39

#define R_HAND_OUT      60  // sweep hand
#define R_HAND_IN       30

// ---- Fixed point trig ----------------------------------------------------
// sin(0..90 deg) * 1024. Angles are whole degrees, 0 = 12 o'clock, clockwise.
static const int16_t sin_tab[91] = {
       0,   18,   36,   54,   71,   89,  107,  125,  143,  160,  178,  195,
     213,  230,  248,  265,  282,  299,  316,  333,  350,  367,  384,  400,
     416,  433,  449,  465,  481,  496,  512,  527,  543,  558,  573,  587,
     602,  616,  630,  644,  658,  672,  685,  698,  711,  724,  737,  749,
     761,  773,  784,  796,  807,  818,  828,  839,  849,  859,  868,  878,
     887,  896,  904,  912,  920,  928,  935,  943,  949,  956,  962,  968,
     974,  979,  984,  989,  994,  998, 1002, 1005, 1008, 1011, 1014, 1016,
    1018, 1020, 1022, 1023, 1023, 1024, 1024
};

static int isin(int deg) {
    deg %= 360;
    if (deg < 0) deg += 360;
    if (deg <= 90)  return  sin_tab[deg];
    if (deg <= 180) return  sin_tab[180 - deg];
    if (deg <= 270) return -sin_tab[deg - 180];
    return -sin_tab[360 - deg];
}

static int icos(int deg) {
    return isin(deg + 90);
}

static int iabs(int v) {
    return v < 0 ? -v : v;
}

// floor(a / b) for b > 0
static int floor_div(int a, int b) {
    int q = a / b;
    if ((a % b) != 0 && a < 0) q--;
    return q;
}

// Point at radius r (pixels) and angle deg from the dial centre, rounded.
static void polar(int r, int deg, int *x, int *y) {
    *x = CX + ((r * isin(deg) + 512) >> 10);
    *y = CY - ((r * icos(deg) + 512) >> 10);
}

// ---- Clipped drawing primitives -----------------------------------------
static void rect(int x, int y, int w, int h, int color) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCREEN_W) w = SCREEN_W - x;
    if (y + h > SCREEN_H) h = SCREEN_H - y;
    if (w > 0 && h > 0) lcd_fill_rect(x, y, w, h, color);
}

static void dot(int x, int y, int color) {
    if (x >= 0 && x < SCREEN_W && y >= 0 && y < SCREEN_H) lcd_set_pixel(x, y, color);
}

// Line of the given thickness. Pixels along the major axis that share a
// minor-axis coordinate are merged into a single fill_rect, which keeps the
// syscall count roughly equal to the line's minor-axis extent.
static void line(int x0, int y0, int x1, int y1, int thick, int color) {
    int dx = x1 - x0, dy = y1 - y0;
    int adx = iabs(dx), ady = iabs(dy);
    int n = (adx > ady) ? adx : ady;
    int lo = thick / 2;

    if (n == 0) {
        rect(x0 - lo, y0 - lo, thick, thick, color);
        return;
    }

    int sx = (dx < 0) ? -1 : 1;
    int sy = (dy < 0) ? -1 : 1;
    int run_start = 0;
    int run_minor = 0;

    for (int i = 1; i <= n + 1; i++) {
        int minor = 0;
        if (i <= n) {
            int m = (adx >= ady) ? ady : adx;
            minor = (2 * i * m + n) / (2 * n);
        }
        if (i > n || minor != run_minor) {
            int a = run_start, b = i - 1;
            if (adx >= ady) {
                int xa = x0 + sx * a, xb = x0 + sx * b;
                int y = y0 + sy * run_minor - lo;
                rect(xa < xb ? xa : xb, y, b - a + 1, thick, color);
            } else {
                int ya = y0 + sy * a, yb = y0 + sy * b;
                int x = x0 + sx * run_minor - lo;
                rect(x, ya < yb ? ya : yb, thick, b - a + 1, color);
            }
            run_start = i;
            run_minor = minor;
        }
    }
}

// Line drawn as a pattern of single pixels: one pixel every `step` along it.
static void dotted_line(int x0, int y0, int x1, int y1, int step, int color) {
    int dx = x1 - x0, dy = y1 - y0;
    int adx = iabs(dx), ady = iabs(dy);
    int n = (adx > ady) ? adx : ady;
    if (n == 0) return;

    for (int i = 0; i <= n; i += step) {
        dot(x0 + (2 * i * dx + (dx < 0 ? -n : n)) / (2 * n),
            y0 + (2 * i * dy + (dy < 0 ? -n : n)) / (2 * n), color);
    }
}

// Radial tick between two radii.
static void tick(int deg, int r_in, int r_out, int thick, int color) {
    int x0, y0, x1, y1;
    polar(r_in, deg, &x0, &y0);
    polar(r_out, deg, &x1, &y1);
    line(x0, y0, x1, y1, thick, color);
}

// ---- Convex polygon fill (used for the planes) ---------------------------
// Coordinates are Q4 (1/16 px) with pixel (x, y) centred at (16x+8, 16y+8).
#define POLY_MAX 8
#define POLY_GROW 3   // widen each span slightly so thin parts never vanish

static void poly_fill(const int *px, const int *py, int n, int color) {
    int ymin = py[0], ymax = py[0];
    for (int i = 1; i < n; i++) {
        if (py[i] < ymin) ymin = py[i];
        if (py[i] > ymax) ymax = py[i];
    }

    int y_first = -floor_div(-(ymin - 8), 16);  // ceil((ymin - 8) / 16)
    int y_last  = floor_div(ymax - 8, 16);

    // merge identical consecutive spans into one taller rect
    int pend_x = 0, pend_w = 0, pend_y = 0, pend_h = 0;

    for (int y = y_first; y <= y_last + 1; y++) {
        int xs = 0, w = 0;

        if (y <= y_last) {
            int yc = y * 16 + 8;
            int xl = 0x7fffffff, xr = -0x7fffffff;
            for (int i = 0; i < n; i++) {
                int j = (i + 1 == n) ? 0 : i + 1;
                int ya = py[i], yb = py[j];
                if (ya == yb) continue;
                int lo = (ya < yb) ? ya : yb;
                int hi = (ya < yb) ? yb : ya;
                if (yc < lo || yc > hi) continue;
                int x = px[i] + ((yc - ya) * (px[j] - px[i])) / (yb - ya);
                if (x < xl) xl = x;
                if (x > xr) xr = x;
            }
            if (xl <= xr) {
                xs = -floor_div(-(xl - POLY_GROW - 8), 16);
                int xe = floor_div(xr + POLY_GROW - 8, 16);
                w = xe - xs + 1;
            }
        }

        if (w > 0 && pend_h > 0 && xs == pend_x && w == pend_w && y == pend_y + pend_h) {
            pend_h++;
            continue;
        }
        if (pend_h > 0) rect(pend_x, pend_y, pend_w, pend_h, color);
        if (w > 0) {
            pend_x = xs; pend_w = w; pend_y = y; pend_h = 1;
        } else {
            pend_h = 0;
        }
    }
}

// ---- Planes ---------------------------------------------------------------
// Shapes are lists of convex pieces in a local frame of 1/4 px units:
//   u = along the direction of flight (nose is +u)
//   v = radially outward from the dial centre
typedef struct {
    uint8_t n;
    int8_t p[POLY_MAX][2];
} piece_t;

// Airliner: ~13 px long, ~10 px wingspan.
static const piece_t airliner[] = {
    // fuselage
    {7, {{26, 0}, {22, 3}, {-22, 3}, {-26, 2}, {-26, -2}, {-22, -3}, {22, -3}}},
    // swept wings
    {4, {{6, 3}, {-8, 20}, {-14, 20}, {-6, 3}}},
    {4, {{6, -3}, {-8, -20}, {-14, -20}, {-6, -3}}},
    // tailplane
    {4, {{-18, 3}, {-24, 9}, {-27, 9}, {-25, 3}}},
    {4, {{-18, -3}, {-24, -9}, {-27, -9}, {-25, -3}}},
};

// Fighter: ~13 px long, ~8 px wingspan, with a needle nose and twin tailplanes.
static const piece_t fighter[] = {
    // fuselage
    {6, {{30, 0}, {18, 3}, {-20, 3}, {-24, 2}, {-24, -2}, {18, -3}}},
    // swept wings
    {4, {{10, 3}, {-8, 16}, {-14, 16}, {-8, 3}}},
    {4, {{10, -3}, {-8, -16}, {-14, -16}, {-8, -3}}},
    // tailplanes
    {4, {{-14, 3}, {-22, 9}, {-26, 9}, {-24, 3}}},
    {4, {{-14, -3}, {-22, -9}, {-26, -9}, {-24, -3}}},
};

// Draw a plane flying tangentially (clockwise) at radius r_px, dial angle deg.
static void draw_plane(const piece_t *shape, int pieces, int r_px, int deg, int color) {
    int c = icos(deg), s = isin(deg);
    // plane centre in Q4
    int cx = CX * 16 + 8 + ((r_px * 16 * s) >> 10);
    int cy = CY * 16 + 8 - ((r_px * 16 * c) >> 10);

    for (int k = 0; k < pieces; k++) {
        int px[POLY_MAX], py[POLY_MAX];
        for (int i = 0; i < shape[k].n; i++) {
            int u = shape[k].p[i][0];
            int v = shape[k].p[i][1];
            // forward = (cos, sin), outward = (sin, -cos); 1 unit = 4 Q4
            px[i] = cx + ((u * c + v * s) * 4) / 1024;
            py[i] = cy + ((u * s - v * c) * 4) / 1024;
        }
        poly_fill(px, py, shape[k].n, color);
    }
}

// ---- Digits ---------------------------------------------------------------
static const uint8_t font3x5[10][5] = {
    {7, 5, 5, 5, 7}, {3, 1, 1, 1, 1}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7},
    {5, 5, 7, 1, 1}, {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1},
    {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}
};

static void draw_digit(int x, int y, int digit, int scale, int color) {
    for (int row = 0; row < 5; row++) {
        uint8_t bits = font3x5[digit][row];
        int col = 0;
        while (col < 3) {
            if (bits & (1 << (2 - col))) {
                int start = col;
                while (col < 3 && (bits & (1 << (2 - col)))) col++;
                rect(x + start * scale, y + row * scale, (col - start) * scale, scale, color);
            } else {
                col++;
            }
        }
    }
}

#define DIGIT_GAP 1   // px between glyphs
#define COLON_GAP 2   // px either side of the colon

// Draw "H:MM" / "HH:MM" centred horizontally on the dial.
static void draw_time(int y, int hour, int minute, bool pad_hour, int scale) {
    int dw = 3 * scale;
    int cw = scale;                       // colon width
    bool two = pad_hour || hour >= 10;
    int hours_w = two ? (2 * dw + DIGIT_GAP) : dw;
    int total = hours_w + COLON_GAP + cw + COLON_GAP + dw + DIGIT_GAP + dw;
    int x = CX - total / 2;

    if (two) {
        draw_digit(x, y, hour / 10, scale, FG);
        x += dw + DIGIT_GAP;
    }
    draw_digit(x, y, hour % 10, scale, FG);
    x += dw + COLON_GAP;

    rect(x, y + scale, cw, scale, FG);
    rect(x, y + 3 * scale, cw, scale, FG);
    x += cw + COLON_GAP;

    draw_digit(x, y, minute / 10, scale, FG);
    x += dw + DIGIT_GAP;
    draw_digit(x, y, minute % 10, scale, FG);
}

// ---- Dial elements --------------------------------------------------------
static void draw_case(void) {
#if DIAL_DARK
    // light bezel in the square's corners, dark dial punched out of it
    lcd_clear(FG);
    lcd_fill_circle(CX, CY, R_DIAL, BG);
#else
    lcd_clear(BG);
    lcd_draw_circle(CX, CY, R_DIAL, FG);
#endif

    // four bezel screws (black heads, white slots) at slightly different
    // angles, like the real thing
    static const int sx[4] = {  7, 120,   7, 120 };
    static const int sy[4] = {  7,   7, 120, 120 };
    static const int sa[4] = { 45, 100,  70,  15 };   // slot angle, degrees
    for (int i = 0; i < 4; i++) {
        lcd_fill_circle(sx[i], sy[i], 4, 0);
        int dx = (3 * isin(sa[i]) + 512) >> 10;
        int dy = (3 * icos(sa[i]) + 512) >> 10;
        line(sx[i] - dx, sy[i] + dy, sx[i] + dx, sy[i] - dy, 1, 1);
    }
}

static void draw_hour_scale(void) {
    for (int i = 0; i < 12; i++) {
        int deg = i * 30;
        if (i == 0) continue;                       // 12 o'clock gets a marker below
        tick(deg, R_HOUR_IN, R_HOUR_OUT, (i % 3 == 0) ? 3 : 2, FG);
    }

    // 12 o'clock: inward pointing triangle, like a radar north marker
    int px[3], py[3];
    px[0] = CX * 16 + 8 - 56; py[0] = (CY - R_HOUR_OUT) * 16;
    px[1] = CX * 16 + 8 + 56; py[1] = (CY - R_HOUR_OUT) * 16;
    px[2] = CX * 16 + 8;      py[2] = (CY - R_HOUR_IN + 1) * 16 + 8;
    poly_fill(px, py, 3, FG);
}

static void draw_minute_scale(void) {
    for (int i = 0; i < 60; i++) {
        if (i % 5 == 0) {
            tick(i * 6, R_MIN_IN_FIVE, R_MIN_OUT, 2, FG);
        } else {
            tick(i * 6, R_MIN_IN, R_MIN_OUT, 1, FG);
        }
    }
}

static void draw_sweep(int sec) {
    int deg = sec * 6;

#if SHOW_SWEEP_TAIL
    // fading trail: each step back is sparser
    static const int trail_step[3] = { 2, 3, 5 };
    for (int i = 0; i < 3; i++) {
        int x0, y0, x1, y1;
        polar(R_HAND_IN + 4, deg - 4 * (i + 1), &x0, &y0);
        polar(R_HAND_OUT - 6, deg - 4 * (i + 1), &x1, &y1);
        dotted_line(x0, y0, x1, y1, trail_step[i], FG);
    }
#endif

    int x0, y0, x1, y1;
    polar(R_HAND_IN, deg, &x0, &y0);
    polar(R_HAND_OUT, deg, &x1, &y1);
    line(x0, y0, x1, y1, 1, FG);
}

static void draw_date(int y, int mday) {
    int scale = 2;
    int dw = 3 * scale;
    int w = 2 * dw + DIGIT_GAP + 6;
    int h = 5 * scale + 4;
    int x = CX - w / 2;

    // light window with dark numerals
    rect(x, y, w, h, FG);
    int dx = x + 3;
    draw_digit(dx, y + 2, mday / 10, scale, BG);
    draw_digit(dx + dw + DIGIT_GAP, y + 2, mday % 10, scale, BG);
}

static void render(int hour24, int minute, int second, int mday, bool is_24h) {
    draw_case();

    draw_minute_scale();
    draw_hour_scale();

#if SHOW_SECONDS
    draw_sweep(second);
#endif

    // continuous motion: the airliner creeps with the minutes, the fighter
    // with the seconds, exactly like the discs on the watch
    int hour_deg = (hour24 % 12) * 30 + minute / 2;
    int min_deg  = minute * 6 + second / 10;
    draw_plane(airliner, sizeof(airliner) / sizeof(airliner[0]), R_PLANE_HOUR, hour_deg, FG);
    draw_plane(fighter,  sizeof(fighter)  / sizeof(fighter[0]),  R_PLANE_MIN,  min_deg,  FG);

    int hour = hour24;
    if (!is_24h) {
        hour = hour24 % 12;
        if (hour == 0) hour = 12;
    }

#if SHOW_DATE
    draw_time(CY - 14, hour, minute, is_24h, 3);
    draw_date(CY + 7, mday);
#else
    draw_time(CY - 7, hour, minute, is_24h, 3);
#endif

    lcd_update();
}

int main(void) {
    struct rtc_time t;
    int h = 10, m = 9, s = 36, mday = 1;

    if (ext_rtc_get_time(&t)) {
        h = t.tm_hour;
        m = t.tm_min;
        s = t.tm_sec;
        if (t.tm_mday >= 1 && t.tm_mday <= 31) mday = t.tm_mday;
    }

    render(h, m, s, mday, settings_time_is_24h());

    return 0;
}
