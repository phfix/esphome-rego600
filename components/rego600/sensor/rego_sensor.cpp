#include "rego_sensor.h"

namespace esphome {
namespace rego {

static const char *TAG = "rego.sensor";

void RegoSensor::dump_config() {
    ESP_LOGCONFIG(TAG, "Rego Sensor:");
    LOG_SENSOR("  ", "Sensor", this);
    ESP_LOGCONFIG(TAG, "  Rego variable: 0x%s", this->int_to_hex(this->rego_variable_).c_str());
    ESP_LOGCONFIG(TAG, "  Value factor: %f", this->value_factor_);
    ESP_LOGCONFIG(TAG, "  Hub: %s", this->hub_->to_str().c_str());
}

void RegoSensor::update() {
    this->hub_->read_value(this, this->rego_variable_, [this](bool ok, int16_t result) {
        if (ok) {
            this->publish_state(result * this->value_factor_);
        } else {
            ESP_LOGE(TAG, "Could not update sensor \"%s\"", this->get_name().c_str());
        }
    });
}

}  // namespace rego
}  // namespace esphome
