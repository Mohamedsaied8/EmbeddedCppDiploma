/*
 * vibration_model.h
 *
 *  On-device ML for vibration condition classification.
 *
 *    ml::FeatureExtractor  collects one window of accelerometer samples and
 *                          computes the 8 orientation-invariant features
 *                          (MUST match ml/features.py)
 *    ml::VibrationModel    runs the tiny MLP trained in ml/train.py
 *                          (weights in the generated vibration_model_data.h)
 *
 *  Pure C++ - no RTOS or hardware dependency, so it can be unit-tested on
 *  the PC with the test vectors exported by train.py.
 */

#ifndef INC_VIBRATION_MODEL_H_
#define INC_VIBRATION_MODEL_H_

#include "vibration_model_data.h"
#include <cstdint>

namespace ml {

constexpr uint32_t kNumFeatures = model_data::kNumFeatures;
constexpr uint32_t kNumClasses  = model_data::kNumClasses;
constexpr uint32_t kWindowSize  = model_data::kWindowSize;

/// Output classes (order fixed by train.py CLASS_NAMES)
enum class Condition : uint8_t {
    Healthy  = 0U,
    Moderate = 1U,   // moderate unbalance
    Severe   = 2U    // severe unbalance
};

const char* conditionName(Condition c);

struct Features {
    float values[kNumFeatures];   // model input
    float rmsTotalG;              // linear units, for display / trending
    float peakG;
    float crest;
};

// ============================================================================
//  Feature extraction
// ============================================================================
class FeatureExtractor {
public:
    /// Add one sample (g). Returns true when a full window is ready.
    bool push(float ax, float ay, float az);

    /// Compute features of the completed window and start a new one.
    void compute(Features& out);

    /// Static helper used by the host test: window = N x 3 interleaved
    static void computeWindow(const float* xyz, uint32_t n, Features& out);

    uint32_t count() const { return m_count; }
    void reset() { m_count = 0U; }

private:
    float    m_xyz[kWindowSize * 3U] = {};
    uint32_t m_count = 0U;
};

// ============================================================================
//  Inference
// ============================================================================
struct Prediction {
    float     probability[kNumClasses];
    Condition condition;        // argmax
    float     faultProbability; // 1 - P(healthy)
};

class VibrationModel {
public:
    static void predict(const Features& f, Prediction& out);

    /// Raw logits (for comparing with PyTorch in the host test)
    static void logits(const float* features, float* out);
};

} // namespace ml

#endif /* INC_VIBRATION_MODEL_H_ */
