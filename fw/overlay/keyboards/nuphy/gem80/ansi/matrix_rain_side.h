// SPDX-License-Identifier: GPL-2.0-or-later
// "Matrix rain": полоска над Esc и шильдик. Переносимый код без зависимостей от QMK —
// тот же файл собирается в прошивку и в тесты на ПК. Работает поверх ядра matrix_rain.c.
#pragma once

#include "matrix_rain.h"

#define MR_LOGO_LEN 7 // светодиодов в шильдике

typedef struct {
    uint8_t r, g, b;
} mr_rgb_t;

// Режимы полоски над Esc. Диоды под одним рассеивателем сливаются в один цвет,
// поэтому все режимы, кроме первого, красят полоску целиком и играют яркостью во времени.
enum {
    MR_BAR_RUNNER = 0, // бегущий огонёк по пяти диодам (первая версия)
    MR_BAR_SOURCE,     // "источник": вспыхивает, когда капля падает на Esc, и гаснет как хвост
    MR_BAR_PULSE,      // "пульс": яркость = темп набора, вспышка на каждое нажатие, в простое дышит
    MR_BAR_SIGNAL,     // "сигнал": мерцает как индикатор передачи данных, чаще при наборе
    MR_BAR_MODES
};

// Режимы шильдика.
enum {
    MR_LOGO_SOLID = 0, // один цвет, ярче при наборе (первая версия)
    MR_LOGO_GRADIENT,  // неподвижный градиент слева направо: от тёмного цвета дождя к цвету голов
    MR_LOGO_FLOW,      // тот же градиент, но бегущий волной; при наборе быстрее
    MR_LOGO_METER,     // шкала: заполняется слева направо по темпу набора
    MR_LOGO_HEAT,      // "накал": тёмный цвет дождя, от набора белеет, на самом быстром наборе краснеет
    MR_LOGO_HEAT_DARK, // тот же накал, но в простое шильдик погашен
    MR_LOGO_MODES
};

#define MR_BAR_DEFAULT MR_BAR_PULSE
#define MR_LOGO_DEFAULT MR_LOGO_HEAT

void mr_side_init(uint32_t seed);
void mr_side_keypress(void);
// Один шаг (MR_TICK_MS); вызывать сразу после mr_tick(). tail — тот же параметр, что у дождя.
void mr_side_tick(uint8_t tail);

// Цвета на выходе — в полной шкале 0..255; общую яркость подсветки накладывает вызывающий.
// tail/head — цвет дождя и цвет голов при полной яркости. Неизвестный режим = режим по умолчанию.
void mr_side_bar(uint8_t mode, mr_rgb_t tail, mr_rgb_t head, mr_rgb_t out[MR_BAR_LEN]);
void mr_side_logo(uint8_t mode, mr_rgb_t tail, mr_rgb_t head, mr_rgb_t out[MR_LOGO_LEN]);
