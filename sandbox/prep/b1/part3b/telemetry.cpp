#include "telemetry.h"

#include <stdexcept>
#include <string>

namespace {

std::uint8_t crc8DvbS2(std::span<const std::uint8_t> data) {
  std::uint8_t crc = 0;
  for (const std::uint8_t byte : data) {
    crc ^= byte;
    for (int bit = 0; bit < 8; ++bit) {
      crc = (crc & 0x80) ? static_cast<std::uint8_t>((crc << 1) ^ 0xD5) : static_cast<std::uint8_t>(crc << 1);
    }
  }
  return crc;
}

std::uint32_t readU32Le(std::span<const std::uint8_t> b) {
  return static_cast<std::uint32_t>(b[0]) | static_cast<std::uint32_t>(b[1]) << 8 |
         static_cast<std::uint32_t>(b[2]) << 16 | static_cast<std::uint32_t>(b[3]) << 24;
}

}  // namespace

Telemetry parseTelemetry(std::span<const std::uint8_t> bytes) {
  if (bytes.size() != 9) {
    throw std::runtime_error("parseTelemetry: expected 9 bytes, got " + std::to_string(bytes.size()));
  }
  if (crc8DvbS2(bytes.first(8)) != bytes[8]) {
    throw std::runtime_error("parseTelemetry: bad crc");
  }
  return Telemetry{readU32Le(bytes.first(4)), static_cast<std::int32_t>(readU32Le(bytes.subspan(4, 4)))};
}
