#!/usr/bin/env bash
# Проверки собранной прошивки: индекс эффекта, RAM, вектора, патч относительно исходников NuPhy
set -euo pipefail
FW=/mnt/d/source/gem80-keymap/fw
cd ~/gem80/qmk_firmware
E=$FW/out/gem80_matrix.elf
S=$FW/out/gem80_stock.elf

echo "== номер эффекта в прошивке (enum)"
arm-none-eabi-readelf --debug-dump=info "$E" 2>/dev/null | grep -A2 -E 'DW_AT_name.*: RGB_MATRIX_(DIGITAL_RAIN|CUSTOM_position_mode|CUSTOM_matrix_rain|EFFECT_MAX)$' | grep -E 'DW_AT_name|const_value' | paste - - | sed 's/<[0-9a-f]*>//g' | awk '{print $NF, $(NF-4)}' | sort -u

echo "== память: состояние эффекта и запас"
arm-none-eabi-nm -S --size-sort "$E" | grep -E ' [bBdD] (s|mr_running|mr_last_tick|mr_last_run)$' || true
for f in "$S" "$E"; do
  arm-none-eabi-nm "$f" | grep -E '__heap_base__|__heap_end__|__main_stack_base__|__main_stack_end__|__process_stack_base__|__process_stack_end__|__bss_end__' | sort | awk -v n="$(basename $f)" '{print n, $1, $3}'
done

echo "== вектора (начальный SP и reset) и размер"
for f in $FW/out/gem80_stock.bin $FW/out/gem80_matrix.bin; do
  printf '%s  %s bytes  ' "$(basename $f)" "$(stat -c %s $f)"; xxd -l 8 -p "$f"
done

echo "== патч относительно исходников NuPhy"
git add -N keyboards/nuphy/gem80 >/dev/null 2>&1 || true
git diff --stat -- keyboards/nuphy/gem80
git diff -- keyboards/nuphy/gem80 > "$FW/matrix-rain.patch"
git reset -q -- keyboards/nuphy/gem80
git diff -- keyboards/nuphy/gem80/ansi/side.c keyboards/nuphy/gem80/ansi/rules.mk keyboards/nuphy/gem80/ansi/keymaps
