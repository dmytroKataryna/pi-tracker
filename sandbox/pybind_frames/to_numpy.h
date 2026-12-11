#pragma once

#include <pybind11/numpy.h>
#include <pybind11/pybind11.h>

#include <cstdint>
#include <memory>

#include "frame.h"

pybind11::array_t<std::uint8_t> toNumpy(std::unique_ptr<Frame> frame);
