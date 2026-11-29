#!/bin/sh
# B1, частина 2: статична (.a) і динамічна (.so) бібліотека.
# Запускати на Pi:  sh sandbox/prep/b1/part2.sh 1   (і так до 5)
# Використовує ваші crc8.h / crc8.c / uplink.cpp з частини 1.
#
# Коротко:
#   .a  (статична)  — архів .o. Лінкер КОПІЮЄ потрібний код у програму під час збірки.
#   .so (динамічна) — у програму записується лише ім'я «потрібна libcrc8.so», а сам код
#                     підвантажує завантажувач (ld.so) під час КОЖНОГО запуску програми.
#   -fPIC           — код, який працює за будь-якою адресою; потрібен для .so.
#   -L<тека> -lcrc8 — де і яку бібліотеку шукати ЛІНКЕРУ (бере libcrc8.so або libcrc8.a).
#
# Крок 1 — передбачити. НЕ запускаючи, допишіть під кожним випадком замість «# ?»:
#   яка команда зупиниться (або OK і що надрукує) — і чому.
#
# Крок 2 — після запуску:
#   ldd /tmp/b1p2/uplink_static          ldd /tmp/b1p2/uplink_shared
#   nm -D /tmp/b1p2/shared/libcrc8.so | grep crc8
#   а) Що ldd показує про libcrc8 для кожної програми?
#   б) Чому у випадку 3 лінкування пройшло, а запуск — ні?
#   в) Для програми на дроні: що б ви обрали для crc8 і чому?

cd "$(dirname "$0")" || exit 1
OUT=/tmp/b1p2
mkdir -p "$OUT/static" "$OUT/shared"

run() {
  echo "\$ $*"
  if "$@"; then
    echo "→ OK"
  else
    echo "→ ЗУПИНИЛОСЬ (код $?)"
    return 1
  fi
}

build_static() {
  run gcc -std=c17 -Wall -Wextra -c crc8.c -o "$OUT/static/crc8.o" &&
  run ar rcs "$OUT/static/libcrc8.a" "$OUT/static/crc8.o"
}

build_shared() {
  run gcc -std=c17 -Wall -Wextra -fPIC -c crc8.c -o "$OUT/shared/crc8.o" &&
  run gcc -shared "$OUT/shared/crc8.o" -o "$OUT/shared/libcrc8.so"
}

case "$1" in
1)  # статична: збираємо libcrc8.a, лінкуємо з нею програму і запускаємо
    build_static &&
    run g++ -std=c++20 -Wall -Wextra uplink.cpp -L"$OUT/static" -lcrc8 -o "$OUT/uplink_static" &&
    run "$OUT/uplink_static"
    # ?
    ;;
2)  # те саме, але після збірки видаляємо libcrc8.a і запускаємо ще раз
    build_static &&
    run g++ -std=c++20 -Wall -Wextra uplink.cpp -L"$OUT/static" -lcrc8 -o "$OUT/uplink_static" &&
    run rm "$OUT/static/libcrc8.a" &&
    run "$OUT/uplink_static"
    # ?
    ;;
3)  # динамічна: збираємо libcrc8.so, лінкуємо з нею програму і запускаємо
    build_shared &&
    run g++ -std=c++20 -Wall -Wextra uplink.cpp -L"$OUT/shared" -lcrc8 -o "$OUT/uplink_shared" &&
    run "$OUT/uplink_shared"
    # ?
    ;;
4)  # та сама програма з випадку 3, але кажемо завантажувачу, де шукати .so
    build_shared &&
    run g++ -std=c++20 -Wall -Wextra uplink.cpp -L"$OUT/shared" -lcrc8 -o "$OUT/uplink_shared" &&
    run env LD_LIBRARY_PATH="$OUT/shared" "$OUT/uplink_shared"
    # ?
    ;;
5)  # rpath: записуємо в програму «шукай .so поруч із собою» ($ORIGIN = тека програми),
    # кладемо програму поруч із libcrc8.so, запускаємо, потім видаляємо .so і запускаємо ще раз
    build_shared &&
    run g++ -std=c++20 -Wall -Wextra uplink.cpp -L"$OUT/shared" -lcrc8 -Wl,-rpath,'$ORIGIN' -o "$OUT/shared/uplink_rpath" &&
    run "$OUT/shared/uplink_rpath" &&
    run rm "$OUT/shared/libcrc8.so" &&
    run "$OUT/shared/uplink_rpath"
    # ?
    ;;
*)
    echo "usage: sh part2.sh <1..5>"
    ;;
esac
