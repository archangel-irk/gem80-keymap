// Заглушка окружения QMK/NuPhy: ровно то, что нужно sleep.c, чтобы собрать его на ПК (см. ../sleep_test.c).
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t link_mode, rf_channel, ble_channel, rf_state, rf_charge, rf_led, rf_baterry, sys_sw_state;
} DEV_INFO_STRUCT;

// значения — как в настоящем ansi.h
#define LINK_BT_1 1
#define LINK_USB 4
#define RF_DISCONNECT 1
#define RF_CONNECT 3
#define CMD_SLEEP 0xF1
#define CMD_HAND 0xF2
#define CMD_SET_CONFIG 0xC1
#define LINK_TIMEOUT (100 * 120)
#define SLEEP_TIME_DELAY (100 * 360)

extern bool f_dev_sleep_enable; // в прошивке это бит в user_config, переключается Fn+]

enum { DC_BOOST_PIN, DRIVER_LED_CS_PIN, DRIVER_SIDE_CS_PIN, SIM_PINS };
void     setPinOutput(int pin);
void     setPinInput(int pin);
void     writePinLow(int pin);
void     writePinHigh(int pin);
uint32_t timer_read32(void);
uint32_t timer_elapsed32(uint32_t t);
void     wait_ms(int ms);

// состояния шины — как в ChibiOS hal_usb.h
enum { USB_READY = 2, USB_ACTIVE = 4, USB_SUSPENDED = 5 };
typedef struct {
    int      state;
    uint16_t status;
} USBDriver;
extern USBDriver USB_DRIVER;
void usb_lld_wakeup_host(USBDriver *u);
void usbWakeupHost(USBDriver *u);
void restart_usb_driver(USBDriver *u);
