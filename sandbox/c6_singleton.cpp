// C6. Потокобезпечний Singleton.
//
// Config — налаштування, які читаються один раз (тут імітація: 50 мс) і далі
// потрібні всім потокам. Аналог у Kotlin — object Config { ... } або by lazy.
//
// Зараз instance() написана "по-простому", як часто пишуть у Java без
// synchronized. Що зробити:
//   1) запустіть тести і поясніть, чому Config створюється кілька разів;
//   2) перепишіть instance() так, щоб об'єкт створювався рівно один раз,
//      без new і без std::mutex (згадайте function-local static з B7);
//   3) зробіть так, щоб ніхто, крім instance(), не міг створити Config
//      і щоб його не можна було скопіювати чи перемістити.
//
// Тести запускають 8 потоків одночасно, і кожен викликає Config::instance().
//
// Збірка і запуск (Mac):
//   clang++ -std=c++20 -Wall -Wextra -fsanitize=address,undefined
//   sandbox/c6_singleton.cpp -o build/c6_singleton && build/c6_singleton
// Бонус: зберіть ще раз з -fsanitize=thread замість address,undefined
// і подивіться, що скаже TSan про стару і про нову версію.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <latch>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

class Config {
public:
  static Config &instance() {
    static Config instance = Config();
    return instance;
  }

  Config(const Config &other) = delete;
  Config &operator=(const Config &other) = delete;

  int fps() const { return fps_; }

  static inline std::atomic<int> created{0}; // для тестів: скільки разів
                                             // відпрацював конструктор

private:
  Config() {
    ++created;
    std::this_thread::sleep_for(
        std::chrono::milliseconds(50)); // "читаємо файл"
    fps_ = 30;
  }

  int fps_ = 0;
};

// ---------- тести (не змінювати) ----------
int main() {
  int failed = 0, total = 0;
  auto check = [&](const char *what, const std::string &got,
                   const std::string &expected) {
    ++total;
    bool ok = got == expected;
    if (!ok)
      ++failed;
    std::printf("%-32s %-12s %s\n", what, got.c_str(),
                ok ? "" : ("<-- FAIL, expected " + expected).c_str());
  };
  auto yes = [](bool b) { return std::string(b ? "yes" : "no"); };

  constexpr int kThreads = 8;
  std::vector<const Config *> seen(kThreads, nullptr);
  std::latch start(kThreads); // усі потоки стартують одночасно
  {
    std::vector<std::thread> threads;
    for (int i = 0; i < kThreads; ++i) {
      threads.emplace_back([&, i] {
        start.arrive_and_wait();
        seen[i] = &Config::instance();
      });
    }
    for (auto &t : threads)
      t.join();
  }
  check("8 threads: constructor ran", std::to_string(Config::created) + "x",
        "1x");
  bool same = true;
  for (const Config *p : seen)
    same = same && p == seen[0];
  check("8 threads: same object?", yes(same), "yes");
  check("instance().fps()", std::to_string(Config::instance().fps()), "30");
  check("2nd call: constructor ran", std::to_string(Config::created) + "x",
        "1x");

  check("Config c; allowed?", yes(std::is_default_constructible_v<Config>),
        "no");
  check("copy allowed?", yes(std::is_copy_constructible_v<Config>), "no");
  check("copy = allowed?", yes(std::is_copy_assignable_v<Config>), "no");
  check("move allowed?", yes(std::is_move_constructible_v<Config>), "no");

  std::printf("\n%d / %d passed\n", total - failed, total);
  return failed == 0 ? 0 : 1;
}
