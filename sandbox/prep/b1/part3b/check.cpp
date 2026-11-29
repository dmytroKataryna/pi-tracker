// check.cpp — перевірки для частини 3b. НЕ змінювати. Запуск: sh sandbox/prep/b1/part3b/part3b.sh
#include "radio.h"

#include <chrono>
#include <cstdio>
#include <exception>
#include <functional>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

using namespace std::chrono_literals;

namespace {

int g_failures = 0;

void expect(bool ok, const char *what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
  std::fflush(stdout);  // щоб рядок не загубився, якщо далі все впаде
  if (!ok) {
    ++g_failures;
  }
}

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

bool isCorrupted(std::uint32_t seq) { return seq % 7 == 6; }  // так SDK псує кожен 7-й пакет

// Пакети мають іти підряд: усі seq від 0, крім зіпсованих, без пропусків і повторів,
// і в кожному altitudeCm == 1000 + seq (тобто дані скопійовано цілими).
bool inOrder(const std::vector<Telemetry> &all) {
  std::uint32_t expected = 0;
  for (const Telemetry &t : all) {
    while (isCorrupted(expected)) {
      ++expected;
    }
    if (t.seq != expected) {
      std::printf("      очікувався seq %u, а прийшов %u (пропуск, повтор або сміття)\n", expected, t.seq);
      return false;
    }
    if (t.altitudeCm != 1000 + static_cast<std::int32_t>(t.seq)) {
      std::printf("      seq %u: altitudeCm = %d, а має бути %d (дані зіпсовано)\n", t.seq, t.altitudeCm,
                  1000 + static_cast<std::int32_t>(t.seq));
      return false;
    }
    ++expected;
  }
  return true;
}

void append(std::vector<Telemetry> &to, std::vector<Telemetry> from) {
  to.insert(to.end(), from.begin(), from.end());
}

template <typename R>
void checkNoCopyNoMove() {
  constexpr bool copyable = std::is_copy_constructible_v<R> || std::is_copy_assignable_v<R>;
  constexpr bool movable = std::is_move_constructible_v<R> || std::is_move_assignable_v<R>;
  expect(!copyable, copyable ? "1. Radio не можна копіювати (зараз можна)" : "1. Radio не можна копіювати");
  expect(!movable, movable ? "2. Radio не можна переміщувати (зараз можна)" : "2. Radio не можна переміщувати");
}

}  // namespace

int main() {
  checkNoCopyNoMove<Radio>();

  check("3. start(): пакети приходять, по порядку і цілими (дані скопійовано)", [] {
    Radio radio{"/dev/radio0"};
    radio.start();
    std::this_thread::sleep_for(100ms);
    radio.stop();
    const std::vector<Telemetry> packets = radio.takePackets();
    std::printf("      прийнято %zu пакетів\n", packets.size());
    return packets.size() > 50 && inOrder(packets);
  });

  check("4. зіпсовані пакети відкинуто і пораховано, виняток не вийшов у C-код", [] {
    Radio radio{"/dev/radio0"};
    radio.start();
    std::this_thread::sleep_for(100ms);
    radio.stop();
    const std::vector<Telemetry> packets = radio.takePackets();
    if (packets.empty()) {
      return false;
    }
    std::size_t expectedBad = 0;
    for (std::uint32_t seq = 0; seq <= packets.back().seq; ++seq) {
      expectedBad += isCorrupted(seq) ? 1 : 0;
    }
    const std::size_t bad = radio.badPackets();
    std::printf("      badPackets() = %zu, очікується %zu або %zu\n", bad, expectedBad, expectedBad + 1);
    return bad == expectedBad || bad == expectedBad + 1;
  });

  check("5. takePackets() з іншого потоку під час прийому: нічого не губиться і не дублюється", [] {
    // Гонку не видно щоразу, тому три прогони з різним темпом.
    const std::chrono::microseconds pauses[] = {1000us, 300us, 100us};
    for (const std::chrono::microseconds pause : pauses) {
      Radio radio{"/dev/radio0"};
      radio.start();
      std::vector<Telemetry> all;
      for (int i = 0; i < 300; ++i) {
        std::this_thread::sleep_for(pause);
        append(all, radio.takePackets());
      }
      radio.stop();
      append(all, radio.takePackets());
      std::printf("      пауза %lld мкс: прийнято %zu пакетів\n", static_cast<long long>(pause.count()), all.size());
      if (all.size() < 50 || !inOrder(all)) {
        return false;
      }
    }
    return true;
  });

  check("6. start() двічі → std::runtime_error з \"device busy\"", [] {
    Radio radio{"/dev/radio0"};
    radio.start();
    try {
      radio.start();
    } catch (const std::runtime_error &e) {
      std::printf("      what(): \"%s\"\n", e.what());
      radio.stop();
      return contains(e.what(), "device busy");
    }
    radio.stop();
    return false;
  });

  check("7. stop() можна викликати без start() і кілька разів поспіль", [] {
    Radio radio{"/dev/radio0"};
    radio.stop();
    radio.start();
    radio.stop();
    radio.stop();
    return true;
  });

  check("8. після stop() колбек більше не викликається", [] {
    Radio radio{"/dev/radio0"};
    radio.start();
    std::this_thread::sleep_for(20ms);
    radio.stop();
    radio.takePackets();
    std::this_thread::sleep_for(20ms);
    return radio.takePackets().empty();
  });

  check("9. деструктор сам зупиняє прийом до radio_close (без явного stop())", [] {
    {
      Radio radio{"/dev/radio0"};
      radio.start();
      std::this_thread::sleep_for(20ms);
    }
    Radio again{"/dev/radio0"};
    return true;
  });

  std::printf("\n%s: помилок %d\n", g_failures == 0 ? "ГОТОВО" : "Є ПОМИЛКИ", g_failures);
  std::printf("(Звіт ASan / LeakSanitizer нижче — теж помилка.)\n");
  return g_failures == 0 ? 0 : 1;
}
