#pragma once
/**
 * MAX98357A I2S class-D amplifier on I2S1 (master, TX), PCM16 mono.
 *
 * Producer (assistant_task) calls play() with any byte count; the audio goes
 * through a FreeRTOS StreamBuffer to speaker_task, which owns the I2S channel.
 * The stream buffer decouples bursty network reads from the steady I2S clock.
 */
#include <atomic>
#include <cstddef>
#include <cstdint>
#include "driver/i2s_std.h"
#include "freertos/FreeRTOS.h"
#include "freertos/stream_buffer.h"

class Speaker {
public:
    void init();
    /** Start a new utterance (resets the odd-byte carry). */
    void begin_stream() { has_carry_ = false; }
    /** Queue raw PCM16-LE bytes. Blocks while the stream buffer is full. */
    void play(const uint8_t* data, size_t len);
    /** Block until everything queued has been played. */
    void wait_until_drained();
    /** Body of speaker_task - never returns. */
    [[noreturn]] void run();

private:
    void push_samples(int16_t* s, size_t n);

    i2s_chan_handle_t tx_ = nullptr;
    StreamBufferHandle_t stream_ = nullptr;
    std::atomic<bool> busy_{false};
    bool enabled_ = false;
    bool has_carry_ = false;
    uint8_t carry_ = 0;
    int16_t scratch_[512];
};
