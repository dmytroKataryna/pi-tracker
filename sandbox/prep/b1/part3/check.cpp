// check.cpp — перевірки для вашого Radio. НЕ змінювати. Запуск: sh sandbox/prep/b1/part3/part3.sh
#include "radio.h"

#include <cstdio>
#include <exception>
#include <functional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

namespace {

int g_failures = 0;

void expect(bool ok, const char *what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
  std::fflush(stdout);  // щоб рядок не загубився, якщо SDK далі викличе abort()
  if (!ok) {
    ++g_failures;
  }
}

// Запускає перевірку; якщо вилетів неочікуваний виняток — це FAIL, а не падіння програми.
void check(const char *what, const std::function<bool()> &body) {
  try {
    expect(body(), what);
  } catch (const std::exception &e) {
    std::printf("FAIL  %s\n      неочікуваний виняток: %s\n", what, e.what());
    std::fflush(stdout);
    ++g_failures;
  }
}

bool contains(const std::string &text, const char *part) { return text.find(part) != std::string::npos; }

// Шаблон потрібен, щоб if constexpr справді відкидав гілку: поза шаблоном
// компілюються обидві, і код з переміщенням не зібрався б для непереміщуваного R.
template <typename R>
void checkCopyAndMove() {
  if constexpr (std::is_copy_constructible_v<R> || std::is_copy_assignable_v<R>) {
    expect(false, "5. Radio не можна копіювати (зараз можна)");
  } else {
    expect(true, "5. Radio не можна копіювати");
  }

  if constexpr (std::is_move_constructible_v<R>) {
    check("6. переміщення: пристрій переходить до нового об'єкта і закривається один раз", [] {
      bool ok = false;
      {
        R a{"/dev/radio0"};
        R b{std::move(a)};
        ok = b.firmwareVersion() == "radio-fw 2.4.1";
      }
      R again{"/dev/radio0"};
      return ok;
    });
  } else {
    expect(false, "6. переміщення: Radio зараз не переміщується");
  }
}

}  // namespace

int main() {
  check("1. неіснуючий пристрій → std::runtime_error з текстом від radio_strerror", [] {
    try {
      Radio radio{"/dev/radio9"};
    } catch (const std::runtime_error &e) {
      std::printf("      what(): \"%s\"\n", e.what());
      return contains(e.what(), "no such device");
    }
    return false;
  });

  check("2. firmwareVersion() повертає \"radio-fw 2.4.1\"", [] {
    Radio radio{"/dev/radio0"};
    return radio.firmwareVersion() == "radio-fw 2.4.1";
  });

  check("3. поки Radio живий, другий відкрити не можна → \"device busy\"", [] {
    Radio first{"/dev/radio0"};
    try {
      Radio second{"/dev/radio0"};
    } catch (const std::runtime_error &e) {
      return contains(e.what(), "device busy");
    }
    return false;
  });

  check("4. після знищення Radio пристрій закрито — його можна відкрити знову", [] {
    { Radio first{"/dev/radio0"}; }
    Radio second{"/dev/radio0"};
    return true;
  });

  checkCopyAndMove<Radio>();

  std::printf("\n%s: помилок %d\n", g_failures == 0 ? "ГОТОВО" : "Є ПОМИЛКИ", g_failures);
  std::printf("(Якщо нижче з'явиться звіт LeakSanitizer — це теж помилка: пам'ять не звільнено.)\n");
  return g_failures == 0 ? 0 : 1;
}
