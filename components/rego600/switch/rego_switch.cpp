#include "rego_switch.h"

namespace esphome {
namespace rego {

static const char *TAG = "rego.switch";

void RegoSwitch::setup() {
    // Read the current state once at start; it is published when the answer arrives.
    this->update();
}

void RegoSwitch::dump_config() {
    ESP_LOGCONFIG(TAG, "Rego Switch:");
    LOG_SWITCH("  ", "Switch", this);
    ESP_LOGCONFIG(TAG, "  Rego variable: 0x%s", this->int_to_hex(this->rego_variable_).c_str());
    ESP_LOGCONFIG(TAG, "  Payload true: %s", this->int_to_hex(this->action_payload_true_).c_str());
    ESP_LOGCONFIG(TAG, "  Payload false: %s", this->int_to_hex(this->action_payload_false_).c_str());
    ESP_LOGCONFIG(TAG, "  Hub: %s", this->hub_->to_str().c_str());
}

void RegoSwitch::update() {
    this->hub_->read_value(this, this->rego_variable_, [this](bool ok, int16_t result) {
        if (ok) {
            this->publish_state(result == this->action_payload_true_);
        } else {
            ESP_LOGE(TAG, "Could not update switch \"%s\"", this->get_name().c_str());
        }
    });
}

void RegoSwitch::write_state(bool state) {
    this->attempt_ = 0;
    this->write_(state);
}

void RegoSwitch::write_(bool state) {
    int16_t value = (state ? this->action_payload_true_ : this->action_payload_false_);
    this->hub_->write_value(this, this->rego_variable_, value, [this, state](bool ok) {
        if (ok) {
            this->publish_state(state);
            this->attempt_ = 0;
            return;
        }
        ESP_LOGE(TAG, "Could not set \"%s\" to switch \"%s\"", (state ? "true" : "false"), this->get_name().c_str());
        if (this->attempt_ < this->max_retry_attempts_) {
            this->attempt_++;
            if (this->hub_->get_log_all()) {
                ESP_LOGI(TAG, "Retry %u of %u", this->attempt_, this->max_retry_attempts_);
            }
            this->write_(state);
        } else {
            this->attempt_ = 0;
        }
    });
}

}  // namespace rego
}  // namespace esphome
