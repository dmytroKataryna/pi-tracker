#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

// Чистий C++: про Python цей файл нічого не знає. Міст до Python — у bindings.cpp
std::size_t countChanged(std::span<const std::uint8_t> a,
                         std::span<const std::uint8_t> b,
                         int threshold);
