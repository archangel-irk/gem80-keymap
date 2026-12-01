#!/usr/bin/env bash
# Цвет шильдика в режимах "накал" при разном темпе набора
cd ~/gem80/test
for mode in 4 5; do
    for k in 0 1 2 3 4 5 6 7 8 10; do
        printf 'режим %s, %2s наж/с:' "$mode" "$k"
        ./harness show 2 "$mode" "$k" 0 | tail -1
    done
done
