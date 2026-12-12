/*
 * mpu6050.cpp
 */

#include "mpu6050.h"

namespace mpu6050 {

namespace {
inline int16_t be16(const uint8_t* p) {
    return static_cast<int16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

void shortDelay(uint32_t loops) {
    for (volatile uint32_t i = 0; i < loops; ++i) {}
}
} // namespace

i2c::Status Mpu6050::init(const Config& cfg) {
    i2c::Status st = bus()->writeReg8(m_address, reg::PWR_MGMT_1, reg::PWR_RESET);
    if (st != i2c::Status::Ok) { return st; }
    shortDelay(100'000U);                       // ~100 ms: device reset time

    uint8_t who = 0U;
    st = bus()->readReg(m_address, reg::WHO_AM_I, &who, 1U);
    if (st != i2c::Status::Ok) { return st; }
    if ((who & 0x7EU) != (reg::kWhoAmIValue & 0x7EU)) { return i2c::Status::Nack; }

    const uint8_t setup[][2] = {
        { reg::PWR_MGMT_1,   reg::PWR_CLK_PLL_XGYRO },
        { reg::CONFIG,       static_cast<uint8_t>(cfg.dlpf) },
        { reg::SMPLRT_DIV,   sampleRateDivider(cfg.rateHz) },
        { reg::ACCEL_CONFIG, static_cast<uint8_t>(cfg.accel) },
        { reg::GYRO_CONFIG,  static_cast<uint8_t>(cfg.gyro) },
        { reg::INT_ENABLE,   reg::INT_DATA_RDY },
    };
    for (const auto& r : setup) {
        st = bus()->writeReg8(m_address, r[0], r[1]);
        if (st != i2c::Status::Ok) { return st; }
    }

    m_accelScale = 1.0f / accelLsbPerG(cfg.accel);
    m_gyroScale  = 1.0f / gyroLsbPerDps(cfg.gyro);
    return i2c::Status::Ok;
}

i2c::Status Mpu6050::read(Sample& out) {
    uint8_t raw[14];
    const i2c::Status st = bus()->readReg(m_address, reg::ACCEL_XOUT_H, raw, sizeof(raw));
    if (st != i2c::Status::Ok) { return st; }

    out.ax    = be16(&raw[0])  * m_accelScale;
    out.ay    = be16(&raw[2])  * m_accelScale;
    out.az    = be16(&raw[4])  * m_accelScale;
    out.tempC = be16(&raw[6])  / 340.0f + 36.53f;   // datasheet formula
    out.gx    = be16(&raw[8])  * m_gyroScale;
    out.gy    = be16(&raw[10]) * m_gyroScale;
    out.gz    = be16(&raw[12]) * m_gyroScale;
    return st;
}

bool Mpu6050::dataReady() {
    uint8_t s = 0U;
    return (bus()->readReg(m_address, reg::INT_STATUS, &s, 1U) == i2c::Status::Ok)
           && ((s & reg::INT_DATA_RDY) != 0U);
}

} // namespace mpu6050
