#pragma once
#include "components/balboa_spa/balboaspa.h"
#include <cassert>
#include <iostream>
using namespace esphome;
using namespace esphome::balboa_spa;

// Frames go through the real CRC/parser/CTS/transmitter, only UART and clock
// are replaced. CRC is the protocol's CRC-8/SMBUS with initial/final XOR 2.
inline std::vector<uint8_t> frame(std::vector<uint8_t> body) {
  body.insert(body.begin(), uint8_t(body.size() + 2));
  uint8_t crc = 2;
  for (auto b : body) {
    crc ^= b;
    for (int i = 0; i < 8; ++i) crc = (crc & 128) ? (crc << 1) ^ 7 : crc << 1;
  }
  body.push_back(crc ^ 2);
  body.insert(body.begin(), 0x7e);
  body.push_back(0x7e);
  return body;
}
inline void receive(BalboaSpa &spa, const std::vector<uint8_t> &bytes, uint32_t now) {
  test_now = now;
  spa.rx.insert(spa.rx.end(), bytes.begin(), bytes.end());
  spa.update();
}
inline std::vector<uint8_t> status(bool high, uint8_t lights = 0) {
  std::vector<uint8_t> body(29, 0);
  body[0] = 0xff; body[1] = 0xaf; body[2] = 0x13;
  body[5] = 60; body[8] = 1; // water 30 C, rest mode
  body[13] = high ? 4 : 0;
  body[17] = lights;
  body[23] = 70; // setpoint 35 C
  return frame(body);
}
inline void cts(BalboaSpa &spa, uint32_t now) {
  spa.tx.clear();
  receive(spa, frame({10, 0xbf, 6}), now);
}
inline bool toggle(const BalboaSpa &spa, uint8_t command) {
  return spa.tx.size() == 9 && spa.tx[4] == 0x11 && spa.tx[5] == command;
}
