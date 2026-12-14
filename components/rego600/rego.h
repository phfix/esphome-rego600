/*!
 * Base definition for rego_interface with class definitions for both internal and external use.
 *
 * The hub talks to the Rego controller without blocking: entities queue a
 * request together with a callback, and loop() runs one request at a time
 * (wait for the inter-command gap, send, collect the answer, call back).
 */

#pragma once

#include "esphome/core/component.h"
#include "esphome/components/uart/uart.h"

#include "constants.h"

#include <cstdint>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <map>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace esphome {
namespace rego {

#define MAX_READ 128
#define MAX_QUEUE 64

using ReadCallback = std::function<void(bool ok, int16_t value)>;
using WriteCallback = std::function<void(bool ok)>;
// ok = the full expected length arrived; data/len hold whatever did arrive.
using RawCallback = std::function<void(bool ok, const uint8_t *data, size_t len)>;

// Command ids (Rego 6xx serial protocol)
static const uint8_t CMD_READ_FRONT_PANEL = 0x00;   // LEDs, 5-byte answer like a register read
static const uint8_t CMD_WRITE_FRONT_PANEL = 0x01;  // keys and wheel, 1-byte ack
static const uint8_t CMD_READ_SYSTEM_REG = 0x02;
static const uint8_t CMD_WRITE_SYSTEM_REG = 0x03;
static const uint8_t CMD_READ_DISPLAY = 0x20;       // one display row, 42-byte answer
static const uint8_t CMD_READ_LAST_ERROR = 0x40;

// Front panel addresses (Rego 600-635), from BlueAndi/IVTRego6xxControl
static const uint16_t PANEL_KEY_POWER = 0x0008;
static const uint16_t PANEL_KEY_LEFT = 0x0009;
static const uint16_t PANEL_KEY_MIDDLE = 0x000A;
static const uint16_t PANEL_KEY_RIGHT = 0x000B;
static const uint16_t PANEL_WHEEL = 0x0044;
static const int32_t PANEL_PRESS = 0x000001;
static const int32_t PANEL_WHEEL_LEFT = 0x1FFFFF;   // -1 as a 21-bit value
static const int32_t PANEL_WHEEL_RIGHT = 0x000001;

class RegoInterfaceComponent : public Component {
public:
    void setup() override {}
    void dump_config() override;
    void loop() override;

    // Queue a read of a register; cb is called from loop() with the result.
    // owner identifies the caller: a read for the same owner and register that
    // is already queued or in flight is not queued again.
    // cmd is CMD_READ_SYSTEM_REG, or CMD_READ_FRONT_PANEL for the LEDs.
    void read_value(const void *owner, int16_t reg, ReadCallback cb, uint8_t cmd = CMD_READ_SYSTEM_REG);
    // Queue a write of a register; cb is called from loop() with the result.
    // A write to the same register that is still waiting in the queue gets the
    // new value and callback instead (the latest value wins).
    void write_value(const void *owner, int16_t reg, int16_t value, WriteCallback cb);
    // Queue a front panel key press or wheel step (value sent as 21 bits).
    // Never merged with another queued press: two presses are two presses.
    void write_front_panel(const void *owner, int16_t reg, int32_t value, WriteCallback cb);
    // Queue any read command with a known answer length (e.g. last error line,
    // 42 bytes); the raw answer is passed to cb. Duplicates are skipped like reads.
    void read_raw(const void *owner, uint8_t cmd, int16_t reg, size_t expected, RawCallback cb);

    void set_model(std::string model){ this->model_ = model; }
    void set_log_all(bool log_all) {this->log_all_ = log_all; }
    void set_read_delay(uint32_t delay) {this->read_delay_ = delay; }
    void set_retry_sleep(uint32_t sleep) {this->read_retry_sleep_ = sleep; }
    void set_retry_attempts(uint8_t attempts) {this->read_retry_attempts_ = attempts; }
    void set_command_gap(uint32_t gap) {this->command_gap_ = gap; }
    void set_uart_parent(esphome::uart::UARTComponent *parent) { this->uart_ = parent; }
    bool get_uart_bussy() { return this->state_ != State::IDLE || !this->queue_.empty(); }
    bool get_log_all() { return this->log_all_; }
    std::string to_str() { return "Model: " + this->model_ + " UART: " + std::to_string(this->uart_->get_baud_rate()) + " baud"; }

protected:
    enum class State : uint8_t { IDLE, WAITING };

    struct Request {
        const void *owner;
        uint8_t cmd;
        int16_t reg;
        int32_t val;
        size_t expected;
        ReadCallback on_read;
        WriteCallback on_write;
        RawCallback on_raw;
    };

    bool is_queued_(const void *owner, uint8_t cmd, int16_t reg) const;

    bool enqueue_(Request &&req);
    void start_request_();
    void finish_request_(bool complete);
    bool decode_read_(int16_t *result);
    uint32_t response_timeout_() const { return this->read_delay_ + (uint32_t) this->read_retry_attempts_ * this->read_retry_sleep_; }
    void int16_to_7bit_array(int16_t value, uint8_t *write_array); // convert int (16 bit) to array for sending
    static void int21_to_7bit_array(int32_t value, uint8_t *write_array);
    std::string data_to_hexstr(const uint8_t *data, size_t len);

    // Request state
    std::deque<Request> queue_;
    State state_{State::IDLE};
    uint8_t response_[MAX_READ];
    size_t received_{0};
    size_t expected_{0};
    uint32_t request_start_{0};
    uint32_t last_transaction_end_{0};

    // Config parameters
    esphome::uart::UARTComponent *uart_{nullptr};
    std::string model_;
    bool log_all_{false};
    uint32_t read_delay_ = 10;
    uint32_t read_retry_sleep_ = 10;
    uint8_t read_retry_attempts_ = 5;
    uint32_t command_gap_ = 100;
};

class RegoBase : public PollingComponent {
public:
    void register_hub(RegoInterfaceComponent *hub){ this->hub_ = hub; }
    void set_rego_variable(std::uint16_t rego_variable) { this->rego_variable_ = rego_variable; }
    void set_rego_address(std::uint8_t rego_address) { this->rego_address_ = rego_address; }
    void update() override { }

protected:
    std::string int_to_hex(std::uint16_t value) {
        std::stringstream stream;
        stream << std::setfill('0') << std::setw(sizeof(value)*2) << std::hex << value;
        return stream.str();
    }

    RegoInterfaceComponent *hub_;
    std::uint16_t rego_variable_;
    std::uint8_t rego_address_ = 0x02;
};

}  // namespace rego
}  // namespace esphome
