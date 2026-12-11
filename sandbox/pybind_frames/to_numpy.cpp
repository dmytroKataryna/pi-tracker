// P2. Кадр із C++ у Python без копії.
//
// toNumpy отримує кадр у володіння і повертає масив numpy розміром height ×
// width. Зараз функція працює правильно, але копіює всі пікселі: конструктор
// array_t(розміри, вказівник) завжди робить копію.
//
// Треба віддати Python ту саму пам'ять, без копії:
//   - масив дивиться прямо в frame->pixels;
//   - кадр живе, поки живий масив (або будь-який його зріз);
//   - коли Python відпустив останній, кадр видаляється, рівно один раз.
//
// Зібрати й перевірити (з будь-якої папки):
//   ~/pi-tracker/sandbox/pybind_frames/build.sh

#include "to_numpy.h"

namespace py = pybind11;

py::array_t<std::uint8_t> toNumpy(std::unique_ptr<Frame> frame) {
  py::capsule owner(frame.get(), [](void* p) { delete static_cast<Frame*>(p); });
  auto frameReleased = frame.release();
  return py::array_t<std::uint8_t>(
    {frameReleased->height, frameReleased->width}, 
    frameReleased->pixels.data(),
    owner
  );
}
