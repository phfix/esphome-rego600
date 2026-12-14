#include "rego.h"

#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/core/util.h"
#include "esphome/core/version.h"

namespace esphome {
namespace rego {

static const char *TAG = "rego";

void RegoInterfaceComponent::dump_config() {
    ESP_LOGCONFIG(TAG, "Rego Interface:");
    ESP_LOGCONFIG(TAG, "  %s", this->to_str().c_str());
    ESP_LOGCONFIG(TAG, "  Timeout: %u ms, command gap: %u ms", (unsigned) this->response_timeout_(), (unsigned) this->command_gap_);
}

bool RegoInterfaceComponent::is_queued_(const void *owner, uint8_t cmd, int16_t reg) const {
    // Already queued or in flight for this caller: its answer is on the way.
    for (const Request &q : this->queue_) {
        if (q.cmd == cmd && q.owner == owner && q.reg == reg) {
            if (this->log_all_) {
                ESP_LOGD(TAG, "Command %02x for 0x%04x already queued, skipping", cmd, (unsigned) (uint16_t) reg);
            }
            return true;
        }
    }
    return false;
}

void RegoInterfaceComponent::read_value(const void *owner, int16_t reg, ReadCallback cb, uint8_t cmd) {
    if (this->is_queued_(owner, cmd, reg)) return;
    Request req{};
    req.owner = owner;
    req.cmd = cmd;
    req.reg = reg;
    req.val = 0;
    req.expected = 5;
    req.on_read = std::move(cb);
    this->enqueue_(std::move(req));
}

void RegoInterfaceComponent::read_raw(const void *owner, uint8_t cmd, int16_t reg, size_t expected, RawCallback cb) {
    if (this->is_queued_(owner, cmd, reg)) return;
    Request req{};
    req.owner = owner;
    req.cmd = cmd;
    req.reg = reg;
    req.val = 0;
    req.expected = std::min<size_t>(expected, MAX_READ);
    req.on_raw = std::move(cb);
    this->enqueue_(std::move(req));
}

void RegoInterfaceComponent::write_value(const void *owner, int16_t reg, int16_t value, WriteCallback cb) {
    // A write to the same register still waiting in the queue takes the new
    // value instead. The front request is skipped while it is in flight.
    size_t first = (this->state_ == State::WAITING) ? 1 : 0;
    for (size_t i = first; i < this->queue_.size(); i++) {
        Request &q = this->queue_[i];
        if (q.cmd == CMD_WRITE_SYSTEM_REG && q.reg == reg) {
            ESP_LOGD(TAG, "Write to 0x%04x already queued, replacing value %d with %d",
                     (unsigned) (uint16_t) reg, (int) q.val, value);
            q.owner = owner;
            q.val = value;
            q.on_write = std::move(cb);
            return;
        }
    }
    Request req{};
    req.owner = owner;
    req.cmd = CMD_WRITE_SYSTEM_REG;
    req.reg = reg;
    req.val = value;
    req.expected = 1;
    req.on_write = std::move(cb);
    this->enqueue_(std::move(req));
}

void RegoInterfaceComponent::write_front_panel(const void *owner, int16_t reg, int32_t value, WriteCallback cb) {
    Request req{};
    req.owner = owner;
    req.cmd = CMD_WRITE_FRONT_PANEL;
    req.reg = reg;
    req.val = value;
    req.expected = 1;
    req.on_write = std::move(cb);
    this->enqueue_(std::move(req));
}

bool RegoInterfaceComponent::enqueue_(Request &&req) {
    if (this->queue_.size() >= MAX_QUEUE) {
        ESP_LOGW(TAG, "Request queue full (%u), dropping request for register 0x%04x",
                 (unsigned) this->queue_.size(), (unsigned) (uint16_t) req.reg);
        if (req.on_read) req.on_read(false, 0);
        if (req.on_write) req.on_write(false);
        if (req.on_raw) req.on_raw(false, nullptr, 0);
        return false;
    }
    this->queue_.push_back(std::move(req));
    return true;
}

void RegoInterfaceComponent::loop() {
    const uint32_t now = millis();

    if (this->state_ == State::WAITING) {
        size_t n;
        while (this->received_ < MAX_READ && (n = this->uart_->available()) > 0) {
            n = std::min<size_t>(n, MAX_READ - this->received_);
            this->uart_->read_array(this->response_ + this->received_, n);
            this->received_ += n;
        }
        if (this->received_ >= this->expected_) {
            this->finish_request_(true);
        } else if ((now - this->request_start_) > this->response_timeout_()) {
            this->finish_request_(false);
        }
        return;
    }

    if (this->queue_.empty()) {
        // Log data on the bus that nobody asked for
        size_t available = this->uart_->available();
        if (available > 0) {
            uint8_t junk[MAX_READ];
            size_t n = std::min<size_t>(available, MAX_READ);
            this->uart_->read_array(junk, n);
            ESP_LOGI(TAG, "Data received from UART outside request: %s", this->data_to_hexstr(junk, n).c_str());
        }
        return;
    }

    // The Rego ignores a command that arrives too soon after its previous
    // answer: keep a minimum gap between transactions.
    if (this->last_transaction_end_ != 0 && (now - this->last_transaction_end_) < this->command_gap_) {
        return;
    }
    this->start_request_();
}

void RegoInterfaceComponent::start_request_() {
    const Request &req = this->queue_.front();

    // Compose command
    uint8_t request[9];
    request[0] = 0x81;
    request[1] = req.cmd;
    this->int16_to_7bit_array(req.reg, request + 2);
    if (req.cmd == CMD_WRITE_FRONT_PANEL) {
        // Panel values are 21 bits (wheel left = 0x1FFFFF -> 7f 7f 7f)
        int21_to_7bit_array(req.val, request + 5);
    } else {
        this->int16_to_7bit_array((int16_t) req.val, request + 5);
    }
    request[8] = 0;
    for (int i = 2; i < 8; i++) {
        request[8] ^= request[i];
    }

    // Discard any stale bytes (late answer to a previous, timed-out request)
    // so they are not taken as the answer to this request.
    size_t n;
    while ((n = this->uart_->available()) > 0) {
        uint8_t junk[MAX_READ];
        n = std::min<size_t>(n, MAX_READ);
        this->uart_->read_array(junk, n);
        ESP_LOGW(TAG, "Discarded stale UART data before send: %s", this->data_to_hexstr(junk, n).c_str());
    }

    ESP_LOGD(TAG, "Command to send: %s", this->data_to_hexstr(request, sizeof(request)).c_str());
    this->uart_->write_array(request, sizeof(request));
    this->uart_->flush();  // 9 bytes at 19200 baud: about 5 ms

    // Expected answer length: read value = 5 bytes, write = 1 byte (ack),
    // raw reads give their own length.
    this->expected_ = req.expected;
    this->received_ = 0;
    this->request_start_ = millis();
    this->state_ = State::WAITING;
}

void RegoInterfaceComponent::finish_request_(bool complete) {
    // Take the request off the queue before calling back, so a callback may
    // queue a new request (e.g. a retry).
    Request req = std::move(this->queue_.front());
    this->queue_.pop_front();
    this->state_ = State::IDLE;
    this->last_transaction_end_ = millis();

    if (req.on_raw) {
        // The caller interprets the answer itself, also a short one.
        ESP_LOGD(TAG, "Response received: %s (%u of %u bytes, %u ms)",
                 this->data_to_hexstr(this->response_, this->received_).c_str(), (unsigned) this->received_,
                 (unsigned) this->expected_, (unsigned) (this->last_transaction_end_ - this->request_start_));
        req.on_raw(complete, this->response_, this->received_);
        return;
    }

    bool ok = false;
    int16_t value = 0;
    if (!complete) {
        if (this->received_ == 0) {
            ESP_LOGE(TAG, "No response within %u ms", (unsigned) this->response_timeout_());
        } else {
            ESP_LOGE(TAG, "Incomplete response (%u of %u bytes) within %u ms: %s", (unsigned) this->received_,
                     (unsigned) this->expected_, (unsigned) this->response_timeout_(),
                     this->data_to_hexstr(this->response_, this->received_).c_str());
        }
    } else {
        ESP_LOGD(TAG, "Response received: %s (%u ms)", this->data_to_hexstr(this->response_, this->received_).c_str(),
                 (unsigned) (this->last_transaction_end_ - this->request_start_));
        if (req.on_read) {
            // Register and front panel reads share the 5-byte answer
            ok = this->decode_read_(&value);
        } else {
            ok = (this->response_[0] == 0x01);
            if (ok) {
                ESP_LOGD(TAG, "Positive response to write command");
            } else {
                ESP_LOGE(TAG, "Negative response to write command: %02x", this->response_[0]);
            }
        }
    }

    if (req.on_read) req.on_read(ok, value);
    if (req.on_write) req.on_write(ok);
}

bool RegoInterfaceComponent::decode_read_(int16_t *result) {
    const uint8_t *r = this->response_;
    if (!(r[0] == 0x01 || r[0] == 0x0C)) {
        ESP_LOGE(TAG, "Response from wrong address");
        return false;
    }
    if (r[4] != (r[1] ^ r[2] ^ r[3])) {
        ESP_LOGE(TAG, "Response wrong checksum");
        return false;
    }
    *result = ((int16_t) r[1] << 14) | ((int16_t) r[2] << 7) | (int16_t) r[3];
    ESP_LOGD(TAG, "Response decoded to %d", *result);
    return true;
}

void RegoInterfaceComponent::int16_to_7bit_array(int16_t value, uint8_t *write_array)
{
    *(write_array+2) = (uint8_t)value & 0x7F;
    *(write_array+1) = (uint8_t)(value>>7) & 0x7F;
    *write_array = (uint8_t)(value>>14) & 0x03;
}

void RegoInterfaceComponent::int21_to_7bit_array(int32_t value, uint8_t *write_array)
{
    write_array[0] = (uint8_t) ((value >> 14) & 0x7F);
    write_array[1] = (uint8_t) ((value >> 7) & 0x7F);
    write_array[2] = (uint8_t) (value & 0x7F);
}

std::string RegoInterfaceComponent::data_to_hexstr(const uint8_t *data, size_t len)
{
    std::stringstream ss;
    ss << std::hex;
    for( size_t i = 0; i < len; ++i )
        ss << std::setw(2) << std::setfill('0') << (int)data[i];
    return ss.str();
}

}  // namespace rego
}  // namespace esphome
