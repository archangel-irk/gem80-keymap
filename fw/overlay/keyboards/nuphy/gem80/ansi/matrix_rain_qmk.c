// SPDX-License-Identifier: GPL-2.0-or-later
// "Matrix rain" для NuPhy Gem80 — привязка ядра (matrix_rain.c) к QMK:
// отрисовка клавиш, полоски над Esc и шильдика, реакция на нажатия и Caps Lock.
#include "ansi.h"
#include "matrix_rain.h"
#include "matrix_rain_side.h"
#ifdef VIA_ENABLE
#    include "eeprom.h"
#    include "via.h"
#endif

// ---- Параметры эффекта по умолчанию (подобраны в симуляторе) --------------
// Все они меняются на лету по VIA (канал 0) и хранятся в памяти клавиатуры, см. ниже.
#ifndef MR_DENSITY
#    define MR_DENSITY 120    // густота дождя в простое
#endif
#ifndef MR_TAIL
#    define MR_TAIL 236       // длина хвоста (затухание за тик, x/256)
#endif
#ifndef MR_REACT
#    define MR_REACT 20       // прибавка активности за нажатие
#endif
#ifndef MR_BOOST
#    define MR_BOOST 48       // насколько набор ускоряет и сгущает дождь
#endif
#ifndef MR_FLOOR
#    define MR_FLOOR 0        // фоновое свечение клавиш
#endif
#ifndef MR_GLITCH
#    define MR_GLITCH 64      // частота глитчей, 0 = выключены
#endif
#ifndef MR_HEAD_WHITE
#    define MR_HEAD_WHITE 110 // "белизна" головы капли: 0 = цвет дождя, 255 = чисто белая
#endif
#define MR_CAPS_HUE 0         // Caps Lock: весь дождь красный ("красная таблетка")
#define MR_CAPS_LED 63        // светодиод под Caps Lock
#define MR_LOGO_FIRST 5       // шильдик — светодиоды 5..11 боковой цепочки (MR_LOGO_LEN штук)

_Static_assert(MR_LEDS <= RGB_MATRIX_LED_COUNT, "matrix_rain: LED count mismatch");
_Static_assert(MR_CAPS_LED < MR_LEDS, "matrix_rain: bad caps LED");

extern DEV_INFO_STRUCT dev_info;
extern uint8_t         side_light;
extern uint8_t         logo_light;
extern const uint8_t   side_light_table[6];
void                   side_rgb_set_color(int index, uint8_t red, uint8_t green, uint8_t blue);

// Настройки эффекта. Порядок полей = номера значений VIA (1..9); поле 0 — признак "записано".
// Магию менять при каждом изменении состава полей, чтобы старая запись не читалась как новая.
#define MR_CFG_MAGIC 0xA8
typedef struct {
    uint8_t magic;
    uint8_t density;    // 1
    uint8_t boost;      // 2
    uint8_t tail;       // 3
    uint8_t head_white; // 4
    uint8_t floor;      // 5
    uint8_t glitch;     // 6
    uint8_t react;      // 7
    uint8_t bar;        // 8  режим полоски над Esc (MR_BAR_*)
    uint8_t logo;       // 9  режим шильдика (MR_LOGO_*)
} mr_cfg_t;

static mr_cfg_t mr_cfg = {
    .magic      = MR_CFG_MAGIC,
    .density    = MR_DENSITY,
    .boost      = MR_BOOST,
    .tail       = MR_TAIL,
    .head_white = MR_HEAD_WHITE,
    .floor      = MR_FLOOR,
    .glitch     = MR_GLITCH,
    .react      = MR_REACT,
    .bar        = MR_BAR_DEFAULT,
    .logo       = MR_LOGO_DEFAULT,
};

#ifdef VIA_ENABLE
_Static_assert(sizeof(mr_cfg_t) == VIA_EEPROM_CUSTOM_CONFIG_SIZE, "matrix_rain: VIA_EEPROM_CUSTOM_CONFIG_SIZE must match mr_cfg_t");

// Загрузка сохранённых настроек при старте. Если в памяти не наши данные — остаются значения по умолчанию.
void via_init_kb(void) {
    mr_cfg_t saved;
    eeprom_read_block(&saved, (void *)VIA_EEPROM_CUSTOM_CONFIG_ADDR, sizeof(saved));
    if (saved.magic == MR_CFG_MAGIC) {
        mr_cfg = saved;
    }
}

static uint8_t *mr_cfg_field(uint8_t value_id) {
    switch (value_id) {
        case 1: return &mr_cfg.density;
        case 2: return &mr_cfg.boost;
        case 3: return &mr_cfg.tail;
        case 4: return &mr_cfg.head_white;
        case 5: return &mr_cfg.floor;
        case 6: return &mr_cfg.glitch;
        case 7: return &mr_cfg.react;
        case 8: return &mr_cfg.bar;
        case 9: return &mr_cfg.logo;
        default: return NULL;
    }
}

// Состояние сна — значение 10, только чтение (via.py sleep). Нужно, чтобы проверять сон без глаз на клавиатуре.
// Ответ: data[3] — биты: 0 сон по простою включён (Fn+]), 1 питание диодов снято, 2 спит до нажатия;
//        data[4..5] — время без нажатий в сотых долях секунды (счётчик замирает на 65535).
#define MR_VIA_SLEEP_STATE 10
extern bool     f_usb_sleep;
extern bool     f_wakeup_prepare;
extern uint16_t no_act_time;

// VIA: канал 0 (id_custom_channel). data = [команда, канал, номер значения, значение].
// Любое значение 0..255 допустимо — ядро проверено на крайних сочетаниях,
// неизвестный номер режима полоски или шильдика рисуется как режим по умолчанию.
void via_custom_value_command_kb(uint8_t *data, uint8_t length) {
    if (length >= 6 && data[0] == id_custom_get_value && data[1] == id_custom_channel && data[2] == MR_VIA_SLEEP_STATE) {
        data[3] = (uint8_t)((f_dev_sleep_enable ? 1 : 0) | ((f_usb_sleep || f_wakeup_prepare) ? 2 : 0) | (f_wakeup_prepare ? 4 : 0));
        data[4] = (uint8_t)(no_act_time >> 8);
        data[5] = (uint8_t)(no_act_time & 0xFF);
        return;
    }
    if (length >= 4 && data[1] == id_custom_channel) {
        uint8_t *field = mr_cfg_field(data[2]);
        switch (data[0]) {
            case id_custom_set_value:
                if (field) {
                    *field = data[3];
                    return;
                }
                break;
            case id_custom_get_value:
                if (field) {
                    data[3] = *field;
                    return;
                }
                break;
            case id_custom_save:
                eeprom_update_block(&mr_cfg, (void *)VIA_EEPROM_CUSTOM_CONFIG_ADDR, sizeof(mr_cfg));
                return;
        }
    }
    data[0] = id_unhandled;
}
#endif // VIA_ENABLE

static bool     mr_running   = false;
static uint32_t mr_last_tick = 0;
static uint32_t mr_last_run  = 0;

static bool mr_caps_on(void) {
    if (dev_info.link_mode == LINK_USB) {
        return host_keyboard_led_state().caps_lock;
    }
    return (dev_info.rf_led & 0x02) != 0;
}

static uint8_t mr_scale(uint8_t c, uint8_t level) {
    return (uint8_t)(((uint16_t)c * ((uint16_t)level + 1)) >> 8);
}

// Цвет хвоста (полная яркость v) и цвет головы для текущих настроек подсветки.
static void mr_colours(uint8_t v, RGB *tail, RGB *head) {
    HSV hsv = rgb_matrix_config.hsv;
    hsv.v   = v;
    if (mr_caps_on()) hsv.h = MR_CAPS_HUE;
    *tail = hsv_to_rgb(hsv);
    hsv.s = (uint8_t)(hsv.s > mr_cfg.head_white ? hsv.s - mr_cfg.head_white : 0);
    *head = hsv_to_rgb(hsv);
}

// Эффект сейчас выбран и реально отрисовывается (не спим, подсветка включена).
bool matrix_rain_active(void) {
    return mr_running && rgb_matrix_is_enabled() && rgb_matrix_get_mode() == RGB_MATRIX_CUSTOM_matrix_rain && timer_elapsed32(mr_last_run) < 300;
}

// Вызывается из rgb_matrix_user.inc на каждом кадре подсветки.
bool matrix_rain_run(bool init) {
    uint32_t now = timer_read32();

    if (init || !mr_running || timer_elapsed32(mr_last_run) > 1000) {
        mr_init(now | 1);
        mr_side_init(now | 1);
        mr_last_tick = now;
        mr_running   = true;
    }
    mr_last_run = now;

    uint32_t ticks = (now - mr_last_tick) / MR_TICK_MS;
    if (ticks > 4) {
        ticks        = 4; // после долгой паузы не догоняем, а продолжаем с текущего момента
        mr_last_tick = now;
    } else {
        mr_last_tick += ticks * MR_TICK_MS;
    }

    const mr_params_t p = {
        .speed   = rgb_matrix_config.speed,
        .density = mr_cfg.density,
        .tail    = mr_cfg.tail,
        .react   = mr_cfg.react,
        .boost   = mr_cfg.boost,
        .floor   = mr_cfg.floor,
        .glitch  = mr_cfg.glitch,
    };
    while (ticks--) {
        mr_tick(&p);
        mr_side_tick(p.tail);
    }

    RGB tail, head;
    mr_colours(rgb_matrix_config.hsv.v, &tail, &head);
    bool caps = mr_caps_on();

    for (uint8_t led = 0; led < MR_LEDS; led++) {
        if (mr_led_head(led)) {
            rgb_matrix_set_color(led, head.r, head.g, head.b);
            continue;
        }
        uint8_t g = mr_led_glow(led);
        if (caps && led == MR_CAPS_LED && g < 200) g = 200;
        uint8_t lvl = mr_gamma(g);
        rgb_matrix_set_color(led, mr_scale(tail.r, lvl), mr_scale(tail.g, lvl), mr_scale(tail.b, lvl));
    }
    return false; // весь кадр готов за один вызов
}

// Вызывается из process_record_user на каждое нажатие.
void matrix_rain_on_key(uint8_t row, uint8_t col) {
    if (!matrix_rain_active()) return;
    if (row >= MATRIX_ROWS || col >= MATRIX_COLS) return;
    mr_keypress(g_led_config.matrix_co[row][col], mr_cfg.react);
    mr_side_keypress();
}

static uint8_t mr_side_level(uint8_t light) {
    return side_light_table[light > 5 ? 5 : light];
}

static mr_rgb_t mr_from_rgb(RGB c) {
    mr_rgb_t o = {c.r, c.g, c.b};
    return o;
}

// Вывод готовых цветов на боковую цепочку. Как и в штатных режимах NuPhy, итог вдвое тусклее шкалы яркости.
static void mr_side_out(uint8_t first, const mr_rgb_t *c, uint8_t n, uint8_t level) {
    for (uint8_t i = 0; i < n; i++) {
        side_rgb_set_color(first + i, mr_scale(c[i].r, level) >> 1, mr_scale(c[i].g, level) >> 1, mr_scale(c[i].b, level) >> 1);
    }
}

// Полоска над Esc. Режим — настройка 8 (см. matrix_rain_side.h).
void matrix_rain_bar_show(void) {
    static uint32_t last = 0;
    RGB             tail, head;
    mr_rgb_t        out[MR_BAR_LEN];

    // вызывается на каждом витке главного цикла; перерисовываем не чаще раза в тик
    if (timer_elapsed32(last) < MR_TICK_MS) return;
    last = timer_read32();

    mr_colours(255, &tail, &head);
    mr_side_bar(mr_cfg.bar, mr_from_rgb(tail), mr_from_rgb(head), out);
    mr_side_out(0, out, MR_BAR_LEN, mr_side_level(side_light));
}

// Шильдик "gem". Режим — настройка 9.
void matrix_rain_logo_show(void) {
    static uint32_t last = 0;
    RGB             tail, head;
    mr_rgb_t        out[MR_LOGO_LEN];

    if (timer_elapsed32(last) < MR_TICK_MS) return;
    last = timer_read32();

    mr_colours(255, &tail, &head);
    mr_side_logo(mr_cfg.logo, mr_from_rgb(tail), mr_from_rgb(head), out);
    mr_side_out(MR_LOGO_FIRST, out, MR_LOGO_LEN, mr_side_level(logo_light));
}
