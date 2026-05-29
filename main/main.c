/**
 * @file main.c
 * @brief ESP-NOW → MQTT Gateway
 *
 * This device acts as the bridge between a wireless ESP-NOW sensor
 * mesh and an MQTT broker reachable over Wi-Fi.
 *
 *  ┌─────────────┐  ESP-NOW   ┌──────────────┐  MQTT/TCP  ┌────────┐
 *  │ Sensor Node │ ─────────► │ This Gateway │ ──────────► │ Broker │
 *  └─────────────┘            └──────────────┘             └────────┘
 *
 * Key design points:
 *  - Wi-Fi stays in APSTA mode so ESP-NOW and STA internet coexist.
 *  - Received ESP-NOW packets are queued from the Wi-Fi receive
 *    callback into a FreeRTOS queue, then processed by a dedicated
 *    task to avoid blocking the Wi-Fi stack.
 *  - Uses the built-in esp_mqtt component for a robust MQTT client.
 *  - Each node gets its own MQTT topic:  sensors/<node_id>/data
 *
 * Board : ESP32 / ESP32-S3 with Wi-Fi
 * IDF   : ESP-IDF v5.x
 *
 * Configuration: set WIFI_SSID, WIFI_PASS, MQTT_BROKER_URI in this
 * file or move them to sdkconfig (Kconfig) for a cleaner approach.
 */

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "nvs_flash.h"
#include "esp_mac.h"
#include "mqtt_client.h"

#include "espnow_packet.h"
#include "wifi_manager.h"

static const char *TAG = "GW";

/* ── User configuration ─────────────────────────────────────── */
#define WIFI_SSID         "YourSSID"
#define WIFI_PASS         "YourPassword"
#define MQTT_BROKER_URI   "mqtt://mqtt.example.com:1883"
#define MQTT_TOPIC_PREFIX "sensors"

/* ── Internal state ─────────────────────────────────────────── */
#define RX_QUEUE_DEPTH  32

static QueueHandle_t         s_rx_queue  = NULL;
static esp_mqtt_client_handle_t s_mqtt   = NULL;
static bool                  s_mqtt_up   = false;

typedef struct {
    uint8_t              src_mac[ESP_NOW_ETH_ALEN];
    espnow_sensor_pkt_t  pkt;
    int8_t               rssi;
} rx_event_t;

/* ── ESP-NOW receive callback ────────────────────────────────── */
static void espnow_recv_cb(const esp_now_recv_info_t *info,
                           const uint8_t *data, int len)
{
    if (len != sizeof(espnow_sensor_pkt_t)) return;

    rx_event_t evt;
    memcpy(evt.src_mac, info->src_addr, ESP_NOW_ETH_ALEN);
    memcpy(&evt.pkt, data, sizeof(espnow_sensor_pkt_t));
    evt.rssi = (int8_t)info->rx_ctrl->rssi;

    BaseType_t hp_woken = pdFALSE;
    xQueueSendFromISR(s_rx_queue, &evt, &hp_woken);
    if (hp_woken) portYIELD_FROM_ISR();
}

/* ── MQTT event handler ──────────────────────────────────────── */
static void mqtt_event_handler(void *arg,
                               esp_event_base_t base,
                               int32_t event_id,
                               void *event_data)
{
    switch (event_id) {
        case MQTT_EVENT_CONNECTED:
            ESP_LOGI(TAG, "MQTT connected");
            s_mqtt_up = true;
            break;
        case MQTT_EVENT_DISCONNECTED:
            ESP_LOGW(TAG, "MQTT disconnected");
            s_mqtt_up = false;
            break;
        case MQTT_EVENT_ERROR:
            ESP_LOGE(TAG, "MQTT error");
            break;
        default:
            break;
    }
}

/* ── Forwarding task ─────────────────────────────────────────── */
static void forward_task(void *pvParameters)
{
    rx_event_t  evt;
    char        topic[64];
    char        payload[128];

    while (1) {
        if (xQueueReceive(s_rx_queue, &evt, portMAX_DELAY) != pdTRUE)
            continue;

        /* Format topic as: sensors/<hex_node_id>/data */
        snprintf(topic, sizeof(topic),
                 "%s/%02X/data", MQTT_TOPIC_PREFIX, evt.pkt.node_id);

        /* Format JSON payload */
        snprintf(payload, sizeof(payload),
                 "{"
                 "\"node\":\"0x%02X\","
                 "\"temperature\":%.2f,"
                 "\"humidity\":%.2f,"
                 "\"rssi\":%d,"
                 "\"seq\":%u,"
                 "\"mac\":\"%02X:%02X:%02X:%02X:%02X:%02X\""
                 "}",
                 evt.pkt.node_id,
                 evt.pkt.temperature,
                 evt.pkt.humidity,
                 evt.rssi,
                 evt.pkt.seq_num,
                 evt.src_mac[0], evt.src_mac[1], evt.src_mac[2],
                 evt.src_mac[3], evt.src_mac[4], evt.src_mac[5]);

        if (s_mqtt_up) {
            int msg_id = esp_mqtt_client_publish(s_mqtt, topic,
                                                  payload, 0, 1, 0);
            if (msg_id >= 0) {
                ESP_LOGI(TAG, "→ %s  %s", topic, payload);
            } else {
                ESP_LOGW(TAG, "MQTT publish failed (will retry next packet)");
            }
        } else {
            ESP_LOGW(TAG, "MQTT not connected — dropping packet from node 0x%02X",
                     evt.pkt.node_id);
        }
    }
}

/* ── Application entry point ─────────────────────────────────── */
void app_main(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    /* Wi-Fi (APSTA mode — required for ESP-NOW + STA internet) */
    ESP_ERROR_CHECK(wifi_manager_init(WIFI_SSID, WIFI_PASS));
    ESP_LOGI(TAG, "Wi-Fi connected");

    /* ESP-NOW */
    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_recv_cb(espnow_recv_cb));

    /* MQTT */
    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = MQTT_BROKER_URI,
    };
    s_mqtt = esp_mqtt_client_init(&mqtt_cfg);
    esp_mqtt_client_register_event(s_mqtt, ESP_EVENT_ANY_ID,
                                   mqtt_event_handler, NULL);
    esp_mqtt_client_start(s_mqtt);

    /* RX queue */
    s_rx_queue = xQueueCreate(RX_QUEUE_DEPTH, sizeof(rx_event_t));
    configASSERT(s_rx_queue);

    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    ESP_LOGI(TAG, "Gateway ready — MAC: " MACSTR, MAC2STR(mac));

    xTaskCreate(forward_task, "forward_task", 8192, NULL, 5, NULL);
}
