// C8. Свій Vector<T> і правило п'яти (rule of five).
//
// Vector сам володіє буфером у купі (data_ = new T[capacity_]), тому
// компілятор НЕ може правильно скопіювати його сам: згенерована копія
// скопіювала б лише вказівник (два власники одного буфера, як у C4).
//
// Що дописати:
//   1) деструктор — звільнити буфер (new T[] ↔ delete[]);
//   2) push_back — якщо місця немає, вирости вдвічі (0 → 1 → 2 → 4 → 8 ...):
//      новий буфер, скопіювати старі елементи, звільнити старий буфер;
//   3) конструктор копіювання — ГЛИБОКА копія: свій буфер, свої елементи;
//   4) operator= копіювання — те саме, але в об'єкта вже є старий буфер,
//      і a = a не має нічого зламати;
//   5) конструктор переміщення — забрати буфер, джерело залишити порожнім;
//   6) operator= переміщення — звільнити свій старий буфер, забрати чужий.
//   Обидва переміщення — noexcept.
//
// Probe рахує, скільки його об'єктів зараз живе (як у C4): після кінця
// блоку має бути alive=0, інакше якийсь буфер не звільнено.
//
// Збірка і запуск (Mac):
//   clang++ -std=c++20 -Wall -Wextra -fsanitize=address,undefined
//   sandbox/c8_vector.cpp -o build/c8_vector && build/c8_vector
#include <cstddef>
#include <cstdio>
#include <string>
#include <type_traits>
#include <utility>

template <typename T> class Vector {
public:
  Vector() = default;

  ~Vector() { delete[] data_; }

  Vector(const Vector &other) {
    if (this != &other) {
      data_ = new T[other.capacity_];
      size_ = other.size_;
      capacity_ = other.capacity_;

      for (std::size_t i = 0; i < other.size_; i++) {
        data_[i] = other.data_[i];
      }
    }
  }

  Vector &operator=(const Vector &other) {
    if (this == &other) {
      return *this;
    }

    T *temp = new T[other.capacity_];
    for (std::size_t i = 0; i < other.size_; i++) {
      temp[i] = other.data_[i];
    }

    delete[] data_;

    size_ = other.size_;
    capacity_ = other.capacity_;
    data_ = temp;

    return *this;
  }

  Vector(Vector &&other) noexcept {
    size_ = other.size_;
    capacity_ = other.capacity_;
    data_ = other.data_;
    other.data_ = nullptr;
    other.size_ = 0;
    other.capacity_ = 0;
  }

  Vector &operator=(Vector &&other) noexcept {
     if (this == &other) {
      return *this;
    }
    delete[] data_;
    size_ = other.size_;
    capacity_ = other.capacity_;
    data_ = other.data_;
    other.data_ = nullptr;
    other.size_ = 0;
    other.capacity_ = 0;
    return *this;
  }

  void push_back(const T &value) {
    if (size_ < capacity_) {
      data_[size_] = value;
      size_ = size_ + 1;
    } else {
      if (capacity_ == 0) {
        capacity_ = 1;
      } else {
        capacity_ = capacity_ * 2;
      }

      T *newData = new T[capacity_];
      for (std::size_t i = 0; i < size_; i++) {
        newData[i] = data_[i];
      }
      newData[size_] = value;
      size_ = size_ + 1;

      delete[] data_;
      data_ = newData;
    }
  }

  T &operator[](std::size_t i) { return data_[i]; }
  const T &operator[](std::size_t i) const { return data_[i]; }
  std::size_t size() const { return size_; }
  std::size_t capacity() const { return capacity_; }

private:
  std::size_t size_ = 0;
  std::size_t capacity_ = 0;
  T *data_ = nullptr;
};

// ---------- тести (не змінювати) ----------
struct Probe {
  static inline int alive = 0; // скільки Probe зараз живе
  int value = 0;
  Probe() { ++alive; }
  Probe(int v) : value(v) { ++alive; }
  Probe(const Probe &o) : value(o.value) { ++alive; }
  Probe &operator=(const Probe &) = default;
  ~Probe() { --alive; }
};

template <typename T> std::string str(const Vector<T> &v) {
  std::string s;
  for (std::size_t i = 0; i < v.size(); ++i) {
    if constexpr (std::is_same_v<T, std::string>)
      s += v[i].substr(0, 3);
    else
      s += std::to_string(v[i]);
    if (i + 1 < v.size())
      s += " ";
  }
  return "[" + s + "]";
}

int main() {
  int failed = 0, total = 0;
  auto check = [&](const char *what, const std::string &got,
                   const std::string &expected) {
    ++total;
    bool ok = got == expected;
    if (!ok)
      ++failed;
    std::printf("%-30s %-24s %s\n", what, got.c_str(),
                ok ? "" : ("<-- FAIL, expected " + expected).c_str());
  };
  auto alive = [] { return "alive=" + std::to_string(Probe::alive); };

  {
    Vector<int> v;
    check("empty", str(v) + " cap=" + std::to_string(v.capacity()), "[] cap=0");
  }
  {
    Vector<int> v;
    std::string caps;
    for (int i = 1; i <= 9; ++i) {
      v.push_back(i);
      caps += std::to_string(v.capacity()) + " ";
    }
    check("push_back 1..9", str(v), "[1 2 3 4 5 6 7 8 9]");
    check("capacity after each", caps, "1 2 4 4 8 8 8 8 16 ");
  }
  {
    Vector<int> a;
    for (int i = 1; i <= 3; ++i)
      a.push_back(i);
    Vector<int> b = a;
    if (b.size() > 0)
      b[0] = 100;
    check("copy ctor: deep", "a=" + str(a) + " b=" + str(b),
          "a=[1 2 3] b=[100 2 3]");
  }
  {
    Vector<int> a, b;
    for (int i = 1; i <= 3; ++i)
      a.push_back(i);
    b.push_back(9);
    b = a;
    if (b.size() > 0)
      b[0] = 100;
    check("copy =: deep", "a=" + str(a) + " b=" + str(b),
          "a=[1 2 3] b=[100 2 3]");
  }
  {
    Vector<int> a;
    for (int i = 1; i <= 3; ++i)
      a.push_back(i);
    Vector<int> &alias = a;
    a = alias;
    check("copy =: a = a", str(a), "[1 2 3]");
  }
  {
    Vector<int> a;
    for (int i = 1; i <= 3; ++i)
      a.push_back(i);
    Vector<int> b = std::move(a);
    check("move ctor", "a=" + str(a) + " b=" + str(b), "a=[] b=[1 2 3]");
  }
  {
    Vector<int> a, b;
    for (int i = 1; i <= 3; ++i)
      a.push_back(i);
    b.push_back(9);
    b = std::move(a);
    check("move =", "a=" + str(a) + " b=" + str(b), "a=[] b=[1 2 3]");
  }
  {
    Vector<std::string> a;
    for (const char *w : {"one", "two", "six"})
      a.push_back(std::string(w) + std::string(40, '.'));
    Vector<std::string> b = a;
    if (b.size() > 1)
      b[1] = "XYZ";
    check("Vector<string> copy", "a=" + str(a) + " b=" + str(b),
          "a=[one two six] b=[one XYZ six]");
  }

  Probe::alive = 0;
  {
    Vector<Probe> v;
    for (int i = 0; i < 9; ++i)
      v.push_back(Probe(i));
  }
  check("Probe: growth, after scope", alive(), "alive=0");
  {
    Vector<Probe> a;
    a.push_back(Probe(1));
    [[maybe_unused]] Vector<Probe> b = a;
  }
  check("Probe: copy ctor, after", alive(), "alive=0");
  {
    Vector<Probe> a, b;
    a.push_back(Probe(1));
    b.push_back(Probe(2));
    b = a;
  }
  check("Probe: copy =, after", alive(), "alive=0");
  {
    Vector<Probe> a, b;
    a.push_back(Probe(1));
    b.push_back(Probe(2));
    b = std::move(a);
  }
  check("Probe: move =, after", alive(), "alive=0");

  using V = Vector<int>;
  check("move ctor noexcept?",
        std::is_nothrow_move_constructible_v<V> ? "yes" : "no", "yes");
  check("move = noexcept?", std::is_nothrow_move_assignable_v<V> ? "yes" : "no",
        "yes");

  {
    Vector<std::string> v;
    v.push_back(std::string(40, 'a'));
    v.push_back(std::string(40, 'b')); // тепер size == capacity == 2
    if (v.size() == 2 && v.capacity() == 2) {
      v.push_back(v[0]); // підступний: value посилається в СТАРИЙ буфер
      check("push_back(v[0]) when full", str(v), "[aaa bbb aaa]");
    } else {
      check("push_back(v[0]) when full", "not full: " + str(v),
            "[aaa bbb aaa]");
    }
  }

  std::printf("\n%d / %d passed\n", total - failed, total);
  return failed == 0 ? 0 : 1;
}
