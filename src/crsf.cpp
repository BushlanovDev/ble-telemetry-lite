#include "crsf.h"
#include <cstring>

static bool isAddress(uint8_t b) {
    return b == CRSF_ADDRESS_RADIO || b == CRSF_ADDRESS_RX || b == CRSF_ADDRESS_TX || b == CRSF_SYNC_BYTE;
}

void CrsfParser::reset() {
    used_ = 0;
    recovering_ = false;
}

void CrsfParser::feed(uint8_t byte, uint32_t now) {
    if (!used_ && !isAddress(byte))
        return;
    lastByte_ = now;
    buffer_[used_++] = byte;
    if (used_ == 2 || (used_ > 2 && used_ == size_t(buffer_[1]) + 2))
        parse(false);
}

void CrsfParser::expire(uint32_t now, uint32_t baud) {
    if (!used_)
        return;
    const uint32_t limit = (CRSF_MAX_PACKET_SIZE * 10000UL + baud - 1) / baud + 10;
    if (now - lastByte_ >= (limit < 30 ? 30 : limit))
        parse(true);
}

// Preserve an incomplete candidate until its CRC can be checked or it times out.
// Only after that can a sync byte inside its payload start a new frame.
void CrsfParser::parse(bool expired) {
    size_t pos = 0;
    while (pos < used_) {
        const uint8_t *p = buffer_ + pos;
        const size_t remaining = used_ - pos;
        if (!isAddress(*p)) {
            ++pos;
            continue;
        }
        if (remaining >= 2 && (p[1] < CRSF_MIN_PAYLOAD_SIZE || p[1] > CRSF_MAX_PAYLOAD_SIZE)) {
            ++lengthErrors;
        } else if (remaining < 2 || remaining < size_t(p[1]) + 2) {
            if (!expired)
                break;
        } else if (crc_.calc(p + 2, p[1] - 1) == p[p[1] + 1]) {
            if (recovering_)
                ++resyncs;
            recovering_ = false;
            receive_(p, p[1] + 2);
            pos += p[1] + 2;
            continue;
        } else {
            ++crcErrors;
        }
        recovering_ = true;
        ++pos;
    }
    if (pos) {
        used_ -= pos;
        if (used_)
            std::memmove(buffer_, buffer_ + pos, used_);
    }
}
