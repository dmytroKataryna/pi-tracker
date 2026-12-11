#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

// Сірий кадр, який створив C++ (наприклад, отримав з камери чи декодера).
// Лічильник alive показує, скільки кадрів зараз живі: так тести бачать витік і зарано звільнену пам'ять
struct Frame {
  Frame(int w, int h)
      : width(w), height(h),
        pixels(static_cast<std::size_t>(w) * static_cast<std::size_t>(h)) {
    ++alive;
  }
  ~Frame() { --alive; }

  // Кадр не копіюється і не переміщується: передаємо лише володіння, через unique_ptr
  Frame(const Frame&) = delete;
  Frame& operator=(const Frame&) = delete;

  int width;
  int height;
  std::vector<std::uint8_t> pixels;

  static inline std::atomic<int> alive{0};
};
