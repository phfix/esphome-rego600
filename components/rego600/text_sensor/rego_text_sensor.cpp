#include "rego_text_sensor.h"

namespace esphome {
namespace rego {

static const char *TAG = "rego.text_sensor";

static const size_t ERROR_LINE_LEN = 42;
static const uint8_t NO_ERROR = 0xFF;

// Error codes as listed by BlueAndi/IVTRego6xxControl (Rego6xxErrorRsp.cpp).
static const char *const ERROR_TEXTS[] = {
    "Givarfel GT1 radiatorretur",          // 0
    "Givarfel GT2 utomhus",                // 1
    "Givarfel GT3 varmvatten",             // 2
    "Givarfel GT4 shunt/framledning",      // 3
    "Givarfel GT5 rum",                    // 4
    "Givarfel GT6 kompressor",             // 5
    "Givarfel GT8 värmebärare ut",         // 6
    "Givarfel GT9 värmebärare in",         // 7
    "Givarfel GT10 köldbärare in",         // 8
    "Givarfel GT11 köldbärare ut",         // 9
    "Motorskydd kompressor",               // 10
    "Elkassett",                           // 11
    "Motorskydd köldbärarpump (MB2)",      // 12
    "Lågtryckspressostat (LP)",            // 13
    "Högtryckspressostat (HP)",            // 14
    "Hög retur (GT9)",                     // 15
    "Värmebärare ut över max (GT8)",       // 16
    "Köldbärare in under gräns (GT10)",    // 17
    "Köldbärare ut under gräns (GT11)",    // 18
    "Överhettning kompressor (GT6)",       // 19
    "Fel fasföljd",                        // 20
    "Strömavbrott",                        // 21
    "Värmebärare delta T för hög",         // 22
};

const char *RegoLastErrorTextSensor::describe(uint8_t code) {
    if (code < sizeof(ERROR_TEXTS) / sizeof(ERROR_TEXTS[0])) {
        return ERROR_TEXTS[code];
    }
    return nullptr;
}

static uint8_t nibbles_to_byte(const uint8_t *p) {
    return (uint8_t) (((p[0] & 0x0F) << 4) | (p[1] & 0x0F));
}

bool RegoLastErrorTextSensor::decode(const uint8_t *data, size_t len, std::string *text) {
    if (data == nullptr || len < 2) {
        return false;
    }
    // "No error" may come as a short answer, so check it before the length.
    if (data[1] == NO_ERROR) {
        *text = "Inget larm loggat";
        return true;
    }
    if (len < ERROR_LINE_LEN) {
        ESP_LOGW(TAG, "Error line too short (%u bytes)", (unsigned) len);
        return false;
    }
    uint8_t checksum = 0;
    for (size_t i = 1; i < ERROR_LINE_LEN - 1; i++) {
        checksum ^= data[i];
    }
    if (checksum != data[ERROR_LINE_LEN - 1]) {
        ESP_LOGW(TAG, "Error line wrong checksum");
        return false;
    }

    uint8_t code = nibbles_to_byte(data + 1);

    // Time stamp "YYMMDD HH:MM:SS" -> "20YY-MM-DD HH:MM:SS"
    char ts[16];
    for (size_t i = 0; i < 15; i++) {
        char c = (char) nibbles_to_byte(data + 3 + 2 * i);
        ts[i] = (c >= 0x20 && c < 0x7F) ? c : '?';
    }
    ts[15] = '\0';
    std::string when;
    if (ts[6] == ' ') {
        when = std::string("20") + ts[0] + ts[1] + "-" + ts[2] + ts[3] + "-" + ts[4] + ts[5] + (ts + 6);
    } else {
        when = ts;
    }

    const char *desc = describe(code);
    char buf[96];
    if (desc != nullptr) {
        snprintf(buf, sizeof(buf), "%s (%s)", desc, when.c_str());
    } else {
        snprintf(buf, sizeof(buf), "Okänd felkod %u (%s)", code, when.c_str());
    }
    *text = buf;
    return true;
}

void RegoLastErrorTextSensor::dump_config() {
    ESP_LOGCONFIG(TAG, "Rego last error text sensor:");
    LOG_TEXT_SENSOR("  ", "TextSensor", this);
    ESP_LOGCONFIG(TAG, "  Hub: %s", this->hub_->to_str().c_str());
}

void RegoLastErrorTextSensor::update() {
    this->hub_->read_raw(this, CMD_READ_LAST_ERROR, 0, ERROR_LINE_LEN,
                         [this](bool complete, const uint8_t *data, size_t len) {
        std::string text;
        if (RegoLastErrorTextSensor::decode(data, len, &text)) {
            if (text != this->state) {
                this->publish_state(text);
            }
        } else {
            ESP_LOGE(TAG, "Could not read last error for \"%s\" (%u bytes)", this->get_name().c_str(),
                     (unsigned) len);
        }
    });
}

static const size_t DISPLAY_ROW_LEN = 42;
static const size_t DISPLAY_CHARS = 20;

bool RegoDisplayTextSensor::decode(const uint8_t *data, size_t len, std::string *text) {
    if (data == nullptr || len < DISPLAY_ROW_LEN) {
        return false;
    }
    uint8_t checksum = 0;
    for (size_t i = 1; i < DISPLAY_ROW_LEN - 1; i++) {
        checksum ^= data[i];
    }
    if (checksum != data[DISPLAY_ROW_LEN - 1]) {
        ESP_LOGW(TAG, "Display row wrong checksum");
        return false;
    }
    std::string out;
    for (size_t i = 0; i < DISPLAY_CHARS; i++) {
        uint8_t c = nibbles_to_byte(data + 1 + 2 * i);
        if (c < 0x20 || c == 0x7F) {
            out += ' ';            // control characters and padding
        } else if (c < 0x80) {
            out += (char) c;
        } else {                   // ISO 8859-1 -> UTF-8
            out += (char) (0xC0 | (c >> 6));
            out += (char) (0x80 | (c & 0x3F));
        }
    }
    size_t end = out.find_last_not_of(' ');
    out.erase(end == std::string::npos ? 0 : end + 1);
    *text = out;
    return true;
}

void RegoDisplayTextSensor::dump_config() {
    ESP_LOGCONFIG(TAG, "Rego display text sensor:");
    LOG_TEXT_SENSOR("  ", "TextSensor", this);
    ESP_LOGCONFIG(TAG, "  Row: %u", (unsigned) this->rego_variable_ + 1);
    ESP_LOGCONFIG(TAG, "  Hub: %s", this->hub_->to_str().c_str());
}

void RegoDisplayTextSensor::update() {
    this->hub_->read_raw(this, CMD_READ_DISPLAY, this->rego_variable_, DISPLAY_ROW_LEN,
                         [this](bool complete, const uint8_t *data, size_t len) {
        std::string text;
        if (complete && RegoDisplayTextSensor::decode(data, len, &text)) {
            if (text != this->state || !this->has_state()) {
                this->publish_state(text);
            }
        } else {
            ESP_LOGE(TAG, "Could not read display row %u for \"%s\" (%u bytes)",
                     (unsigned) this->rego_variable_ + 1, this->get_name().c_str(), (unsigned) len);
        }
    });
}

}  // namespace rego
}  // namespace esphome
