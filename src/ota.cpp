#include "ota.h"
#include <cstring>

const char *OtaUpload::checkHeader(const uint8_t *data, size_t length, uint16_t chip) {
    if (length < sizeof(header_) || data[0] != 0xe9)
        return "Invalid ESP image header";
    if ((unsigned(data[12]) | (unsigned(data[13]) << 8U)) != chip)
        return "Firmware is for a different chip";
    // ESP_APP_DESC_MAGIC_WORD follows the image and first segment headers.
    const uint8_t magic[] = {0x32, 0x54, 0xcd, 0xab};
    if (std::memcmp(data + 32, magic, sizeof(magic)) != 0)
        return "Select the application firmware.bin from the release ZIP";
    return nullptr;
}

void OtaUpload::reject(int status, const char *message) {
    if (started_)
        writer_.abort();
    started_ = false;
    error_ = {status, message};
}

static size_t parseSize(const char *text) {
    size_t value = 0;
    for (; *text; ++text) {
        if (*text < '0' || *text > '9' || value > (UINT32_MAX - (*text - '0')) / 10)
            return 0;
        value = value * 10 + (*text - '0');
    }
    return value == UINT32_MAX ? 0 : value;
}

void OtaUpload::verifySize(const void *request, const char *size) {
    if (request == owner_ && !error_.status && parseSize(size) != received_)
        reject(400, "Firmware size mismatch");
}

bool OtaUpload::start(const void *request, uint16_t chip, const char *size) {
    if (owner_ || completed_)
        return false;
    owner_ = request;
    chip_ = chip;
    received_ = expected_ = 0;
    started_ = final_ = false;
    error_ = {0, nullptr};
    if (size) {
        expected_ = parseSize(size);
        if (expected_ < sizeof(header_))
            reject(400, "Invalid firmware size");
    }
    return true;
}

void OtaUpload::chunk(const void *request, size_t index, uint8_t *data, size_t length, bool final) {
    if (owner_ != request || error_.status)
        return;
    if (final_ || index != received_ || (expected_ && length > expected_ - received_)) {
        reject(400, "Unexpected file offset or length");
        return;
    }
    final_ = final;
    if (!started_) {
        const size_t need = sizeof(header_) - received_;
        const size_t take = length < need ? length : need;
        if (take)
            std::memcpy(header_ + received_, data, take);
        received_ += take;
        if (received_ < sizeof(header_))
            return;
        const char *reason = checkHeader(header_, received_, chip_);
        if (reason) {
            reject(400, reason);
            return;
        }
        started_ = writer_.begin(expected_);
        if (!started_) {
            reject(500, "Could not start firmware update");
            return;
        }
        if (writer_.write(header_, sizeof(header_)) != sizeof(header_)) {
            reject(500, "Could not write firmware header");
            return;
        }
        data += take;
        length -= take;
    }
    if (length && writer_.write(data, length) != length) {
        reject(500, "Could not write firmware");
        return;
    }
    received_ += length;
}

OtaResult OtaUpload::finish(const void *request) {
    if (owner_ != request) {
        if (owner_ || completed_)
            return {409, "Another update is in progress"};
        return {400, "Missing firmware.bin"};
    }
    if (!error_.status && (!started_ || !final_ || (expected_ && received_ != expected_)))
        reject(400, "Incomplete firmware upload");
    if (!error_.status) {
        completed_ = writer_.end(!expected_);
        if (!completed_)
            reject(500, "Firmware validation or activation failed");
    }
    started_ = false;
    owner_ = nullptr;
    return completed_ ? OtaResult{200, "OK"} : error_;
}

void OtaUpload::disconnect(const void *request) {
    if (owner_ != request)
        return;
    if (started_)
        writer_.abort();
    started_ = false;
    owner_ = nullptr;
}
