#include "mirror_target.h"
#include "mirror_bindings.h"
#include "stdint_target.h"

static int get_sin1000(int i) {
    static const int16_t sin_tbl[16] = {
        0, 105, 208, 309, 407, 500, 588, 669,
        743, 809, 866, 914, 951, 978, 995, 1000
    };
    i = i % 60;
    if (i < 0) i += 60;

    // Map quadrant
    if (i <= 15) return sin_tbl[i];
    if (i <= 30) return sin_tbl[30 - i];
    if (i <= 45) return -sin_tbl[i - 30];
    return -sin_tbl[60 - i];
}

void simple_itoa(int num, char* str) {
    int divisor = 1;
    int i = 0;

    while (num / divisor >= 10) {
        divisor *= 10;
    }

    while (divisor > 0) {
        str[i++] = '0' + (num / divisor);
        num %= divisor;
        divisor /= 10;
    }

    str[i] = '\0';
}

void face_analog(int h, int m, int s, bool show_seconds) {
    int cx = 64;
    int cy = 64;
    int radius = 63;
    const void *font = lcd_get_font_org_01();

    for (int i = 0; i < 60; i++) {
        // Get unit vectors scaled up by a factor of 1000
        int dir_x = get_sin1000(i);
        int dir_y = -get_sin1000(i + 15); // cos(x) is sin(x + 90)

        int abs_x = (dir_x < 0) ? -dir_x : dir_x;
        int abs_y = (dir_y < 0) ? -dir_y : dir_y;
        int max_dir = (abs_x > abs_y) ? abs_x : abs_y;

        // Project the circular coordinates onto square bounds
        int edge_x = (dir_x * radius) / max_dir;
        int edge_y = (dir_y * radius) / max_dir;

        int tick_len = (i % 5 == 0) ? 8 : 3;

        // Subtract standard euclidean length towards the center
        int inner_x = edge_x - (dir_x * tick_len) / 1000;
        int inner_y = edge_y - (dir_y * tick_len) / 1000;

        lcd_draw_fast_line(cx + inner_x, cy + inner_y,
                           cx + edge_x, cy + edge_y, 0);

        if (i % 5 == 0) {
            int hr_num = (i == 0) ? 12 : (i / 5);
            char hr_str[4];
            simple_itoa(hr_num, hr_str);

            int text_inset = 15;
            int text_center_x = edge_x - (dir_x * text_inset) / 1000;
            int text_center_y = edge_y - (dir_y * text_inset) / 1000;

            int bx, by, bw, bh;
            lcd_get_font_bounds_lc(hr_str, font, 0, 0, 1, &bx, &by, &bw, &bh);

            int text_x = cx + text_center_x - (bw / 2);
            int text_y = cy + text_center_y - (bh / 2);

            lcd_draw_font_lc(text_x, text_y, hr_str, font, 0, 1);
        }
    }

    int sec_angle = s * 6;
    int min_angle = m * 6;
    int hr_angle = (h % 12) * 30 + (m * 30) / 60;

    // Hour Hand: Base width of 5 pixels (w = -2 to 2), converging to 1 point at the tip (tx = 0)
    for (int16_t w = -2; w <= 2; w++) {
        int16_t bx = w;
        int16_t by = 0;
        int16_t tx = 0;
        int16_t ty = -35;

        lcd_rotate_point(&bx, &by, hr_angle);
        lcd_rotate_point(&tx, &ty, hr_angle);
        lcd_draw_fast_line(cx + bx, cy + by, cx + tx, cy + ty, 0);
    }

    // Minute Hand: Base width of 3 pixels (w = -1 to 1), converging to 1 point at the tip (tx = 0)
    for (int16_t w = -1; w <= 1; w++) {
        int16_t bx = w;
        int16_t by = 0;
        int16_t tx = 0;
        int16_t ty = -52;

        lcd_rotate_point(&bx, &by, min_angle);
        lcd_rotate_point(&tx, &ty, min_angle);
        lcd_draw_fast_line(cx + bx, cy + by, cx + tx, cy + ty, 0);
    }

    // Second Hand: Remains a single, sharp 1-pixel line
    if (show_seconds) {
        int16_t sx = 0, sy = -60;
        lcd_rotate_point(&sx, &sy, sec_angle);
        lcd_draw_fast_line(cx, cy, cx + sx, cy + sy, 0);
    }

    lcd_fill_circle(cx, cy, 4, 0);
    if (show_seconds) {
        lcd_fill_circle(cx, cy, 1, 1);
    }
}

int main(void) {
    struct rtc_time t;
    int h = 12, m = 0, s = 0;

    if (ext_rtc_get_time(&t)) {
        h = t.tm_hour;
        m = t.tm_min;
        s = t.tm_sec;
    }

    lcd_clear(1);
    face_analog(h, m, s, false);
    lcd_update();

    return 0;
}
