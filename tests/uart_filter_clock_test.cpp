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

int main() {
  time_sync_keeps_clock_mode();
  time_sync_waits_for_first_status();
  std::cout << "Filter and clock scenarios passed\n";
}
