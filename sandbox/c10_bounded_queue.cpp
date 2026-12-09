// C10. Producer-consumer: обмежена черга на condition_variable — з голови.
//
// Класичне завдання "напишіть на дошці". BlockingQueue у проєкті ви вже
// писали; тут те саме, але БЕЗ підглядання в
// include/pi_tracker/blocking_queue.h. Java: ArrayBlockingQueue — push = put,
// pop = take.
//
//   виробники ──push──► [ 1 2 3 . . ] ──pop──► споживачі
//                        capacity = 5
//
//   push(value): черга повна   → ЧЕКАТИ (спати, не крутитися в циклі),
//                поки хтось не забере. Повертає false, якщо черга закрита.
//   pop():       черга порожня → ЧЕКАТИ, поки хтось не покладе.
//                Закрита й порожня → std::nullopt. Закрита, але є елементи →
//                спершу віддати їх.
//   close():     більше нічого не приймаємо; розбудити ВСІХ, хто чекає
//                (і в push, і в pop).
//   size():      скільки зараз у черзі.
//
// Поля вже оголошено, треба дописати чотири методи.
// Тип T може бути таким, що не копіюється (тест з unique_ptr).
//
// Збірка і запуск (Mac):
//   clang++ -std=c++20 -g -Wall -Wextra -fsanitize=address,undefined
//   sandbox/c10_bounded_queue.cpp -o build/c10 && build/c10
// Багатопотоковий код перевіряємо ще й TSan (окрема збірка):
//   clang++ -std=c++20 -g -O1 -fsanitize=thread
//   sandbox/c10_bounded_queue.cpp -o build/c10_tsan && build/c10_tsan
// Якщо тест зависне (deadlock), сторож через 10 с надрукує HANG і завершить
// програму.
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

template <typename T> class BoundedQueue {
public:
  explicit BoundedQueue(std::size_t capacity) : capacity_(capacity) {}
  BoundedQueue(const BoundedQueue &) = delete;
  BoundedQueue &operator=(const BoundedQueue &) = delete;

  bool push(T value) {
    std::unique_lock lock(m_);

    notFull_.wait(lock,
                  [this] { return closed_ || items_.size() < capacity_; });

    if (!closed_) {
      items_.push_back(std::move(value));
      notEmpty_.notify_one();
      return true;
    }

    return false;
  }

  std::optional<T> pop() {
    std::unique_lock lock(m_);

    notEmpty_.wait(lock, [this] { return closed_ || items_.size() != 0; });

    if (closed_ && items_.empty()) {
      return std::nullopt;
    }

    T e = std::move(items_.front());
    items_.pop_front();
    notFull_.notify_one();
    return e;
  }

  void close() {
    {
      std::lock_guard lock(m_);
      closed_ = true;
    }
    notEmpty_.notify_all();
    notFull_.notify_all();
  }

  std::size_t size() const {
    std::lock_guard lock(m_);
    return items_.size();
  }

private:
  const std::size_t capacity_;
  std::deque<T> items_;
  bool closed_ = false;
  mutable std::mutex m_;             // mutable — щоб лочити і в const size()
  std::condition_variable notEmpty_; // тут чекає pop
  std::condition_variable notFull_;  // тут чекає push
};

// ---------- тести (не змінювати) ----------
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

std::atomic<const char *> g_test{"start"};
std::atomic<int> g_testNo{0};

void startWatchdog() {
  std::thread([] {
    int last = -1;
    auto since = Clock::now();
    for (;;) {
      std::this_thread::sleep_for(50ms);
      int now = g_testNo.load();
      if (now != last) {
        last = now;
        since = Clock::now();
      } else if (Clock::now() - since > 10s) {
        std::printf("%-34s HANG: завис більше ніж на 10 с\n", g_test.load());
        std::fflush(stdout);
        std::_Exit(2);
      }
    }
  }).detach();
}
void begin(const char *name) {
  g_test = name;
  ++g_testNo;
}
long msSince(Clock::time_point t0) {
  return (long)std::chrono::duration_cast<std::chrono::milliseconds>(
             Clock::now() - t0)
      .count();
}
std::string str(const std::optional<int> &v) {
  return v ? std::to_string(*v) : "nullopt";
}
std::string yes(bool b) { return b ? "yes" : "no"; }

int main() {
  startWatchdog();
  int failed = 0, total = 0;
  auto check = [&](const char *what, const std::string &got,
                   const std::string &expected) {
    ++total;
    bool ok = got == expected;
    if (!ok)
      ++failed;
    std::printf("%-34s %-24s %s\n", what, got.c_str(),
                ok ? "" : ("<-- FAIL, expected " + expected).c_str());
    std::fflush(stdout);
  };

  begin("FIFO, one thread");
  {
    BoundedQueue<int> q(5);
    bool p = q.push(1) && q.push(2) && q.push(3);
    std::string got = "push=" + yes(p) + " size=" + std::to_string(q.size());
    got += " " + str(q.pop()) + " " + str(q.pop()) + " " + str(q.pop());
    got += " size=" + std::to_string(q.size());
    check("FIFO, one thread", got, "push=yes size=3 1 2 3 size=0");
  }

  begin("pop waits for push");
  {
    BoundedQueue<int> q(5);
    std::optional<int> got;
    long waited = 0;
    std::thread consumer([&] {
      auto t0 = Clock::now();
      got = q.pop();
      waited = msSince(t0);
    });
    std::this_thread::sleep_for(200ms);
    q.push(42);
    consumer.join();
    check("pop waits for push", str(got) + " waited=" + yes(waited >= 150),
          "42 waited=yes");
  }

  begin("pop sleeps, does not spin");
  {
    BoundedQueue<int> q(5);
    std::optional<int> got;
    std::thread consumer([&] { got = q.pop(); });
    std::this_thread::sleep_for(50ms); // споживач уже чекає в pop
    std::clock_t c0 = std::clock();    // процесорний час усього процесу
    std::this_thread::sleep_for(300ms);
    long cpuMs = (long)((std::clock() - c0) * 1000 / CLOCKS_PER_SEC);
    q.push(7);
    consumer.join();
    std::string verdict =
        cpuMs < 100 ? "ok" : "spin " + std::to_string(cpuMs) + " ms CPU";
    check("pop sleeps, does not spin", str(got) + " " + verdict, "7 ok");
  }

  begin("push waits when full");
  {
    BoundedQueue<int> q(2);
    q.push(1);
    q.push(2);
    std::atomic<bool> done{false};
    std::thread producer([&] {
      q.push(3);
      done = true;
    });
    std::this_thread::sleep_for(200ms);
    bool blocked = !done;
    std::string got = "blocked=" + yes(blocked) + " " + str(q.pop());
    producer.join();
    got += " " + str(q.pop()) + " " + str(q.pop());
    check("push waits when full", got, "blocked=yes 1 2 3");
  }

  begin("close wakes waiting pop");
  {
    BoundedQueue<int> q(2);
    std::optional<int> got = 0;
    long waited = 0;
    std::thread consumer([&] {
      auto t0 = Clock::now();
      got = q.pop();
      waited = msSince(t0);
    });
    std::this_thread::sleep_for(100ms);
    q.close();
    consumer.join();
    check("close wakes waiting pop", str(got) + " waited=" + yes(waited >= 50),
          "nullopt waited=yes");
  }

  begin("close: give the rest first");
  {
    BoundedQueue<int> q(5);
    q.push(1);
    q.push(2);
    q.close();
    std::string got = str(q.pop()) + " " + str(q.pop()) + " " + str(q.pop());
    check("close: give the rest first", got, "1 2 nullopt");
  }

  begin("push after close");
  {
    BoundedQueue<int> q(5);
    q.close();
    bool p = q.push(1);
    check("push after close",
          "push=" + yes(p) + " size=" + std::to_string(q.size()),
          "push=no size=0");
  }

  begin("close wakes waiting push");
  {
    BoundedQueue<int> q(1);
    q.push(1);
    bool p = true;
    long waited = 0;
    std::thread producer([&] {
      auto t0 = Clock::now();
      p = q.push(2);
      waited = msSince(t0);
    });
    std::this_thread::sleep_for(100ms);
    q.close();
    producer.join();
    check("close wakes waiting push",
          "push=" + yes(p) + " waited=" + yes(waited >= 50),
          "push=no waited=yes");
  }

  begin("move-only type (unique_ptr)");
  {
    BoundedQueue<std::unique_ptr<int>> q(2);
    q.push(std::make_unique<int>(7));
    auto p = q.pop();
    check("move-only type (unique_ptr)",
          (p && *p) ? std::to_string(**p) : "none", "7");
  }

  begin("4 producers x 10000, 4 consumers");
  {
    constexpr int kProducers = 4, kConsumers = 4, kPerProducer = 10000;
    constexpr int kTotal = kProducers * kPerProducer;
    BoundedQueue<int> q(8);
    std::vector<std::atomic<int>> seen(kTotal); // скільки разів бачили число
    std::vector<std::thread> producers, consumers;
    for (int c = 0; c < kConsumers; ++c) {
      consumers.emplace_back([&] {
        while (auto v = q.pop()) {
          if (*v >= 0 && *v < kTotal)
            ++seen[*v];
        }
      });
    }
    for (int p = 0; p < kProducers; ++p) {
      producers.emplace_back([&, p] {
        for (int i = 0; i < kPerProducer; ++i)
          q.push(p * kPerProducer + i);
      });
    }
    for (auto &t : producers)
      t.join();
    q.close();
    for (auto &t : consumers)
      t.join();
    int got = 0, dup = 0, lost = 0;
    for (auto &s : seen) {
      int n = s.load();
      got += n;
      if (n > 1)
        ++dup;
      if (n == 0)
        ++lost;
    }
    check("4 producers x 10000, 4 consumers",
          "items=" + std::to_string(got) + " dup=" + std::to_string(dup) +
              " lost=" + std::to_string(lost),
          "items=40000 dup=0 lost=0");
  }

  std::printf("\n%d / %d passed\n", total - failed, total);
  return failed == 0 ? 0 : 1;
}
