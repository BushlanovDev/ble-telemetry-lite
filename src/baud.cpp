#include "baud.h"

static constexpr uint32_t rates[] = {DEFAULT_SERIAL_BAUDRATE, 57600, 400000, 921600, 1870000, 3750000, 5250000};
static constexpr uint32_t windowMs = 2000;

const char *baudStateName(BaudState state) {
    static const char *const names[] = {"WAITING", "DETECTING", "LOCKED", "FAILED", "MANUAL"};
    return names[static_cast<unsigned>(state)];
}

void BaudDetector::configure(uint32_t manual, uint32_t lastAuto) {
    preferred_ = DEFAULT_SERIAL_BAUDRATE;
    for (auto b: rates) {
        if (b == lastAuto)
            preferred_ = b;
    }
    index_ = 0;
    order_[0] = manual ? manual : preferred_;
    state_ = manual ? BaudState::Manual : BaudState::Waiting;
}

void BaudDetector::start(uint32_t now) {
    static_assert(sizeof(order_) == sizeof(rates), "Candidate array must fit the baud list");
    // After a quiet interval keep the speed at which the first byte arrived.
    const uint32_t first = rate();
    unsigned n = 0;
    order_[n++] = first;
    if (preferred_ != first)
        order_[n++] = preferred_;
    for (auto b: rates) {
        if (b != first && b != preferred_)
            order_[n++] = b;
    }
    index_ = passes_ = frames_ = 0;
    since_ = now;
    state_ = BaudState::Detecting;
}

void BaudDetector::bytes(uint32_t now) {
    // A read can cross the silence deadline between two calls to tick().
    const bool paused = (state_ == BaudState::Detecting || state_ == BaudState::Failed) && now - last_ >= windowMs;
    if (state_ == BaudState::Waiting || paused)
        start(now);
    last_ = now;
}

void BaudDetector::frame() {
    if (state_ == BaudState::Detecting && ++frames_ == 3)
        state_ = BaudState::Locked;
}

void BaudDetector::tick(uint32_t now) {
    if (state_ != BaudState::Detecting && state_ != BaudState::Failed)
        return;
    if (now - last_ >= windowMs) {
        state_ = BaudState::Waiting;
        return;
    }
    if (state_ == BaudState::Failed || now - since_ < windowMs)
        return;
    since_ = now;
    frames_ = 0;
    if (++index_ == sizeof(rates) / sizeof(*rates)) {
        index_ = 0;
        if (++passes_ == 2)
            state_ = BaudState::Failed;
    }
}
