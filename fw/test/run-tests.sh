#!/usr/bin/env bash
# Тесты на ПК: ядро matrix_rain и сон (sleep.c из overlay). Строгие предупреждения + AddressSanitizer + UBSan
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

# Сон: настоящий sleep.c (код NuPhy с нашими правками из make-overlay.py) с заглушками QMK, по сценариям.
# Подробный вывод: ~/gem80/test/sleep_test -v.  Другой файл для проверки: SLEEP_C=путь.
SLEEP_C="${SLEEP_C:-$CORE/sleep.c}"
gcc -std=gnu11 -O1 -g -Wall -c -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$FW/test/sleep/stub" "$SLEEP_C" -o sleep_under_test.o
gcc -std=gnu11 -O1 -g -Wall -Wextra -Wshadow -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$FW/test/sleep/stub" "$FW/test/sleep/sleep_test.c" sleep_under_test.o -o sleep_test
./sleep_test
