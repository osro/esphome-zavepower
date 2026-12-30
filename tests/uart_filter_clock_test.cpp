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

using Schedule = std::array<uint8_t, 8>;
void finished(const FilterSpa &t) {
  assert(!t.spa.commands_pending() && !t.spa.command_failed());
}

void one_field_edit_right_after_boot_keeps_the_rest() {
  FilterSpa t;
  t.spa.set_filter1_start_time(5, 15);
  assert(t.spa.commands_pending());
  t.run(3000);
  assert((t.fake.schedule == Schedule{{5, 15, 1, 0, 0x80 | 12, 0, 1, 30}}));
  assert(t.fake.filter_writes == 1);
  assert(t.seen == 1); // only the check is published, not the pre-write read
  finished(t);
}

void change_made_on_the_panel_survives_an_edit() {
  FilterSpa t; t.run(2000);
  t.fake.schedule[2] = 3;
  t.spa.set_filter1_start_time(5, 0); t.run(3000);
  assert(t.fake.schedule[0] == 5 && t.fake.schedule[2] == 3);
  finished(t);
}

void quick_edits_become_one_write() {
  FilterSpa t; t.run(2000);
  t.spa.set_filter1_start_time(1, 10);
  t.spa.set_filter1_duration(2, 20);
  t.spa.set_filter2_start_time(13, 30);
  t.spa.set_filter2_duration(3, 40);
  t.run(3000);
  assert((t.fake.schedule == Schedule{{1, 10, 2, 20, 0x80 | 13, 30, 3, 40}}));
  assert(t.fake.filter_writes == 1);
  finished(t);
}

void temperature_command_and_filter_edit_are_both_sent() {
  FilterSpa t; t.run(2000);
  t.spa.set_filter1_start_time(5, 0);
  t.spa.set_temp(36); t.run(3000);
  assert(t.fake.temp_writes == 1 && t.fake.setpoint == 72);
  assert(t.fake.filter_writes == 1 && t.fake.schedule[0] == 5);
}

void filter2_off_and_on_keeps_its_times() {
  FilterSpa t; t.run(2000);
  t.spa.disable_filter2(); t.run(3000);
  assert((t.fake.schedule == Schedule{{2, 0, 1, 0, 12, 0, 1, 30}}));
  finished(t);
  t.spa.enable_filter2(); t.run(3000);
  assert((t.fake.schedule == Schedule{{2, 0, 1, 0, 0x80 | 12, 0, 1, 30}}));
  finished(t);
}

void setting_a_filter2_time_enables_it() {
  FilterSpa t; t.fake.schedule[4] = 12; t.run(2000);
  t.spa.set_filter2_duration(2, 0); t.run(3000);
  assert(t.fake.schedule[4] == (0x80 | 12) && t.fake.schedule[6] == 2);
  finished(t);
}

void filter2_without_duration_is_not_switched_on() {
  FilterSpa t; t.fake.schedule = {{2, 0, 1, 0, 12, 0, 0, 0}}; t.run(2000);
  t.spa.enable_filter2(); t.run(3000);
  assert(t.fake.filter_writes == 0);
  assert(!t.spa.commands_pending() && t.spa.command_failed());
}

void ignored_write_reports_failure_and_shows_the_spa_value() {
  FilterSpa t; t.fake.accept_filter_writes = false; t.run(2000);
  uint8_t shown = 0;
  t.spa.register_filter_listener([&](SpaFilterSettings *f) { shown = f->filter1_hour; });
  t.spa.set_filter1_start_time(5, 0); t.run(3000);
  assert(t.fake.filter_writes == 2 && shown == 2); // one resend, then give up
  assert(!t.spa.commands_pending() && t.spa.command_failed());
}

void unanswered_read_writes_nothing_and_fails_after_30s() {
  FilterSpa t; t.run(2000);
  int published = t.seen;
  t.fake.answer_filter_requests = false;
  t.spa.set_filter1_start_time(5, 0);
  t.run(29000);
  assert(t.spa.commands_pending() && !t.spa.command_failed());
  t.run(2000);
  assert(!t.spa.commands_pending() && t.spa.command_failed());
  assert(t.fake.filter_writes == 0);
  assert(t.seen == published + 1); // controls return to the last known values
}

void reply_from_before_the_write_is_not_the_check() {
  FilterSpa t; t.run(2000);
  auto old_reply = t.fake.filter_frame();
  t.spa.set_filter1_start_time(5, 0);
  while (t.fake.filter_writes == 0) t.fake.step(t.spa);
  receive(t.spa, old_reply, t.fake.now);
  assert(t.spa.commands_pending() && !t.spa.command_failed());
  t.run(3000);
  finished(t);
}

void edit_during_the_check_keeps_both() {
  FilterSpa t; t.fake.accept_filter_writes = false; t.run(2000);
  t.spa.set_filter1_start_time(5, 0);
  while (t.fake.filter_writes == 0) t.fake.step(t.spa);
  t.fake.accept_filter_writes = true;
  t.spa.set_filter1_duration(2, 0); t.run(3000);
  assert(t.fake.schedule[0] == 5 && t.fake.schedule[2] == 2);
  finished(t);
}

void lost_write_is_resent_once_on_a_fresh_read() {
  FilterSpa t; t.fake.writes_to_lose = 1; t.run(2000);
  t.spa.set_filter1_start_time(5, 0);
  while (t.fake.filter_writes == 0) t.fake.step(t.spa);
  t.fake.schedule[2] = 3; // changed on the panel between the attempts
  t.run(3000);
  assert(t.fake.filter_writes == 2);
  assert(t.fake.schedule[0] == 5 && t.fake.schedule[2] == 3);
  finished(t);
}

void write_that_cannot_be_checked_is_resent_after_30s() {
  FilterSpa t; t.run(2000);
  t.spa.set_filter1_start_time(5, 0);
  while (t.fake.filter_writes == 0) t.fake.step(t.spa);
  t.fake.answer_filter_requests = false;
  t.run(31000);
  assert(t.spa.commands_pending() && !t.spa.command_failed());
  t.fake.answer_filter_requests = true;
  t.run(12000);
  assert(t.fake.filter_writes == 2);
  finished(t);
}

void a_new_edit_gets_its_own_resend() {
  FilterSpa t; t.fake.accept_filter_writes = false; t.run(2000);
  t.spa.set_filter1_start_time(5, 0); t.run(3000);
  assert(t.spa.command_failed() && t.fake.filter_writes == 2);
  t.fake.accept_filter_writes = true; t.fake.writes_to_lose = 1;
  t.spa.set_filter1_start_time(6, 0); t.run(3000);
  assert(t.fake.filter_writes == 4 && t.fake.schedule[0] == 6);
  finished(t);
}

void temperature_reading_is_absent_when_the_spa_sends_none() {
  FilterSpa t; t.fake.water = 74; t.run(500);
  assert(t.spa.get_current_state()->reading_c == 37);
  t.fake.water = 0xff; t.run(500);
  assert(std::isnan(t.spa.get_current_state()->reading_c));
  assert(t.spa.get_current_state()->raw_temp == 0xff);
  assert(t.spa.get_current_state()->current_temp == 37); // still shown
}

int main() {
  temperature_reading_is_absent_when_the_spa_sends_none();
  lost_write_is_resent_once_on_a_fresh_read();
  write_that_cannot_be_checked_is_resent_after_30s();
  a_new_edit_gets_its_own_resend();
  one_field_edit_right_after_boot_keeps_the_rest();
  change_made_on_the_panel_survives_an_edit();
  quick_edits_become_one_write();
  temperature_command_and_filter_edit_are_both_sent();
  filter2_off_and_on_keeps_its_times();
  setting_a_filter2_time_enables_it();
  filter2_without_duration_is_not_switched_on();
  ignored_write_reports_failure_and_shows_the_spa_value();
  unanswered_read_writes_nothing_and_fails_after_30s();
  reply_from_before_the_write_is_not_the_check();
  edit_during_the_check_keeps_both();
  identical_filter_replies_are_processed();
  lost_filter_reply_is_retried_then_left_to_periodic_refresh();
  short_filter_reply_is_ignored();
  time_sync_keeps_clock_mode();
  time_sync_waits_for_first_status();
  std::cout << "Filter and clock scenarios passed\n";
}
