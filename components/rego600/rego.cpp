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
    ESP_LOGCONFIG(TAG, "  UART device: %s", this->uart_);  // TODO: Need a "to_str" representation
    // ESP_LOGCONFIG(TAG, "  UART device: %s", std::to_string(this->uart_->get_baud_rate()));
    ESP_LOGCONFIG(TAG, "  Model: %s", this->model_);  // TODO: Need a "to_str" representation
}

void RegoInterfaceComponent::loop() {
    if (this->bussy_) {
        this->bussy_counter_++;
    }
    else {
        this->bussy_counter_ = 0;
        // Check the UART rx-buffer for received data that is not requested by any entity
        int available = 0;
        uint8_t response[MAX_READ];
        if ((available = this->uart_->available()) > 0) {
            // this->activity_set_active("Reading data");
            size_t read_bytes = std::min<size_t>(available, MAX_READ);
            this->uart_->read_array(response, read_bytes);
            ESP_LOGI(TAG, "Data received from UART outside request: %s", this->data_to_hexstr(response, available).c_str());
        }
    }
    if (this->bussy_counter_ > 2000) {  // TODO: This can probably be solved much better with a timer or time-delta function
        ESP_LOGD(TAG, "Max bussy_counter reached, resetting and enabling communication");
        this->bussy_ = false;
        this->bussy_counter_ = 0;
    }
}

bool RegoInterfaceComponent::read_value(int16_t reg, int16_t *result)
{
    // ESP_LOGD(TAG, "Processing read of register %s (%u)", this->data_to_hexstr, this->data_to_hexstr(reg, sizeof(reg)).c_str(), reg);
    size_t available = 0;
    uint8_t response[MAX_READ];
    if (! this->command_and_response(0x81, 0x02, reg, 0x00, &available, response))
    {
        return false;
    }

    if (available != 5) {
        ESP_LOGE(TAG, "Response wrong size");
        return false;
    }

    if (! (response[0] == 0x01 || response[0] == 0x0C)) {
        ESP_LOGE(TAG, "Response from wrong address");
        return false;
    }

    if (response[4] != (response[1]^response[2]^response[3])) {
        ESP_LOGE(TAG, "Response wrong checksum");
        return false;
    }

    *result = ( (int16_t)*(response+1) << 14 ) | ( (int16_t)*(response+2) << 7 ) | (int16_t)*(response+3);
    ESP_LOGD(TAG, "Response decoded to %d", *result);
    return true;
}


bool RegoInterfaceComponent::read_text(int16_t reg, std::string *result)
{
    // ESP_LOGD(TAG, "Processing read of register %s (%u)", this->data_to_hexstr, this->data_to_hexstr(reg, sizeof(reg)).c_str(), reg);
    size_t available = 0;
    uint8_t response[MAX_READ];
    if (! this->command_and_response(0x81, 0x04, reg, 0x00, &available, response))
    {
        return false;
    }

    if (available < 4) {
        ESP_LOGE(TAG, "Response too short %u", available);
        return false;
    }

    if (! (response[0] == 0x01 || response[0] == 0x0C)) {
        ESP_LOGE(TAG, "Response from wrong address");
        return false;
    }

    uint8_t calc_checksum = 0;
    for (int i=1; (i+1)<available; i++)
    {
        calc_checksum ^= response[i];
    }
    if (response[available + 1] != calc_checksum) {
        ESP_LOGE(TAG, "Response wrong checksum");
        return false;
    }

    // std::stringstream ss;
    // // ss << std::hex;
    // for (int i=1; (i+2)<available; i+=2)
    //     char letter = (char)(response[i] << 4 | response[i+1]);
    //     ss << letter;
    //     // ss << std::setw(2) << std::setfill('0') << (int)data[i];
    // std::string text_string = ss.str();


    uint8_t result_size = (available - 2) / 2;
    // uint8_t text[MAX_READ / 2];
    char text[MAX_READ / 2];
    int j = 0;
    for (int i=1; (i+2)<available; i+=2)
    {
        text[j] = (char)(response[i] << 4 | response[i+1]);
        j++;
    }
    std::string text_string(text, j);
    // *result = ( (int16_t)*(response+1) << 14 ) | ( (int16_t)*(response+2) << 7 ) | (int16_t)*(response+3);
    // ESP_LOGD(TAG, "Response decoded to %d", *result);
    return true;
}

bool RegoInterfaceComponent::write_value(int16_t reg, int16_t value, uint16_t *result)
{
    // ESP_LOGD(TAG, "Processing write value %u to register %s (%u)", value, this->data_to_hexstr, data_to_hexstr(reg, sizeof(reg)).c_str(), reg);
    size_t available = 0;
    uint8_t response[MAX_READ];
    if (! this->command_and_response(0x81, 0x03, reg, value, &available, response))
    {
        return false;
    }

    if (available == 1 && response[0] == 0x01) {
        *result = response[0];
        ESP_LOGD(TAG, "Positive response to write command (%u)", *result);
        return true;
    }

    return false;
}

void RegoInterfaceComponent::int16_to_7bit_array(int16_t value, uint8_t *write_array)
{
    *(write_array+2) = (uint8_t)value & 0x7F;
    *(write_array+1) = (uint8_t)(value>>7) & 0x7F;
    *write_array = (uint8_t)(value>>14) & 0x03;
}

std::string RegoInterfaceComponent::data_to_hexstr(const uint8_t *data, size_t len)
{
    std::stringstream ss;
    ss << std::hex;
    for( int i(0) ; i < len; ++i )
        ss << std::setw(2) << std::setfill('0') << (int)data[i];
    return ss.str();
}

bool RegoInterfaceComponent::command_and_response(uint8_t addr, uint8_t cmd, uint16_t reg, uint16_t val, size_t *available, uint8_t *response)
{
    if (this->bussy_) {
        if (this->log_all_) {
            ESP_LOGW(TAG, "UART bus bussy (%u), more attempts will be made", this->bussy_counter_);
        }
        return false;
    }
    else if (this->log_all_) {
        ESP_LOGD(TAG, "UART bus free to use");
    }
    this->bussy_ = true;

    // Compose command
    uint8_t request[9];
    *request = addr;
    *(request+1) = cmd;
    this->int16_to_7bit_array(reg,request+2);
    this->int16_to_7bit_array(val,request+5);
    *(request+8) = 0;
    for (int i=2; i< 8; i++)
    {
        *(request+8) ^= *(request+i); // update XOR with data
    }

    // The Rego ignores a command that arrives too soon after its previous
    // answer: keep a minimum gap between the end of one transaction and the
    // start of the next.
    if (this->command_gap_ > 0 && this->last_transaction_end_ != 0) {
        uint32_t since = millis() - this->last_transaction_end_;
        if (since < this->command_gap_) {
            delay(this->command_gap_ - since);
        }
    }

    // Discard any stale bytes (late answer to a previous, timed-out request)
    // so they are not taken as the answer to this request.
    {
        uint8_t junk[MAX_READ];
        size_t n;
        while ((n = this->uart_->available()) > 0) {
            n = std::min<size_t>(n, MAX_READ);
            this->uart_->read_array(junk, n);
            ESP_LOGW(TAG, "Discarded stale UART data before send: %s", this->data_to_hexstr(junk, n).c_str());
        }
    }

    // Send command
    ESP_LOGD(TAG, "Command to send: %s", this->data_to_hexstr(request, sizeof(request)).c_str());
    this->uart_->write_array(request, sizeof(request));
    this->uart_->flush();

    // Expected answer length: read value = 5 bytes, write = 1 byte (ack).
    // Other commands (text etc.) have unknown length: wait for silence instead.
    size_t expected = 0;
    if (cmd == 0x02) expected = 5;
    else if (cmd == 0x03) expected = 1;

    // Collect bytes until the full answer has arrived (or timeout).
    // Earlier code took whatever was in the buffer at the first poll, which
    // split answers in two and shifted all following values one step.
    const uint32_t timeout = (uint32_t) this->read_delay_ +
                             (uint32_t) this->read_retry_attempts_ * this->read_retry_sleep_;
    const uint32_t start = millis();
    uint32_t last_rx = start;
    *available = 0;
    while (true) {
        size_t n = this->uart_->available();
        if (n > 0) {
            n = std::min<size_t>(n, MAX_READ - *available);
            if (n == 0) break;  // buffer full
            this->uart_->read_array(response + *available, n);
            *available += n;
            last_rx = millis();
            if (expected > 0 && *available >= expected) break;
        }
        uint32_t now = millis();
        if (expected == 0 && *available > 0 && (now - last_rx) > 20) break;  // unknown length: 20 ms silence
        if ((now - start) > timeout) break;
        delay(2);
    }

    this->bussy_ = false;
    this->last_transaction_end_ = millis();
    if (*available == 0) {
        ESP_LOGE(TAG, "No response within %u ms", timeout);
        return false;
    }
    ESP_LOGD(TAG, "Response received: %s (%u ms)", this->data_to_hexstr(response, *available).c_str(),
             (unsigned) (millis() - start));
    if (expected > 0 && *available < expected) {
        ESP_LOGE(TAG, "Incomplete response (%u of %u bytes) within %u ms", *available, expected, timeout);
        return false;
    }
    return true;
}

}  // namespace rego
}  // namespace esphome
