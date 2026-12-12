/*
 * mpu6050.h
 *
 *  InvenSense MPU-6050 (accelerometer + gyroscope) driver over I2C.
 *
 *  Configured for vibration monitoring:
 *    - accelerometer +-8 g   (same range as the training dataset sensor)
 *    - 50 Hz sample rate     (same rate as the training dataset)
 *    - DLPF 21 Hz            (anti-aliasing below Nyquist = 25 Hz)
 */

#ifndef INC_MPU6050_H_
#define INC_MPU6050_H_

#include "i2c.h"
#include <cstdint>

namespace mpu6050 {

// ============================================================================
//  Register map
// ============================================================================
namespace reg {
constexpr uint8_t SMPLRT_DIV   = 0x19U;
constexpr uint8_t CONFIG       = 0x1AU;
constexpr uint8_t GYRO_CONFIG  = 0x1BU;
constexpr uint8_t ACCEL_CONFIG = 0x1CU;
constexpr uint8_t INT_ENABLE   = 0x38U;
constexpr uint8_t INT_STATUS   = 0x3AU;
constexpr uint8_t ACCEL_XOUT_H = 0x3BU;   // 14 bytes: accel(6) temp(2) gyro(6)
constexpr uint8_t PWR_MGMT_1   = 0x6BU;
constexpr uint8_t WHO_AM_I     = 0x75U;

constexpr uint8_t PWR_RESET        = 0x80U;
constexpr uint8_t PWR_CLK_PLL_XGYRO = 0x01U;   // better stability than internal 8 MHz
constexpr uint8_t INT_DATA_RDY     = 0x01U;
constexpr uint8_t kWhoAmIValue     = 0x68U;
} // namespace reg

constexpr uint8_t  kDefaultAddress   = 0x68U;   // AD0 = GND (0x69 when AD0 = VCC)
constexpr uint32_t kGyroOutputRateHz = 1000U;   // with DLPF enabled


// ============================================================================
//  Enum classes
// ============================================================================
enum class AccelRange : uint8_t {   // ACCEL_CONFIG AFS_SEL[4:3]
    G2  = (0U << 3),
    G4  = (1U << 3),
    G8  = (2U << 3),
    G16 = (3U << 3)
};

enum class GyroRange : uint8_t {    // GYRO_CONFIG FS_SEL[4:3]
    Dps250  = (0U << 3),
    Dps500  = (1U << 3),
    Dps1000 = (2U << 3),
    Dps2000 = (3U << 3)
};

enum class Dlpf : uint8_t {         // CONFIG DLPF_CFG[2:0], accel bandwidth
    Hz260 = 0U,
    Hz184 = 1U,
    Hz94  = 2U,
    Hz44  = 3U,
    Hz21  = 4U,
    Hz10  = 5U,
    Hz5   = 6U
};


// ============================================================================
//  Compile-time helpers
// ============================================================================
constexpr float accelLsbPerG(AccelRange r) {
    return 16384.0f / static_cast<float>(1U << (static_cast<uint8_t>(r) >> 3));
}
constexpr float gyroLsbPerDps(GyroRange r) {
    return 131.0f / static_cast<float>(1U << (static_cast<uint8_t>(r) >> 3));
}
constexpr uint8_t sampleRateDivider(uint32_t rateHz) {
    return static_cast<uint8_t>((kGyroOutputRateHz / rateHz) - 1U);
}

static_assert(sampleRateDivider(50U) == 19U, "50 Hz -> SMPLRT_DIV 19");


// ============================================================================
//  Data types
// ============================================================================
struct Sample {
    float ax, ay, az;       // g
    float gx, gy, gz;       // deg/s
    float tempC;            // die temperature
};

struct Config {
    AccelRange accel   = AccelRange::G8;
    GyroRange  gyro    = GyroRange::Dps500;
    Dlpf       dlpf    = Dlpf::Hz21;
    uint32_t   rateHz  = 50U;
};


// ============================================================================
//  Driver class
// ============================================================================
class Mpu6050 {
public:
    constexpr explicit Mpu6050(i2c::Instance bus, uint8_t address = kDefaultAddress)
        : m_bus(bus), m_address(address),
          m_accelScale(1.0f / accelLsbPerG(AccelRange::G8)),
          m_gyroScale(1.0f / gyroLsbPerDps(GyroRange::Dps500)) {}

    /// Reset, check WHO_AM_I and configure. Bus must already be constructed.
    i2c::Status init(const Config& cfg = Config{});

    /// Read accel + temp + gyro in one 14-byte burst
    i2c::Status read(Sample& out);

    /// Data-ready flag (cleared by reading INT_STATUS)
    bool dataReady();

private:
    i2c::I2c* bus() const { return i2c::get(m_bus); }

    i2c::Instance m_bus;
    uint8_t       m_address;
    float         m_accelScale;
    float         m_gyroScale;
};

} // namespace mpu6050

#endif /* INC_MPU6050_H_ */
