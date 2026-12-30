#include "components/balboa_spa/temperature_estimator.h"
#include <cassert>
#include <cmath>
#include <iostream>
using esphome::balboa_spa::TemperatureEstimator;

// Drives the estimator every 30 s, as the firmware does.
struct Tub {
  TemperatureEstimator est;
  uint32_t now = 1800000000;
  void run(float hours, bool flow, float reading) {
    for (uint32_t end = now + uint32_t(hours * 3600); now < end; now += 30) est.update(now, flow, reading);
  }
  void pump(float temp, float hours = 1) { run(hours, true, temp); }
  void idle(float hours) { run(hours, false, NAN); }
  float value() const { return est.estimate(now); }
};
bool near(float a, float b, float tolerance = 0.06f) { return std::fabs(a - b) < tolerance; }

void follows_real_readings_while_the_pump_runs() {
  Tub t; t.pump(37);
  assert(near(t.value(), 37));
}
void unknown_while_idle_until_a_rate_is_learned() {
  Tub t; t.pump(37); t.idle(5);
  assert(std::isnan(t.value()) && std::isnan(t.est.rate()));
}
void learns_the_rate_and_then_estimates() {
  Tub t; t.pump(37); t.idle(10); t.pump(35);
  assert(near(t.est.rate(), 0.2f, 0.005f));
  t.idle(5);
  assert(near(t.value(), 34));
}
void ignores_cold_pipe_water_at_pump_start() {
  Tub t; t.pump(37); t.idle(10);
  t.run(4.0f / 60, true, 28);
  assert(std::isnan(t.est.rate()));
  t.pump(35);
  assert(near(t.est.rate(), 0.2f, 0.005f));
}
void one_odd_period_barely_matters() {
  Tub t; t.pump(37);
  for (float drop : {2.0f, 2.0f, 9.0f, 2.0f, 2.0f}) { t.idle(10); t.pump(37 - drop); t.pump(37); }
  assert(near(t.est.rate(), 0.2f, 0.005f));
}
void uses_only_the_last_seven_periods() {
  Tub t; t.pump(37);
  for (int i = 0; i < 7; ++i) { t.idle(10); t.pump(35); t.pump(37); }
  for (int i = 0; i < 4; ++i) { t.idle(10); t.pump(33); t.pump(37); }
  assert(near(t.est.rate(), 0.4f, 0.005f));
}
void short_idle_and_warming_teach_nothing() {
  Tub t; t.pump(37); t.idle(3); t.pump(36); t.idle(10); t.pump(38);
  assert(std::isnan(t.est.rate()));
}
void short_jet_use_does_not_reset_the_estimate() {
  Tub t; t.pump(37); t.idle(10); t.pump(35); t.idle(5);
  t.run(2.0f / 60, true, 20); t.idle(1);
  assert(near(t.value(), 33.8f));
}
void restart_keeps_the_estimate_but_does_not_learn_from_that_gap() {
  Tub t; t.pump(37); t.idle(10); t.pump(35);
  assert(t.est.take_unsaved());
  t.idle(3);
  Tub after; after.now = t.now + 3600;
  after.est.restore(t.est.saved());
  after.idle(1);
  assert(near(after.value(), 34));
  after.pump(30);
  assert(near(after.est.rate(), 0.2f, 0.005f));
}
void lost_connection_is_not_learned_from() {
  Tub t; t.pump(37); t.idle(5); t.now += 3600; t.idle(5); t.pump(30);
  assert(std::isnan(t.est.rate()));
}
void very_old_reading_gives_no_estimate() {
  Tub t; t.pump(37); t.idle(10); t.pump(35); t.idle(49);
  assert(std::isnan(t.value()));
}
void pump_without_a_reading_keeps_estimating() {
  Tub t; t.pump(37); t.idle(10); t.pump(35); t.idle(5); t.run(1, true, NAN);
  assert(near(t.value(), 33.8f));
}
void saves_rarely() {
  Tub t; int saves = 0;
  t.pump(37); t.idle(10); t.pump(35); t.est.take_unsaved();
  for (uint32_t end = t.now + 86400; t.now < end; t.now += 30) {
    t.est.update(t.now, false, NAN); saves += t.est.take_unsaved();
  }
  assert(saves == 1); // the end of the run
}
void rejects_damaged_saved_data() {
  TemperatureEstimator::Saved bad{}; bad.count = 200; bad.anchor_temp = NAN;
  Tub t; t.est.restore(bad); t.idle(1);
  assert(std::isnan(t.value()) && std::isnan(t.est.rate()));
}

int main() {
  follows_real_readings_while_the_pump_runs();
  unknown_while_idle_until_a_rate_is_learned();
  learns_the_rate_and_then_estimates();
  ignores_cold_pipe_water_at_pump_start();
  one_odd_period_barely_matters();
  uses_only_the_last_seven_periods();
  short_idle_and_warming_teach_nothing();
  short_jet_use_does_not_reset_the_estimate();
  restart_keeps_the_estimate_but_does_not_learn_from_that_gap();
  lost_connection_is_not_learned_from();
  very_old_reading_gives_no_estimate();
  pump_without_a_reading_keeps_estimating();
  saves_rarely();
  rejects_damaged_saved_data();
  std::cout << "Temperature estimate scenarios passed\n";
}
