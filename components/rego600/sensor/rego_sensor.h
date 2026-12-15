#pragma once

#include "esphome.h"
#include "esphome/components/rego600/rego.h"

#include <vector>

namespace esphome {
namespace rego {

class RegoSensor : public sensor::Sensor, public RegoBase {
public:
    // void setup() override { this->publish_state(50); }
    void dump_config() override;
    void update() override;
    void set_value_factor(float value_factor) { this->value_factor_ = value_factor; }
    void set_read_command(uint8_t cmd) { this->read_command_ = cmd; }
    void set_value_signed(bool value_signed) { this->value_signed_ = value_signed; }
protected:
    float value_factor_;
    uint8_t read_command_ = CMD_READ_SYSTEM_REG;
    bool value_signed_ = true;  // false: 0..65535, e.g. counters
};

}  // namespace rego
}  // namespace esphome
