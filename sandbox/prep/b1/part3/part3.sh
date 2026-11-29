#!/bin/sh
# B1, частина 3a: безпечна C++-обгортка над C SDK — володіння і помилки.
# Запускати на Pi:  sh sandbox/prep/b1/part3/part3.sh
#
# radio_sdk.h / radio_sdk.c — «SDK виробника» (на C, не змінювати).
# radio.h / radio.cpp       — ВАША обгортка (вимоги — на початку radio.h).
# check.cpp                 — перевірки (не змінювати).
# Усе збирається з ASan/UBSan: витоки, подвійне звільнення і free/delete не з того
# виділення буде видно одразу.

cd "$(dirname "$0")" || exit 1
OUT=/tmp/b1p3
mkdir -p "$OUT"
SAN="-g -fsanitize=address,undefined -fno-omit-frame-pointer"

gcc -std=c17 -Wall -Wextra -Werror $SAN -c radio_sdk.c -o "$OUT/radio_sdk.o" &&
g++ -std=c++20 -Wall -Wextra -Werror $SAN check.cpp radio.cpp "$OUT/radio_sdk.o" -o "$OUT/check" &&
"$OUT/check"
