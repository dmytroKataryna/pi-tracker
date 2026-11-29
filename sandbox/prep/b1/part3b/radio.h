// radio.h — ВАША C++-обгортка над radio_sdk.h. Частина 3b: прийом пакетів.
// Основа — ваш код з частини 3a.
//
// Вимоги з 3a лишаються: radio_close рівно один раз; помилки SDK → std::runtime_error
// з текстом від radio_strerror; рядок версії звільняється через radio_free_string.
//
// Нові вимоги:
//   5. start() запускає прийом через radio_start. SDK викликає колбек зі СВОГО потоку.
//      Колбек для C — статична функція з сигнатурою radio_packet_cb: (data, len, user_data).
//      Як user_data передайте this, а в колбеку поверніть його назад через static_cast.
//      Помилка radio_start → std::runtime_error ("radio_start: device busy").
//   6. У колбеку: розібрати пакет через parseTelemetry (telemetry.h) і зберегти Telemetry.
//      data дійсні ЛИШЕ під час виклику колбеку.
//      parseTelemetry кидає виняток на зіпсованому пакеті. Виняток НЕ повинен вийти в C-код:
//      такий пакет відкинути і порахувати — badPackets().
//   7. takePackets() забирає накопичені пакети. Його викликають з ІНШОГО потоку,
//      поки SDK викликає колбек → спільні дані треба захистити.
//   8. stop() зупиняє прийом (можна викликати кілька разів). Деструктор теж зупиняє прийом,
//      і до radio_close (на запущеному пристрої SDK закривати не дозволяє).
//   9. Radio не можна ні копіювати, ні ПЕРЕМІЩУВАТИ (подумайте чому — підказка у вимозі 5).
//
// Можна додавати приватні поля, функції і #include. Публічні методи не змінюйте
// (крім спеціальних методів копіювання/переміщення — їх вирішуйте самі).
#pragma once

#include "radio_sdk.h"
#include "telemetry.h"

#include <string>
#include <memory>
#include <cstddef>
#include <vector>
#include <atomic>

   class Radio {
public:
  explicit Radio(const std::string &device);
  ~Radio();

  Radio(const Radio &) = delete;
  Radio &operator=(const Radio &) = delete;

  Radio(Radio && other) = delete;
  Radio &operator=(Radio && other) = delete;

    std::string firmwareVersion() const;

  void start();                          // почати прийом
  void stop();                           // зупинити прийом
  std::vector<Telemetry> takePackets();  // забрати прийняті пакети (з іншого потоку)
  std::size_t badPackets() const;        // скільки зіпсованих пакетів відкинуто

private:
  radio_device *dev;
  std::atomic<std::size_t> m_badPackets{0};
  std::vector<Telemetry> m_packets{};
  mutable std::mutex m_mutex;

   struct RadioVersiontUnref
    {
        void operator()(char *s) const
        {
            radio_free_string(s);
        }
    };

    using RadioVersionPtr = std::unique_ptr<char, RadioVersiontUnref>;


    static void on_packet(const uint8_t *data, size_t len, void *user_data) noexcept {
        Radio* self = static_cast<Radio*>(user_data);        
        std::span<const uint8_t> bytes{data, len};
        try {
        Telemetry telemetry = parseTelemetry(bytes);
         std::lock_guard lock{self->m_mutex};
        self->m_packets.push_back(telemetry);
        } catch (...) {
            self->m_badPackets.fetch_add(1);
        }
    }

};
