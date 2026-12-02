// SPDX-License-Identifier: GPL-2.0-or-later
// Тест сна: настоящий sleep.c из overlay прогоняется на ПК по сценариям (кабель, выключенный ПК, Bluetooth),
// проверяется, когда подано питание на диоды. Запуск — из run-tests.sh.
// Время идёт по миллисекунде; счётчики простоя тикают как в timer_pro() из ansi.c.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ansi.h"

DEV_INFO_STRUCT dev_info;
uint16_t        rf_linking_time, no_act_time;
bool            f_goto_sleep, f_wakeup_prepare, f_dev_sleep_enable;
extern bool     f_usb_sleep;
USBDriver       USB_DRIVER;
void            Sleep_Handle(void);

static uint32_t now;
static bool     pin_out[SIM_PINS], pin_high[SIM_PINS];
static int      host_wakeups, cmd_sleep, cmd_hand, led_switches, failures;
static bool     verbose;

void     setPinOutput(int p) { pin_out[p] = true; }
void     setPinInput(int p) { pin_out[p] = false; }
void     writePinLow(int p) { pin_high[p] = false; }
void     writePinHigh(int p) { pin_high[p] = true; }
uint32_t timer_read32(void) { return now; }
uint32_t timer_elapsed32(uint32_t t) { return now - t; }
void     wait_ms(int ms) { (void)ms; }
void     usbWakeupHost(USBDriver *u) { u->state = USB_ACTIVE; }
void     restart_usb_driver(USBDriver *u) { (void)u; }
void     m_break_all_key(void) {}

// сигнал resume хосту; на неспящей шине он ломает обмен, поэтому такой вызов — ошибка
void usb_lld_wakeup_host(USBDriver *u) {
    if (u->state != USB_SUSPENDED) {
        printf("  ОШИБКА: [%.2f c] resume на неспящей шине\n", now / 1000.0);
        failures++;
    }
    u->state = USB_ACTIVE;
    host_wakeups++;
}

uint8_t uart_send_cmd(uint8_t cmd, uint8_t ack_cnt, uint8_t delayms) {
    (void)ack_cnt;
    (void)delayms;
    if (cmd == CMD_SLEEP || cmd == CMD_SET_CONFIG) cmd_sleep++;
    if (cmd == CMD_HAND) cmd_hand++;
    return 0;
}

// питание диодов клавиш и боковой цепочки: ключ открыт, когда вывод — выход с нулём
static bool leds_on(void) {
    bool keys = pin_out[DRIVER_LED_CS_PIN] && !pin_high[DRIVER_LED_CS_PIN];
    bool side = pin_out[DRIVER_SIDE_CS_PIN] && !pin_high[DRIVER_SIDE_CS_PIN];
    if (keys != side) {
        printf("  ОШИБКА: [%.2f c] питание клавиш и боковых диодов разошлось\n", now / 1000.0);
        failures++;
    }
    return keys;
}

static void run(uint32_t ms) {
    static int last = -1;
    for (uint32_t i = 0; i < ms; i++, now++) {
        if (now % 10 == 0) { // timer_pro(): в трёхрежимной сборке rf_linking_time прибавляется дважды
            if (no_act_time < 0xffff) no_act_time++;
            if (rf_linking_time < 0xffff) rf_linking_time++;
            if (rf_linking_time < 0xffff) rf_linking_time++;
        }
        if (now % 200 == 0 && dev_info.link_mode != LINK_USB && dev_info.rf_state == RF_CONNECT) rf_linking_time = 0; // dev_sts_sync()
        Sleep_Handle();
        int on = leds_on();
        if (on != last) {
            if (last != -1) led_switches++;
            last = on;
            if (verbose) printf("      [%8.2f c] диоды %s\n", now / 1000.0, on ? "горят" : "погашены");
        }
    }
}

static void key(void) { no_act_time = 0; } // process_record_kb()

static void expect(bool ok, const char *what) {
    if (verbose || !ok) printf("  %s: [%.2f c] %s\n", ok ? "ок" : "ОШИБКА", now / 1000.0, what);
    if (!ok) failures++;
}

// начало сценария: клавиатура бодрствует, только что нажата клавиша
static void scenario(const char *name, int link, int rf, bool sleep_enabled) {
    printf("%s\n", name);
    dev_info.link_mode = (uint8_t)link;
    dev_info.rf_state  = (uint8_t)rf;
    USB_DRIVER.state   = USB_ACTIVE;
    USB_DRIVER.status  = 0;
    f_dev_sleep_enable = sleep_enabled;
    rf_linking_time    = 0;
    key();
    run(500);
    host_wakeups = cmd_sleep = cmd_hand = led_switches = 0;
    key();
    expect(leds_on() && !f_wakeup_prepare && !f_goto_sleep && !f_usb_sleep, "в начале сценария бодрствует");
}

#define MIN 60000u

int main(int argc, char **argv) {
    verbose = argc > 1 && !strcmp(argv[1], "-v");
    // как m_gpio_init(): преобразователь и питание диодов включены
    setPinOutput(DC_BOOST_PIN); writePinHigh(DC_BOOST_PIN);
    setPinOutput(DRIVER_LED_CS_PIN); writePinLow(DRIVER_LED_CS_PIN);
    setPinOutput(DRIVER_SIDE_CS_PIN); writePinLow(DRIVER_SIDE_CS_PIN);

    scenario("1. Кабель, ПК включён: гаснет через 6 минут, нажатие будит", LINK_USB, 0, true);
    run(6 * MIN - 200); expect(leds_on(), "за 0,2 с до шести минут ещё горит");
    run(400);           expect(!leds_on(), "через 6 минут погашено");
    run(60 * MIN);      expect(!leds_on() && led_switches == 1, "час простоя — остаётся погашено");
    key(); run(100);    expect(leds_on(), "нажатие — горит через 0,1 с");
    expect(host_wakeups == 0 && cmd_sleep == 0, "ПК и радиомодуль не трогали");

    scenario("2. Кабель, ПК включён, сон выключен (Fn+]): не гаснет", LINK_USB, 0, false);
    run(30 * MIN); expect(leds_on() && led_switches == 0, "полчаса простоя — горит");

    scenario("3. Кабель, ПК выключили: гаснет через секунду и не загорается, нажатие будит ПК", LINK_USB, 0, true);
    run(5000); USB_DRIVER.state = USB_SUSPENDED; USB_DRIVER.status = 2; // хост разрешил будить себя
    run(900);  expect(leds_on(), "0,9 с после выключения — ещё горит (выдержка)");
    run(200);  expect(!leds_on() && !pin_high[DC_BOOST_PIN], "через 1,1 с погашено, преобразователь выключен");
    run(10 * 60 * MIN); expect(!leds_on() && led_switches == 1, "10 часов — остаётся погашено");
    key(); run(100);
    expect(leds_on() && pin_high[DC_BOOST_PIN], "нажатие — горит, преобразователь включён");
    expect(host_wakeups == 1 && USB_DRIVER.state == USB_ACTIVE, "ПК получил ровно один сигнал пробуждения");
    run(6 * MIN + 200); expect(!leds_on(), "дальше обычный сон по простою");

    scenario("4. Кабель, ПК выключили, сон выключен (Fn+]): всё равно гаснет, как в заводской", LINK_USB, 0, false);
    USB_DRIVER.state = USB_SUSPENDED;
    run(1100);     expect(!leds_on(), "через 1,1 с погашено");
    run(60 * MIN); expect(!leds_on() && led_switches == 1, "час — остаётся погашено");

    scenario("5. Кабель, ПК выключили и включили кнопкой: клавиатура просыпается сама", LINK_USB, 0, true);
    USB_DRIVER.state = USB_SUSPENDED; USB_DRIVER.status = 2;
    run(30 * MIN); expect(!leds_on(), "пока ПК выключен — погашено");
    USB_DRIVER.state = USB_READY; run(300); // сброс шины при включении
    USB_DRIVER.state = USB_ACTIVE; run(500); expect(!leds_on(), "шина активна 0,5 с — ещё погашено (выдержка)");
    USB_DRIVER.state = USB_SUSPENDED; run(3000); expect(!leds_on(), "шина снова уснула — остаётся погашено");
    USB_DRIVER.state = USB_ACTIVE; run(1100);    expect(leds_on(), "шина активна секунду — горит");
    expect(host_wakeups == 0, "сигнал пробуждения на работающую шину не подавался");
    run(6 * MIN + 200); expect(!leds_on(), "дальше обычный сон по простою");
    key(); run(100);    expect(leds_on(), "нажатие будит");

    scenario("6. Кабель: уснула по простою, потом ПК выключили и включили", LINK_USB, 0, true);
    run(7 * MIN); expect(!leds_on(), "погашено по простою");
    USB_DRIVER.state = USB_SUSPENDED; run(20 * MIN); expect(!leds_on() && led_switches == 1, "ПК выключен — погашено");
    USB_DRIVER.state = USB_ACTIVE; run(1100);        expect(leds_on(), "ПК включён — горит");

    scenario("7. Bluetooth, связь есть: гаснет через 6 минут и не загорается, нажатие будит", LINK_BT_1, RF_CONNECT, true);
    run(6 * MIN - 200); expect(leds_on(), "за 0,2 с до шести минут ещё горит");
    run(400);           expect(!leds_on() && cmd_sleep == 1, "через 6 минут погашено, радиомодулю дана команда сна");
    run(10 * 60 * MIN); expect(!leds_on() && led_switches == 1 && cmd_sleep == 1, "10 часов — остаётся погашено");
    key(); run(100);    expect(leds_on() && cmd_hand == 1, "нажатие — горит, радиомодуль разбужен");
    expect(host_wakeups == 0, "шину USB не трогали");

    scenario("8. Bluetooth, связь есть, сон выключен (Fn+]): не гаснет", LINK_BT_1, RF_CONNECT, false);
    run(30 * MIN); expect(leds_on() && led_switches == 0 && cmd_sleep == 0, "полчаса простоя — горит");

    scenario("9. Bluetooth, компьютер не на связи: гаснет через минуту поиска и не загорается", LINK_BT_1, RF_DISCONNECT, true);
    run(59 * 1000); expect(leds_on(), "59 с — ещё горит");
    run(2 * 1000);  expect(!leds_on() && cmd_sleep == 1, "61 с — погашено");
    run(60 * MIN);  expect(!leds_on() && led_switches == 1 && cmd_sleep == 1, "час — остаётся погашено");
    key(); run(100); expect(leds_on(), "нажатие будит");

    scenario("10. Bluetooth, компьютер не на связи, сон выключен (Fn+]): не гаснет", LINK_BT_1, RF_DISCONNECT, false);
    run(30 * MIN); expect(leds_on() && led_switches == 0, "полчаса — горит");

    scenario("11. Три цикла сон/пробуждение подряд по Bluetooth", LINK_BT_1, RF_CONNECT, true);
    for (int i = 0; i < 3; i++) {
        run(6 * MIN + 200); expect(!leds_on(), "погашено");
        key(); run(100);    expect(leds_on(), "горит");
    }
    expect(led_switches == 6 && cmd_sleep == 3 && cmd_hand == 3, "ровно три засыпания и три пробуждения");

    printf(failures ? "сон: ОШИБОК %d\n" : "сон: все сценарии пройдены\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
