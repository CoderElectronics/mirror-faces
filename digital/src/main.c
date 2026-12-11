#include "mirror_target.h"
#include "mirror_bindings.h"
#include "stdint_target.h"

static void draw_digit(int x, int y, int digit, int color) {
    static const uint8_t digits[10][5] = {
        {7, 5, 5, 5, 7}, {3, 1, 1, 1, 1}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7},
        {5, 5, 7, 1, 1}, {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1},
        {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}
    };

    int size = 11;
    for (int row = 0; row < 5; row++) {
        for (int col = 0; col < 3; col++) {
            if (digits[digit][row] & (1 << (2 - col))) {
                lcd_fill_rect(x + col * size, y + row * size, size, size, color);
            }
        }
    }
}

void face_digital(int h, int m, int s, bool show_seconds, int mon, int mday) {
    lcd_fill_rect(0, 0, 128, 64, 1);
    lcd_fill_rect(0, 64, 128, 64, 0);

    int display_h = h % 12;
    if (display_h == 0) display_h = 12;

    int h_tens = display_h / 10;
    int h_ones = display_h % 10;
    int m_tens = m / 10;
    int m_ones = m % 10;

    if (h_tens > 0) {
        draw_digit(24, 5, h_tens, 0);
    }
    draw_digit(71, 5, h_ones, 0);
    draw_digit(24, 68, m_tens, 1);
    draw_digit(71, 68, m_ones, 1);

    if (h >= 12) {
        lcd_fill_rect(112, 10, 8, 8, 0);
    } else {
        lcd_draw_rect(112, 10, 8, 8, 0);
    }

    lcd_fill_rect(34, 58, 60, 13, 1);
    lcd_draw_rect(34, 58, 60, 13, 0);

    const void *font = lcd_get_font_org_01();

    static const char months[12][4] = {
        "JAN", "FEB", "MAR", "APR", "MAY", "JUN",
        "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"
    };
    if (mon < 0 || mon > 11) mon = 0;
    if (mday < 1 || mday > 31) mday = 1;

    char date_str[8];
    date_str[0] = months[mon][0];
    date_str[1] = months[mon][1];
    date_str[2] = months[mon][2];
    date_str[3] = ' ';
    int n = 4;
    if (mday >= 10) date_str[n++] = '0' + (mday / 10);
    date_str[n++] = '0' + (mday % 10);
    date_str[n] = '\0';

    int bx, by, bw, bh;
    lcd_get_font_bounds_lc(date_str, font, 0, 0, 1, &bx, &by, &bw, &bh);
    lcd_draw_font_lc(64 - bw / 2, 62, date_str, font, 0, 1);
}

int main(void) {
    struct rtc_time t;
    int h = 12, m = 0, s = 0, mon = 0, mday = 1;
    if (ext_rtc_get_time(&t)) {
        h = t.tm_hour;
        m = t.tm_min;
        s = t.tm_sec;
        mon = t.tm_mon;
        mday = t.tm_mday;
    }

    bool is_24h = settings_time_is_24h();
    if (!is_24h) {
        h = h % 12;
        if (h == 0) h = 12;
    }

    lcd_clear(1);
    face_digital(h, m, s, false, mon, mday);
    lcd_update();

    return 0;
}
