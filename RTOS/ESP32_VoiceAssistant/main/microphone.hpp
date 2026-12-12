#pragma once
/**
 * INMP441 I2S MEMS microphone on I2S0 (master, RX).
 * The INMP441 sends 24-bit samples left-aligned in a 32-bit slot. We read both
 * slots (stereo) and keep the one the mic drives - this avoids the classic-ESP32
 * mono-RX slot quirks - then convert to 16-bit with a DC-blocking filter.
 */
#include <cstddef>
#include <cstdint>
#include "driver/i2s_std.h"

class Microphone {
public:
    void init();
    void start();
    void stop();
    /** Blocking read of up to max_samples PCM16 samples. Returns samples read. */
    size_t read(int16_t* out, size_t max_samples, uint32_t timeout_ms);

private:
    i2s_chan_handle_t rx_ = nullptr;
    int32_t raw_[256 * 2];        // 256 stereo frames
    float dc_x_ = 0, dc_y_ = 0;   // DC blocker state
};
