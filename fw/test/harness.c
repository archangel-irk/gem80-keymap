// Стенд для ядра matrix_rain: собирается обычным gcc на ПК с санитайзерами.
//   harness soak            — долгий прогон со случайным вводом, проверка инвариантов
//   harness trace SEED N    — детерминированный прогон, печать кадров (для сверки с JS-симулятором)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "matrix_rain.h"
#include "matrix_rain_side.h"

static uint32_t lcg = 1;
static uint32_t rnd(void) {
    lcg = lcg * 1664525u + 1013904223u;
    return lcg >> 8;
}

static void check(const mr_params_t *p, long tick) {
    for (int led = 0; led < MR_LEDS; led++) {
        if (mr_led_glow((uint8_t)led) < p->floor) {
            printf("FAIL tick %ld: led %d ниже фона\n", tick, led);
            exit(1);
        }
    }
    int heads = 0;
    for (int i = 0; i < MR_BAR_LEN; i++) heads += mr_bar_head((uint8_t)i);
    if (heads > 1) {
        printf("FAIL tick %ld: на полоске %d голов\n", tick, heads);
        exit(1);
    }
    // вне диапазона — безопасные значения
    if (mr_led_glow(200) != 0 || mr_led_head(255) || mr_bar_glow(9) != 0) {
        printf("FAIL tick %ld: выход за границы\n", tick);
        exit(1);
    }
}

static int soak(void) {
    // все крайние сочетания параметров + случайный ввод, включая мусорные индексы светодиодов
    const uint8_t edge[] = {0, 1, 64, 128, 254, 255};
    const int     ne     = (int)(sizeof(edge) / sizeof(edge[0]));
    long          total  = 0, lit = 0, maxact = 0;

    for (int a = 0; a < ne; a++)
        for (int b = 0; b < ne; b++)
            for (int c = 0; c < ne; c++) {
                mr_params_t p = {.speed = edge[a], .density = edge[b], .tail = edge[c], .react = edge[(a + b) % ne], .boost = edge[(b + c) % ne], .floor = edge[(a + c) % ne], .glitch = edge[(a + b + c) % ne]};
                mr_init(rnd() | 1);
                for (long t = 0; t < 4000; t++) {
                    uint32_t r = rnd();
                    if ((r & 7) == 0) mr_keypress((uint8_t)(rnd() & 0xFF), p.react); // любой байт, в т.ч. 88..255
                    if ((r & 0xFFF) == 5) mr_init(rnd());                             // переинициализация посреди работы, в т.ч. seed 0
                    mr_tick(&p);
                    check(&p, t);
                    for (int led = 0; led < MR_LEDS; led++) lit += mr_led_head((uint8_t)led);
                    if (mr_activity() > maxact) maxact = mr_activity();
                    total++;
                }
            }
    printf("soak OK: %ld тиков, голов засвечено %ld, макс. активность %ld\n", total, lit, maxact);
    return 0;
}

// Номинальные параметры: статистика поведения в простое и при наборе.
static void stats(const char *name, int keys_per_sec, const mr_params_t *p) {
    double     heads = 0, glitch = 0, bar = 0, act = 0;
    const long ticks = 50 * 120; // 2 минуты
    mr_init(12345);
    for (long t = 0; t < ticks; t++) {
        if (keys_per_sec && (t % (50 / keys_per_sec)) == 0) mr_keypress((uint8_t)(34 + rnd() % 30), p->react);
        mr_tick(p);
        for (int led = 0; led < MR_LEDS; led++) heads += mr_led_head((uint8_t)led);
        glitch += mr_glitching();
        for (int i = 0; i < MR_BAR_LEN; i++) bar += mr_bar_head((uint8_t)i);
        act += mr_activity();
    }
    printf("%-22s голов на кадр %.2f | активность %.0f | глитч-кадров/мин %.0f | полоска занята %.0f%%\n", name, heads / (double)ticks, act / (double)ticks, glitch / 2.0, 100.0 * bar / (double)ticks);
}

static int trace(uint32_t seed, long n) {
    const mr_params_t p = {.speed = 128, .density = 120, .tail = 236, .react = 20, .boost = 48, .floor = 0, .glitch = 64};
    mr_init(seed);
    lcg = seed;
    for (long t = 0; t < n; t++) {
        if (rnd() % 9 == 0) mr_keypress((uint8_t)(rnd() % 100), p.react);
        mr_tick(&p);
        // контрольная сумма кадра: все выходы ядра
        uint32_t h = 2166136261u;
        for (int led = 0; led < MR_LEDS; led++) {
            h = (h ^ mr_led_glow((uint8_t)led)) * 16777619u;
            h = (h ^ (uint32_t)mr_led_head((uint8_t)led)) * 16777619u;
        }
        for (int i = 0; i < MR_BAR_LEN; i++) {
            h = (h ^ mr_bar_glow((uint8_t)i)) * 16777619u;
            h = (h ^ (uint32_t)mr_bar_head((uint8_t)i)) * 16777619u;
        }
        h = (h ^ mr_activity()) * 16777619u;
        h = (h ^ (uint32_t)mr_glitching()) * 16777619u;
        printf("%08x\n", h);
    }
    return 0;
}

// ---- полоска и шильдик (matrix_rain_side.c) --------------------------------
static const char *shade(mr_rgb_t c) {
    static const char *ramp[] = {" ", ".", ":", "-", "=", "+", "*", "#", "%", "@"};
    int                v      = c.r > c.g ? c.r : c.g;
    if (c.b > v) v = c.b;
    return ramp[v * 9 / 255];
}

// Прогон всех режимов (включая несуществующие номера) с мусорными цветами и параметрами.
static int side_soak(void) {
    const mr_params_t p   = {.speed = 128, .density = 120, .tail = 236, .react = 20, .boost = 48, .floor = 0, .glitch = 64};
    long              lit = 0;
    for (int mode = 0; mode < 256; mode += (mode < 8 ? 1 : 31)) {
        mr_init((uint32_t)mode + 7u);
        mr_side_init((uint32_t)mode * 2654435761u);
        for (long t = 0; t < 30000; t++) {
            if (rnd() % 7 == 0) {
                mr_keypress((uint8_t)(rnd() % 100), p.react);
                mr_side_keypress();
            }
            mr_tick(&p);
            mr_side_tick((uint8_t)rnd());
            mr_rgb_t tail = {(uint8_t)rnd(), (uint8_t)rnd(), (uint8_t)rnd()};
            mr_rgb_t head = {(uint8_t)rnd(), (uint8_t)rnd(), (uint8_t)rnd()};
            mr_rgb_t bar[MR_BAR_LEN], logo[MR_LOGO_LEN];
            mr_side_bar((uint8_t)mode, tail, head, bar);
            mr_side_logo((uint8_t)mode, tail, head, logo);
            for (int i = 0; i < MR_BAR_LEN; i++) lit += bar[i].r + bar[i].g + bar[i].b;
            for (int i = 0; i < MR_LOGO_LEN; i++) lit += logo[i].r + logo[i].g + logo[i].b;
        }
    }
    printf("side soak OK (контрольная сумма яркости %ld)\n", lit);
    return 0;
}

// Как это выглядит: зелёный дождь, по строке раз в 0,1 с. keys — нажатий в секунду.
static int side_show(int bar_mode, int logo_mode, int keys, int frames) {
    const mr_params_t p    = {.speed = 128, .density = 120, .tail = 236, .react = 20, .boost = 48, .floor = 0, .glitch = 64};
    const mr_rgb_t    tail = {0, 255, 0}, head = {110, 255, 110};
    long              bmin = 255, bmax = 0, bsum = 0, n = 0;
    mr_init(4242);
    mr_side_init(4242);
    printf("полоска %d, шильдик %d, %d нажатий/с\n", bar_mode, logo_mode, keys);
    for (long t = 0; t < 50 * 60; t++) {
        if (keys && (t % (50 / keys)) == 0) {
            mr_keypress((uint8_t)(34 + rnd() % 30), p.react);
            mr_side_keypress();
        }
        mr_tick(&p);
        mr_side_tick(p.tail);
        mr_rgb_t bar[MR_BAR_LEN], logo[MR_LOGO_LEN];
        mr_side_bar((uint8_t)bar_mode, tail, head, bar);
        mr_side_logo((uint8_t)logo_mode, tail, head, logo);
        if (t >= 500) { // после разгона
            if (bar[2].g < bmin) bmin = bar[2].g;
            if (bar[2].g > bmax) bmax = bar[2].g;
            bsum += bar[2].g;
            n++;
        }
        if (t >= 500 && t % 5 == 0 && frames-- > 0) {
            printf("  [");
            for (int i = 0; i < MR_BAR_LEN; i++) printf("%s", shade(bar[i]));
            printf("]   [");
            for (int i = 0; i < MR_LOGO_LEN; i++) printf("%s", shade(logo[i]));
            printf("]  шильдик G: ");
            for (int i = 0; i < MR_LOGO_LEN; i++) printf("%3d ", logo[i].g);
            printf("\n");
        }
    }
    printf("  полоска (зелёный канал): мин %ld, средн %ld, макс %ld\n", bmin, bsum / n, bmax);
    {
        mr_rgb_t logo[MR_LOGO_LEN];
        mr_side_logo((uint8_t)logo_mode, tail, head, logo);
        printf("  в конце: активность %d, шильдик[0] RGB %d %d %d\n", mr_activity(), logo[0].r, logo[0].g, logo[0].b);
    }
    return 0;
}

// Трасса полоски и шильдика для сверки с JS-портом (docs/index.html: sideTrace). Сценарий тот же, что в trace.
static int side_trace(uint32_t seed, long n) {
    const mr_params_t p    = {.speed = 128, .density = 120, .tail = 236, .react = 20, .boost = 48, .floor = 0, .glitch = 64};
    const mr_rgb_t    tail = {0, 255, 0}, head = {110, 255, 110};
    mr_init(seed);
    mr_side_init(seed);
    lcg = seed;
    for (long t = 0; t < n; t++) {
        if (rnd() % 9 == 0) {
            mr_keypress((uint8_t)(rnd() % 100), p.react);
            mr_side_keypress();
        }
        mr_tick(&p);
        mr_side_tick(p.tail);
        uint32_t h = 2166136261u;
        mr_rgb_t bar[MR_BAR_LEN], logo[MR_LOGO_LEN];
        for (int mode = 0; mode < MR_BAR_MODES; mode++) {
            mr_side_bar((uint8_t)mode, tail, head, bar);
            for (int i = 0; i < MR_BAR_LEN; i++) {
                h = (h ^ bar[i].r) * 16777619u;
                h = (h ^ bar[i].g) * 16777619u;
                h = (h ^ bar[i].b) * 16777619u;
            }
        }
        for (int mode = 0; mode < MR_LOGO_MODES; mode++) {
            mr_side_logo((uint8_t)mode, tail, head, logo);
            for (int i = 0; i < MR_LOGO_LEN; i++) {
                h = (h ^ logo[i].r) * 16777619u;
                h = (h ^ logo[i].g) * 16777619u;
                h = (h ^ logo[i].b) * 16777619u;
            }
        }
        printf("%08x\n", h);
    }
    return 0;
}

// Один кадр после нескольких секунд набора: состояние всех светодиодов текстом — для отладки.
static int frame_dump(uint32_t seed, long ticks, int keys) {
    const mr_params_t p = {.speed = 128, .density = 120, .tail = 236, .react = 20, .boost = 48, .floor = 0, .glitch = 64};
    mr_init(seed);
    mr_side_init(seed);
    lcg = seed;
    for (long t = 0; t < ticks; t++) {
        if (keys && (t % (50 / keys)) == 0) {
            mr_keypress((uint8_t)(34 + rnd() % 30), p.react);
            mr_side_keypress();
        }
        mr_tick(&p);
        mr_side_tick(p.tail);
    }
    for (int led = 0; led < MR_LEDS; led++) printf("led %d %d %d\n", led, mr_led_glow((uint8_t)led), mr_led_head((uint8_t)led));
    const mr_rgb_t tail = {0, 255, 0}, head = {110, 255, 110};
    mr_rgb_t       bar[MR_BAR_LEN], logo[MR_LOGO_LEN];
    mr_side_bar(MR_BAR_DEFAULT, tail, head, bar);
    mr_side_logo(MR_LOGO_DEFAULT, tail, head, logo);
    for (int i = 0; i < MR_BAR_LEN; i++) printf("bar %d %d %d %d\n", i, bar[i].r, bar[i].g, bar[i].b);
    for (int i = 0; i < MR_LOGO_LEN; i++) printf("logo %d %d %d %d\n", i, logo[i].r, logo[i].g, logo[i].b);
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 4 && !strcmp(argv[1], "sidetrace")) return side_trace((uint32_t)strtoul(argv[2], NULL, 0), atol(argv[3]));
    if (argc >= 5 && !strcmp(argv[1], "frame")) return frame_dump((uint32_t)strtoul(argv[2], NULL, 0), atol(argv[3]), atoi(argv[4]));
    if (argc >= 2 && !strcmp(argv[1], "side")) return side_soak();
    if (argc >= 6 && !strcmp(argv[1], "show")) return side_show(atoi(argv[2]), atoi(argv[3]), atoi(argv[4]), atoi(argv[5]));
    if (argc >= 4 && !strcmp(argv[1], "trace")) return trace((uint32_t)strtoul(argv[2], NULL, 0), atol(argv[3]));
    if (argc >= 2 && !strcmp(argv[1], "stats")) {
        const mr_params_t p = {.speed = 128, .density = 120, .tail = 236, .react = 20, .boost = 48, .floor = 0, .glitch = 64};
        stats("простой", 0, &p);
        stats("набор 2 клавиши/с", 2, &p);
        stats("набор 5 клавиш/с", 5, &p);
        stats("набор 10 клавиш/с", 10, &p);
        return 0;
    }
    return soak();
}
