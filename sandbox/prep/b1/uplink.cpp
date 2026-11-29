// Наш C++-код, який користується C-бібліотекою crc8.
#include "crc8.h"

#include <array>
#include <cstdint>
#include <cstdio>

int main() {
  // Тіло запиту MSP v2 MSP_STATUS: flag = 0, cmd = 100 (u16 LE), size = 0 (u16 LE).
  // Повний кадр: $ X < 00 64 00 00 00 8F — останній байт і є CRC.
  const std::array<std::uint8_t, 5> body{0x00, 0x64, 0x00, 0x00, 0x00};
  std::printf("crc8 = 0x%02X (очікується 0x8F)\n", crc8_dvb_s2(body.data(), body.size()));
}
