#include "radio.h"

#include <stdexcept>
#include "radio_sdk.h"

using namespace std::string_literals;

Radio::Radio(const std::string &device) : dev{nullptr} {
    int code = radio_open(device.data(), &dev);
    if(code < 0) {
      const char* err = radio_strerror(code);
      throw std::runtime_error("radio_open: "s + err);
    };  
}

  Radio::~Radio() {
    radio_close(dev);
  }

  Radio::Radio(Radio && other) noexcept {
    this->dev = other.dev;
    other.dev = nullptr;
  }

  Radio &Radio::operator=(Radio && other) noexcept{
    if (this == &other){
      return *this;
    }
    radio_close(dev);
    this->dev = other.dev;
    other.dev = nullptr;
    return *this;
  }

std::string Radio::firmwareVersion() const {
   char* raw = radio_firmware_version(dev);
    if (raw == nullptr) {
        throw std::runtime_error("firmwareVersion: nullptr");
    }
    Radio::RadioVersionPtr guard{raw};
    char* res = guard.get();
    if (res == nullptr) {
        throw std::runtime_error("firmwareVersion: nullptr");
    }
    return std::string{res};
}
