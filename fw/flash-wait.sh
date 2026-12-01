#!/usr/bin/env bash
# Ждёт клавиатуру в режиме загрузчика (STM32 DFU) и заливает прошивку.
#   bash flash-wait.sh путь/к/прошивке.bin [сколько секунд ждать]
DFU="$LOCALAPPDATA/QMK/Toolbox/dfu-util.exe"
BIN="${1:?нужен путь к .bin}"
WAIT="${2:-1500}"
[ -f "$BIN" ] || { echo "нет файла $BIN"; exit 1; }
found=
for _ in $(seq 1 "$WAIT"); do
    if "$DFU" -l 2>/dev/null | grep -qi '0483:df11'; then found=1; break; fi
    sleep 1
done
[ -n "$found" ] || { echo "TIMEOUT: загрузчик не появился за $WAIT с"; exit 2; }
sleep 1
"$DFU" -a 0 -d 0483:DF11 -s 0x08000000:leave -D "$BIN"
rc=$?
echo "dfu-util exit $rc"
exit $rc
