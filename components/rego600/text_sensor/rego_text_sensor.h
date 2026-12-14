#pragma once

#include "esphome.h"
#include "esphome/components/rego600/rego.h"

#include <string>

namespace esphome {
namespace rego {

// Last error line from the Rego (command 0x40). The answer is 42 bytes:
// address, error code (2 nibbles), time stamp "YYMMDD HH:MM:SS" (15 chars as
// nibble pairs), padding, checksum. Error code 0xFF means no error logged.
// Format from openHAB regoheatpump and BlueAndi/IVTRego6xxControl.
class RegoLastErrorTextSensor : public text_sensor::TextSensor, public RegoBase {
public:
    void dump_config() override;
    void update() override;

    // Exposed for tests: turns a raw answer into the published text.
    static bool decode(const uint8_t *data, size_t len, std::string *text);
    static const char *describe(uint8_t code);
};

// One row of the front panel display (command 0x20, rego_variable = row 0..3).
// The answer is 42 bytes: address, 20 characters as nibble pairs, checksum
// (XOR of bytes 1..40). Characters are taken as ISO 8859-1 and sent as UTF-8.
class RegoDisplayTextSensor : public text_sensor::TextSensor, public RegoBase {
public:
    void dump_config() override;
    void update() override;

    static bool decode(const uint8_t *data, size_t len, std::string *text);
};

}  // namespace rego
}  // namespace esphome
