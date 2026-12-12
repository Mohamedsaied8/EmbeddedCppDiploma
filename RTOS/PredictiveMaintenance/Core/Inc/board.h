/*
 * board.h
 *
 *  Pin map + global device objects for the Blue Pill (STM32F103C8T6).
 *
 *  +-----------+--------+-------------------------------------------------+
 *  | Device    | Pin    | Notes                                           |
 *  +-----------+--------+-------------------------------------------------+
 *  | MPU6050   | PB6/7  | I2C1 SCL/SDA, addr 0x68 (AD0 = GND)             |
 *  | OLED      | PB6/7  | same I2C1 bus, SSD1306 addr 0x3C                |
 *  | DHT11     | PA1    | data, 10k pull-up to 3V3 (on most modules)      |
 *  | Relay     | PB12   | IN of relay module (machine power)              |
 *  | Buzzer    | PB13   | active buzzer (+ via transistor if > 10 mA)     |
 *  | RGB LED   | PA2/3/4| R / G / B through 220-330 R, common cathode     |
 *  | L293D EN1 | PA6    | TIM3_CH1 PWM 1 kHz                              |
 *  | L293D IN1 | PB8    |                                                 |
 *  | L293D IN2 | PB9    |                                                 |
 *  | BTN RUN   | PB14   | to GND, internal pull-up  (start / stop)        |
 *  | BTN ACK   | PB15   | to GND (mute / reset trip, long = recalibrate)  |
 *  | BTN MODE  | PA0    | to GND (next OLED page)                         |
 *  | USART1    | PA9/10 | TX/RX 115200 8N1 -> USB-UART (logging)          |
 *  | Heartbeat | PC13   | on-board LED (active low)                       |
 *  +-----------+--------+-------------------------------------------------+
 *  TIM2 = 1 MHz free-running counter for DHT11 timing.
 */

#ifndef INC_BOARD_H_
#define INC_BOARD_H_

#include "gpio.h"
#include "timer.h"
#include "i2c.h"
#include "actuators.h"
#include "mpu6050.h"
#include "ssd1306.h"
#include "dht11.h"

namespace board {

// ---- buses / timers --------------------------------------------------------
constexpr i2c::Instance kSensorBus   = i2c::Instance::I2c1;
constexpr i2c::Speed    kSensorSpeed = i2c::Speed::Fast400k;
constexpr tim::Instance kUsTimer     = tim::Instance::Tim2;
constexpr tim::Instance kPwmTimer    = tim::Instance::Tim3;

// ---- pins ------------------------------------------------------------------
constexpr gpio::Pin kDhtPin      {gpio::Instance::PortA, 1U};
constexpr gpio::Pin kRelayPin    {gpio::Instance::PortB, 12U};
constexpr gpio::Pin kBuzzerPin   {gpio::Instance::PortB, 13U};
constexpr gpio::Pin kLedRedPin   {gpio::Instance::PortA, 2U};
constexpr gpio::Pin kLedGreenPin {gpio::Instance::PortA, 3U};
constexpr gpio::Pin kLedBluePin  {gpio::Instance::PortA, 4U};
constexpr gpio::Pin kMotorEnPin  {gpio::Instance::PortA, 6U};    // TIM3_CH1
constexpr gpio::Pin kMotorIn1Pin {gpio::Instance::PortB, 8U};
constexpr gpio::Pin kMotorIn2Pin {gpio::Instance::PortB, 9U};
constexpr gpio::Pin kBtnRunPin   {gpio::Instance::PortB, 14U};
constexpr gpio::Pin kBtnAckPin   {gpio::Instance::PortB, 15U};
constexpr gpio::Pin kBtnModePin  {gpio::Instance::PortA, 0U};
constexpr gpio::Pin kHeartbeatPin{gpio::Instance::PortC, 13U};

/// Most cheap relay modules are active-LOW - change here if yours is not
constexpr gpio::ActiveLevel kRelayActive = gpio::ActiveLevel::Low;

// ---- device objects (defined in board.cpp) ----------------------------------
extern mpu6050::Mpu6050   imu;
extern ssd1306::Ssd1306   oled;
extern dht11::Dht11       dht;
extern relay::Relay       machineRelay;
extern buzzer::Buzzer     alarmBuzzer;
extern rgb::RgbLed        statusLed;
extern l293d::MotorDriver motor;
extern button::Button     btnRun;
extern button::Button     btnAck;
extern button::Button     btnMode;

struct InitResult {
    bool imuOk;
    bool oledOk;
};

/// Configure every peripheral (call once, before the scheduler starts)
InitResult init();

/// Machine power: relay + motor together
void machineOn(uint16_t speedPermille);
void machineOff();

/// Fail-safe outputs: machine off, alarm on. Callable from any context.
void enterSafeState();

} // namespace board

#endif /* INC_BOARD_H_ */
