#!/bin/sh
# B1, частина 1: C-бібліотека в C++-коді (extern "C").
# Запускати на Pi:  sh sandbox/prep/b1/part1.sh 1
#
# Файли: crc8.h і crc8.c — бібліотека на C (від іншої команди), uplink.cpp — наш C++-код.
# gcc компілює як C, g++ — як C++ (-x c++ змушує g++ вважати .c файлом на C++).
#
# Крок 1 — передбачити. НЕ запускаючи, допишіть під кожним випадком замість «# ?»:
#   яка з команд зупиниться і на якому етапі (або OK і що надрукує), і чому.
#
# Крок 2 — після запуску подивіться сирі імена (без -C):
#   nm /tmp/b1/crc8.o | grep crc8
#   nm /tmp/b1/crc8_cpp.o | grep crc8
#   nm /tmp/b1/uplink.o | grep crc8
#   а) Чим відрізняються імена і звідки різниця?
#   б) Чому випадок 2 працює?
#   в) Чому в реальному проєкті випадок 2 — не вихід? (Подумайте, що саме вам дає інша команда.)
#
# Крок 3 — виправте ТІЛЬКИ crc8.h так, щоб випадок 1 надрукував 0x8F.
#   uplink.cpp і crc8.c не чіпати. crc8.c і далі має компілюватися gcc як C.

cd "$(dirname "$0")" || exit 1
OUT=/tmp/b1
mkdir -p "$OUT"

run() {
  echo "\$ $*"
  if "$@"; then
    echo "→ OK"
  else
    echo "→ ЗУПИНИЛОСЬ (код $?)"
    return 1
  fi
}

case "$1" in
1)  # бібліотеку компілюємо як C, наш код як C++, лінкуємо разом
    run gcc -std=c17 -Wall -Wextra -c crc8.c -o "$OUT/crc8.o" &&
    run g++ -std=c++20 -Wall -Wextra -c uplink.cpp -o "$OUT/uplink.o" &&
    run g++ "$OUT/uplink.o" "$OUT/crc8.o" -o "$OUT/uplink" &&
    run "$OUT/uplink"
    # ?
    ;;
2)  # ту саму бібліотеку компілюємо як C++
    run g++ -std=c++20 -Wall -Wextra -x c++ -c crc8.c -o "$OUT/crc8_cpp.o" &&
    run g++ -std=c++20 -Wall -Wextra -c uplink.cpp -o "$OUT/uplink.o" &&
    run g++ "$OUT/uplink.o" "$OUT/crc8_cpp.o" -o "$OUT/uplink" &&
    run "$OUT/uplink"
    # ?
    ;;
*)
    echo "usage: sh part1.sh <1..2>"
    ;;
esac
