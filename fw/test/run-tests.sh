#!/usr/bin/env bash
# Тесты ядра matrix_rain на ПК: строгие предупреждения + AddressSanitizer + UBSan
set -euo pipefail
FW=/mnt/d/source/gem80-keymap/fw
CORE=$FW/overlay/keyboards/nuphy/gem80/ansi
mkdir -p ~/gem80/test && cd ~/gem80/test
gcc -std=c11 -O1 -g -Wall -Wextra -Wconversion -Wshadow -Werror \
    -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$CORE" "$FW/test/harness.c" "$CORE/matrix_rain.c" "$CORE/matrix_rain_side.c" -o harness
./harness soak
./harness side
./harness stats
./harness trace 0xC0FFEE 3000 > "$FW/test/trace_c.txt"
./harness sidetrace 0xC0FFEE 3000 > "$FW/test/trace_side_c.txt"
echo "trace: $(wc -l < "$FW/test/trace_c.txt") кадров, sha1 $(sha1sum < "$FW/test/trace_c.txt" | cut -c1-12)"
echo "sidetrace: $(wc -l < "$FW/test/trace_side_c.txt") кадров, sha1 $(sha1sum < "$FW/test/trace_side_c.txt" | cut -c1-12)"
