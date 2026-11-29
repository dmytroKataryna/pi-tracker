#include "radio.h"

#include <stdexcept>
#include "radio_sdk.h"
#include <utility>
#include <mutex> 
#include <span> 
#include <cstdint>

using namespace std::string_literals;

Radio::Radio(const std::string &device) : dev{nullptr} {
    int code = radio_open(device.data(), &dev);
    if(code < 0) {
      const char* err = radio_strerror(code);
      throw std::runtime_error("radio_open: "s + err);
    };  
}

  Radio::~Radio() {
    radio_stop(dev);
    radio_close(dev);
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

void Radio::start() { 
  radio_packet_cb cb = Radio::on_packet;
  int code = radio_start(this->dev, cb, this);
  if(code < 0) {
      throw std::runtime_error ("device busy");
  };  
  
}

void Radio::stop() { 
  radio_stop(dev);
}

std::vector<Telemetry> Radio::takePackets() {
  std::lock_guard lock{m_mutex};
  return std::exchange(m_packets, std::vector<Telemetry>{});
}

std::size_t Radio::badPackets() const { 
  return m_badPackets;
}
