// SPDX-License-Identifier: GPL-2.0-or-later
// "Matrix rain": полоска над Esc и шильдик. См. matrix_rain_side.h.
#include "matrix_rain_side.h"

#include <string.h>

#define BAR_RUNNER_FLOOR 110 // бегущий огонёк: полоска не гаснет полностью
#define BAR_SOURCE_FLOOR 90  // "источник": тление между каплями
#define BAR_SIGNAL_LOW 80    // "сигнал": яркость в паузах
#define LOGO_SOLID_IDLE 120  // один цвет: яркость шильдика в простое (до гамма-кривой)
#define LOGO_HEAT_DARK 110   // "накал": яркость тёмного цвета в простое (до гамма-кривой)

static struct {
    uint32_t rng;
    uint16_t flow;     // фаза волны шильдика, старший байт = положение гребня
    uint16_t breath;   // фаза "дыхания" полоски
    uint8_t  flash;    // вспышка от нажатия, затухает
    uint8_t  src_glow; // "источник": свечение после капли
    bool     src_head; // "источник": голова капли сейчас на Esc
    bool     sig_on;   // "сигнал": текущее состояние
    uint8_t  sig_left; // "сигнал": тиков до переключения
    uint8_t  meter;    // сглаженная активность для шкалы
} ss;

static uint32_t ss_rand(void) {
    uint32_t x = ss.rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    ss.rng = x;
    return x;
}

static uint8_t sc8(uint8_t c, uint8_t level) {
    return (uint8_t)(((uint16_t)c * ((uint16_t)level + 1u)) >> 8);
}

static uint8_t mix8(uint8_t a, uint8_t b, uint8_t m) {
    return (uint8_t)(((uint32_t)a * (255u - m) + (uint32_t)b * m + 127u) / 255u);
}

static mr_rgb_t rgb_scale(mr_rgb_t c, uint8_t level) {
    mr_rgb_t o = {sc8(c.r, level), sc8(c.g, level), sc8(c.b, level)};
    return o;
}

// m = 0 -> a, m = 255 -> b
static mr_rgb_t rgb_mix(mr_rgb_t a, mr_rgb_t b, uint8_t m) {
    mr_rgb_t o = {mix8(a.r, b.r, m), mix8(a.g, b.g, m), mix8(a.b, b.b, m)};
    return o;
}

// треугольная волна 0..254..0 с периодом 256
static uint8_t tri8(uint8_t x) {
    return (uint8_t)((x < 128 ? x : (uint8_t)(255u - x)) << 1);
}

void mr_side_init(uint32_t seed) {
    memset(&ss, 0, sizeof(ss));
    ss.rng      = seed ? seed : 1;
    ss.sig_left = 1;
}

void mr_side_keypress(void) {
    ss.flash = 255;
}

void mr_side_tick(uint8_t tail) {
    uint8_t act = mr_activity();

    // волна шильдика: полный проход за ~3 с в простое и ~1 с при быстром наборе
    ss.flow = (uint16_t)(ss.flow + 440u + (((uint16_t)act * 7u) >> 1));
    // дыхание полоски: период 4 с
    ss.breath = (uint16_t)(ss.breath + 328u);
    // вспышка от нажатия гаснет примерно за 0,2 с
    ss.flash = (uint8_t)(((uint16_t)ss.flash * 200u) >> 8);

    // "источник": полоска — как клетка над Esc
    ss.src_head = mr_led_head(0);
    if (ss.src_head) {
        ss.src_glow = 255;
    } else {
        ss.src_glow = (uint8_t)(((uint16_t)ss.src_glow * tail) >> 8);
    }

    // "сигнал": короткие вспышки, паузы тем короче, чем активнее набор
    if (ss.sig_left) ss.sig_left--;
    if (ss.sig_left == 0) {
        ss.sig_on = !ss.sig_on;
        if (ss.sig_on) {
            ss.sig_left = (uint8_t)(1u + ss_rand() % 3u);
        } else {
            ss.sig_left = (uint8_t)(1u + ss_rand() % (2u + ((255u - act) >> 3)));
        }
    }

    // шкала: сглаженная активность
    if (act > ss.meter) {
        ss.meter = (uint8_t)(ss.meter + (act - ss.meter + 3) / 4);
    } else if (act < ss.meter) {
        ss.meter = (uint8_t)(ss.meter - (ss.meter - act + 3) / 4);
    }
}

void mr_side_bar(uint8_t mode, mr_rgb_t tail, mr_rgb_t head, mr_rgb_t out[MR_BAR_LEN]) {
    mr_rgb_t c;
    uint8_t  g;

    if (mode >= MR_BAR_MODES) mode = MR_BAR_DEFAULT;

    switch (mode) {
        case MR_BAR_RUNNER:
            for (uint8_t i = 0; i < MR_BAR_LEN; i++) {
                if (mr_bar_head(i)) {
                    out[i] = head;
                    continue;
                }
                g = mr_bar_glow(i);
                if (g < BAR_RUNNER_FLOOR) g = BAR_RUNNER_FLOOR;
                // хвост вдвое тусклее головы, чтобы огонёк читался
                out[i] = rgb_scale(tail, (uint8_t)(mr_gamma(g) >> 1));
            }
            return;

        case MR_BAR_SOURCE:
            if (ss.src_head) {
                c = head;
            } else {
                g = ss.src_glow < BAR_SOURCE_FLOOR ? BAR_SOURCE_FLOOR : ss.src_glow;
                c = rgb_scale(tail, mr_gamma(g));
            }
            break;

        case MR_BAR_SIGNAL:
            if (ss.sig_on) {
                c = rgb_mix(tail, head, 96);
            } else {
                c = rgb_scale(tail, mr_gamma(BAR_SIGNAL_LOW));
            }
            break;

        case MR_BAR_PULSE:
        default: {
            // в простое дышит между 120 и 170 (примерно яркость штатного режима), набор поднимает до полной
            uint8_t idle = (uint8_t)(120u + (((uint16_t)tri8((uint8_t)(ss.breath >> 8)) * 50u) >> 8));
            g            = (uint8_t)(idle + (((uint16_t)mr_activity() * (255u - idle)) >> 8));
            if (g < ss.flash) g = ss.flash;
            c = rgb_scale(rgb_mix(tail, head, ss.flash), mr_gamma(g));
            break;
        }
    }

    for (uint8_t i = 0; i < MR_BAR_LEN; i++) {
        out[i] = c;
    }
}

// Цвет точки градиента: w = 0 — тёмный цвет дождя, w = 255 — яркий цвет голов. Набор подсвечивает всё.
static mr_rgb_t logo_colour(uint8_t w, mr_rgb_t tail, mr_rgb_t head) {
    uint8_t b = (uint8_t)(50u + (((uint16_t)w * 205u) >> 8));                 // 50..254
    b         = (uint8_t)(b + (((uint16_t)(255u - b) * mr_activity()) >> 9)); // + до половины запаса
    uint8_t m = (uint8_t)(((uint16_t)w * w) >> 8);
    return rgb_scale(rgb_mix(tail, head, m), mr_gamma(b));
}

// 0 при a <= lo, 255 при a >= hi, между ними линейно
static uint8_t seg8(uint8_t a, uint8_t lo, uint8_t hi) {
    if (a <= lo) return 0;
    if (a >= hi) return 255;
    return (uint8_t)(((uint16_t)(a - lo) * 255u) / (uint16_t)(hi - lo));
}

// "Накал": цвет шильдика по темпу набора a (сглаженная активность).
// Пороги при настройках по умолчанию: ~4 нажатия/с — яркий цвет дождя, ~6 — белый, от ~8 — красный.
static mr_rgb_t logo_heat(uint8_t a, bool from_dark, mr_rgb_t tail) {
    const mr_rgb_t white = {255, 255, 255};
    const mr_rgb_t red   = {255, 0, 0};
    uint8_t        g     = (uint8_t)(LOGO_HEAT_DARK + (((uint16_t)seg8(a, 16, 120) * (255u - LOGO_HEAT_DARK)) >> 8));
    mr_rgb_t       c     = rgb_scale(tail, mr_gamma(g)); // тёмный -> яркий цвет дождя
    c                    = rgb_mix(c, white, seg8(a, 110, 195));
    c                    = rgb_mix(c, red, seg8(a, 205, 240));
    if (from_dark) c = rgb_scale(c, seg8(a, 0, 24)); // из темноты: разгорается с первых нажатий
    return c;
}

// Глитчи дождя шильдик не трогают: на нём они выглядят как подёргивание.
void mr_side_logo(uint8_t mode, mr_rgb_t tail, mr_rgb_t head, mr_rgb_t out[MR_LOGO_LEN]) {
    if (mode >= MR_LOGO_MODES) mode = MR_LOGO_DEFAULT;

    if (mode == MR_LOGO_SOLID || mode == MR_LOGO_HEAT || mode == MR_LOGO_HEAT_DARK) {
        mr_rgb_t c;
        if (mode == MR_LOGO_SOLID) {
            uint8_t g = (uint8_t)(LOGO_SOLID_IDLE + (((uint16_t)mr_activity() * (255u - LOGO_SOLID_IDLE)) >> 8));
            c         = rgb_scale(tail, mr_gamma(g));
        } else {
            c = logo_heat(ss.meter, mode == MR_LOGO_HEAT_DARK, tail);
        }
        for (uint8_t i = 0; i < MR_LOGO_LEN; i++) {
            out[i] = c;
        }
        return;
    }

    uint16_t fill = (uint16_t)((uint16_t)ss.meter * MR_LOGO_LEN); // шкала: 0..1785
    for (uint8_t i = 0; i < MR_LOGO_LEN; i++) {
        uint8_t w;
        switch (mode) {
            case MR_LOGO_GRADIENT:
                w = (uint8_t)(((uint16_t)i * 255u) / (MR_LOGO_LEN - 1));
                break;
            case MR_LOGO_METER: {
                uint16_t from = (uint16_t)((uint16_t)i * 255u);
                if (fill <= from) {
                    w = 0;
                } else {
                    uint16_t over = (uint16_t)(fill - from);
                    w             = over > 255u ? 255 : (uint8_t)over;
                }
                if (i == 0 && w < 70) w = 70; // первый диод тлеет всегда
                break;
            }
            case MR_LOGO_FLOW:
            default:
                // гребень волны бежит слева направо; на шильдике умещается одна волна
                w = tri8((uint8_t)((uint16_t)i * 36u - (ss.flow >> 8)));
                break;
        }
        out[i] = logo_colour(w, tail, head);
    }
}
