#include "microphone.hpp"
#include "esp_check.h"
#include "esp_log.h"
#include "sdkconfig.h"

static const char* TAG = "mic";

void Microphone::init()
{
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num  = 6;
    chan_cfg.dma_frame_num = 256;
    ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, nullptr, &rx_));

    i2s_std_config_t cfg = {
        .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(CONFIG_VA_MIC_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = static_cast<gpio_num_t>(CONFIG_VA_MIC_SCK_GPIO),
            .ws   = static_cast<gpio_num_t>(CONFIG_VA_MIC_WS_GPIO),
            .dout = I2S_GPIO_UNUSED,
            .din  = static_cast<gpio_num_t>(CONFIG_VA_MIC_SD_GPIO),
            .invert_flags = {},
        },
    };
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(rx_, &cfg));
    ESP_LOGI(TAG, "INMP441 ready: %d Hz, SCK=%d WS=%d SD=%d", CONFIG_VA_MIC_SAMPLE_RATE,
             CONFIG_VA_MIC_SCK_GPIO, CONFIG_VA_MIC_WS_GPIO, CONFIG_VA_MIC_SD_GPIO);
}

void Microphone::start()
{
    dc_x_ = dc_y_ = 0;
    ESP_ERROR_CHECK(i2s_channel_enable(rx_));
}

void Microphone::stop() { ESP_ERROR_CHECK(i2s_channel_disable(rx_)); }

size_t Microphone::read(int16_t* out, size_t max_samples, uint32_t timeout_ms)
{
#if CONFIG_VA_MIC_USE_RIGHT_SLOT
    constexpr int slot = 1;
#else
    constexpr int slot = 0;
#endif
    size_t frames = max_samples < 256 ? max_samples : 256;
    size_t got = 0;
    if (i2s_channel_read(rx_, raw_, frames * 2 * sizeof(int32_t), &got, timeout_ms) != ESP_OK) return 0;
    frames = got / (2 * sizeof(int32_t));

    for (size_t i = 0; i < frames; ++i) {
        float x = float(raw_[i * 2 + slot] >> CONFIG_VA_MIC_GAIN_SHIFT);
        // 1st-order high-pass (DC blocker): y[n] = x[n] - x[n-1] + 0.995*y[n-1]
        float y = x - dc_x_ + 0.995f * dc_y_;
        dc_x_ = x; dc_y_ = y;
        if (y > 32767.f) y = 32767.f;
        if (y < -32768.f) y = -32768.f;
        out[i] = static_cast<int16_t>(y);
    }
    return frames;
}
