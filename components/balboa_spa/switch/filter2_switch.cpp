#include "filter2_switch.h"

namespace esphome
{
    namespace balboa_spa
    {
        static const char *TAG = "balboa_spa.switch";

        void Filter2Switch::update(SpaFilterSettings *filterSettings)
        {
            if (this->state != filterSettings->filter2_enable)
            {
                this->publish_state(filterSettings->filter2_enable);
            }
        }

        void Filter2Switch::set_parent(BalboaSpa *parent)
        {
            spa = parent;
            // Subscribe to filter settings updates to sync switch state
            parent->register_filter_listener([this](SpaFilterSettings *filterSettings) {
                this->update(filterSettings);
            });
        }

        void Filter2Switch::write_state(bool state)
        {
            // Shown as requested until the spa confirms or refuses it.
            if (state)
                spa->enable_filter2();
            else
                spa->disable_filter2();
            this->publish_state(state);
        }

    } // namespace balboa_spa
} // namespace esphome
