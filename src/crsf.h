#pragma once
#include <stddef.h>
#include "crc.h"

#define CRSF_ADDRESS_RADIO 0xEA
#define CRSF_ADDRESS_RX 0xEC
#define CRSF_ADDRESS_TX 0xEE
#define CRSF_SYNC_BYTE 0xC8
#define CRSF_PING_PACKET_ID 0x28
#define CRSF_RC_SYNC_PACKET_ID 0x3A
#define CRSF_MAX_PACKET_SIZE 64
#define CRSF_MIN_PAYLOAD_SIZE 3
#define CRSF_MAX_PAYLOAD_SIZE 62
#define CRSF_CRC_POLY 0xD5

class CrsfParser {
public:
    using Receiver = void (*)(const uint8_t *, size_t);

    explicit CrsfParser(Receiver receive) noexcept :
        receive_(receive) {
    }

    void feed(uint8_t byte, uint32_t now);

    void expire(uint32_t now, uint32_t baud);

    void reset();

    uint32_t lengthErrors = 0;
    uint32_t crcErrors = 0;
    uint32_t resyncs = 0;

private:
    void parse(bool expired);

    Receiver receive_;
    GENERIC_CRC8 crc_{CRSF_CRC_POLY};
    uint8_t buffer_[CRSF_MAX_PACKET_SIZE];
    size_t used_ = 0;
    uint32_t lastByte_ = 0;
    bool recovering_ = false;
};
