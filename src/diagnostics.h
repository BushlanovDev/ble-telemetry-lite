#pragma once
#include <cmath>
#include <stddef.h>
#include "baud.h"

struct Diagnostics {
    uint32_t rxBytes = 0, valid = 0, sent = 0;
    uint32_t bytesPerSec = 0, framesPerSec = 0, sentPerSec = 0;
    uint32_t crcErrors = 0, lengthErrors = 0, resyncs = 0, overflows = 0, dropped = 0;
    uint32_t freeHeap = 0, baud = DEFAULT_SERIAL_BAUDRATE;
    float temperatureC = NAN;
    uint64_t uptimeMs = 0;
    uint16_t mtu = 23, clients = 0;
    uint8_t uartStatus = 1;
    BaudState state = BaudState::Waiting;

    void recordSend(bool telemetry, bool accepted) {
        if (telemetry) {
            if (accepted)
                ++sent;
            else
                ++dropped;
        }
    }

    bool sample(uint32_t now);

    size_t json(bool ble, char *out, size_t capacity) const;

private:
    uint32_t lastSample = 0;
};
