#!/usr/bin/env bash
# Сборка прошивки Gem80.  build.sh stock  — чистые исходники NuPhy;  build.sh matrix — с наложенным overlay.
# Результат копируется в /mnt/d/source/gem80-keymap/fw/out/
set -euo pipefail
MODE="${1:-matrix}"
FW=/mnt/d/source/gem80-keymap/fw
SRC=~/gem80/qmk_firmware
. ~/gem80/venv/bin/activate
command -v qmk >/dev/null || pip install -q qmk
cd "$SRC"
# всегда начинаем с чистого дерева клавиатуры
git checkout -q -- keyboards/nuphy/gem80
git clean -fdq keyboards/nuphy/gem80
if [ "$MODE" = matrix ]; then
  cp -rv "$FW/overlay/." "$SRC/" | sed 's/^/overlay: /'
fi
git status --short keyboards/nuphy/gem80
rm -rf .build/obj_nuphy_gem80_ansi_via .build/nuphy_gem80_ansi_via.*
make -j"$(nproc)" nuphy/gem80/ansi:via ${EXTRA_MAKE:-} 2>&1 | tail -${TAIL:-40}
ls -l .build/nuphy_gem80_ansi_via.bin
arm-none-eabi-size .build/nuphy_gem80_ansi_via.elf
mkdir -p "$FW/out"
cp .build/nuphy_gem80_ansi_via.bin "$FW/out/gem80_$MODE.bin"
cp .build/nuphy_gem80_ansi_via.elf "$FW/out/gem80_$MODE.elf"
sha1sum "$FW/out/gem80_$MODE.bin"
