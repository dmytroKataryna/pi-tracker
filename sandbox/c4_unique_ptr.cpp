// C4. Свій UniquePtr<T> — спрощений std::unique_ptr.
//
// UniquePtr — ЄДИНИЙ власник об'єкта в купі:
//   - коли UniquePtr знищується, він видаляє свій об'єкт (delete);
//   - копіювати не можна (двоє власників = подвійний delete);
//   - переміщати можна: власність переходить, джерело стає порожнім.
//
// Що дописати (зараз клас компілюється, але нічим не володіє):
//   1) explicit у конструкторі;
//   2) деструктор;
//   3) заборонити копіювання — конструктор копіювання і operator= копіювання;
//   4) переміщення — конструктор і operator=, обидва noexcept;
//   5) release() — віддати вказівник і перестати ним володіти (НЕ видаляти);
//   6) reset(p) — видалити старий об'єкт і взяти p;
//   7) бонус: makeUnique<T>(args...) — сигнатура вже є, допишіть тіло.
//
// Синтаксис-підказка: заборона — "= delete"; переміщення приймає UniquePtr&&.
// Об'єкт Probe рахує, скільки його копій зараз живе (Probe::alive) —
// так тести бачать і витоки, і зайві delete.
//
// Збірка і запуск (Mac):
//   clang++ -std=c++20 -Wall -Wextra -fsanitize=address,undefined
//   sandbox/c4_unique_ptr.cpp -o build/c4_unique_ptr && build/c4_unique_ptr
#include <cstdio>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

template <typename T> class UniquePtr {
public:
  explicit UniquePtr(T *p = nullptr) : ptr_(p) {}
  ~UniquePtr() { delete ptr_; }

  UniquePtr(const UniquePtr &other) = delete;
  UniquePtr &operator=(const UniquePtr &other) = delete;

  UniquePtr(UniquePtr &&other) noexcept { this->ptr_ = other.release(); }
  UniquePtr &operator=(UniquePtr &&other) noexcept {
    this->reset(other.release());
    return *this;
  }

  T *get() const { return ptr_; }
  T &operator*() const { return *ptr_; }
  T *operator->() const { return ptr_; }
  explicit operator bool() const { return ptr_ != nullptr; }

  T *release() {
    T *returnPointer = ptr_;
    ptr_ = nullptr;
    return returnPointer;
  }
  void reset(T *p = nullptr) {
    delete ptr_;
    ptr_ = p;
  }

private:
  T *ptr_;
};

// Бонус: makeUnique<Probe>(42) == UniquePtr<Probe>(new Probe(42))
template <typename T, typename... Args>
UniquePtr<T> makeUnique(Args &&...args) {
  auto t = new T(std::forward<Args>(args)...);
  return UniquePtr<T>(t);
}

// ---------- тести (не змінювати) ----------
struct Probe {
  static inline int alive = 0; // скільки Probe зараз живе
  int value;
  explicit Probe(int v) : value(v) { ++alive; }
  ~Probe() { --alive; }
  Probe(const Probe &) = delete;
  Probe &operator=(const Probe &) = delete;
};

std::string val(const UniquePtr<Probe> &p) {
  return p.get() != nullptr ? std::to_string(p->value) : "null";
}
std::string alive() { return "alive=" + std::to_string(Probe::alive); }

void sink(UniquePtr<Probe> p) { (void)p; } // забирає власність і видаляє

int main() {
  int failed = 0, total = 0;
  auto check = [&](const char *what, const std::string &got,
                   const std::string &expected) {
    ++total;
    bool ok = got == expected;
    if (!ok)
      ++failed;
    std::printf("%-34s %-20s %s\n", what, got.c_str(),
                ok ? "" : ("<-- FAIL, expected " + expected).c_str());
  };
  auto yes = [](bool b) { return std::string(b ? "yes" : "no"); };

  {
    Probe::alive = 0;
    UniquePtr<Probe> p;
    check("default: get, bool", val(p) + (p ? " true" : " false"),
          "null false");
  }
  {
    Probe::alive = 0;
    {
      UniquePtr<Probe> p(new Probe(7));
      check("owns: ->, *",
            std::to_string(p->value) + " " + std::to_string((*p).value), "7 7");
    }
    check("owns: after scope", alive(), "alive=0");
  }
  {
    Probe::alive = 0;
    {
      UniquePtr<Probe> a(new Probe(1));
      UniquePtr<Probe> b(std::move(a));
      check("move ctor: a, b", "a=" + val(a) + " b=" + val(b), "a=null b=1");
    }
    check("move ctor: after scope", alive(), "alive=0");
  }
  {
    Probe::alive = 0;
    {
      UniquePtr<Probe> a(new Probe(1));
      UniquePtr<Probe> b(new Probe(2));
      b = std::move(a);
      check("move =: a, b", "a=" + val(a) + " b=" + val(b), "a=null b=1");
      check("move =: old b deleted", alive(), "alive=1");
    }
    check("move =: after scope", alive(), "alive=0");
  }
  {
    Probe::alive = 0;
    UniquePtr<Probe> p(new Probe(5));
    Probe *raw = p.release();
    check("release: p, raw",
          "p=" + val(p) + " raw=" +
              (raw ? std::to_string(raw->value) : "null") + " " + alive(),
          "p=null raw=5 alive=1");
    delete raw;
  }
  {
    Probe::alive = 0;
    UniquePtr<Probe> p(new Probe(1));
    p.reset(new Probe(2));
    check("reset(new): p", "p=" + val(p) + " " + alive(), "p=2 alive=1");
    p.reset();
    check("reset(): p", "p=" + val(p) + " " + alive(), "p=null alive=0");
  }
  {
    Probe::alive = 0;
    UniquePtr<Probe> a(new Probe(3));
    sink(std::move(a));
    check("sink(std::move(a))", "a=" + val(a) + " " + alive(),
          "a=null alive=0");
  }
  {
    Probe::alive = 0;
    std::vector<UniquePtr<Probe>> v;
    for (int i = 1; i <= 3; ++i)
      v.push_back(UniquePtr<Probe>(new Probe(i)));
    std::string s;
    for (const auto &p : v)
      s += val(p) + " ";
    check("vector<UniquePtr>", s + alive(), "1 2 3 alive=3");
    v.clear();
    check("vector: after clear", alive(), "alive=0");
  }

  using UP = UniquePtr<Probe>;
  check("copy ctor allowed?", yes(std::is_copy_constructible_v<UP>), "no");
  check("copy = allowed?", yes(std::is_copy_assignable_v<UP>), "no");
  check("move ctor noexcept?", yes(std::is_nothrow_move_constructible_v<UP>),
        "yes");
  check("move = noexcept?", yes(std::is_nothrow_move_assignable_v<UP>), "yes");
  check("Probe* -> UP implicitly?", yes(std::is_convertible_v<Probe *, UP>),
        "no");
  check("sizeof(UP) == sizeof(T*)?", yes(sizeof(UP) == sizeof(Probe *)), "yes");

  {
    Probe::alive = 0;
    {
      auto p = makeUnique<Probe>(42);
      check("bonus makeUnique<Probe>(42)", "p=" + val(p) + " " + alive(),
            "p=42 alive=1");
    }
    auto s = makeUnique<std::string>(3, 'x');
    check("bonus makeUnique<string>(3,'x')", s.get() ? *s : "null", "xxx");
  }

  std::printf("\n%d / %d passed\n", total - failed, total);
  return failed == 0 ? 0 : 1;
}
