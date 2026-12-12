/*
 * vibration_model.cpp
 *
 *  Keep compute() mathematically identical to ml/features.py::extract().
 */

#include "vibration_model.h"
#include <cmath>

namespace ml {

namespace {
constexpr float kLogEps = 1e-4f;
constexpr float kVarEps = 1e-12f;

/// y[out] = W[out][in] * x[in] + b[out]   (+ optional ReLU)
template <uint32_t In, uint32_t Out>
void dense(const float (&w)[In * Out], const float (&b)[Out], const float* x, float* y, bool relu) {
    for (uint32_t o = 0; o < Out; ++o) {
        float acc = b[o];
        const float* row = &w[o * In];
        for (uint32_t i = 0; i < In; ++i) { acc += row[i] * x[i]; }
        y[o] = (relu && (acc < 0.0f)) ? 0.0f : acc;
    }
}
} // namespace

const char* conditionName(Condition c) {
    switch (c) {
        case Condition::Healthy:  return "HEALTHY";
        case Condition::Moderate: return "MODERATE";
        case Condition::Severe:   return "SEVERE";
    }
    return "?";
}

// ---------------------------------------------------------------------------
//  FeatureExtractor
// ---------------------------------------------------------------------------
bool FeatureExtractor::push(float ax, float ay, float az) {
    if (m_count < kWindowSize) {
        m_xyz[m_count * 3U + 0U] = ax;
        m_xyz[m_count * 3U + 1U] = ay;
        m_xyz[m_count * 3U + 2U] = az;
        ++m_count;
    }
    return m_count >= kWindowSize;
}

void FeatureExtractor::compute(Features& out) {
    computeWindow(m_xyz, m_count, out);
    m_count = 0U;
}

void FeatureExtractor::computeWindow(const float* xyz, uint32_t n, Features& out) {
    const float invN = 1.0f / static_cast<float>(n);

    // 1) mean per axis (gravity / DC component)
    float mean[3] = {0.0f, 0.0f, 0.0f};
    for (uint32_t k = 0; k < n; ++k) {
        for (uint32_t a = 0; a < 3U; ++a) { mean[a] += xyz[k * 3U + a]; }
    }
    for (float& m : mean) { m *= invN; }

    // 2) variance per axis + peak dynamic magnitude
    float var[3] = {0.0f, 0.0f, 0.0f};
    float peak = 0.0f;
    for (uint32_t k = 0; k < n; ++k) {
        float mag2 = 0.0f;
        for (uint32_t a = 0; a < 3U; ++a) {
            const float d = xyz[k * 3U + a] - mean[a];
            var[a] += d * d;
            mag2   += d * d;
        }
        const float mag = std::sqrt(mag2);
        if (mag > peak) { peak = mag; }
    }
    float stdev[3];
    for (uint32_t a = 0; a < 3U; ++a) {
        var[a] *= invN;
        stdev[a] = std::sqrt(var[a]);
    }
    const float rmsTotal = std::sqrt(var[0] + var[1] + var[2]);

    // 3) axes sorted by std, high -> low (stable, like numpy argsort(kind="stable"))
    uint32_t order[3] = {0U, 1U, 2U};
    for (uint32_t i = 1; i < 3U; ++i) {
        const uint32_t key = order[i];
        int32_t j = static_cast<int32_t>(i) - 1;
        while ((j >= 0) && (stdev[order[j]] < stdev[key])) {
            order[j + 1] = order[j];
            --j;
        }
        order[j + 1] = key;
    }
    const uint32_t dom = order[0];

    // 4) kurtosis + zero-crossing rate of the dominant axis
    float m4 = 0.0f;
    uint32_t crossings = 0U;
    bool prevPositive = (xyz[dom] - mean[dom]) >= 0.0f;
    for (uint32_t k = 0; k < n; ++k) {
        const float d = xyz[k * 3U + dom] - mean[dom];
        m4 += d * d * d * d;
        const bool positive = d >= 0.0f;
        if ((k > 0U) && (positive != prevPositive)) { ++crossings; }
        prevPositive = positive;
    }
    m4 *= invN;
    const float kurt = m4 / (var[dom] * var[dom] + kVarEps);
    const float crest = peak / (rmsTotal + kLogEps);

    out.values[0] = std::log(rmsTotal + kLogEps);
    out.values[1] = std::log(stdev[order[0]] + kLogEps);
    out.values[2] = std::log(stdev[order[1]] + kLogEps);
    out.values[3] = std::log(stdev[order[2]] + kLogEps);
    out.values[4] = std::log(peak + kLogEps);
    out.values[5] = crest;
    out.values[6] = kurt;
    out.values[7] = static_cast<float>(crossings) / static_cast<float>(n - 1U);

    out.rmsTotalG = rmsTotal;
    out.peakG     = peak;
    out.crest     = crest;
}

// ---------------------------------------------------------------------------
//  VibrationModel
// ---------------------------------------------------------------------------
void VibrationModel::logits(const float* features, float* out) {
    namespace md = model_data;
    float x[md::kNumFeatures];
    for (uint32_t i = 0; i < md::kNumFeatures; ++i) {
        x[i] = (features[i] - md::kFeatureMean[i]) / md::kFeatureStd[i];
    }
    float h1[md::kHidden1];
    float h2[md::kHidden2];
    dense<md::kNumFeatures, md::kHidden1>(md::kW1, md::kB1, x,  h1, true);
    dense<md::kHidden1,     md::kHidden2>(md::kW2, md::kB2, h1, h2, true);
    dense<md::kHidden2,     md::kNumClasses>(md::kW3, md::kB3, h2, out, false);
}

void VibrationModel::predict(const Features& f, Prediction& out) {
    float z[kNumClasses];
    logits(f.values, z);

    // numerically stable softmax
    float zmax = z[0];
    uint32_t best = 0U;
    for (uint32_t c = 1; c < kNumClasses; ++c) {
        if (z[c] > zmax) { zmax = z[c]; best = c; }
    }
    float sum = 0.0f;
    for (uint32_t c = 0; c < kNumClasses; ++c) {
        out.probability[c] = std::exp(z[c] - zmax);
        sum += out.probability[c];
    }
    for (float& p : out.probability) { p /= sum; }

    out.condition        = static_cast<Condition>(best);
    out.faultProbability = 1.0f - out.probability[static_cast<uint32_t>(Condition::Healthy)];
}

} // namespace ml
