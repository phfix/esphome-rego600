#pragma once

#include "esphome.h"
#include "esphome/components/rego600/rego.h"

#include <vector>

namespace esphome {
namespace rego {

class RegoBinarySensor : public binary_sensor::BinarySensor, public RegoBase {
public:
    void dump_config() override;
    void update() override;
    void set_payload_true(uint16_t payload) { this->payload_true_ = payload; }
    void set_front_panel(bool front_panel) { this->front_panel_ = front_panel; }
    // void set_payload_false(uint8_t payload) { this->payload_false_ = payload; }
protected:
    uint16_t payload_true_ = 1;
    bool front_panel_ = false;  // LED: read with command 0x00, on when non-zero
    // uint16_t payload_false_ = 0;
};

}  // namespace rego
}  // namespace esphome
