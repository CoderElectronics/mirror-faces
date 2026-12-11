/**
 * Slides face for mirror OS
 *
 * Inspired by Pebble's "Slides of Time". Four full-height digit wheels
 * (H H M M). The current time sits in an inverted band across the middle
 * row; the neighbouring digits on each wheel are shown above and below it.
 * On launch the wheels spin into place, staggered left to right.
 */

#include "mirror_target.h"
#include "mirror_bindings.h"
#include "stdint_target.h"

#define SCREEN_W     128
#define SCREEN_H     128

#define NUM_REELS    4
#define RING_SIZE    10          // digits 0-9, repeating

#define COL_W        (SCREEN_W / NUM_REELS)
#define CELL_H       36          // height of one digit cell / the middle band
#define BAND_TOP     ((SCREEN_H - CELL_H) / 2)
#define BAND_BOT     (BAND_TOP + CELL_H)

#define DIGIT_SCALE  5
#define DIGIT_W      (3 * DIGIT_SCALE)
#define DIGIT_H      (5 * DIGIT_SCALE)

// Keep the whole spin short (BASE_FRAMES + 3 * STAGGER frames). The host
// appears to cut apps off after roughly ten frames, which previously left the
// wheels stopped mid-spin and showing the wrong time.
#define FRAME_MS     20
#define BASE_FRAMES  6
#define STAGGER      1

// Fill a rect clipped vertically to [clip_top, clip_bot)
static void fill_rect_vclip(int x, int y, int w, int h, int color, int clip_top, int clip_bot) {
    int y0 = (y > clip_top) ? y : clip_top;
    int y1 = (y + h < clip_bot) ? (y + h) : clip_bot;
    if (y1 > y0) {
        lcd_fill_rect(x, y0, w, y1 - y0, color);
    }
}

static void draw_digit_clipped(int x, int y, int digit, int color, int clip_top, int clip_bot) {
    static const uint8_t digits[10][5] = {
        {7, 5, 5, 5, 7}, {3, 1, 1, 1, 1}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7},
        {5, 5, 7, 1, 1}, {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1},
        {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}
    };

    // skip glyphs entirely outside the clip region
    if (y + DIGIT_H <= clip_top || y >= clip_bot) return;

    for (int row = 0; row < 5; row++) {
        for (int col = 0; col < 3; col++) {
            if (digits[digit][row] & (1 << (2 - col))) {
                fill_rect_vclip(x + col * DIGIT_SCALE, y + row * DIGIT_SCALE,
                                DIGIT_SCALE, DIGIT_SCALE, color, clip_top, clip_bot);
            }
        }
    }
}

// Wheels whose 0 cell is drawn blank (leading hour digit in 12h mode)
static bool hide_zero[NUM_REELS];

// Draw a digit in black on white outside the band, white on black inside it.
static void draw_cell(int col, int x, int cell_y, int idx) {
    if (idx == 0 && hide_zero[col]) return;

    int dx = x + (COL_W - DIGIT_W) / 2;
    int dy = cell_y + (CELL_H - DIGIT_H) / 2;

    draw_digit_clipped(dx, dy, idx, 0, 0, BAND_TOP);
    draw_digit_clipped(dx, dy, idx, 1, BAND_TOP, BAND_BOT);
    draw_digit_clipped(dx, dy, idx, 0, BAND_BOT, SCREEN_H);
}

// pos is the wheel's scroll position in pixels along the ring of cells.
// When pos is a multiple of CELL_H, that cell sits centered in the band.
static void draw_wheel(int col, int pos) {
    int x = col * COL_W;
    int base = pos / CELL_H;
    int frac = pos % CELL_H;

    for (int j = -2; j <= 3; j++) {
        int idx = (base + j + RING_SIZE * 2) % RING_SIZE;
        draw_cell(col, x, BAND_TOP + j * CELL_H - frac, idx);
    }
}

static void render(const int *pos) {
    lcd_clear(1);
    lcd_fill_rect(0, BAND_TOP, SCREEN_W, CELL_H, 0);

    for (int i = 0; i < NUM_REELS; i++) {
        draw_wheel(i, pos[i]);
    }
    lcd_update();
}

static void face_slides(const int *target) {
    int start[NUM_REELS];
    int dist[NUM_REELS];
    int frames[NUM_REELS];
    int pos[NUM_REELS];
    int max_frames = 0;

    for (int i = 0; i < NUM_REELS; i++) {
        // spin in from 0, at least one full revolution
        start[i] = 0;
        dist[i] = (target[i] + RING_SIZE) * CELL_H;
        frames[i] = BASE_FRAMES + i * STAGGER;
        if (frames[i] > max_frames) max_frames = frames[i];
    }

    for (int f = 0; f <= max_frames; f++) {
        for (int i = 0; i < NUM_REELS; i++) {
            int t = (f < frames[i]) ? f : frames[i];
            int x = (t * 1000) / frames[i];
            int inv = 1000 - x;
            int ease = 1000 - ((inv * inv) / 1000) * inv / 1000; // cubic ease-out
            pos[i] = (start[i] + (dist[i] * ease) / 1000) % (RING_SIZE * CELL_H);
        }
        render(pos);
        if (f < max_frames) msleep(FRAME_MS);
    }

    // Make sure the exact final frame (wheels settled on the time) is what
    // stays on screen.
    for (int i = 0; i < NUM_REELS; i++) {
        pos[i] = (start[i] + dist[i]) % (RING_SIZE * CELL_H);
    }
    msleep(FRAME_MS);
    render(pos);
}

int main(void) {
    struct rtc_time t;
    int h = 12, m = 0;

    if (ext_rtc_get_time(&t)) {
        h = t.tm_hour;
        m = t.tm_min;
    }

    bool is_24h = settings_time_is_24h();
    if (!is_24h) {
        h = h % 12;
        if (h == 0) h = 12;
    }

    int target[NUM_REELS];
    hide_zero[0] = !is_24h;
    target[0] = h / 10;
    target[1] = h % 10;
    target[2] = m / 10;
    target[3] = m % 10;

    face_slides(target);

    return 0;
}
