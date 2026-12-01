#!/usr/bin/env bash
# Проверка среды сборки QMK внутри WSL
whoami
for t in git make gcc arm-none-eabi-gcc arm-none-eabi-objcopy qmk python3 pip3 dfu-util dfu-suffix; do
  printf '%-24s' "$t:"
  command -v "$t" || echo MISSING
done
arm-none-eabi-gcc --version 2>/dev/null | head -1
python3 --version
df -h ~ | tail -1
ls ~ | head -30
