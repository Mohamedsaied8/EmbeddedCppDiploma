#include "speaker.hpp"
#include <cstring>
#include "esp_log.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char* TAG = "speaker";
static constexpr size_t STREAM_BYTES = 16 * 1024;  // ~0.33 s at 24 kHz

void Speaker::init()
{
    stream_ = xStreamBufferCreate(STREAM_BYTES, 2);
    configASSERT(stream_);

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num  = 6;
    chan_cfg.dma_frame_num = 240;
    chan_cfg.auto_clear    = true;  // send silence on underrun instead of repeating old data
    ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, &tx_, nullptr));

    i2s_std_config_t cfg = {
        .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(CONFIG_VA_SPK_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = static_cast<gpio_num_t>(CONFIG_VA_SPK_BCLK_GPIO),
            .ws   = static_cast<gpio_num_t>(CONFIG_VA_SPK_LRC_GPIO),
            .dout = static_cast<gpio_num_t>(CONFIG_VA_SPK_DIN_GPIO),
            .din  = I2S_GPIO_UNUSED,
            .invert_flags = {},
        },
    };
    // Mono data duplicated into both slots: the MAX98357A (SD pin default) plays (L+R)/2.
    cfg.slot_cfg.slot_mask = I2S_STD_SLOT_BOTH;
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx_, &cfg));
    ESP_LOGI(TAG, "MAX98357A ready: %d Hz, BCLK=%d LRC=%d DIN=%d", CONFIG_VA_SPK_SAMPLE_RATE,
             CONFIG_VA_SPK_BCLK_GPIO, CONFIG_VA_SPK_LRC_GPIO, CONFIG_VA_SPK_DIN_GPIO);
}

void Speaker::push_samples(int16_t* s, size_t n)
{
    constexpr int32_t vol = CONFIG_VA_SPK_VOLUME * 256 / 100;  // Q8 gain
    for (size_t i = 0; i < n; ++i) s[i] = static_cast<int16_t>((int32_t(s[i]) * vol) >> 8);
    busy_ = true;
    xStreamBufferSend(stream_, s, n * sizeof(int16_t), portMAX_DELAY);
}

void Speaker::play(const uint8_t* data, size_t len)
{
    size_t fill = 0;  // samples in scratch_
    auto* out = reinterpret_cast<uint8_t*>(scratch_);
    if (has_carry_ && len > 0) {           // finish a sample split across network reads
        out[0] = carry_; out[1] = *data++; --len;
        fill = 1; has_carry_ = false;
    }
    while (len >= 2) {
        size_t n = (sizeof(scratch_) / 2) - fill;
        if (n > len / 2) n = len / 2;
        std::memcpy(out + fill * 2, data, n * 2);
        data += n * 2; len -= n * 2; fill += n;
        if (fill == sizeof(scratch_) / 2) { push_samples(scratch_, fill); fill = 0; }
    }
    if (fill) push_samples(scratch_, fill);
    if (len == 1) { carry_ = *data; has_carry_ = true; }
}

void Speaker::wait_until_drained()
{
    while (busy_ || !xStreamBufferIsEmpty(stream_)) vTaskDelay(pdMS_TO_TICKS(20));
}

void Speaker::run()
{
    static uint8_t buf[1024];
    for (;;) {
        size_t n = xStreamBufferReceive(stream_, buf, sizeof(buf), pdMS_TO_TICKS(100));
        if (n == 0) {
            if (enabled_) {               // idle -> let DMA flush, then stop the clocks
                vTaskDelay(pdMS_TO_TICKS(60));
                i2s_channel_disable(tx_);
                enabled_ = false;
            }
            busy_ = false;
            continue;
        }
        busy_ = true;                     // cleared only after the channel goes idle
        if (!enabled_) { i2s_channel_enable(tx_); enabled_ = true; }
        size_t written = 0;
        i2s_channel_write(tx_, buf, n & ~size_t(1), &written, portMAX_DELAY);
    }
}
