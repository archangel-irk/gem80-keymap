#!/usr/bin/env bash
# Python-окружение для сборки QMK (venv в ~/gem80/venv, систему не трогает)
set -euo pipefail
cd ~/gem80
[ -d venv ] || python3 -m venv venv
. venv/bin/activate
pip install -q --upgrade pip
pip install -q -r qmk_firmware/requirements.txt
pip list 2>/dev/null | grep -iE 'milc|hjson|jsonschema|dotty|pygments|argcomplete|pyusb|hid|pillow|pyserial'
cd qmk_firmware
git describe --tags --always 2>/dev/null || true
cat quantum/version.h 2>/dev/null || true
grep -n "QMK_VERSION\|version" paths.mk builddefs/build_keyboard.mk 2>/dev/null | head
