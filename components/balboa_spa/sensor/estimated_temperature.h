#pragma once

#include "esphome/components/sensor/sensor.h"
#include "esphome/core/component.h"
#include "esphome/core/preferences.h"
#include "../balboaspa.h"
#include "../temperature_estimator.h"

namespace esphome
{
  namespace balboa_spa
  {

    // Feeds the spa's pump state and readings to the estimator and publishes it.
    class EstimatedTemperature : public PollingComponent
    {
    public:
      void setup() override;
      void update() override;

      void set_parent(BalboaSpa *parent) { spa_ = parent; }
      void set_temperature_sensor(sensor::Sensor *sensor) { temperature_ = sensor; }
      void set_rate_sensor(sensor::Sensor *sensor) { rate_ = sensor; }

    private:
      BalboaSpa *spa_{nullptr};
      sensor::Sensor *temperature_{nullptr};
      sensor::Sensor *rate_{nullptr};
      TemperatureEstimator estimator_;
      ESPPreferenceObject pref_;
    };

  } // namespace balboa_spa
} // namespace esphome
