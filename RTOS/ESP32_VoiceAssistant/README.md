# ESP32 Voice Assistant (FreeRTOS + ESP-IDF)

Push-to-talk voice assistant: hold the button, speak, release.
The ESP32 records your voice, turns it into text, asks **Claude** for an answer, and plays the
answer through a speaker.

```
INMP441 mic ─I2S0─▶ ESP32 ──HTTPS──▶ Speech-to-text (OpenAI)
                      │   ──HTTPS──▶ Claude Messages API (claude-opus-5-5)
MAX98357A ◀─I2S1───── │   ◀─HTTPS── Text-to-speech, 24 kHz PCM, streamed as it downloads
   + speaker
```

## Hardware (all commonly stocked by Egyptian electronics shops)

You can find these at shops such as RAM Electronics, Future Electronics Egypt and Makers Electronics.
Check stock before buying.

| Part | Choice | Why |
|---|---|---|
| MCU | **ESP32 DevKit V1 / DevKitC (ESP32-WROOM-32)**, 38 or 30 pin | Cheapest and most widely available ESP32 board. An ESP32-WROVER board with PSRAM also works and allows longer recordings. |
| Microphone | **INMP441 I2S MEMS microphone module** | Digital I2S output, so there's no analog noise or ADC to deal with. 24-bit and cheap. |
| Amplifier | **MAX98357A I2S 3 W class-D amplifier module** | Takes I2S directly with no DAC needed, and runs from 5 V. |
| Speaker | **4 Ω or 8 Ω, 3 W, 40–50 mm speaker** | Matches what the MAX98357A can drive. |
| Button | The board's **BOOT button (GPIO0)**, or any push button to GND | Push-to-talk. |
| Misc | Breadboard, jumper wires, good USB cable / 5 V 2 A supply | Wi-Fi TX + amplifier peaks need stable power. |

## Wiring

| INMP441 | ESP32 | | MAX98357A | ESP32 |
|---|---|---|---|---|
| VDD | 3V3 | | VIN | 5V (VIN pin) |
| GND | GND | | GND | GND |
| L/R | GND (left slot) | | BCLK | GPIO26 |
| SCK | GPIO32 | | LRC | GPIO27 |
| WS | GPIO25 | | DIN | GPIO22 |
| SD | GPIO33 | | GAIN | leave floating (9 dB) |
| | | | SD | leave floating (plays (L+R)/2) |

Status LED is the on-board LED (GPIO2). You can change any pin in `menuconfig`.

**LED patterns:** short blip means connecting to Wi-Fi. Off means ready. Solid means listening.
Fast blink means thinking. Slow blink means speaking.

## Build and flash

```bash
. ~/.espressif/v6.1/esp-idf/export.sh
cd RTOS/ESP32_VoiceAssistant
idf.py menuconfig        # → "Voice Assistant Configuration": Wi-Fi + both API keys
idf.py build flash monitor
```

You need two API keys:
- **Anthropic** (the LLM): https://platform.claude.com
- **OpenAI** (speech-to-text and text-to-speech). The endpoints are configurable, so any
  OpenAI-compatible speech service works too.

Keys are stored in `sdkconfig`, which is **git-ignored**. Never commit it.

The first build downloads `espressif/cjson` from the ESP component registry. ESP-IDF v6 no
longer bundles cJSON.

## FreeRTOS design

| Task | Prio / core | Job |
|---|---|---|
| `button_task` | 5 / any | Debounces the button and sets or clears `PTT_PRESSED_BIT` in an **event group**. |
| `mic_task` | 6 / core 1 | While the bit is set, reads I2S and appends PCM to the recording, then sends a **task notification** to `assistant_task`. |
| `assistant_task` | 4 / core 0 | STT → Claude → TTS. Has a 12 KB stack because TLS needs it. Runs on the same core as Wi-Fi. |
| `speaker_task` | 6 / core 1 | Drains a 16 KB **stream buffer** into I2S, and shuts the I2S clock off when idle. |
| `led_task` | 1 / any | Shows the state from a `std::atomic<AssistantState>`. |

Teaching points in the code:
- **Event group** for a level signal (button held) that more than one task can watch.
- **Task notification** as the lightest way to signal "recording ready" to exactly one task.
- **Stream buffer** between a bursty producer (network) and a fixed-rate consumer (I2S DMA).
- **Ownership handoff** instead of a mutex. The recording is written only by `mic_task`, then
  read only by `assistant_task`.
- **Chunked buffer** (`audio_recording.cpp`). A 128 KB recording is stored as 4 KB blocks,
  because the ESP32 heap rarely has one free block that large.
- **Core pinning.** Audio runs on core 1, networking on core 0 with Wi-Fi.

## Tuning

- **Recording is silent:** toggle *"Mic L/R pin tied to 3V3"* in menuconfig.
- **Recording is too quiet or distorted:** lower or raise *"Mic 32->16 bit right shift"*. Use 13 for louder, 15 for quieter.
- **Answers are slow:** keep effort at `low`. Most of the delay is the network and STT. The
  monitor prints the timing of each stage.
- **Speaking Arabic:** set the language hint to `ar` for better transcription. Claude answers in
  the language you spoke.
- **Longer questions:** use a WROVER board, enable `CONFIG_SPIRAM` (see `sdkconfig.defaults`),
  and raise *"Max recording length"*.
