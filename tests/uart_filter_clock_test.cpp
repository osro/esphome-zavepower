#include "fake_spa.h"

void time_sync_keeps_clock_mode() {
  for (bool mode_24h : {true, false}) {
    BalboaSpa spa; FakeSpa fake; fake.clock_24h = mode_24h;
    fake.connect(spa); fake.run(spa, 1000);
    spa.set_hour(14); spa.set_minute(35); fake.run(spa, 500);
    assert(fake.time_writes == 1);
    assert(fake.hour == 14 && fake.minute == 35);
    assert(fake.clock_24h == mode_24h);
  }
}

void time_sync_waits_for_first_status() {
  BalboaSpa spa; FakeSpa fake; fake.clock_24h = false; fake.send_status = false;
  fake.connect(spa);
  spa.set_hour(14); spa.set_minute(35); fake.run(spa, 1000);
  assert(fake.time_writes == 0);
  fake.send_status = true; fake.run(spa, 500);
  assert(fake.time_writes == 1 && !fake.clock_24h && fake.hour == 14);
}

struct FilterSpa {
  BalboaSpa spa; FakeSpa fake; int seen = 0;
  FilterSpa() {
    spa.register_filter_listener([this](SpaFilterSettings *) { ++seen; });
    fake.connect(spa);
  }
  void run(uint32_t ms) { fake.run(spa, ms); }
};

void identical_filter_replies_are_processed() {
  FilterSpa t; t.run(2000);
  assert(t.seen == 1);
  t.fake.send_status = false; // nothing else touches the stored checksum
  t.spa.request_filter_settings_update(); t.run(1000);
  assert(t.seen == 2);
  t.spa.request_filter_settings_update(); t.run(1000);
  assert(t.seen == 3);
}

void lost_filter_reply_is_retried_then_left_to_periodic_refresh() {
  FilterSpa t; t.fake.answer_filter_requests = false;
  t.run(5000);
  assert(t.fake.filter_requests == 1);
  t.run(60000);
  assert(t.fake.filter_requests == 4);
  t.fake.answer_filter_requests = true;
  t.run(600000);
  assert(t.seen >= 1);
}

void short_filter_reply_is_ignored() {
  FilterSpa t; t.run(2000);
  receive(t.spa, frame({FakeSpa::ID, 0xbf, 0x23, 9, 9}), t.fake.now);
  assert(t.seen == 1);
  assert(t.spa.get_current_filter_settings()->filter1_hour == 2);
}

int main() {
  identical_filter_replies_are_processed();
  lost_filter_reply_is_retried_then_left_to_periodic_refresh();
  short_filter_reply_is_ignored();
  time_sync_keeps_clock_mode();
  time_sync_waits_for_first_status();
  std::cout << "Filter and clock scenarios passed\n";
}
