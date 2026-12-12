/*
 * health_analyzer.cpp
 */

#include "health_analyzer.h"

namespace app {

namespace {
inline float clamp01(float v) { return (v < 0.0f) ? 0.0f : ((v > 1.0f) ? 1.0f : v); }
inline float maxf(float a, float b) { return (a > b) ? a : b; }
inline float ewma(float prev, float x, float alpha) { return prev + alpha * (x - prev); }
} // namespace

// ---------------------------------------------------------------------------
//  TrendEstimator
// ---------------------------------------------------------------------------
void TrendEstimator::push(float y) {
    m_y[m_head] = y;
    m_head = (m_head + 1U) % config::kTrendWindow;
    if (m_count < config::kTrendWindow) { ++m_count; }
}

TrendEstimator::Fit TrendEstimator::fit() const {
    Fit f{0.0f, 0.0f};
    if (m_count < 3U) { return f; }
    // oldest sample first: x = 0 .. n-1
    const uint32_t n     = m_count;
    const uint32_t start = (m_head + config::kTrendWindow - n) % config::kTrendWindow;
    float sx = 0.0f, sy = 0.0f, sxx = 0.0f, sxy = 0.0f, syy = 0.0f;
    for (uint32_t i = 0; i < n; ++i) {
        const float x = static_cast<float>(i);
        const float y = m_y[(start + i) % config::kTrendWindow];
        sx += x; sy += y; sxx += x * x; sxy += x * y; syy += y * y;
    }
    const float nf  = static_cast<float>(n);
    const float vx  = nf * sxx - sx * sx;
    const float vy  = nf * syy - sy * sy;
    const float cxy = nf * sxy - sx * sy;
    if (vx > 0.0f) { f.slope = cxy / vx; }
    if ((vx > 0.0f) && (vy > 0.0f)) { f.r2 = (cxy * cxy) / (vx * vy); }
    return f;
}

// ---------------------------------------------------------------------------
//  Calibration
// ---------------------------------------------------------------------------
void HealthAnalyzer::startCalibration() {
    m_calibrating = true;
    m_calCount    = 0U;
    m_calSum      = 0.0f;
    m_haveHealth  = false;
    m_trend.reset();
}

uint8_t HealthAnalyzer::calibrationPercent() const {
    if (m_calibrated && !m_calibrating) { return 100U; }
    return static_cast<uint8_t>((m_calCount * 100U) / config::kCalibrationSeconds);
}

// ---------------------------------------------------------------------------
//  Inputs
// ---------------------------------------------------------------------------
void HealthAnalyzer::onVibration(const ml::Features& f, const ml::Prediction& p, bool running) {
    if (!m_haveVib) {
        m_rmsSmoothed = f.rmsTotalG;
        for (uint32_t c = 0; c < ml::kNumClasses; ++c) { m_prob[c] = p.probability[c]; }
        m_haveVib = true;
    } else {
        m_rmsSmoothed = ewma(m_rmsSmoothed, f.rmsTotalG, config::kRmsSmoothing);
        for (uint32_t c = 0; c < ml::kNumClasses; ++c) {
            m_prob[c] = ewma(m_prob[c], p.probability[c], config::kProbSmoothing);
        }
    }

    if (m_calibrating && running) {
        m_calSum += f.rmsTotalG;
        if (++m_calCount >= config::kCalibrationSeconds) {
            const float mean = m_calSum / static_cast<float>(m_calCount);
            m_baseline    = maxf(mean, config::kMinBaselineG);
            m_calibrated  = true;
            m_calibrating = false;
            m_haveHealth  = false;
            m_trend.reset();
        }
    }
}

void HealthAnalyzer::onClimate(float tempC, float humidity) {
    m_tempC        = tempC;
    m_humidity     = humidity;
    m_climateValid = true;
    m_climateFails = 0U;
}

void HealthAnalyzer::onClimateError() {
    if (++m_climateFails >= config::kClimateFailLimit) { m_climateValid = false; }
}

ml::Condition HealthAnalyzer::condition() const {
    uint32_t best = 0U;
    for (uint32_t c = 1; c < ml::kNumClasses; ++c) {
        if (m_prob[c] > m_prob[best]) { best = c; }
    }
    return static_cast<ml::Condition>(best);
}

// ---------------------------------------------------------------------------
//  Assessment
// ---------------------------------------------------------------------------
Assessment HealthAnalyzer::assess() {
    Assessment a;
    const float pMod    = probability(ml::Condition::Moderate);
    const float pSevere = probability(ml::Condition::Severe);
    const float pFault  = pMod + pSevere;

    // ---- vibration severity 0..1 ------------------------------------------
    float vibSev = clamp01(0.5f * pMod + pSevere);            // ML view
    if (m_calibrated) {                                       // baseline view
        const float ratio = m_rmsSmoothed / m_baseline;
        vibSev = maxf(vibSev, clamp01((ratio - 1.0f) / (config::kRmsCritRatio - 1.0f)));
        if (m_rmsSmoothed >= rmsCritG())      { a.reasons |= reason::kRmsCritical; }
        else if (m_rmsSmoothed >= rmsWarnG()) { a.reasons |= reason::kRmsHigh; }
    }
    if (pSevere >= config::kSevereProbCritical) { a.reasons |= reason::kMlSevere; }
    else if (pFault >= config::kFaultProbWarning) { a.reasons |= reason::kMlFault; }

    // ---- thermal severity 0..1 --------------------------------------------
    float tempSev = 0.0f;
    if (m_climateValid) {
        tempSev = clamp01((m_tempC - config::kTempNominalC)
                          / (config::kTempCriticalC - config::kTempNominalC));
        if (m_tempC >= config::kTempCriticalC)     { a.reasons |= reason::kTempCritical; }
        else if (m_tempC >= config::kTempWarningC) { a.reasons |= reason::kTempHigh; }
    } else if (m_climateFails >= config::kClimateFailLimit) {
        a.reasons |= reason::kClimateSensor;
    }

    // ---- health index + trend prediction ----------------------------------
    a.health = 100.0f * (1.0f - maxf(vibSev, tempSev));

    // Trend on the *smoothed* health: a straight line through noisy 1 s
    // values would turn random dips into false "failure soon" alarms.
    m_healthSmoothed = m_haveHealth ? ewma(m_healthSmoothed, a.health, config::kHealthSmoothing)
                                    : a.health;
    m_haveHealth = true;
    if (!m_calibrating) { m_trend.push(m_healthSmoothed); }

    const TrendEstimator::Fit fit = m_trend.fit();          // slope in %/s
    a.trendPerMin = fit.slope * 60.0f;
    a.trendR2     = fit.r2;
    if (a.health <= config::kHealthCritical) {
        a.ttfSeconds = 0;
    } else if ((m_trend.count() >= config::kTrendMinSamples)
               && (fit.slope < -config::kMinFallingSlope) && (fit.r2 >= config::kMinTrendR2)) {
        a.ttfSeconds = static_cast<int32_t>((m_healthSmoothed - config::kHealthCritical) / -fit.slope);
        if (a.ttfSeconds < config::kPredictWarningSec) { a.reasons |= reason::kTrend; }
    }

    // ---- overall severity ---------------------------------------------------
    constexpr uint16_t kCritMask = reason::kMlSevere | reason::kRmsCritical | reason::kTempCritical;
    if (a.reasons & kCritMask)            { a.severity = Severity::Critical; }
    else if (a.reasons != reason::kNone)  { a.severity = Severity::Warning; }
    return a;
}

} // namespace app
