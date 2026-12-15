#include "rego_sensor.h"

namespace esphome {
namespace rego {

static const char *TAG = "rego.sensor";

void RegoSensor::dump_config() {
    ESP_LOGCONFIG(TAG, "Rego Sensor:");
    LOG_SENSOR("  ", "Sensor", this);
    ESP_LOGCONFIG(TAG, "  Rego variable: 0x%s (read command 0x%02x)", this->int_to_hex(this->rego_variable_).c_str(),
                  this->read_command_);
    ESP_LOGCONFIG(TAG, "  Value factor: %f", this->value_factor_);
    ESP_LOGCONFIG(TAG, "  Hub: %s", this->hub_->to_str().c_str());
}

void RegoSensor::update() {
    this->hub_->read_value(this, this->rego_variable_, [this](bool ok, int16_t result) {
        if (ok) {
            float raw = this->value_signed_ ? (float) result : (float) (uint16_t) result;
            this->publish_state(raw * this->value_factor_);
        } else {
            ESP_LOGE(TAG, "Could not update sensor \"%s\"", this->get_name().c_str());
        }
    }, this->read_command_);
}

}  // namespace rego
}  // namespace esphome
