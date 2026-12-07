// C7. Довжина C-рядка без strlen. Видалення пробілів: вручну і через
// erase-remove.
//
// 1) myStrlen(s) — скільки символів до '\0' (сам '\0' не рахується).
//    Без std::strlen. Якщо цікаво — спробуйте через різницю вказівників.
// 2) removeSpaces(s) — зараз написана "в лоб" і має ДВІ проблеми:
//    одна видна в тестах як неправильний результат, друга — як "slow".
//    Знайдіть обидві і перепишіть: один прохід по рядку, два індекси
//    (звідки читаємо і куди пишемо), без erase у циклі, в кінці resize.
// 3) removeSpacesStd(s) — те саме одним рядком через std::remove і erase
//    (erase-remove idiom).
//
// Збірка і запуск (Mac):
//   clang++ -std=c++20 -Wall -Wextra -fsanitize=address,undefined
//   sandbox/c7_strings.cpp -o build/c7_strings && build/c7_strings
// Поріг швидкості (50 мс) розрахований на цю команду на Mac.
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>

std::size_t myStrlen(const char *s) {
  const char *end = s;
  while (*end != '\0') {
    ++end;
  }
  return static_cast<std::size_t>(end - s);
}

void removeSpaces(std::string &s) {
  std::size_t write = 0;
  for (std::size_t read = 0; read < s.size(); ++read) {
    if (s[read] != ' ') {
      s[write] = s[read];
      write++;
    }
  }
  s.resize(write);
}

void removeSpacesStd(std::string &s) {
  auto iterator = std::remove(s.begin(), s.end(), ' ');
  s.erase(iterator, s.end());
}

// ---------- тести (не змінювати) ----------
int main() {
  int failed = 0, total = 0;
  auto check = [&](const std::string &what, const std::string &got,
                   const std::string &expected) {
    ++total;
    bool ok = got == expected;
    if (!ok)
      ++failed;
    std::printf("%-36s %-22s %s\n", what.c_str(), ("\"" + got + "\"").c_str(),
                ok ? "" : ("<-- FAIL, expected \"" + expected + "\"").c_str());
  };

  for (const char *s : {"", "a", "hello", "привіт"}) {
    check(std::string("myStrlen(\"") + s + "\")", std::to_string(myStrlen(s)),
          std::to_string(std::strlen(s)));
  }
  {
    std::string longStr(1000, 'x');
    check("myStrlen(1000 x 'x')", std::to_string(myStrlen(longStr.c_str())),
          "1000");
  }

  struct Case {
    const char *in;
    const char *out;
  };
  const Case cases[] = {
      {"", ""},
      {"abc", "abc"},
      {"a b c", "abc"},
      {"a  b", "ab"},
      {"   ", ""},
      {" lead and trail ", "leadandtrail"},
      {"привіт світ", "привітсвіт"},
  };
  auto runAll = [&](const char *name, void (*fn)(std::string &)) {
    for (const Case &c : cases) {
      std::string s = c.in;
      fn(s);
      check(std::string(name) + "(\"" + c.in + "\")", s, c.out);
    }
    std::string big;
    for (int i = 0; i < 100000; ++i)
      big += "a "; // 200 000 символів
    auto t0 = std::chrono::steady_clock::now();
    fn(big);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                  std::chrono::steady_clock::now() - t0)
                  .count();
    bool right = big == std::string(100000, 'a');
    std::string verdict = !right    ? "wrong"
                          : ms < 50 ? "ok"
                                    : "slow " + std::to_string(ms) + " ms";
    check(std::string(name) + ": 200 000 chars", verdict, "ok");
  };
  runAll("removeSpaces", removeSpaces);
  runAll("removeSpacesStd", removeSpacesStd);

  std::printf("\n%d / %d passed\n", total - failed, total);
  return failed == 0 ? 0 : 1;
}
