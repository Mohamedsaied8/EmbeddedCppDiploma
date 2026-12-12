/*
 * app_config.h
 *
 *  All tunable numbers of the predictive-maintenance application in one
 *  place. Everything is constexpr -> zero RAM, checked at compile time.
 */

#ifndef INC_APP_CONFIG_H_
#define INC_APP_CONFIG_H_

#include <cstdint>
#include "vibration_model_data.h"

namespace app {
namespace config {

// ---------------------------------------------------------------------------
//  Sampling
// ---------------------------------------------------------------------------
constexpr uint32_t kVibSampleHz      = ml::model_data::kSampleRateHz;   // 50 Hz (= dataset)
constexpr uint32_t kVibSamplePeriodMs = 1000U / kVibSampleHz;           // 20 ms
constexpr uint32_t kClimatePeriodMs  = 2000U;     // DHT11: max 1 reading / s
constexpr uint32_t kButtonPeriodMs   = 10U;
constexpr uint32_t kAlarmPeriodMs    = 50U;
constexpr uint32_t kDisplayPeriodMs  = 250U;
constexpr uint32_t kLoggerPeriodMs   = 1000U;

/// true  -> USART1 streams every raw sample "R,ax_mg,ay_mg,az_mg" (training data)
/// false -> USART1 prints one CSV status line per second
constexpr bool     kStreamRawSamples = false;
constexpr uint32_t kUartBaud         = 115200U;

// ---------------------------------------------------------------------------
//  Vibration - ML model (probabilities are smoothed with an EWMA)
// ---------------------------------------------------------------------------
constexpr float kProbSmoothing       = 0.3f;    // EWMA alpha per 1 s window
constexpr float kFaultProbWarning    = 0.60f;   // P(moderate) + P(severe)
constexpr float kSevereProbCritical  = 0.70f;   // P(severe)

// ---------------------------------------------------------------------------
//  Vibration - baseline rule (learned during calibration, model independent)
// ---------------------------------------------------------------------------
constexpr uint32_t kCalibrationSeconds = 20U;
constexpr float    kMinBaselineG       = 0.010f;   // avoid a ~0 baseline
constexpr float    kRmsWarnRatio       = 2.5f;     // x baseline RMS
constexpr float    kRmsCritRatio       = 4.0f;
constexpr float    kRmsSmoothing       = 0.3f;

// ---------------------------------------------------------------------------
//  Temperature (DHT11 range is 0..50 C)
// ---------------------------------------------------------------------------
constexpr float kTempNominalC  = 30.0f;
constexpr float kTempWarningC  = 40.0f;
constexpr float kTempCriticalC = 47.0f;
constexpr uint32_t kClimateFailLimit = 3U;   // consecutive DHT11 errors -> sensor fault

// ---------------------------------------------------------------------------
//  Prediction (trend of the health index)
// ---------------------------------------------------------------------------
constexpr uint32_t kTrendWindow        = 60U;    // samples (1 per second)
constexpr uint32_t kTrendMinSamples    = 30U;
constexpr float    kHealthSmoothing    = 0.1f;   // EWMA on health before the fit
constexpr float    kHealthCritical     = 25.0f;  // health % considered "failed"
constexpr float    kMinFallingSlope    = 0.05f;  // %/s (3 %/min), ignore flatter trends
constexpr float    kMinTrendR2         = 0.6f;   // fit must explain >= 60 % of variance
constexpr int32_t  kPredictWarningSec  = 600;    // predicted failure < 10 min -> warning

// ---------------------------------------------------------------------------
//  State machine debouncing (in 1 s assessments)
// ---------------------------------------------------------------------------
constexpr uint8_t kWarnPersistence  = 3U;   // consecutive warnings to enter WARNING
constexpr uint8_t kCritPersistence  = 2U;   // consecutive criticals to TRIP
constexpr uint8_t kClearPersistence = 10U;  // consecutive OKs to leave WARNING
constexpr uint8_t kVibFailLimit     = 10U;  // consecutive MPU6050 read errors -> FAULT

// ---------------------------------------------------------------------------
//  Machine (L293D PWM duty, per-mille)
// ---------------------------------------------------------------------------
constexpr uint16_t kMotorNominalPermille = 900U;
constexpr uint16_t kMotorDeratePermille  = 550U;   // WARNING: reduce load

static_assert(kVibSamplePeriodMs * kVibSampleHz == 1000U, "integer sample period");
static_assert(kTempWarningC < kTempCriticalC, "temperature thresholds order");
static_assert(kMotorDeratePermille < kMotorNominalPermille, "derating must slow down");

} // namespace config
} // namespace app

#endif /* INC_APP_CONFIG_H_ */
