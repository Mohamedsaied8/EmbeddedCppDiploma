/*
 * health_analyzer.h
 *
 *  Predictive-maintenance logic (pure C++, no RTOS / hardware):
 *
 *   1. Vibration condition  - ML model probabilities (smoothed)
 *                             + RMS relative to a learned healthy baseline
 *   2. Temperature          - DHT11 thresholds
 *   3. Health index 0..100  - worst of the vibration and thermal severities
 *   4. Prediction           - linear regression on the last 60 s of the
 *                             health index -> seconds until it reaches the
 *                             "failed" level (time-to-failure, TTF)
 */

#ifndef INC_HEALTH_ANALYZER_H_
#define INC_HEALTH_ANALYZER_H_

#include "app_config.h"
#include "vibration_model.h"
#include <cstdint>

namespace app {

enum class Severity : uint8_t {
    Ok,
    Warning,
    Critical
};

/// Why the severity is what it is (bit mask)
namespace reason {
constexpr uint16_t kNone          = 0U;
constexpr uint16_t kMlFault       = (1U << 0);   // model says unbalance
constexpr uint16_t kMlSevere      = (1U << 1);
constexpr uint16_t kRmsHigh       = (1U << 2);   // RMS above baseline limits
constexpr uint16_t kTempHigh      = (1U << 3);
constexpr uint16_t kTrend         = (1U << 4);   // predicted failure soon
constexpr uint16_t kClimateSensor = (1U << 5);   // DHT11 not answering
constexpr uint16_t kRmsCritical   = (1U << 6);
constexpr uint16_t kTempCritical  = (1U << 7);
} // namespace reason

/// Simple least-squares slope over a ring buffer (x = sample index, 1 s)
class TrendEstimator {
public:
    void reset() { m_count = 0U; m_head = 0U; }
    void push(float y);
    uint32_t count() const { return m_count; }

    struct Fit {
        float slope;    // dy / dx (per sample)
        float r2;       // coefficient of determination 0..1
    };
    Fit fit() const;

private:
    float    m_y[config::kTrendWindow] = {};
    uint32_t m_count = 0U;
    uint32_t m_head  = 0U;
};

struct Assessment {
    Severity severity      = Severity::Ok;
    uint16_t reasons       = reason::kNone;
    float    health        = 100.0f;   // %
    int32_t  ttfSeconds    = -1;       // -1 = no failure predicted
    float    trendPerMin   = 0.0f;     // health %/min (smoothed)
    float    trendR2       = 0.0f;     // confidence of the trend fit
};

class HealthAnalyzer {
public:
    // ---- calibration -------------------------------------------------------
    void startCalibration();
    bool isCalibrated() const     { return m_calibrated; }
    bool isCalibrating() const    { return m_calibrating; }
    uint8_t calibrationPercent() const;

    // ---- inputs ------------------------------------------------------------
    /// Once per vibration window (1 s). 'running' = machine powered.
    void onVibration(const ml::Features& f, const ml::Prediction& p, bool running);
    void onClimate(float tempC, float humidity);
    void onClimateError();

    // ---- output ------------------------------------------------------------
    /// Call after onVibration(): evaluates everything and updates the trend
    Assessment assess();

    // ---- accessors for display / logging ----------------------------------
    float rmsSmoothedG() const  { return m_rmsSmoothed; }
    float baselineG() const     { return m_baseline; }
    float rmsWarnG() const      { return m_baseline * config::kRmsWarnRatio; }
    float rmsCritG() const      { return m_baseline * config::kRmsCritRatio; }
    float probability(ml::Condition c) const { return m_prob[static_cast<uint32_t>(c)]; }
    ml::Condition condition() const;
    float tempC() const         { return m_tempC; }
    float humidity() const      { return m_humidity; }
    bool  climateValid() const  { return m_climateValid; }

private:
    // calibration
    bool     m_calibrated  = false;
    bool     m_calibrating = false;
    uint32_t m_calCount    = 0U;
    float    m_calSum      = 0.0f;
    float    m_baseline    = config::kMinBaselineG;

    // vibration
    bool  m_haveVib      = false;
    float m_rmsSmoothed  = 0.0f;
    float m_prob[ml::kNumClasses] = {1.0f, 0.0f, 0.0f};

    // climate
    bool     m_climateValid = false;
    float    m_tempC        = 0.0f;
    float    m_humidity     = 0.0f;
    uint32_t m_climateFails = 0U;

    // prediction
    bool  m_haveHealth     = false;
    float m_healthSmoothed = 100.0f;
    TrendEstimator m_trend;
};

} // namespace app

#endif /* INC_HEALTH_ANALYZER_H_ */
