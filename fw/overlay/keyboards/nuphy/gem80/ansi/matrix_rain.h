// SPDX-License-Identifier: GPL-2.0-or-later
// "Matrix rain" для NuPhy Gem80 — переносимое ядро эффекта (без зависимостей от QMK).
// Один и тот же файл собирается в прошивку и в тестовый стенд на ПК.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define MR_ROWS 6
#define MR_COLS 17
#define MR_LEDS 88       // светодиоды под клавишами (индексы 0..87)
#define MR_NO_LED 255
#define MR_MAX_DROPS 24
#define MR_BAR_LEN 5     // полоска над Esc
#define MR_TICK_MS 20    // шаг симуляции

typedef struct {
    uint8_t speed;   // скорость падения, 128 = номинал (берётся из настройки "Effect Speed")
    uint8_t density; // густота дождя в простое (порог рождения капли на колонку за тик, из 65536)
    uint8_t tail;    // длина хвоста: множитель затухания за тик, x/256
    uint8_t react;   // сколько "активности" даёт одно нажатие
    uint8_t boost;   // насколько активность ускоряет и сгущает дождь
    uint8_t floor;   // фоновое свечение клавиш (0 = чёрный фон)
    uint8_t glitch;  // частота глитчей, 64 = номинал, 0 = выключены
} mr_params_t;

void mr_init(uint32_t seed);
void mr_keypress(uint8_t led, uint8_t react); // нажата клавиша со светодиодом led; react — прибавка активности
void mr_tick(const mr_params_t *p);   // продвинуть симуляцию на один тик

uint8_t mr_led_glow(uint8_t led);     // яркость хвоста 0..255
bool    mr_led_head(uint8_t led);     // на клавише сейчас "голова" капли или глитч
uint8_t mr_bar_glow(uint8_t i);       // полоска: яркость сегмента 0..255
bool    mr_bar_head(uint8_t i);       // полоска: голова бегущего огня
uint8_t mr_activity(void);            // 0..255, растёт от набора текста
bool    mr_glitching(void);           // прямо сейчас идёт вспышка глитча

// Кривая яркости: хвост гаснет квадратично — выглядит естественнее линейного.
static inline uint8_t mr_gamma(uint8_t g) {
    return (uint8_t)(((uint16_t)g * g + g) >> 8);
}
