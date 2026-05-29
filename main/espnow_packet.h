/**
 * @file espnow_packet.h
 * @brief Shared packet struct for sensor nodes and the gateway.
 *        Must be identical on both sides of the radio link.
 */

#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct __attribute__((packed)) {
    uint8_t  node_id;       /**< Last MAC octet — simple node identifier */
    uint8_t  seq_num;       /**< Rolling counter for loss detection       */
    float    temperature;   /**< °C                                       */
    float    humidity;      /**< %RH                                      */
} espnow_sensor_pkt_t;

#ifdef __cplusplus
}
#endif
