/*
 * board.cpp
 */

#include "board.h"

namespace board {

// Global device objects: constexpr constructors only store pin numbers,
// so nothing touches the hardware before init() runs.
mpu6050::Mpu6050   imu{kSensorBus};
ssd1306::Ssd1306   oled{kSensorBus};
dht11::Dht11       dht{kDhtPin, kUsTimer};
relay::Relay       machineRelay{kRelayPin, kRelayActive};
buzzer::Buzzer     alarmBuzzer{kBuzzerPin};
rgb::RgbLed        statusLed{kLedRedPin, kLedGreenPin, kLedBluePin, rgb::Common::Cathode};
l293d::MotorDriver motor{kMotorIn1Pin, kMotorIn2Pin, kMotorEnPin, kPwmTimer, tim::Channel::Ch1};
button::Button     btnRun{kBtnRunPin};
button::Button     btnAck{kBtnAckPin};
button::Button     btnMode{kBtnModePin};

InitResult init() {
    // Outputs first, in their safe state
    machineRelay.init();
    motor.init();
    alarmBuzzer.init();
    statusLed.init();
    kHeartbeatPin.init(gpio::Mode::OutputPushPull2MHz);
    kHeartbeatPin.set();                         // PC13 LED off (active low)

    btnRun.init();
    btnAck.init();
    btnMode.init();

    // 1 MHz time base for the DHT11 protocol
    tim::Timer* us = new (kUsTimer) tim::Timer(kUsTimer);
    us->startMicrosecondCounter();
    dht.init();

    // Shared I2C bus: MPU6050 + SSD1306
    new (kSensorBus) i2c::I2c(kSensorBus, kSensorSpeed);
    InitResult r{};
    r.imuOk  = (imu.init()  == i2c::Status::Ok);
    r.oledOk = (oled.init() == i2c::Status::Ok);
    return r;
}

void machineOn(uint16_t speedPermille) {
    machineRelay.on();
    motor.run(l293d::Direction::Forward, speedPermille);
}

void machineOff() {
    motor.brake();
    machineRelay.off();
}

void enterSafeState() {
    // Only atomic BSRR/BRR writes and CCR writes -> safe from hooks / ISRs
    machineRelay.off();
    motor.coast();
    alarmBuzzer.on();
    statusLed.set(rgb::Color::Red);
}

} // namespace board
