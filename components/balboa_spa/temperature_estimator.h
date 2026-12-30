#pragma once

#include <cmath>
#include <cstdint>

namespace esphome {
namespace balboa_spa {

// The spa only measures the tub while water flows. This learns how fast this
// particular tub cools between measurements and estimates the temperature
// meanwhile. Times are wall-clock seconds, so an estimate survives a restart.
class TemperatureEstimator {
 public:
  static constexpr uint32_t SETTLE_S = 5 * 60;           // cold pipe water has cleared
  static constexpr uint32_t MIN_IDLE_S = 4 * 3600;       // readings are in 0.5 C steps
  static constexpr uint32_t MAX_IDLE_S = 48 * 3600;
  static constexpr uint32_t MAX_SILENCE_S = 10 * 60;     // longer: a pump may have run unseen
  static constexpr uint32_t SAVE_INTERVAL_S = 3600;
  static constexpr float MAX_RATE = 1.5f;                // C per hour
  static constexpr uint8_t HISTORY = 7;

  struct Saved {
    uint32_t anchor_time;  // last settled reading; 0 = none
    float anchor_temp;
    float rates[HISTORY];
    uint8_t count;
    uint8_t next;
  };

  // reading is NAN when the spa reports none.
  void update(uint32_t now, bool flow, float reading) {
    if (last_update_ == 0 || now < last_update_ || now - last_update_ > MAX_SILENCE_S) {
      flowing_ = settled_ = false;
      idle_observed_ = false;
    }
    last_update_ = now;

    if (!flow) {
      if (settled_) unsaved_ = true;
      flowing_ = settled_ = false;
      return;
    }
    if (!flowing_) {
      flowing_ = true;
      flow_started_ = now;
    }
    if (now - flow_started_ < SETTLE_S || std::isnan(reading)) return;

    if (!settled_) {
      learn_(reading);
      settled_ = true;
      idle_observed_ = true;
      unsaved_ = true;
      saved_at_ = now;
    } else if (now - saved_at_ >= SAVE_INTERVAL_S) {
      unsaved_ = true;
      saved_at_ = now;
    }
    data_.anchor_time = now;
    data_.anchor_temp = reading;
  }

  // NAN when unknown.
  float estimate(uint32_t now) const {
    if (data_.anchor_time == 0 || now < data_.anchor_time) return NAN;
    if (settled_) return data_.anchor_temp;
    const uint32_t idle = now - data_.anchor_time;
    if (idle > MAX_IDLE_S) return NAN;
    return data_.anchor_temp - rate() * idle / 3600.0f;
  }

  // Median cooling in C per hour; NAN until one idle period has been learned.
  float rate() const {
    if (data_.count == 0) return NAN;
    float sorted[HISTORY];
    for (uint8_t i = 0; i < data_.count; ++i) {
      uint8_t j = i;
      for (; j > 0 && sorted[j - 1] > data_.rates[i]; --j) sorted[j] = sorted[j - 1];
      sorted[j] = data_.rates[i];
    }
    const uint8_t mid = data_.count / 2;
    return data_.count % 2 ? sorted[mid] : (sorted[mid - 1] + sorted[mid]) / 2;
  }

  const Saved &saved() const { return data_; }

  // True once after something worth keeping across a restart has changed.
  bool take_unsaved() {
    const bool unsaved = unsaved_;
    unsaved_ = false;
    return unsaved;
  }

  void restore(const Saved &saved) {
    if (saved.count > HISTORY || saved.next >= HISTORY || !std::isfinite(saved.anchor_temp)) return;
    for (uint8_t i = 0; i < saved.count; ++i)
      if (!(saved.rates[i] >= 0 && saved.rates[i] <= MAX_RATE)) return;
    data_ = saved;
  }

 private:
  void learn_(float reading) {
    if (!idle_observed_ || flow_started_ < data_.anchor_time) return;
    const uint32_t idle = flow_started_ - data_.anchor_time;
    if (idle < MIN_IDLE_S || idle > MAX_IDLE_S) return;
    const float rate = (data_.anchor_temp - reading) * 3600.0f / idle;
    if (rate < 0 || rate > MAX_RATE) return;
    data_.rates[data_.next] = rate;
    data_.next = (data_.next + 1) % HISTORY;
    if (data_.count < HISTORY) ++data_.count;
  }

  Saved data_{};
  uint32_t last_update_{0}, flow_started_{0}, saved_at_{0};
  bool flowing_{false}, settled_{false}, idle_observed_{false}, unsaved_{false};
};

}  // namespace balboa_spa
}  // namespace esphome
