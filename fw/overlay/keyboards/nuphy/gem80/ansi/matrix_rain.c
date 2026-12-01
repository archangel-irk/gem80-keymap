// SPDX-License-Identifier: GPL-2.0-or-later
// "Matrix rain" для NuPhy Gem80 — переносимое ядро эффекта. См. matrix_rain.h.
#include "matrix_rain.h"

#include <string.h>

#define X MR_NO_LED

// Физическая сетка 6x17 -> индекс светодиода. Колонки — по реальному положению клавиш,
// широкие клавиши (пробел, шифты, Enter) занимают несколько колонок.
static const uint8_t mr_cell_led[MR_ROWS][MR_COLS] = {
    //  0   1   2   3   4   5   6   7   8   9  10  11  12  13  14  15  16
    {   0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15, 16}, // Esc F1..F12 F13 | кот скрин замок
    {  33, 32, 31, 30, 29, 28, 27, 26, 25, 24, 23, 22, 21, 20, 19, 18, 17}, // ` 1..0 - = Bksp | Ins Home PgUp
    {  34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50}, // Tab Q..] \     | Del End PgDn
    {  63, 62, 61, 60, 59, 58, 57, 56, 55, 54, 53, 52, 51, 51,  X,  X,  X}, // Caps A..' Enter
    {  64, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 75,  X, 76,  X}, // LShift Z../ RShift | Up
    {  87, 86, 85, 84, 84, 84, 84, 84, 84, 84, 83, 82, 81, 80, 79, 78, 77}, // Ctrl Win Alt Space Alt Opt Fn Ctrl | < v >
};

#undef X

typedef struct {
    uint16_t pos;    // положение головы, 8.8 (старший байт — ряд)
    uint8_t  col;
    uint8_t  speed;  // 1/256 ряда за тик
    uint8_t  active;
} mr_drop_t;

static struct {
    uint8_t   glow[MR_ROWS][MR_COLS];
    uint8_t   head[MR_ROWS][MR_COLS];
    mr_drop_t drops[MR_MAX_DROPS];
    uint32_t  rng;
    uint8_t   activity;
    uint8_t   act_div;

    uint8_t   glitch_row, glitch_col, glitch_len;
    uint8_t   glitch_ticks;
    uint8_t   glitch_on;
    uint16_t  glitch_wait;

    uint8_t   bar_glow[MR_BAR_LEN];
    uint16_t  bar_pos;    // 8.8
    uint8_t   bar_active;
    uint8_t   bar_head;   // индекс сегмента с головой или MR_NO_LED

    uint8_t   led_glow[MR_LEDS];
    uint8_t   led_head[MR_LEDS];
} s;

static uint16_t mr_rand(void) {
    // xorshift32
    uint32_t x = s.rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    s.rng = x;
    return (uint16_t)(x >> 16);
}

void mr_init(uint32_t seed) {
    memset(&s, 0, sizeof(s));
    s.rng         = seed ? seed : 0x9E3779B9u;
    s.glitch_wait = 100;
    s.bar_head    = MR_NO_LED;
}

static void mr_light(uint8_t row, uint8_t col) {
    s.glow[row][col] = 255;
    s.head[row][col] = 1;
}

static void mr_spawn(uint8_t row, uint8_t col) {
    mr_light(row, col);
    for (uint8_t i = 0; i < MR_MAX_DROPS; i++) {
        if (!s.drops[i].active) {
            s.drops[i].active = 1;
            s.drops[i].col    = col;
            s.drops[i].pos    = (uint16_t)((uint16_t)row << 8);
            s.drops[i].speed  = (uint8_t)(20 + mr_rand() % 15);
            break;
        }
    }
    if (row == 0 && !s.bar_active) {
        s.bar_active = 1;
        s.bar_pos    = 0;
    }
}

void mr_keypress(uint8_t led, uint8_t react) {
    uint8_t rows[8], cols[8], n = 0;

    uint16_t a = (uint16_t)(s.activity + react);
    s.activity = (uint8_t)(a > 255 ? 255 : a);

    if (led >= MR_LEDS) return;
    for (uint8_t r = 0; r < MR_ROWS; r++) {
        for (uint8_t c = 0; c < MR_COLS; c++) {
            if (mr_cell_led[r][c] == led && n < 8) {
                rows[n] = r;
                cols[n] = c;
                n++;
            }
        }
    }
    if (!n) return;

    // широкая клавиша: капля стартует из случайной из её колонок
    uint8_t k = (uint8_t)(mr_rand() % n);
    mr_spawn(rows[k], cols[k]);
}

void mr_tick(const mr_params_t *p) {
    uint8_t r, c, i;

    // 1. активность затухает экспоненциально, раз в 100 мс
    if (++s.act_div >= 5) {
        uint8_t d = (uint8_t)(s.activity / 16 + 1);
        s.act_div  = 0;
        s.activity = (uint8_t)(s.activity > d ? s.activity - d : 0);
    }

    // 2. хвосты гаснут, головы прошлого тика сбрасываются
    for (r = 0; r < MR_ROWS; r++) {
        for (c = 0; c < MR_COLS; c++) {
            s.glow[r][c] = (uint8_t)(((uint16_t)s.glow[r][c] * p->tail) >> 8);
            s.head[r][c] = 0;
        }
    }

    // 3. капли падают; скорость растёт с настройкой и с активностью
    uint16_t sf1 = (uint16_t)(128 + p->speed);                                    // 128..383, номинал 256
    uint16_t sf2 = (uint16_t)(256 + (((uint16_t)s.activity * p->boost) >> 6));    // 256..509
    for (i = 0; i < MR_MAX_DROPS; i++) {
        mr_drop_t *d = &s.drops[i];
        if (!d->active) continue;
        uint16_t v = (uint16_t)(((uint16_t)d->speed * sf1) >> 8);
        v          = (uint16_t)(((uint32_t)v * sf2) >> 8);
        if (v > 255) v = 255; // не больше ряда за тик, чтобы не перепрыгивать клавиши
        d->pos = (uint16_t)(d->pos + v);
        r      = (uint8_t)(d->pos >> 8);
        if (r >= MR_ROWS) {
            d->active = 0;
        } else {
            mr_light(r, d->col);
        }
    }

    // 4. новые капли сверху; чем больше активность, тем гуще
    uint16_t thr = (uint16_t)(p->density + (((uint32_t)p->density * s.activity * p->boost) >> 11));
    for (c = 0; c < MR_COLS; c++) {
        if (mr_rand() < thr && !s.head[0][c]) {
            mr_spawn(0, c);
        }
    }

    // 5. глитчи: редкая мерцающая вспышка одной клавиши или куска ряда
    s.glitch_on = 0;
    if (p->glitch) {
        if (s.glitch_ticks) {
            s.glitch_ticks--;
            s.glitch_on = (uint8_t)(mr_rand() & 1);
            if (s.glitch_on) {
                for (i = 0; i < s.glitch_len; i++) {
                    c = (uint8_t)(s.glitch_col + i);
                    if (c < MR_COLS) s.glow[s.glitch_row][c] = 200;
                }
            }
        } else if (s.glitch_wait) {
            s.glitch_wait--;
        } else {
            // до четырёх попыток попасть в клетку, где есть светодиод
            for (i = 0; i < 4; i++) {
                s.glitch_row = (uint8_t)(mr_rand() % MR_ROWS);
                s.glitch_col = (uint8_t)(mr_rand() % MR_COLS);
                if (mr_cell_led[s.glitch_row][s.glitch_col] < MR_LEDS) break;
            }
            s.glitch_len   = (uint8_t)((mr_rand() & 3) == 0 ? 3 : 1);
            s.glitch_ticks = (uint8_t)(5 + mr_rand() % 8);
            // пауза 3..9 с при номинале, при активном наборе — до трёх раз чаще
            uint32_t w = (uint32_t)(150 + mr_rand() % 300);
            w          = w * 64 / p->glitch;
            w          = w * (uint32_t)(384 - s.activity) / 384;
            s.glitch_wait = (uint16_t)(w > 60000 ? 60000 : w);
        }
    }

    // 6. полоска над Esc: огонёк пробегает слева направо при рождении капли
    s.bar_head = MR_NO_LED;
    for (i = 0; i < MR_BAR_LEN; i++) {
        s.bar_glow[i] = (uint8_t)(((uint16_t)s.bar_glow[i] * 215) >> 8);
    }
    if (s.bar_active) {
        uint16_t bv = (uint16_t)((60u * sf2) >> 8);
        if (bv > 255) bv = 255;
        s.bar_pos = (uint16_t)(s.bar_pos + bv);
        i         = (uint8_t)(s.bar_pos >> 8);
        if (i >= MR_BAR_LEN) {
            s.bar_active = 0;
        } else {
            s.bar_glow[i] = 255;
            s.bar_head    = i;
        }
    }

    // 7. сетка -> светодиоды (широкая клавиша берёт максимум по своим колонкам)
    memset(s.led_glow, 0, sizeof(s.led_glow));
    memset(s.led_head, 0, sizeof(s.led_head));
    for (r = 0; r < MR_ROWS; r++) {
        for (c = 0; c < MR_COLS; c++) {
            uint8_t led = mr_cell_led[r][c];
            if (led >= MR_LEDS) continue;
            if (s.glow[r][c] > s.led_glow[led]) s.led_glow[led] = s.glow[r][c];
            if (s.head[r][c]) s.led_head[led] = 1;
        }
    }
    if (s.glitch_on) {
        for (i = 0; i < s.glitch_len; i++) {
            c = (uint8_t)(s.glitch_col + i);
            if (c < MR_COLS) {
                uint8_t led = mr_cell_led[s.glitch_row][c];
                if (led < MR_LEDS) s.led_head[led] = 1;
            }
        }
    }
    for (i = 0; i < MR_LEDS; i++) {
        if (s.led_glow[i] < p->floor) s.led_glow[i] = p->floor;
    }
}

uint8_t mr_led_glow(uint8_t led) {
    return led < MR_LEDS ? s.led_glow[led] : 0;
}

bool mr_led_head(uint8_t led) {
    return led < MR_LEDS && s.led_head[led];
}

uint8_t mr_bar_glow(uint8_t i) {
    return i < MR_BAR_LEN ? s.bar_glow[i] : 0;
}

bool mr_bar_head(uint8_t i) {
    return i == s.bar_head;
}

uint8_t mr_activity(void) {
    return s.activity;
}

bool mr_glitching(void) {
    return s.glitch_on;
}
