#include "rego_number.h"

namespace esphome {
namespace rego {

static const char *TAG = "rego.number";

void RegoNumber::setup() {
    // Read the current value once at start; it is published when the answer arrives.
    this->update();
}

void RegoNumber::dump_config() {
    ESP_LOGCONFIG(TAG, "Rego Number:");
    LOG_NUMBER("  ", "Number", this);
    ESP_LOGCONFIG(TAG, "  Rego variable: 0x%s", this->int_to_hex(this->rego_variable_).c_str());
    ESP_LOGCONFIG(TAG, "  Value factor: %f", this->value_factor_);
    ESP_LOGCONFIG(TAG, "  Hub: %s", this->hub_->to_str().c_str());
}

void RegoNumber::update() {
    this->hub_->read_value(this, this->rego_variable_, [this](bool ok, int16_t result) {
        if (ok) {
            this->publish_state(result * this->value_factor_);
        } else {
            ESP_LOGE(TAG, "Could not update number \"%s\"", this->get_name().c_str());
        }
    });
}

void RegoNumber::control(float value) {
    this->attempt_ = 0;
    this->write_(value);
}

void RegoNumber::write_(float value) {
    this->hub_->write_value(this, this->rego_variable_, (int16_t)(value / this->value_factor_), [this, value](bool ok) {
        if (ok) {
            this->publish_state(value);
            this->attempt_ = 0;
            return;
        }
        ESP_LOGE(TAG, "Could not write \"%f\" to number \"%s\"", value, this->get_name().c_str());
        if (this->attempt_ < this->max_retry_attempts_) {
            this->attempt_++;
            if (this->hub_->get_log_all()) {
                ESP_LOGI(TAG, "Retry %u of %u", this->attempt_, this->max_retry_attempts_);
            }
            this->write_(value);
        } else {
            this->attempt_ = 0;
        }
    });
}

}  // namespace rego
}  // namespace esphome
