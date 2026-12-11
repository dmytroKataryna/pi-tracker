// Міст Python ↔ C++ (готовий, міняти не треба)
#include "to_numpy.h"

namespace py = pybind11;

namespace {

// Адреса пікселів останнього кадру: тест порівнює її з адресою масиву numpy
std::uintptr_t lastAddress = 0;

// «Камера»: створює кадр з відомим візерунком, піксель = (x + y) % 256
std::unique_ptr<Frame> capture(int width, int height) {
  auto frame = std::make_unique<Frame>(width, height);
  std::size_t i = 0;
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      frame->pixels[i++] = static_cast<std::uint8_t>(x + y);
    }
  }
  lastAddress = reinterpret_cast<std::uintptr_t>(frame->pixels.data());
  return frame;
}

}  // namespace

PYBIND11_MODULE(frames, m) {
  m.def("capture", [](int width, int height) { return toNumpy(capture(width, height)); },
        py::arg("width"), py::arg("height"));
  m.def("alive", [] { return Frame::alive.load(); });
  m.def("last_address", [] { return lastAddress; });
}
