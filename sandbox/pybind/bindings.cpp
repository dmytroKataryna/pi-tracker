// Міст Python ↔ C++ (готовий, міняти не треба). Аналог JNI-обгортки в Android NDK.
#include <pybind11/numpy.h>
#include <pybind11/pybind11.h>

#include "motion.h"

namespace py = pybind11;

// Масив numpy з елементами uint8, що лежать у пам'яті підряд
using Frame = py::array_t<std::uint8_t, py::array::c_style>;

// Погляд на пам'ять масиву без копіювання. Дійсний, поки живий сам масив
std::span<const std::uint8_t> view(const Frame& frame) {
  return {frame.data(), static_cast<std::size_t>(frame.size())};
}

// Ім'я модуля (motion) має збігатися з іменем файлу .so та з `import motion`
PYBIND11_MODULE(motion, m) {
  m.def(
      "count_changed",
      [](const Frame& a, const Frame& b, int threshold) {
        return countChanged(view(a), view(b), threshold);
      },
      py::arg("a"), py::arg("b"), py::arg("threshold"));
}
