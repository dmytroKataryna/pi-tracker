// telemetry.h — готовий розбір пакета телеметрії (НЕ змінювати).
#pragma once

#include <cstdint>
#include <span>

struct Telemetry {
  std::uint32_t seq;         // номер пакета
  std::int32_t altitudeCm;   // висота, см
};

// Розбирає пакет [seq u32 LE][altitude i32 LE][crc8 DVB-S2].
// Кидає std::runtime_error, якщо довжина не 9 байт або CRC не збігається.
Telemetry parseTelemetry(std::span<const std::uint8_t> bytes);
