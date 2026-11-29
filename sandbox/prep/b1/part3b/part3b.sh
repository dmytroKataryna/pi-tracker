#!/bin/sh
# B1, частина 3b: колбеки з C SDK — void* user_data, потоки, винятки, порядок знищення.
# Запускати на Pi:  sh sandbox/prep/b1/part3b/part3b.sh
#
# radio_sdk.h / radio_sdk.c — «SDK виробника», тепер із прийомом пакетів (не змінювати).
# telemetry.h / telemetry.cpp — готовий розбір пакета (не змінювати).
# radio.h / radio.cpp        — ВАША обгортка: основа з частини 3a + нові методи (вимоги — у radio.h).
# check.cpp                  — перевірки (не змінювати).
#
# Збирається з ASan/UBSan. TSan на Pi не працює (ядро Pi 5 має 47-бітний адресний простір,
# а TSan підтримує 39/42/48), тому гонки ловить перевірка 5 — і TSan на Mac під час рев'ю.

cd "$(dirname "$0")" || exit 1
OUT=/tmp/b1p3b
mkdir -p "$OUT"
SAN="-g -fsanitize=address,undefined -fno-omit-frame-pointer"

gcc -std=c17 -Wall -Wextra -Werror $SAN -pthread -c radio_sdk.c -o "$OUT/radio_sdk.o" &&
g++ -std=c++20 -Wall -Wextra -Werror $SAN -pthread check.cpp radio.cpp telemetry.cpp "$OUT/radio_sdk.o" -o "$OUT/check" &&
"$OUT/check"
