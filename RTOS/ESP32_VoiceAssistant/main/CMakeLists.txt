idf_component_register(
    SRCS
        "main.cpp"
        "app_state.cpp"
        "wifi.cpp"
        "audio_recording.cpp"
        "microphone.cpp"
        "speaker.cpp"
        "http_util.cpp"
        "stt_client.cpp"
        "claude_client.cpp"
        "tts_client.cpp"
    INCLUDE_DIRS "."
    PRIV_REQUIRES
        esp_wifi esp_netif esp_event nvs_flash
        esp_http_client esp-tls mbedtls
        esp_driver_i2s esp_driver_gpio
        esp_timer
)
