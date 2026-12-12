#include "audio_recording.hpp"
#include <cstring>
#include "esp_heap_caps.h"
#include "esp_log.h"

static const char* TAG = "recording";

AudioRecording::AudioRecording(uint32_t sample_rate, size_t max_bytes)
    : sample_rate_(sample_rate), max_bytes_(max_bytes)
{
    chunks_.reserve((max_bytes + CHUNK_BYTES - 1) / CHUNK_BYTES);
}

AudioRecording::~AudioRecording()
{
    for (uint8_t* c : chunks_) heap_caps_free(c);
}

void AudioRecording::clear() { used_ = 0; }

bool AudioRecording::append(const int16_t* samples, size_t count)
{
    const uint8_t* src = reinterpret_cast<const uint8_t*>(samples);
    size_t len = count * sizeof(int16_t);
    while (len > 0) {
        if (used_ >= max_bytes_) return false;
        size_t idx = used_ / CHUNK_BYTES, off = used_ % CHUNK_BYTES;
        if (idx == chunks_.size()) {
            // Prefer PSRAM if the board has it, fall back to internal RAM.
            auto* c = static_cast<uint8_t*>(heap_caps_malloc_prefer(CHUNK_BYTES, 2,
                                                                    MALLOC_CAP_SPIRAM, MALLOC_CAP_8BIT));
            if (!c) {
                ESP_LOGE(TAG, "out of memory at %u bytes", unsigned(used_));
                return false;
            }
            chunks_.push_back(c);
        }
        size_t n = CHUNK_BYTES - off;
        if (n > len) n = len;
        if (n > max_bytes_ - used_) n = max_bytes_ - used_;
        std::memcpy(chunks_[idx] + off, src, n);
        used_ += n; src += n; len -= n;
    }
    return true;
}

static void put_u32(uint8_t* p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static void put_u16(uint8_t* p, uint16_t v) { p[0] = v; p[1] = v >> 8; }

void AudioRecording::wav_header(uint8_t h[44]) const
{
    std::memcpy(h, "RIFF", 4);      put_u32(h + 4, 36 + used_);
    std::memcpy(h + 8, "WAVEfmt ", 8);
    put_u32(h + 16, 16);            // fmt chunk size
    put_u16(h + 20, 1);             // PCM
    put_u16(h + 22, 1);             // mono
    put_u32(h + 24, sample_rate_);
    put_u32(h + 28, sample_rate_ * 2);  // byte rate
    put_u16(h + 32, 2);             // block align
    put_u16(h + 34, 16);            // bits per sample
    std::memcpy(h + 36, "data", 4); put_u32(h + 40, used_);
}
