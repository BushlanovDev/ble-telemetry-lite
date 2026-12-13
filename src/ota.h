#pragma once
#include <stddef.h>
#include <stdint.h>

class OtaWriter {
public:
    virtual bool begin(size_t size) = 0;

    virtual size_t write(uint8_t *data, size_t length) = 0;

    virtual bool end(bool unknownSize) = 0;

    virtual void abort() = 0;

protected:
    ~OtaWriter() = default;
};

struct OtaResult {
    int status;
    const char *message;
};

// All calls are serialized by the AsyncTCP event task. Never dereference owner_.
class OtaUpload {
public:
    explicit OtaUpload(OtaWriter &writer) noexcept :
        writer_(writer) {
    }

    static const char *checkHeader(const uint8_t *data, size_t length, uint16_t chip);

    bool start(const void *request, uint16_t chip, const char *size);

    void verifySize(const void *request, const char *size);

    void chunk(const void *request, size_t index, uint8_t *data, size_t length, bool final);

    OtaResult finish(const void *request);

    void disconnect(const void *request);

private:
    void reject(int status, const char *message);

    OtaWriter &writer_;
    const void *owner_ = nullptr;
    OtaResult error_{0, nullptr};
    uint16_t chip_ = 0;
    uint8_t header_[36];
    size_t expected_ = 0, received_ = 0;
    bool started_ = false, final_ = false, completed_ = false;
};
