#pragma once
/**
 * PCM16 mono recording stored as a list of small fixed-size chunks.
 *
 * Why chunks? A 4 s clip at 16 kHz is 128 KB, but an ESP32 without PSRAM rarely
 * has a single free block that large (heap is fragmented across DRAM regions).
 * Many 4 KB blocks fit easily. With PSRAM the chunks go there automatically.
 *
 * Ownership: mic_task fills it, then hands it to assistant_task via a task
 * notification; only one task touches it at a time, so no mutex is needed.
 */
#include <cstddef>
#include <cstdint>
#include <vector>

class AudioRecording {
public:
    static constexpr size_t CHUNK_BYTES = 4096;

    AudioRecording(uint32_t sample_rate, size_t max_bytes);
    ~AudioRecording();
    AudioRecording(const AudioRecording&) = delete;
    AudioRecording& operator=(const AudioRecording&) = delete;

    /** Append samples; returns false when full (or out of memory). */
    bool append(const int16_t* samples, size_t count);
    void clear();  // keeps chunks allocated for reuse

    size_t   bytes() const { return used_; }
    float    seconds() const { return float(used_) / (2.0f * sample_rate_); }
    uint32_t sample_rate() const { return sample_rate_; }
    bool     full() const { return used_ >= max_bytes_; }

    /** Visit the data chunk by chunk (e.g. to stream it into an HTTP request). */
    template <typename F> bool for_each_chunk(F&& fn) const
    {
        size_t left = used_;
        for (uint8_t* c : chunks_) {
            if (left == 0) break;
            size_t n = left < CHUNK_BYTES ? left : CHUNK_BYTES;
            if (!fn(c, n)) return false;
            left -= n;
        }
        return true;
    }

    /** 44-byte RIFF/WAVE header describing the current content. */
    void wav_header(uint8_t out[44]) const;

private:
    uint32_t sample_rate_;
    size_t max_bytes_;
    size_t used_ = 0;
    std::vector<uint8_t*> chunks_;
};
