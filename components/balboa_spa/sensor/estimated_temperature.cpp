#include "estimated_temperature.h"

#include <ctime>

namespace esphome
{
    namespace balboa_spa
    {
        // Change when TemperatureEstimator::Saved changes layout.
        static const uint32_t PREFERENCE_KEY = 0x5BA7E301;

        void EstimatedTemperature::setup()
        {
            pref_ = global_preferences->make_preference<TemperatureEstimator::Saved>(PREFERENCE_KEY, true);
            TemperatureEstimator::Saved saved{};
            if (pref_.load(&saved))
                estimator_.restore(saved);
        }

        void EstimatedTemperature::update()
        {
            const time_t now = ::time(nullptr);
            if (now < 1000000000)
                return; // clock not set yet

            if (spa_->has_status() && spa_->is_communicating())
            {
                const SpaState *state = spa_->get_current_state();
                const bool flow = state->circulation || state->jet1 || state->jet2 || state->jet3 || state->jet4;
                estimator_.update(now, flow, state->reading_c);
                if (estimator_.take_unsaved())
                    pref_.save(&estimator_.saved());
            }

            if (temperature_ != nullptr)
                temperature_->publish_state(estimator_.estimate(now));
            if (rate_ != nullptr)
                rate_->publish_state(estimator_.rate());
        }
    }
}
