idf_component_register(
    SRCS
        "main.c"
        "wifi_manager.c"
    INCLUDE_DIRS "."
    REQUIRES
        esp_wifi
        esp_now
        esp_event
        nvs_flash
        mqtt
        driver
)
