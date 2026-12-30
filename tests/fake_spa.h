#pragma once
// A simulated spa controller on the other end of the UART. It broadcasts
// status, polls the device with clear-to-send, answers requests and applies
// writes. It models our reading of the protocol, not a real controller.
#include "uart_helpers.h"

struct FakeSpa {
  static constexpr uint8_t ID = 10;
  // f1 hour, minute, duration h, m; f2 hour (bit 7 = enabled), minute, duration h, m
  std::array<uint8_t, 8> schedule{{2, 0, 1, 0, 0x80 | 12, 0, 1, 30}};
  bool clock_24h = true;
  uint8_t hour = 8, minute = 0, setpoint = 70, water = 60;

  // Fault injection
  bool answer_filter_requests = true;
  bool accept_filter_writes = true;
  bool send_status = true;
  int writes_to_lose = 0;

  // What the device did
  int filter_requests = 0, filter_writes = 0, time_writes = 0, temp_writes = 0;

  uint32_t now = 0;
  std::vector<uint8_t> reply;

  std::vector<uint8_t> status_frame() const {
    std::vector<uint8_t> body(29, 0);
    body[0] = 0xff; body[1] = 0xaf; body[2] = 0x13;
    body[5] = water; body[6] = hour; body[7] = minute; body[8] = 1;
    body[12] = clock_24h ? 0x02 : 0;
    body[23] = setpoint;
    return frame(body);
  }
  std::vector<uint8_t> filter_frame() const {
    std::vector<uint8_t> body{ID, 0xbf, 0x23};
    body.insert(body.end(), schedule.begin(), schedule.end());
    return frame(body);
  }
  void connect(BalboaSpa &spa) {
    spa.setup();
    spa.set_spa_temp_scale(TEMP_SCALE::C);
    receive(spa, frame({0xfe, 0xbf, 2, ID}), now);
    spa.tx.clear();
  }
  // One bus cycle of 100 ms: deliver any reply, broadcast status, poll, handle.
  void step(BalboaSpa &spa) {
    now += 100;
    if (!reply.empty()) {
      auto r = reply; reply.clear();
      receive(spa, r, now);
    }
    if (send_status) receive(spa, status_frame(), now);
    cts(spa, now);
    handle(spa.tx);
  }
  void run(BalboaSpa &spa, uint32_t ms) {
    for (uint32_t end = now + ms; now < end;) step(spa);
  }
  void handle(const std::vector<uint8_t> &tx) {
    if (tx.size() < 7) return;
    uint8_t type = tx[4];
    if (type == 0x22 && tx[5] == 0x00) {
      reply = frame({ID, 0xbf, 0x2e, 0, 0, 0, 0, 0, 0});
    } else if (type == 0x22 && tx[5] == 0x20) {
      reply = frame({ID, 0xbf, 0x28, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    } else if (type == 0x22 && tx[5] == 0x01) {
      ++filter_requests;
      if (answer_filter_requests) reply = filter_frame();
    } else if (type == 0x23) {
      ++filter_writes;
      if (writes_to_lose > 0)
        --writes_to_lose;
      else if (accept_filter_writes)
        for (int i = 0; i < 8; ++i) schedule[i] = tx[5 + i];
    } else if (type == 0x21) {
      ++time_writes;
      clock_24h = tx[5] & 0x80;
      hour = tx[5] & 0x7f;
      minute = tx[6];
    } else if (type == 0x20) {
      ++temp_writes;
      setpoint = tx[5];
    }
  }
};
