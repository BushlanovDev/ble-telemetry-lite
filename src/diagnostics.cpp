#include "diagnostics.h"
#include <cmath>
#include <cstdio>

bool Diagnostics::sample(uint32_t now) {
    const uint32_t elapsed = now - lastSample;
    if (elapsed < 1000)
        return false;
    lastSample = now;
    uptimeMs += elapsed;
    bytesPerSec = uint64_t(rxBytes) * 1000 / elapsed;
    framesPerSec = uint64_t(valid) * 1000 / elapsed;
    sentPerSec = uint64_t(sent) * 1000 / elapsed;
    rxBytes = valid = sent = 0;
    return true;
}

size_t Diagnostics::json(bool ble, char *out, size_t capacity) const {
    char temperature[16] = "null";
    if (std::isfinite(temperatureC)) {
        const int length = std::snprintf(temperature, sizeof(temperature), "%.1f", temperatureC);
        if (length < 0 || size_t(length) >= sizeof(temperature))
            return 0;
    }

    const int n = std::snprintf(out, capacity,
                           "{\"version\":1,\"state\":\"%s\",\"baud\":%lu,\"uart_status\":%u,"
                           "\"rx_bytes_s\":%lu,\"valid_frames_s\":%lu,\"crc_errors\":%lu,\"length_errors\":%lu,"
                           "\"resyncs\":%lu,\"overflows\":%lu,\"%s\":%u,\"%s\":%lu,\"dropped\":%lu,"
                           "\"free_heap\":%lu,\"uptime_s\":%llu,\"chip_temp_c\":%s}",
                           baudStateName(state), (unsigned long)baud, unsigned(uartStatus), (unsigned long)bytesPerSec,
                           (unsigned long)framesPerSec, (unsigned long)crcErrors, (unsigned long)lengthErrors,
                           (unsigned long)resyncs, (unsigned long)overflows, ble ? "mtu" : "clients",
                           unsigned(ble ? mtu : clients), ble ? "notifications_s" : "sent_frames_s",
                           (unsigned long)sentPerSec, (unsigned long)dropped, (unsigned long)freeHeap,
                           (unsigned long long)(uptimeMs / 1000), temperature);

    return n > 0 && size_t(n) < capacity ? size_t(n) : 0;
}
