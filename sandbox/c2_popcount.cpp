// C2. Порахувати одиниці в числі (і std::popcount із C++20).
//
// Напишіть countBits: скільки бітів дорівнює 1 у 32-бітному числі.
//   - спершу найпростіше: пройти по бітах;
//   - бонус: countBitsFast — цикл виконується стільки разів, скільки в числі
//   одиниць
//     (а не 32 рази);
//   - без std::popcount / __builtin_popcount усередині.
//
// Збірка і запуск (Mac):
//   clang++ -std=c++20 -Wall -Wextra -fsanitize=address,undefined
//   sandbox/c2_popcount.cpp -o build/c2_popcount && build/c2_popcount
#include <bit>
#include <cstdint>
#include <cstdio>
#include <iterator>

int countBits(std::uint32_t x) {
  int result = 0;
  if (x == 0) {
    return result;
  }
  std::uint32_t progress = x;
  while (progress > 0) {
    bool isLastDigit1 = ((progress & 1) == 1);
    if (isLastDigit1) {
      result++;
    }
    progress = progress >> 1;
  }

  return result;
}

int countBitsFast(std::uint32_t x) {
  int result = 0;
  if (x == 0) {
    return result;
  }
  std::uint32_t progress = x;
  while (progress > 0) {
    progress = (progress & (progress - 1));
    result++;
  }
  return result;
}

// ---------- тести (не змінювати) ----------
int main() {
  struct Case {
    std::uint32_t in;
    int expected;
  };
  const Case cases[] = {
      {0, 0},
      {1, 1},
      {0b1011, 3},
      {0xFF, 8},
      {0x80000000u, 1},
      {0xFFFFFFFFu, 32},
      {0x12345678u, 13},
      {0xF0F0F0F0u, 16},
      {0x00010001u, 2},
  };
  int failed = 0;
  std::printf("%-12s %-9s %-10s %-14s %s\n", "input", "expected", "countBits",
              "countBitsFast", "std::popcount");
  for (const auto &c : cases) {
    int a = countBits(c.in), b = countBitsFast(c.in);
    bool ok = a == c.expected && b == c.expected;
    if (!ok)
      ++failed;
    std::printf("0x%08X   %-9d %-10d %-14d %-13d %s\n", c.in, c.expected, a, b,
                std::popcount(c.in), ok ? "" : "<-- FAIL");
  }
  std::printf("\n%d / %zu passed\n",
              static_cast<int>(std::size(cases)) - failed, std::size(cases));
  return failed == 0 ? 0 : 1;
}
