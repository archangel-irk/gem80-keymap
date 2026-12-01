#!/usr/bin/env bash
# Кто в прошивке пользуется malloc (и одинаково ли это в заводской и нашей сборке)
set -euo pipefail
cd /mnt/d/source/gem80-keymap/fw/out
for f in gem80_stock.elf gem80_matrix.elf; do
  echo "== $f"
  arm-none-eabi-objdump -d "$f" > /tmp/dis.txt
  # функции, внутри которых есть вызов malloc/_malloc_r
  awk '/^[0-9a-f]+ <.*>:$/ {fn=$2} /bl\t[0-9a-f]+ <(malloc|_malloc_r)>/ {print fn}' /tmp/dis.txt | sort | uniq -c
  echo "-- вызовы rand/srand:"
  awk '/^[0-9a-f]+ <.*>:$/ {fn=$2} /bl\t[0-9a-f]+ <(rand|srand)>/ {print fn}' /tmp/dis.txt | sort | uniq -c
done
