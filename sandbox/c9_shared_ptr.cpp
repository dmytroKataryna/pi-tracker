// C9. Свій SharedPtr<T> (+ WeakPtr<T>) — спрощені std::shared_ptr / weak_ptr.
//
// Кілька SharedPtr можуть володіти ОДНИМ об'єктом. Скільки їх — зберігається
// в спільному "блоці керування" (ControlBlock), який теж живе в купі:
//
//   a ──┐                      ┌──► Probe(1)
//   b ──┼──► ControlBlock ─────┘    (об'єкт)
//   c ──┘    strong = 3, weak = 0
//
// strong — скільки SharedPtr володіють об'єктом. Коли стає 0 — delete об'єкт.
// weak   — скільки WeakPtr за ним спостерігають (не володіють!).
// Сам ControlBlock видаляється, коли strong == 0 І weak == 0.
//
// Що дописати в SharedPtr:
//   1) конструктор із T*: explicit; якщо p != nullptr — створити ControlBlock;
//   2) деструктор: --strong; якщо 0 — delete об'єкт (і блок, якщо weak == 0);
//   3) копіювання: поділити той самий об'єкт і блок, ++strong;
//      operator= — спершу відпустити свій старий об'єкт; a = a нічого не ламає;
//   4) переміщення (noexcept): забрати ptr_ і cb_, джерело обнулити,
//      лічильник НЕ змінюється;
//   5) reset() — відпустити свій об'єкт і стати порожнім; use_count().
// WeakPtr:
//   6) конструктор із SharedPtr: запам'ятати ptr_ і cb_, ++weak;
//      деструктор: --weak; якщо strong == 0 і weak == 0 — видалити блок;
//   7) expired() — чи об'єкт уже видалено; lock() — якщо живий, ++strong
//      і повернути SharedPtr (для цього є приватний конструктор нижче).
// Бонус: останній тест копіює один SharedPtr із 8 потоків одночасно.
//
// Збірка і запуск (Mac):
//   clang++ -std=c++20 -g -Wall -Wextra -fsanitize=address,undefined
//   sandbox/c9_shared_ptr.cpp -o build/c9_shared_ptr && build/c9_shared_ptr
#include <atomic>
#include <cstdio>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

// atomic, бо бонус-тест копіює один SharedPtr із 8 потоків одночасно.
// Зі звичайним long "++strong" = прочитати, додати, записати — два потоки
// можуть прочитати те саме число, і один інкремент загубиться (B8, частина 2).
struct ControlBlock {
  std::atomic<long> strong = 1;  // скільки SharedPtr володіють об'єктом
  std::atomic<long> weak = 0;    // скільки WeakPtr спостерігають
};

template <typename T> class WeakPtr;

template <typename T> class SharedPtr {
public:
  SharedPtr() = default;

  // Єдине місце, де народжується блок. Для nullptr блоку немає (count=0).
  explicit SharedPtr(T *p) : ptr_(p) {
    if (p) {
      cb_ = new ControlBlock();
    }
  }

  // Деструктор і reset() роблять одне й те саме — "вийти з кімнати".
  ~SharedPtr() { release(); }

  // Копія: НЕ створює новий блок, а бере ті самі дві адреси і ++strong.
  SharedPtr(const SharedPtr &other) : ptr_(other.ptr_), cb_(other.cb_) {
    if (cb_) { // копія порожнього — теж порожня
      ++cb_->strong;
    }
  }

  // c = a:  1) відпустити СВОЄ старе;  2) стати ще одним власником чужого.
  SharedPtr &operator=(const SharedPtr &other) {
    if (this == &other) { // a = a: інакше release() міг би видалити об'єкт,
      return *this;       // а потім ми б "копіювали" з порожнечі
    }
    release();
    ptr_ = other.ptr_;
    cb_ = other.cb_;
    if (cb_) {
      ++cb_->strong;
    }
    return *this;
  }

  // Переміщення: один власник пішов, один прийшов — strong НЕ змінюється,
  // нічого не видаляється. Лише забрати адреси й обнулити джерело.
  SharedPtr(SharedPtr &&other) noexcept : ptr_(other.ptr_), cb_(other.cb_) {
    other.ptr_ = nullptr;
    other.cb_ = nullptr;
  }

  // c = std::move(b):  1) відпустити СВОЄ старе;  2) забрати адреси з b.
  SharedPtr &operator=(SharedPtr &&other) noexcept {
    if (this == &other) {
      return *this;
    }
    release();
    ptr_ = other.ptr_;
    cb_ = other.cb_;
    other.ptr_ = nullptr;
    other.cb_ = nullptr;
    return *this;
  }

  void reset() { release(); }

  long use_count() const {
    if (cb_) {
      return cb_->strong; // atomic<long> → long: атомарне читання
    }
    return 0;
  }

  T *get() const { return ptr_; }
  T &operator*() const { return *ptr_; }
  T *operator->() const { return ptr_; }
  explicit operator bool() const { return ptr_ != nullptr; }

private:
  friend class WeakPtr<T>;
  // Для WeakPtr::lock(): strong уже збільшено, тут лічильники не чіпаємо.
  SharedPtr(T *p, ControlBlock *cb) : ptr_(p), cb_(cb) {}

  // "Вийти з кімнати". private: ззовні його викликати не можна.
  //   спільне (об'єкт, блок)  — видалити лише за умовою;
  //   своє (ptr_, cb_)         — забути ЗАВЖДИ.
  void release() {
    if (!cb_) { // порожній — нічим не володіємо
      return;
    }
    // Результат "--" беремо одразу, а не перечитуємо strong окремо:
    // між двома читаннями інший потік міг би його змінити.
    if (--cb_->strong == 0) { // я був останнім власником
      delete ptr_;
      if (cb_->weak == 0) { // і ніхто не спостерігає
        delete cb_;
      }
    }
    ptr_ = nullptr;
    cb_ = nullptr;
  }

  T *ptr_ = nullptr;
  ControlBlock *cb_ = nullptr;
};

template <typename T> class WeakPtr {
public:
  WeakPtr() = default;

  // Спостерігач: запам'ятати адреси, ++weak. strong не чіпаємо — не володіємо.
  // (sp.ptr_ і sp.cb_ — private у SharedPtr, але там є friend class WeakPtr<T>.)
  WeakPtr(const SharedPtr<T> &sp) : ptr_(sp.ptr_), cb_(sp.cb_) {
    if (cb_) {
      ++cb_->weak;
    }
  }
  WeakPtr(const WeakPtr &) = delete; // для простоти WeakPtr не копіюємо
  WeakPtr &operator=(const WeakPtr &) = delete;

  // Останній спостерігач видаляє блок, якщо власників уже немає.
  // (Сам об'єкт тут НЕ видаляємо — його вже видалив останній SharedPtr.)
  ~WeakPtr() {
    if (!cb_) {
      return;
    }
    if (--cb_->weak == 0 && cb_->strong == 0) {
      delete cb_;
    }
  }

  // Блок живий, поки є хоч один WeakPtr, тому strong можна безпечно прочитати,
  // навіть коли об'єкт уже видалено. Саме для цього блок окремий від об'єкта.
  bool expired() const { return cb_ == nullptr || cb_->strong == 0; }

  // Живий → стати ще одним власником. Помер → порожній SharedPtr.
  // (Спрощення: між expired() і ++ інший потік міг би видалити об'єкт;
  //  std::weak_ptr::lock робить перевірку й ++ одним атомарним кроком.)
  SharedPtr<T> lock() const {
    if (expired()) {
      return SharedPtr<T>();
    }
    ++cb_->strong;
    return SharedPtr<T>(ptr_, cb_);
  }

private:
  T *ptr_ = nullptr;
  ControlBlock *cb_ = nullptr;
};

// ---------- тести (не змінювати) ----------
struct Probe {
  static inline int alive = 0; // скільки Probe зараз живе
  int value;
  explicit Probe(int v) : value(v) { ++alive; }
  ~Probe() { --alive; }
  Probe(const Probe &) = delete;
  Probe &operator=(const Probe &) = delete;
};

std::string val(const SharedPtr<Probe> &p) {
  return p.get() != nullptr ? std::to_string(p->value) : "null";
}
std::string cnt(const SharedPtr<Probe> &p) {
  return "count=" + std::to_string(p.use_count());
}
std::string alive() { return "alive=" + std::to_string(Probe::alive); }

int main() {
  int failed = 0, total = 0;
  auto check = [&](const char *what, const std::string &got,
                   const std::string &expected) {
    ++total;
    bool ok = got == expected;
    if (!ok)
      ++failed;
    std::printf("%-30s %-26s %s\n", what, got.c_str(),
                ok ? "" : ("<-- FAIL, expected " + expected).c_str());
  };
  auto yes = [](bool b) { return std::string(b ? "yes" : "no"); };

  Probe::alive = 0;
  {
    SharedPtr<Probe> p;
    SharedPtr<Probe> n(nullptr);
    check("empty, nullptr", cnt(p) + " " + cnt(n), "count=0 count=0");
  }
  {
    SharedPtr<Probe> a(new Probe(1));
    check("one owner", val(a) + " " + cnt(a) + " " + alive(),
          "1 count=1 alive=1");
    {
      SharedPtr<Probe> b = a;
      check("copy ctor: a, b",
            cnt(a) + " " + cnt(b) + " same=" + yes(a.get() == b.get()),
            "count=2 count=2 same=yes");
    }
    check("copy ctor: b died", cnt(a) + " " + alive(), "count=1 alive=1");
  }
  check("last owner died", alive(), "alive=0");

  Probe::alive = 0;
  {
    SharedPtr<Probe> a(new Probe(1));
    SharedPtr<Probe> c(new Probe(2));
    c = a;
    check("copy =: old c deleted", val(c) + " " + cnt(a) + " " + alive(),
          "1 count=2 alive=1");
    SharedPtr<Probe> &alias = a;
    a = alias;
    check("copy =: a = a", cnt(a) + " " + alive(), "count=2 alive=1");
  }
  check("copy =: after scope", alive(), "alive=0");

  Probe::alive = 0;
  {
    SharedPtr<Probe> a(new Probe(1));
    SharedPtr<Probe> b = std::move(a);
    check("move ctor", "a=" + val(a) + " b=" + val(b) + " " + cnt(b),
          "a=null b=1 count=1");
    SharedPtr<Probe> c(new Probe(3));
    c = std::move(b);
    check("move =: old c deleted",
          "b=" + val(b) + " c=" + val(c) + " " + cnt(c) + " " + alive(),
          "b=null c=1 count=1 alive=1");
  }
  check("move: after scope", alive(), "alive=0");

  Probe::alive = 0;
  {
    SharedPtr<Probe> a(new Probe(1));
    SharedPtr<Probe> b = a;
    a.reset();
    check("reset(): not last", "a=" + val(a) + " " + cnt(b) + " " + alive(),
          "a=null count=1 alive=1");
    b.reset();
    check("reset(): last", "b=" + val(b) + " " + alive(), "b=null alive=0");
  }

  Probe::alive = 0;
  {
    SharedPtr<Probe> a(new Probe(1));
    std::vector<SharedPtr<Probe>> v(10, a);
    check("vector of 10 copies", cnt(a), "count=11");
    v.clear();
    check("vector cleared", cnt(a) + " " + alive(), "count=1 alive=1");
  }

  using SP = SharedPtr<Probe>;
  check("Probe* -> SP implicitly?", yes(std::is_convertible_v<Probe *, SP>),
        "no");
  check("move ctor noexcept?", yes(std::is_nothrow_move_constructible_v<SP>),
        "yes");

  Probe::alive = 0;
  {
    SharedPtr<Probe> a(new Probe(1));
    WeakPtr<Probe> w(a);
    check("weak: does not own", cnt(a) + " expired=" + yes(w.expired()),
          "count=1 expired=no");
    {
      SharedPtr<Probe> locked = w.lock();
      check("weak: lock() while alive", val(locked) + " " + cnt(a),
            "1 count=2");
    }
    a.reset();
    check("weak: owners gone", alive() + " expired=" + yes(w.expired()),
          "alive=0 expired=yes");
    check("weak: lock() after", val(w.lock()), "null");
  }
  {
    WeakPtr<Probe> w;
    check("weak: empty", "expired=" + yes(w.expired()) + " " + val(w.lock()),
          "expired=yes null");
  }

  Probe::alive = 0;
  {
    SharedPtr<Probe> shared(new Probe(1));
    std::vector<std::thread> threads;
    for (int t = 0; t < 8; ++t) {
      threads.emplace_back([&shared] {
        for (int i = 0; i < 100000; ++i) {
          [[maybe_unused]] SharedPtr<Probe> copy(shared);
        }
      });
    }
    for (auto &t : threads)
      t.join();
    check("bonus: 8 threads x 100k copies", cnt(shared) + " " + alive(),
          "count=1 alive=1");
  }

  std::printf("\n%d / %d passed\n", total - failed, total);
  return failed == 0 ? 0 : 1;
}
