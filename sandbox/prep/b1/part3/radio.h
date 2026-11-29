// radio.h — ВАША C++-обгортка над radio_sdk.h.
//
// Вимоги:
//   1. radio_close викликається рівно один раз — хоч би як об'єкт знищувався.
//   2. Помилка SDK → виняток std::runtime_error з текстом від radio_strerror,
//      наприклад "radio_open: no such device". Коди помилок назовні не виходять.
//   3. firmwareVersion() повертає std::string; рядок від SDK звільняється так,
//      як каже документація SDK.
//   4. Копіювати Radio не можна (подумайте чому). Переміщувати — можна.
//
// Можна додавати приватні поля, допоміжні типи і #include. Публічні методи не змінюйте.
#pragma once

#include "radio_sdk.h"

#include <string>
#include <memory>

   class Radio {
public:
  explicit Radio(const std::string &device);
  ~Radio();

  Radio(const Radio &) = delete;
  Radio &operator=(const Radio &) = delete;

  Radio(Radio && other) noexcept;
  Radio &operator=(Radio && other) noexcept;

   std::string firmwareVersion() const;

private:
  radio_device *dev;

   struct RadioVersiontUnref
    {
        void operator()(char *s) const
        {
            radio_free_string(s);
        }
    };

    using RadioVersionPtr = std::unique_ptr<char, RadioVersiontUnref>;

};
