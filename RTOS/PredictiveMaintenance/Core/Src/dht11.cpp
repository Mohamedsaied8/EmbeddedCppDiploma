/*
 * dht11.cpp
 *
 *  Protocol (after the >= 18 ms start low):
 *    host releases   -> line goes high 20..40 us
 *    sensor response -> 80 us low, 80 us high
 *    40 data bits    -> each: 50 us low, then high 26..28 us ('0') or 70 us ('1')
 *    bytes: RH int, RH dec, T int, T dec, checksum (sum of the first 4)
 */

#include "dht11.h"

namespace dht11 {

int32_t Dht11::waitWhile(bool level, uint16_t timeoutUs) const {
    const tim::Timer* t = tim::get(m_timer);
    const uint16_t start = t->counter();
    while (m_pin.read() == level) {
        if (t->elapsedSince(start) > timeoutUs) { return -1; }
    }
    return t->elapsedSince(start);
}

Status Dht11::finishRead(Reading& out) const {
    m_pin.set();                                    // release, pull-up takes over

    // Sensor response: (high) -> low 80 us -> high 80 us -> first bit low
    if (waitWhile(true,  timing::kResponseTimeoutUs) < 0) { return Status::NoResponse; }
    if (waitWhile(false, timing::kResponseTimeoutUs) < 0) { return Status::NoResponse; }
    if (waitWhile(true,  timing::kResponseTimeoutUs) < 0) { return Status::NoResponse; }

    uint8_t data[5] = {0U, 0U, 0U, 0U, 0U};
    for (uint8_t i = 0; i < 40U; ++i) {
        if (waitWhile(false, timing::kResponseTimeoutUs) < 0) { return Status::Timeout; }
        const int32_t highUs = waitWhile(true, timing::kResponseTimeoutUs);
        if (highUs < 0) { return Status::Timeout; }
        data[i / 8U] = static_cast<uint8_t>(data[i / 8U] << 1);
        if (highUs > timing::kBitOneThresholdUs) { data[i / 8U] |= 1U; }
    }

    const uint8_t sum = static_cast<uint8_t>(data[0] + data[1] + data[2] + data[3]);
    if (sum != data[4]) { return Status::Checksum; }

    out.humidity     = data[0] + data[1] * 0.1f;
    // DHT11 clones put tenths in byte 3; bit 7 = negative on some versions
    const float t    = data[2] + (data[3] & 0x7FU) * 0.1f;
    out.temperatureC = (data[3] & 0x80U) ? -t : t;
    return Status::Ok;
}

} // namespace dht11
