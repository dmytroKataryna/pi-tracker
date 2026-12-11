// P1. Повільна функція з Python → C++ через pybind11.
//
// Детектор руху: скільки пікселів помітно змінилося між двома сірими кадрами.
// Версія на Python (slow_count у test_motion.py) працює, але на кадрі 1280×720
// вона надто повільна для відео. Треба написати те саме на C++.
//
//   countChanged(a, b, threshold):
//     - кадри різного розміру → throw std::invalid_argument("...")
//       (pybind11 сам перетворить його на ValueError у Python);
//     - інакше повернути кількість позицій, де |a[i] - b[i]| > threshold.
//       Рівно threshold — ще НЕ зміна.
//
//   Приклад, threshold = 25:
//     a:   10  100  200   50
//     b:   12  160  175    0
//          2    60   25   50   → змінилися 2 пікселі
//
// Зібрати й перевірити (з будь-якої папки):
//   ~/pi-tracker/sandbox/pybind/build.sh

#include "motion.h"

#include <cstdlib>
#include <iostream>
#include <stdexcept>

std::size_t countChanged(std::span<const std::uint8_t> a,
                         std::span<const std::uint8_t> b, int threshold) {
  if (a.size() != b.size()) {
    throw std::invalid_argument("size does not match");
  }
  std::size_t result = 0;
  for (std::size_t i = 0; i < a.size(); i++) {
    auto diff = std::abs((a[i] - b[i]));

    if (diff > threshold) {
      result = result + 1;
    }
  }

  return result;
}
