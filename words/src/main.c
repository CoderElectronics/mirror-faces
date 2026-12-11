/**
 * Words face for mirror OS
 *
 * Tells the time as up to four stacked words, black on white, left-justified
 * and vertically centered:
 *
 *      IT'S          IT'S          IT'S
 *      FIVE          TWELVE        NINE
 *      THIRTY        O'CLOCK       OH
 *      FOUR                        FIVE
 *     (5:34)        (12:00)       (9:05)
 *
 * Line 1 is always "IT'S", line 2 is the hour (12h words), and the remaining
 * lines spell out the minutes.
 */

#include "mirror_target.h"
#include "mirror_bindings.h"
#include "stdint_target.h"

#define SCREEN_W     128
#define SCREEN_H     128

#define COLOR_BG     1           // white
#define COLOR_FG     0           // black

#define MAX_LINES    4
#define MARGIN_L     6           // left edge padding
#define MARGIN_R     2           // minimum right edge padding
#define MAX_SCALE    4

// 3x5 glyphs, scaled up. One pixel of spacing between letters and two between
// lines (both multiplied by the scale).
#define GLYPH_W      3
#define GLYPH_H      5
#define ADVANCE      (GLYPH_W + 1)
#define LINE_PITCH   (GLYPH_H + 2)

typedef struct {
    char c;
    uint8_t rows[GLYPH_H];       // bit 2 = leftmost column
} glyph_t;

// Only the letters needed to spell the words below.
static const glyph_t font[] = {
    {'C',  {7, 4, 4, 4, 7}},
    {'E',  {7, 4, 6, 4, 7}},
    {'F',  {7, 4, 6, 4, 4}},
    {'G',  {7, 4, 5, 5, 7}},
    {'H',  {5, 5, 7, 5, 5}},
    {'I',  {7, 2, 2, 2, 7}},
    {'K',  {5, 5, 6, 5, 5}},
    {'L',  {4, 4, 4, 4, 7}},
    {'N',  {5, 7, 7, 5, 5}},
    {'O',  {7, 5, 5, 5, 7}},
    {'R',  {6, 5, 6, 5, 5}},
    {'S',  {7, 4, 7, 1, 7}},
    {'T',  {7, 2, 2, 2, 2}},
    {'U',  {5, 5, 5, 5, 7}},
    {'V',  {5, 5, 5, 5, 2}},
    {'W',  {5, 5, 5, 7, 5}},
    {'X',  {5, 5, 2, 5, 5}},
    {'Y',  {5, 5, 2, 2, 2}},
    {'\'', {2, 2, 0, 0, 0}},
};

#define FONT_LEN     ((int)(sizeof(font) / sizeof(font[0])))

static const char *const ones[10] = {
    "", "ONE", "TWO", "THREE", "FOUR", "FIVE", "SIX", "SEVEN", "EIGHT", "NINE"
};

static const char *const teens[10] = {
    "TEN", "ELEVEN", "TWELVE", "THIRTEEN", "FOURTEEN",
    "FIFTEEN", "SIXTEEN", "SEVENTEEN", "EIGHTEEN", "NINETEEN"
};

static const char *const tens[6] = {
    "", "", "TWENTY", "THIRTY", "FORTY", "FIFTY"
};

static int str_len(const char *s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

static int text_width(const char *s, int scale) {
    int n = str_len(s);
    return n ? (n * ADVANCE - 1) * scale : 0;
}

static void draw_glyph(int x, int y, char c, int scale) {
    for (int i = 0; i < FONT_LEN; i++) {
        if (font[i].c != c) continue;

        for (int row = 0; row < GLYPH_H; row++) {
            for (int col = 0; col < GLYPH_W; col++) {
                if (font[i].rows[row] & (1 << (GLYPH_W - 1 - col))) {
                    lcd_fill_rect(x + col * scale, y + row * scale,
                                  scale, scale, COLOR_FG);
                }
            }
        }
        return;
    }
}

static void draw_text(int x, int y, const char *s, int scale) {
    for (int i = 0; s[i]; i++) {
        draw_glyph(x + i * ADVANCE * scale, y, s[i], scale);
    }
}

static void render(const char *const *lines, int count) {
    // Largest scale at which the widest line fits on screen and the whole
    // block fits vertically. A single scale is used so all lines match.
    int widest = 0;
    for (int i = 0; i < count; i++) {
        int w = text_width(lines[i], 1);
        if (w > widest) widest = w;
    }

    int scale = MAX_SCALE;
    while (scale > 1 &&
           (widest * scale > SCREEN_W - MARGIN_L - MARGIN_R ||
            (count * LINE_PITCH - (LINE_PITCH - GLYPH_H)) * scale > SCREEN_H)) {
        scale--;
    }

    int block_h = (count * LINE_PITCH - (LINE_PITCH - GLYPH_H)) * scale;
    int y = (SCREEN_H - block_h) / 2;

    lcd_clear(COLOR_BG);
    for (int i = 0; i < count; i++) {
        draw_text(MARGIN_L, y + i * LINE_PITCH * scale, lines[i], scale);
    }
    lcd_update();
}

int main(void) {
    struct rtc_time t;
    int h = 12, m = 0;

    if (ext_rtc_get_time(&t)) {
        h = t.tm_hour;
        m = t.tm_min;
    }

    // Words are always 12-hour ("THIRTEEN" etc. would be too wide to be
    // readable), regardless of the 24h system setting.
    h = h % 12;
    if (h == 0) h = 12;

    const char *lines[MAX_LINES];
    int count = 0;

    lines[count++] = "IT'S";
    lines[count++] = (h == 10) ? teens[0] : (h == 11) ? teens[1] :
                     (h == 12) ? teens[2] : ones[h];

    if (m == 0) {
        lines[count++] = "O'CLOCK";
    } else if (m < 10) {
        lines[count++] = "OH";
        lines[count++] = ones[m];
    } else if (m < 20) {
        lines[count++] = teens[m - 10];
    } else {
        lines[count++] = tens[m / 10];
        if (m % 10) lines[count++] = ones[m % 10];
    }

    render(lines, count);

    return 0;
}
