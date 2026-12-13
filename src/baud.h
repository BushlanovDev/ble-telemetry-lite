#pragma once
#include <stdint.h>

#define DEFAULT_SERIAL_BAUDRATE 115200
#define SERIAL_BAUDRATE_MIN 1200
#define SERIAL_BAUDRATE_MAX 5250000

enum class BaudState { Waiting, Detecting, Locked, Failed, Manual };

const char *baudStateName(BaudState state);

inline bool isValidBaudrate(uint32_t b) { return b >= SERIAL_BAUDRATE_MIN && b <= SERIAL_BAUDRATE_MAX; }

inline uint32_t savedManualRate(uint32_t stored, bool automatic) {
    return !automatic && isValidBaudrate(stored) ? stored : 0;
}

class BaudDetector {
public:
    void configure(uint32_t manual, uint32_t lastAuto);

    void bytes(uint32_t now);

    void frame();

    void tick(uint32_t now);

    BaudState state() const { return state_; }
    uint32_t rate() const { return order_[index_]; }

private:
    void start(uint32_t now);

    BaudState state_ = BaudState::Waiting;
    uint32_t order_[7] = {DEFAULT_SERIAL_BAUDRATE};
    uint32_t preferred_ = DEFAULT_SERIAL_BAUDRATE;
    uint32_t since_ = 0, last_ = 0;
    unsigned index_ = 0, passes_ = 0, frames_ = 0;
};
