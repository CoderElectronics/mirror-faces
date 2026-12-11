/**
 * Horizon face for Mirror OS
 *
 * Inspired by the Bell & Ross BR-03 "Horizon" limited edition, which turns an
 * aircraft attitude indicator (artificial horizon) into a watch dial:
 *
 *   - Hours   : the whole sky/ground disc rotates once every 12 hours. The
 *               arrow at the top of the sky half is the hour hand and points
 *               at the fixed chapter ring. Pitch-ladder lines ride on the disc.
 *   - Minutes : a large outlined hand over the chapter ring's minute track.
 *   - Seconds : a striped, full-width hand (like the real thing).
 *   - Fixed   : the little aircraft symbol in the middle never moves.
 *
 * Like the original, the horizon is "upside down" for half of the day. Since
 * that is not the easiest thing to read at a glance, a small digital time
 * window sits below the aircraft symbol.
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
#define SHOW_SECONDS    1   // striped seconds hand at the seconds value of launch
#define SHOW_DIGITAL    1   // small digital time window under the aircraft symbol
#define SHOW_LADDER     1   // pitch ladder lines on the horizon disc

// ---- Colours: 1 = white / reflective, 0 = black --------------------------
#define SKY             1
#define GROUND          0

// ---- Dial geometry (pixels, measured from the centre pixel) --------------
#define R_DIAL          62  // dial edge; leaves the square corners for screws
#define R_DISC          50  // horizon disc

#define R_TICK_OUT      61  // chapter ring ticks
#define R_TICK_MIN      57
#define R_TICK_FIVE     54

#define R_MIN_HAND      58  // minute hand tip
#define R_SEC_HAND      60  // seconds hand tip
#define R_SEC_TAIL      14  // seconds hand counterweight length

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

static int isqrt(int v) {
    int r = 0;
    while ((r + 1) * (r + 1) <= v) r++;
    return r;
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

// Line along a ray from the dial centre: from radius r0 to r1 (either may be
// negative to go past the centre) at angle deg.
static void ray(int r0, int r1, int deg, int thick, int color) {
    int x0, y0, x1, y1;
    polar(r0, deg, &x0, &y0);
    polar(r1, deg, &x1, &y1);
    line(x0, y0, x1, y1, thick, color);
}

// ---- Convex polygon fill --------------------------------------------------
// Coordinates are Q4 (1/16 px) with pixel (x, y) centred at (16x+8, 16y+8).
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

// Point in Q4 on a frame rotated to dial angle deg: `out` is distance from the
// dial centre along that angle, `side` is clockwise of it (both in Q4 px).
static void q4_point(int out, int side, int deg, int *x, int *y) {
    int s = isin(deg), c = icos(deg);
    *x = CX * 16 + 8 + ((out * s + side * c) >> 10);
    *y = CY * 16 + 8 - ((out * c - side * s) >> 10);
}

// Isosceles triangle pointing outward along angle deg.
static void triangle(int deg, int r_tip, int r_base, int half_w, int color) {
    int px[3], py[3];
    q4_point(r_tip,  0,       deg, &px[0], &py[0]);
    q4_point(r_base, -half_w, deg, &px[1], &py[1]);
    q4_point(r_base,  half_w, deg, &px[2], &py[2]);
    poly_fill(px, py, 3, color);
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

// Width in pixels of "H:MM" / "HH:MM" at the given scale.
static int time_width(bool two, int scale) {
    int dw = 3 * scale;
    int hours_w = two ? (2 * dw + DIGIT_GAP) : dw;
    return hours_w + COLON_GAP + scale + COLON_GAP + dw + DIGIT_GAP + dw;
}

// Draw the time starting at x, white on whatever is behind it.
static void draw_time(int x, int y, int hour, int minute, bool two, int scale, int color) {
    int dw = 3 * scale;

    if (two) {
        draw_digit(x, y, hour / 10, scale, color);
        x += dw + DIGIT_GAP;
    }
    draw_digit(x, y, hour % 10, scale, color);
    x += dw + COLON_GAP;

    rect(x, y + scale, scale, scale, color);
    rect(x, y + 3 * scale, scale, scale, color);
    x += scale + COLON_GAP;

    draw_digit(x, y, minute / 10, scale, color);
    x += dw + DIGIT_GAP;
    draw_digit(x, y, minute % 10, scale, color);
}

// ---- Dial elements --------------------------------------------------------
static void draw_case(void) {
    // light bezel in the square's corners, dark dial punched out of it
    lcd_clear(1);
    lcd_fill_circle(CX, CY, R_DIAL, 0);

    // four bezel screws (black heads, white slots) at different angles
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

// Fixed chapter ring: 60 minute ticks, thicker 5-minute ticks.
static void draw_chapter_ring(void) {
    for (int i = 1; i < 60; i++) {
        if (i % 5 == 0) {
            ray(R_TICK_FIVE, R_TICK_OUT, i * 6, (i % 15 == 0) ? 3 : 2, 1);
        } else {
            ray(R_TICK_MIN, R_TICK_OUT, i * 6, 1, 1);
        }
    }

    // 12 o'clock: inward pointing triangle
    triangle(0, (R_TICK_FIVE - 1) * 16, R_TICK_OUT * 16, 56, 1);
}

// The rotating sky/ground disc. `phi` is the angle (clockwise from 12) that
// "up" on the disc points to. At phi = 0 it is a level horizon.
static void draw_horizon(int phi) {
    int S = isin(phi);   // "up" direction on screen is (S, -C) / 1024
    int C = icos(phi);

    // rim around the instrument, so the dark ground half still has an edge
    lcd_fill_circle(CX, CY, R_DISC + 2, 1);
    lcd_fill_circle(CX, CY, R_DISC + 1, 0);

    // sky: the whole disc, then ground spans on top of it
    lcd_fill_circle(CX, CY, R_DISC, SKY);

    int pend_x = 0, pend_w = 0, pend_y = 0, pend_h = 0;

    for (int dy = -R_DISC; dy <= R_DISC + 1; dy++) {
        int xs = 0, w = 0;

        if (dy <= R_DISC) {
            // chord of the disc at this row, padded by 1 px so that no sky
            // fringe survives at the rim (the surround is black anyway)
            int half = isqrt(R_DISC * R_DISC - dy * dy) + 1;
            int lo = -half, hi = half;

            // ground is where dx * S < dy * C (below the horizon line)
            if (S == 0) {
                if (dy * C <= 0) hi = lo - 1;                     // no ground
            } else if (S > 0) {
                int t = floor_div(dy * C - 1, S);
                if (t < hi) hi = t;
            } else {
                int t = floor_div(-dy * C, -S) + 1;
                if (t > lo) lo = t;
            }

            if (hi >= lo) {
                xs = CX + lo;
                w = hi - lo + 1;
            }
        }

        int y = CY + dy;
        if (w > 0 && pend_h > 0 && xs == pend_x && w == pend_w && y == pend_y + pend_h) {
            pend_h++;
            continue;
        }
        if (pend_h > 0) rect(pend_x, pend_y, pend_w, pend_h, GROUND);
        if (w > 0) {
            pend_x = xs; pend_w = w; pend_y = y; pend_h = 1;
        } else {
            pend_h = 0;
        }
    }

#if SHOW_LADDER
    // pitch ladder: alternating short / long bars, black on the sky and
    // white on the ground. Offsets are along "up" on the disc.
    static const int8_t off[3] = { 11, 21, 31 };
    static const int8_t len[3] = {  6, 11,  6 };
    for (int i = 0; i < 3; i++) {
        for (int side = -1; side <= 1; side += 2) {
            int o = side * off[i];
            int mx = CX + ((o * S + 512) >> 10);
            int my = CY - ((o * C + 512) >> 10);
            int tx = (len[i] * C + 512) >> 10;
            int ty = (len[i] * S + 512) >> 10;
            line(mx - tx, my - ty, mx + tx, my + ty, 1, side > 0 ? GROUND : SKY);
        }
    }
#endif

    // hour arrow at the top of the sky half; always on sky, so always black
    triangle(phi, (R_DISC + 1) * 16, 38 * 16, 6 * 16 + 8, 0);
}

// Fixed aircraft symbol: outlined so it reads on both sky and ground.
static void draw_aircraft(void) {
    // black outline pass
    rect(CX - 38, CY - 2, 26, 5, 0);   // left wing
    rect(CX + 13, CY - 2, 26, 5, 0);   // right wing
    rect(CX - 38, CY - 2, 5, 10, 0);   // left wing tip, turned down
    rect(CX + 34, CY - 2, 5, 10, 0);   // right wing tip, turned down
    rect(CX - 4,  CY - 4, 9, 9, 0);    // centre

    // white core pass
    rect(CX - 37, CY - 1, 24, 3, 1);
    rect(CX + 14, CY - 1, 24, 3, 1);
    rect(CX - 37, CY - 1, 3, 8, 1);
    rect(CX + 35, CY - 1, 3, 8, 1);
    rect(CX - 3,  CY - 3, 7, 7, 1);
    rect(CX - 1,  CY - 1, 3, 3, 0);    // centre dot
}

// Outlined minute hand with a short tail, readable over sky and ground.
static void draw_minute_hand(int deg) {
    ray(-8, R_MIN_HAND, deg, 5, 0);
    ray(-6, R_MIN_HAND - 2, deg, 3, 1);
}

// Full-width striped seconds hand: black body with white dashes.
static void draw_seconds_hand(int deg) {
    ray(-R_SEC_TAIL, R_SEC_HAND, deg, 3, 0);

    int k = 0;
    for (int r = -R_SEC_TAIL + 1; r < R_SEC_HAND - 1; r += 5, k++) {
        if ((k & 1) == 0) {
            int r1 = r + 4;
            if (r1 > R_SEC_HAND - 1) r1 = R_SEC_HAND - 1;
            ray(r, r1, deg, 1, 1);
        }
    }

    // centre cap
    rect(CX - 2, CY - 2, 5, 5, 0);
    rect(CX - 1, CY - 1, 3, 3, 1);
}

static void draw_digital(int hour, int minute, bool two) {
    int scale = 2;
    int tw = time_width(two, scale);
    int w = tw + 6;
    int h = 5 * scale + 6;
    int x = CX - w / 2;
    int y = CY + 18;

    rect(x, y, w, h, 1);
    rect(x + 1, y + 1, w - 2, h - 2, 0);
    draw_time(x + 3, y + 3, hour, minute, two, scale, 1);
}

static void render(int hour24, int minute, int second, bool is_24h) {
    draw_case();
    draw_chapter_ring();

    // The disc is the hour hand, creeping with the minutes
    draw_horizon((hour24 % 12) * 30 + minute / 2);

    int hour = hour24;
    if (!is_24h) {
        hour = hour24 % 12;
        if (hour == 0) hour = 12;
    }

    draw_aircraft();
    draw_minute_hand(minute * 6 + second / 10);

#if SHOW_SECONDS
    draw_seconds_hand(second * 6);
#endif

    // on top of the hands so the time is never obscured
#if SHOW_DIGITAL
    draw_digital(hour, minute, is_24h || hour >= 10);
#endif

    lcd_update();
}

int main(void) {
    struct rtc_time t;
    int h = 10, m = 9, s = 36;

    if (ext_rtc_get_time(&t)) {
        h = t.tm_hour;
        m = t.tm_min;
        s = t.tm_sec;
    }

    render(h, m, s, settings_time_is_24h());

    return 0;
}
