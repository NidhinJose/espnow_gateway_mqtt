/**
 * @file wifi_manager.h
 * @brief Simple Wi-Fi STA connection helper with event-group
 *        blocking until connected (or timeout).
 */

#pragma once
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define WIFI_MAX_RETRY   10
#define WIFI_TIMEOUT_MS  30000

/**
 * @brief Initialise Wi-Fi in APSTA mode, connect to an AP,
 *        and block until connected or timeout.
 * @param ssid      AP SSID.
 * @param password  AP password.
 * @return ESP_OK when IP is obtained, ESP_ERR_TIMEOUT otherwise.
 */
esp_err_t wifi_manager_init(const char *ssid, const char *password);

#ifdef __cplusplus
}
#endif
