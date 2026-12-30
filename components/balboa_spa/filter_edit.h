#pragma once

#include <array>
#include <cstdint>

#include "spa_types.h"

namespace esphome {
namespace balboa_spa {

// The spa only accepts a whole filter schedule, so an edit is: read the current
// schedule, apply the changed fields, write it, read it back. This holds the
// changed fields and the progress; the UART owner does the reading and writing.
class FilterEdit {
 public:
  enum Phase { IDLE, READING, WRITING, VERIFYING };
  // F2_ENABLE takes an EnableRequest.
  enum Field { F1_START, F1_DURATION, F2_START, F2_DURATION, F2_ENABLE, COUNT };
  enum EnableRequest : uint8_t { OFF, SWITCH_ON, IMPLIED_BY_TIME };
  static constexpr uint32_t DEADLINE_MS = 30000;

  // Unconfirmed fields are kept, so a new edit never drops an earlier one.
  void set(Field field, uint8_t a, uint8_t b, uint32_t now) {
    changes_[field] = {true, a, b};
    if (field == F2_START || field == F2_DURATION) changes_[F2_ENABLE] = {true, IMPLIED_BY_TIME, 0};
    resent_ = false;
    // A schedule that is read but not yet written is still good to apply to.
    if (phase_ != WRITING) phase_ = READING;
    started_ = now;
  }

  // The current schedule has arrived; write at the next transmission slot.
  void schedule_read() { phase_ = WRITING; }

  // An unconfirmed write is tried once more, from a fresh read so that changes
  // made elsewhere in the meantime are kept. Returns false if there is nothing
  // to resend or it has already been resent.
  bool retry(uint32_t now) {
    if (phase_ != VERIFYING || resent_) return false;
    resent_ = true;
    phase_ = READING;
    started_ = now;
    return true;
  }

  // Applies the changes to a freshly read schedule. Returns false if switching
  // Filter 2 on was refused because it has no duration; that change is dropped.
  bool apply(SpaFilterSettings &s) {
    const bool was_enabled = s.filter2_enable;
    if (changes_[F1_START].set) {
      s.filter1_hour = changes_[F1_START].a;
      s.filter1_minute = changes_[F1_START].b;
    }
    if (changes_[F1_DURATION].set) {
      s.filter1_duration_hour = changes_[F1_DURATION].a;
      s.filter1_duration_minute = changes_[F1_DURATION].b;
    }
    if (changes_[F2_START].set) {
      s.filter2_hour = changes_[F2_START].a;
      s.filter2_minute = changes_[F2_START].b;
    }
    if (changes_[F2_DURATION].set) {
      s.filter2_duration_hour = changes_[F2_DURATION].a;
      s.filter2_duration_minute = changes_[F2_DURATION].b;
    }
    auto &enable = changes_[F2_ENABLE];
    if (!enable.set) return true;
    if (enable.a == SWITCH_ON && s.filter2_duration_hour == 0 && s.filter2_duration_minute == 0) {
      s.filter2_enable = was_enabled;
      enable.set = false;
      return false;
    }
    s.filter2_enable = enable.a != OFF;
    return true;
  }

  bool has_changes() const {
    for (const auto &c : changes_)
      if (c.set) return true;
    return false;
  }

  void written(const SpaFilterSettings &sent) {
    expected_ = sent;
    phase_ = VERIFYING;
  }

  // The spa may not keep Filter 2's times while it is disabled, so those are
  // only compared when it is on.
  bool matches(const SpaFilterSettings &s) const {
    const auto &e = expected_;
    return s.filter1_hour == e.filter1_hour && s.filter1_minute == e.filter1_minute &&
           s.filter1_duration_hour == e.filter1_duration_hour &&
           s.filter1_duration_minute == e.filter1_duration_minute && s.filter2_enable == e.filter2_enable &&
           (!e.filter2_enable ||
            (s.filter2_hour == e.filter2_hour && s.filter2_minute == e.filter2_minute &&
             s.filter2_duration_hour == e.filter2_duration_hour &&
             s.filter2_duration_minute == e.filter2_duration_minute));
  }

  void clear() {
    changes_ = {};
    phase_ = IDLE;
  }

  Phase phase() const { return phase_; }
  bool active() const { return phase_ != IDLE; }
  bool expired(uint32_t now) const { return active() && uint32_t(now - started_) >= DEADLINE_MS; }

 private:
  struct Change {
    bool set{false};
    uint8_t a{0}, b{0};
  };
  std::array<Change, COUNT> changes_{};
  SpaFilterSettings expected_{};
  Phase phase_{IDLE};
  bool resent_{false};
  uint32_t started_{0};
};

}  // namespace balboa_spa
}  // namespace esphome
