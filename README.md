# ESP-NOW → MQTT Gateway

A bridge device that receives ESP-NOW packets from sensor nodes and
forwards them as JSON to any standard MQTT broker over Wi-Fi.

This is the "conductor" or hub in a multi-node IoT deployment — the
sensor nodes need no Wi-Fi credentials and are simple to add.

## System overview

```
[Node 0x01] ──┐
[Node 0x02] ──┼── ESP-NOW ──► [This Gateway] ──── Wi-Fi ──► MQTT Broker
[Node 0x0N] ──┘                (APSTA mode)             └──► Subscriber
```

MQTT topic per node: `sensors/<node_id_hex>/data`

Example payload:
```json
{
  "node": "0x01",
  "temperature": 27.40,
  "humidity": 63.10,
  "rssi": -58,
  "seq": 142,
  "mac": "A4:CF:12:34:56:01"
}
```

## Files

| File                | Description                                      |
|---------------------|--------------------------------------------------|
| `main.c`            | ESP-NOW receive → queue → MQTT publish loop      |
| `wifi_manager.c/h`  | Wi-Fi STA helper (APSTA mode, retry, event sync) |
| `espnow_packet.h`   | Shared packet struct (keep in sync with nodes)   |

## Configuration

At the top of `main.c`:
```c
#define WIFI_SSID       "YourSSID"
#define WIFI_PASS       "YourPassword"
#define MQTT_BROKER_URI "mqtt://mqtt.example.com:1883"
```

## Why APSTA mode?

ESP-NOW requires the Wi-Fi radio to be active in either AP or APSTA
mode.  Pure STA mode prevents ESP-NOW from receiving packets.
`WIFI_MODE_APSTA` runs both simultaneously; the AP interface is idle
(no clients connect to the gateway's AP) but keeps the radio in the
right state.

## Build

```bash
idf.py build flash monitor
```

## Extending

* Add MQTT TLS by supplying a CA cert in `esp_mqtt_client_config_t`.
* Subscribe to command topics and relay commands back to nodes via ESP-NOW.
* Pair with the `esp_now_sensor_network` project for sensor nodes.
* Add NVS persistence for MQTT reconnect state between deep sleeps.
