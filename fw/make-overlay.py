#!/usr/bin/env python3
"""Генерирует изменённые копии штатных файлов NuPhy в overlay/ из чистого git-дерева.
Каждая правка обязана примениться ровно один раз — иначе скрипт падает."""
import subprocess
import sys
from pathlib import Path

SRC = Path.home() / "gem80/qmk_firmware"
OVERLAY = Path("/mnt/d/source/gem80-keymap/fw/overlay")
KB = "keyboards/nuphy/gem80/ansi"


def original(rel: str) -> str:
    return subprocess.run(["git", "-C", str(SRC), "show", f"HEAD:{rel}"], check=True, capture_output=True).stdout.decode("utf-8")


def patch(rel: str, edits: list[tuple[str, str]]) -> None:
    text = original(rel)
    for old, new in edits:
        if text.count(old) != 1:
            sys.exit(f"{rel}: фрагмент найден {text.count(old)} раз(а), ожидался 1:\n{old}")
        text = text.replace(old, new)
    out = OVERLAY / rel
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(text.encode("utf-8"))
    print("patched", rel)


patch(f"{KB}/rules.mk", [
    ("SRC += side.c rf.c sleep.c side_driver.c side_logo.c rf_driver.c",
     "SRC += side.c rf.c sleep.c side_driver.c side_logo.c rf_driver.c matrix_rain.c matrix_rain_side.c matrix_rain_qmk.c"),
])

patch(f"{KB}/side.c", [
    # объявления
    ("void m_logo_led_show(void);\n",
     "void m_logo_led_show(void);\n"
     "bool matrix_rain_active(void);\n"
     "void matrix_rain_bar_show(void);\n"
     "void matrix_rain_logo_show(void);\n"),
    # Caps Lock: в режиме Matrix полоска не заливается бирюзовым — она и так краснеет вместе с дождём
    ("void sys_led_show(void) {\n",
     "void sys_led_show(void) {\n"
     "    if (matrix_rain_active() && side_mode != SIDE_OFF) return;\n"),
    # полоска над Esc: в режиме Matrix рисуем её сами вместо штатного режима
    # (системные индикаторы — заряд, связь, режим — по-прежнему рисуются поверх)
    ("    switch (side_mode) {\n",
     "    if (matrix_rain_active() && side_mode != SIDE_OFF) {\n"
     "        matrix_rain_bar_show();\n"
     "    } else\n"
     "    switch (side_mode) {\n"),
    # шильдик
    ("    m_logo_led_show();\n\n    if (timer_elapsed32(side_refresh_time) > 50) {",
     "    if (matrix_rain_active() && logo_mode != SIDE_OFF) {\n"
     "        matrix_rain_logo_show();\n"
     "    } else {\n"
     "        m_logo_led_show();\n"
     "    }\n"
     "\n    if (timer_elapsed32(side_refresh_time) > 50) {"),
])

patch(f"{KB}/keymaps/via/rgb_matrix_user.inc", [
    ("RGB_MATRIX_EFFECT(position_mode)\n",
     "RGB_MATRIX_EFFECT(position_mode)\n"
     "RGB_MATRIX_EFFECT(matrix_rain)\n"),
    ("#endif // RGB_MATRIX_CUSTOM_EFFECT_IMPLS",
     "// Matrix rain: вся логика в keyboards/nuphy/gem80/ansi/matrix_rain*.c\n"
     "bool matrix_rain_run(bool init);\n"
     "\n"
     "static bool matrix_rain(effect_params_t* params) {\n"
     "    return matrix_rain_run(params->init);\n"
     "}\n"
     "\n"
     "#endif // RGB_MATRIX_CUSTOM_EFFECT_IMPLS"),
])

keymap = original(f"{KB}/keymaps/via/keymap.c")
assert "process_record_user" not in keymap
(OVERLAY / KB / "keymaps/via/keymap.c").write_bytes((keymap.rstrip("\n") + """

// Matrix rain: каждое нажатие запускает каплю из-под нажатой клавиши
void matrix_rain_on_key(uint8_t row, uint8_t col);

bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    if (record->event.pressed) {
        matrix_rain_on_key(record->event.key.row, record->event.key.col);
    }
    return true;
}
""").encode("utf-8"))
print("patched", f"{KB}/keymaps/via/keymap.c")
