#include "rego_button.h"

namespace esphome {
namespace rego {

static const char *TAG = "rego.button";

void RegoButton::dump_config() {
    ESP_LOGCONFIG(TAG, "Rego Button:");
    LOG_BUTTON("  ", "Button", this);
    ESP_LOGCONFIG(TAG, "  Rego variable: 0x%s", this->int_to_hex(this->rego_variable_).c_str());
    ESP_LOGCONFIG(TAG, "  Payload: %s", this->int_to_hex(this->action_payload_).c_str());
    ESP_LOGCONFIG(TAG, "  Hub: %s", this->hub_->to_str().c_str());
}

void RegoButton::press_action() {
    this->attempt_ = 0;
    this->send_();
}

void RegoButton::send_() {
    this->hub_->write_value(this, this->rego_variable_, this->action_payload_, [this](bool ok) {
        if (ok) {
            this->attempt_ = 0;
            return;
        }
        ESP_LOGE(TAG, "Could not perform button command \"%s\"", this->get_name().c_str());
        if (this->attempt_ < this->max_retry_attempts_) {
            this->attempt_++;
            if (this->hub_->get_log_all()) {
                ESP_LOGI(TAG, "Retry %u of %u", this->attempt_, this->max_retry_attempts_);
            }
            this->send_();
        } else {
            this->attempt_ = 0;
        }
    });
}

}  // namespace rego
}  // namespace esphome
