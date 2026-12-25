#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HUB_MAX_DEVICES 16

typedef enum {
    HUB_DEV_LIGHT = 0,
    HUB_DEV_DIMMER,
    HUB_DEV_PLUG,
    HUB_DEV_THERMOSTAT,
    HUB_DEV_SENSOR,
} hub_device_type_t;

typedef enum {
    HUB_PROTO_LOCAL = 0,
    HUB_PROTO_THREAD,
    HUB_PROTO_HA,
    HUB_PROTO_MQTT,
} hub_device_proto_t;

typedef enum {
    HUB_SCENE_HOME = 0,
    HUB_SCENE_RELAX,
    HUB_SCENE_NIGHT,
    HUB_SCENE_ALL_OFF,
} hub_scene_t;

typedef struct {
    char id[20];          // unique short id, e.g. "living_lamp"
    char name[28];        // display name, e.g. "Luce Soggiorno"
    char room[20];        // room name, e.g. "Soggiorno"
    hub_device_type_t type;
    hub_device_proto_t proto;
    char target[64];      // Thread IPv6/path ("fd00::1|/light"), HA entity_id ("light.living"), or MQTT subtopic
    bool online;
    bool state;           // ON/OFF for actuators
    int16_t level;        // 0..100 brightness for DIMMER, or target temp * 10 (e.g. 215 = 21.5C) for THERMOSTAT
    float metric_a;       // e.g. current temperature (C) or power (W)
    float metric_b;       // e.g. humidity (%)
} hub_device_t;

typedef struct {
    bool mqtt_connected;
    bool ha_reachable;
    uint8_t device_count;
    uint8_t active_count;
} hub_devices_summary_t;

/**
 * @brief Load smart devices from NVS (or seed default starter devices) and start command worker.
 */
esp_err_t hub_devices_init(void);

/**
 * @brief Start/restart optional MQTT & Home Assistant sync bridges when Wi-Fi connects or config changes.
 */
void hub_devices_on_network_ready(void);

/**
 * @brief Snapshot all devices into caller buffer; returns number of devices copied.
 */
uint8_t hub_devices_get_all(hub_device_t *out_list, uint8_t max_count);

/**
 * @brief Get summary counters and bridge connection states.
 */
void hub_devices_get_summary(hub_devices_summary_t *out);

/**
 * @brief Toggle a device ON/OFF asynchronously (updates UI state immediately and dispatches over Thread/HA/MQTT).
 */
esp_err_t hub_devices_toggle(const char *id);

/**
 * @brief Set device ON/OFF state and/or level (brightness 0..100 or thermostat temp*10) asynchronously.
 */
esp_err_t hub_devices_set(const char *id, bool state, int16_t level, bool update_level);

/**
 * @brief Apply a quick smart home scene across all controllable devices.
 */
esp_err_t hub_devices_apply_scene(hub_scene_t scene);

/**
 * @brief Add or update a device by ID and persist to NVS.
 */
esp_err_t hub_devices_upsert(const hub_device_t *dev);

/**
 * @brief Delete a device by ID and persist to NVS.
 */
esp_err_t hub_devices_delete(const char *id);

/**
 * @brief Helper strings for protocol & device type.
 */
const char *hub_device_proto_str(hub_device_proto_t proto);
const char *hub_device_type_str(hub_device_type_t type);

#ifdef __cplusplus
}
#endif
