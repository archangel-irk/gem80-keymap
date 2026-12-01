#!/usr/bin/env bash
# Клонирует исходники NuPhy (ветка nuphy-keyboards) с сабмодулями в ~/gem80/qmk_firmware
set -euo pipefail
mkdir -p ~/gem80 && cd ~/gem80
if [ ! -d qmk_firmware/.git ]; then
  git clone --depth 1 -b nuphy-keyboards https://github.com/nuphy-src/qmk_firmware.git
fi
cd qmk_firmware
git log -1 --format='%H %ad %s' --date=iso
git submodule sync --recursive
git submodule update --init --recursive --depth 1 --jobs 4
git submodule status
du -sh .
