#include "hub_devices.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hub_config.h"
#include "hub_thread_br.h"
#include "hub_wifi.h"
#include "mqtt_client.h"
#include "nvs.h"

static const char *TAG = "hub_devices";
static const char *NVS_NS = "hub_devs";
static const char *NVS_KEY_LIST = "list_v1";
static const char *NVS_KEY_COUNT = "cnt_v1";

typedef struct {
    char id[20];
    bool state;
    int16_t level;
    bool has_level;
} dev_cmd_t;

static hub_device_t s_devices[HUB_MAX_DEVICES];
static uint8_t s_device_count = 0;
static SemaphoreHandle_t s_lock = NULL;
static QueueHandle_t s_cmd_queue = NULL;
static esp_mqtt_client_handle_t s_mqtt = NULL;
static bool s_mqtt_connected = false;
static bool s_ha_reachable = false;

const char *hub_device_proto_str(hub_device_proto_t proto)
{
    switch (proto) {
    case HUB_PROTO_THREAD: return "THREAD";
    case HUB_PROTO_HA:     return "MATTER/HA";
    case HUB_PROTO_MQTT:   return "MQTT";
    default:               return "LOCALE";
    }
}

const char *hub_device_type_str(hub_device_type_t type)
{
    switch (type) {
    case HUB_DEV_LIGHT:      return "light";
    case HUB_DEV_DIMMER:     return "dimmer";
    case HUB_DEV_PLUG:       return "plug";
    case HUB_DEV_THERMOSTAT: return "thermostat";
    case HUB_DEV_SENSOR:     return "sensor";
    default:                 return "light";
    }
}

static void seed_default_devices(void)
{
    static const hub_device_t k_defaults[] = {
        {
            .id = "liv_main", .name = "Luce Soggiorno", .room = "Soggiorno",
            .type = HUB_DEV_DIMMER, .proto = HUB_PROTO_THREAD,
            .target = "fd00::1|/light", .online = true, .state = true, .level = 80,
        },
        {
            .id = "liv_tv", .name = "Presa TV & Sound", .room = "Soggiorno",
            .type = HUB_DEV_PLUG, .proto = HUB_PROTO_MQTT,
            .target = "living_tv", .online = true, .state = false, .level = 0, .metric_a = 42.5f,
        },
        {
            .id = "liv_thermo", .name = "Termostato Casa", .room = "Soggiorno",
            .type = HUB_DEV_THERMOSTAT, .proto = HUB_PROTO_HA,
            .target = "climate.soggiorno", .online = true, .state = true, .level = 210,
            .metric_a = 20.6f, .metric_b = 48.0f,
        },
        {
            .id = "bed_lamp", .name = "Abat-jour Letto", .room = "Camera",
            .type = HUB_DEV_DIMMER, .proto = HUB_PROTO_THREAD,
            .target = "fd00::2|/light", .online = true, .state = false, .level = 45,
        },
        {
            .id = "bed_sensor", .name = "Sensore Camera", .room = "Camera",
            .type = HUB_DEV_SENSOR, .proto = HUB_PROTO_THREAD,
            .target = "fd00::3|/sensor", .online = true, .state = true, .level = 0,
            .metric_a = 19.8f, .metric_b = 52.0f,
        },
        {
            .id = "kit_led", .name = "LED Cucina", .room = "Cucina",
            .type = HUB_DEV_LIGHT, .proto = HUB_PROTO_MQTT,
            .target = "kitchen_led", .online = true, .state = true, .level = 100,
        },
        {
            .id = "off_desk", .name = "Lampada Studio", .room = "Ufficio",
            .type = HUB_DEV_DIMMER, .proto = HUB_PROTO_LOCAL,
            .target = "office_desk", .online = true, .state = true, .level = 70,
        },
        {
            .id = "off_plug", .name = "Presa Monitor", .room = "Ufficio",
            .type = HUB_DEV_PLUG, .proto = HUB_PROTO_LOCAL,
            .target = "office_plug", .online = true, .state = true, .level = 0, .metric_a = 68.0f,
        },
    };
    s_device_count = (uint8_t)(sizeof(k_defaults) / sizeof(k_defaults[0]));
    memcpy(s_devices, k_defaults, sizeof(k_defaults));
}

static esp_err_t save_devices_nvs_locked(void)
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &nvs);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_u8(nvs, NVS_KEY_COUNT, s_device_count);
    if (err == ESP_OK && s_device_count > 0) {
        err = nvs_set_blob(nvs, NVS_KEY_LIST, s_devices, s_device_count * sizeof(hub_device_t));
    }
    if (err == ESP_OK) {
        err = nvs_commit(nvs);
    }
    nvs_close(nvs);
    return err;
}

static int find_device_idx_locked(const char *id)
{
    if (!id) {
        return -1;
    }
    for (uint8_t i = 0; i < s_device_count; ++i) {
        if (strcmp(s_devices[i].id, id) == 0) {
            return (int)i;
        }
    }
    return -1;
}

static void dispatch_thread_coap(const hub_device_t *dev)
{
    if (dev->target[0] == '\0') {
        return;
    }
    char addr[48] = {0};
    char path[24] = "/light";
    const char *sep = strchr(dev->target, '|');
    if (sep) {
        size_t alen = (size_t)(sep - dev->target);
        if (alen >= sizeof(addr)) alen = sizeof(addr) - 1;
        memcpy(addr, dev->target, alen);
        addr[alen] = '\0';
        strlcpy(path, sep + 1, sizeof(path));
    } else {
        strlcpy(addr, dev->target, sizeof(addr));
    }

    char payload[48];
    if (dev->type == HUB_DEV_DIMMER) {
        snprintf(payload, sizeof(payload), "{\"on\":%s,\"level\":%d}",
                 dev->state ? "true" : "false", dev->level);
    } else if (dev->type == HUB_DEV_THERMOSTAT) {
        snprintf(payload, sizeof(payload), "{\"on\":%s,\"temp\":%.1f}",
                 dev->state ? "true" : "false", dev->level / 10.0f);
    } else {
        snprintf(payload, sizeof(payload), "%s", dev->state ? "1" : "0");
    }

    (void)hub_thread_br_coap_put(addr, path, payload);
}

static hub_config_t s_dev_cfg;

static void dispatch_ha_service(const hub_device_t *dev)
{
    hub_config_get(&s_dev_cfg);
    if (!s_dev_cfg.ha_enabled || s_dev_cfg.ha_url[0] == '\0' || s_dev_cfg.ha_token[0] == '\0' || dev->target[0] == '\0') {
        return;
    }

    const char *domain = "homeassistant";
    const char *service = dev->state ? "turn_on" : "turn_off";
    char body[160];

    if (dev->type == HUB_DEV_THERMOSTAT) {
        domain = "climate";
        if (dev->state) {
            service = "set_temperature";
            snprintf(body, sizeof(body), "{\"entity_id\":\"%s\",\"temperature\":%.1f}",
                     dev->target, dev->level / 10.0f);
        } else {
            service = "turn_off";
            snprintf(body, sizeof(body), "{\"entity_id\":\"%s\"}", dev->target);
        }
    } else if (dev->type == HUB_DEV_DIMMER && dev->state) {
        domain = "light";
        service = "turn_on";
        snprintf(body, sizeof(body), "{\"entity_id\":\"%s\",\"brightness_pct\":%d}",
                 dev->target, dev->level);
    } else {
        if (strncmp(dev->target, "light.", 6) == 0) domain = "light";
        else if (strncmp(dev->target, "switch.", 7) == 0) domain = "switch";
        snprintf(body, sizeof(body), "{\"entity_id\":\"%s\"}", dev->target);
    }

    char url[224];
    snprintf(url, sizeof(url), "%s/api/services/%s/%s", s_dev_cfg.ha_url, domain, service);

    char auth_hdr[HUB_STR_TOKEN + 12];
    snprintf(auth_hdr, sizeof(auth_hdr), "Bearer %s", s_dev_cfg.ha_token);

    esp_http_client_config_t http_cfg = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 5000,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t client = esp_http_client_init(&http_cfg);
    if (!client) {
        return;
    }
    esp_http_client_set_header(client, "Authorization", auth_hdr);
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_post_field(client, body, (int)strlen(body));

    esp_err_t err = esp_http_client_perform(client);
    if (err == ESP_OK) {
        int code = esp_http_client_get_status_code(client);
        s_ha_reachable = (code >= 200 && code < 300);
        ESP_LOGI(TAG, "HA %s/%s (%s) -> HTTP %d", domain, service, dev->target, code);
    } else {
        s_ha_reachable = false;
        ESP_LOGW(TAG, "HA request failed: %s", esp_err_to_name(err));
    }
    esp_http_client_cleanup(client);
}

static void dispatch_mqtt_command(const hub_device_t *dev)
{
    if (!s_mqtt || !s_mqtt_connected) {
        return;
    }
    hub_config_get(&s_dev_cfg);
    const char *prefix = s_dev_cfg.mqtt_prefix[0] ? s_dev_cfg.mqtt_prefix : "threadhub";
    const char *sub = dev->target[0] ? dev->target : dev->id;

    char topic[112];
    char payload[96];
    snprintf(topic, sizeof(topic), "%s/%s/set", prefix, sub);

    if (dev->type == HUB_DEV_DIMMER) {
        snprintf(payload, sizeof(payload), "{\"state\":\"%s\",\"brightness\":%d}",
                 dev->state ? "ON" : "OFF", dev->level);
    } else if (dev->type == HUB_DEV_THERMOSTAT) {
        snprintf(payload, sizeof(payload), "{\"state\":\"%s\",\"target\":%.1f}",
                 dev->state ? "ON" : "OFF", dev->level / 10.0f);
    } else {
        snprintf(payload, sizeof(payload), "%s", dev->state ? "ON" : "OFF");
    }

    esp_mqtt_client_publish(s_mqtt, topic, payload, 0, 1, 0);
    ESP_LOGI(TAG, "MQTT pub %s -> %s", topic, payload);
}

static void mqtt_event_handler(void *arg, esp_event_base_t base, int32_t event_id, void *event_data)
{
    (void)arg;
    (void)base;
    esp_mqtt_event_handle_t ev = (esp_mqtt_event_handle_t)event_data;

    switch ((esp_mqtt_event_id_t)event_id) {
    case MQTT_EVENT_CONNECTED: {
        s_mqtt_connected = true;
        static hub_config_t mcfg_snap;
        hub_config_get(&mcfg_snap);
        char sub_topic[64];
        snprintf(sub_topic, sizeof(sub_topic), "%s/+/state",
                 mcfg_snap.mqtt_prefix[0] ? mcfg_snap.mqtt_prefix : "threadhub");
        esp_mqtt_client_subscribe(s_mqtt, sub_topic, 0);
        ESP_LOGI(TAG, "MQTT connected, subscribed to %s", sub_topic);
        break;
    }
    case MQTT_EVENT_DISCONNECTED:
        s_mqtt_connected = false;
        ESP_LOGW(TAG, "MQTT disconnected");
        break;
    case MQTT_EVENT_DATA: {
        char topic[96] = {0};
        char data[96] = {0};
        size_t tlen = (size_t)ev->topic_len < sizeof(topic) - 1 ? (size_t)ev->topic_len : sizeof(topic) - 1;
        size_t dlen = (size_t)ev->data_len < sizeof(data) - 1 ? (size_t)ev->data_len : sizeof(data) - 1;
        memcpy(topic, ev->topic, tlen);
        memcpy(data, ev->data, dlen);

        // Parse "<prefix>/<dev_target>/state"
        char *slash1 = strchr(topic, '/');
        char *slash2 = slash1 ? strchr(slash1 + 1, '/') : NULL;
        if (slash1 && slash2 && strcmp(slash2, "/state") == 0) {
            *slash2 = '\0';
            const char *key = slash1 + 1;
            if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
                for (uint8_t i = 0; i < s_device_count; ++i) {
                    if (strcmp(s_devices[i].target, key) == 0 || strcmp(s_devices[i].id, key) == 0) {
                        if (strcasecmp(data, "ON") == 0 || strcmp(data, "1") == 0) {
                            s_devices[i].state = true;
                        } else if (strcasecmp(data, "OFF") == 0 || strcmp(data, "0") == 0) {
                            s_devices[i].state = false;
                        } else {
                            cJSON *j = cJSON_Parse(data);
                            if (j) {
                                cJSON *st = cJSON_GetObjectItem(j, "state");
                                cJSON *br = cJSON_GetObjectItem(j, "brightness");
                                cJSON *tp = cJSON_GetObjectItem(j, "temperature");
                                cJSON *hm = cJSON_GetObjectItem(j, "humidity");
                                if (cJSON_IsString(st)) {
                                    s_devices[i].state = (strcasecmp(st->valuestring, "ON") == 0);
                                }
                                if (cJSON_IsNumber(br)) {
                                    s_devices[i].level = (int16_t)br->valueint;
                                }
                                if (cJSON_IsNumber(tp)) {
                                    s_devices[i].metric_a = (float)tp->valuedouble;
                                }
                                if (cJSON_IsNumber(hm)) {
                                    s_devices[i].metric_b = (float)hm->valuedouble;
                                }
                                cJSON_Delete(j);
                            }
                        }
                        s_devices[i].online = true;
                        break;
                    }
                }
                xSemaphoreGive(s_lock);
            }
        }
        break;
    }
    default:
        break;
    }
}

static void devices_worker_task(void *arg)
{
    (void)arg;
    dev_cmd_t cmd;
    while (true) {
        if (xQueueReceive(s_cmd_queue, &cmd, pdMS_TO_TICKS(1000)) == pdTRUE) {
            hub_device_t dev_copy;
            bool found = false;
            if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(200)) == pdTRUE) {
                int idx = find_device_idx_locked(cmd.id);
                if (idx >= 0) {
                    dev_copy = s_devices[idx];
                    found = true;
                }
                xSemaphoreGive(s_lock);
            }
            if (!found) {
                continue;
            }

            switch (dev_copy.proto) {
            case HUB_PROTO_THREAD:
                dispatch_thread_coap(&dev_copy);
                break;
            case HUB_PROTO_HA:
                dispatch_ha_service(&dev_copy);
                break;
            case HUB_PROTO_MQTT:
                dispatch_mqtt_command(&dev_copy);
                break;
            case HUB_PROTO_LOCAL:
            default:
                break;
            }
        }
    }
}

esp_err_t hub_devices_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    s_cmd_queue = xQueueCreate(16, sizeof(dev_cmd_t));
    if (!s_lock || !s_cmd_queue) {
        return ESP_ERR_NO_MEM;
    }

    bool loaded = false;
    nvs_handle_t nvs;
    if (nvs_open(NVS_NS, NVS_READONLY, &nvs) == ESP_OK) {
        uint8_t cnt = 0;
        if (nvs_get_u8(nvs, NVS_KEY_COUNT, &cnt) == ESP_OK && cnt > 0 && cnt <= HUB_MAX_DEVICES) {
            size_t expected = cnt * sizeof(hub_device_t);
            size_t len = expected;
            if (nvs_get_blob(nvs, NVS_KEY_LIST, s_devices, &len) == ESP_OK && len == expected) {
                s_device_count = cnt;
                loaded = true;
                ESP_LOGI(TAG, "Loaded %u smart devices from NVS", s_device_count);
            }
        }
        nvs_close(nvs);
    }

    if (!loaded) {
        seed_default_devices();
        ESP_LOGI(TAG, "Initialized %u default starter smart devices", s_device_count);
    }

    BaseType_t ok = xTaskCreate(devices_worker_task, "hub_devs", 6144, NULL, 4, NULL);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}

void hub_devices_on_network_ready(void)
{
    hub_wifi_status_t wifi;
    hub_wifi_get_status(&wifi);
    if (!wifi.connected) {
        return;
    }

    static hub_config_t cfg;
    hub_config_get(&cfg);

    if (s_mqtt) {
        esp_mqtt_client_stop(s_mqtt);
        esp_mqtt_client_destroy(s_mqtt);
        s_mqtt = NULL;
        s_mqtt_connected = false;
    }

    if (cfg.mqtt_enabled && cfg.mqtt_uri[0] != '\0') {
        esp_mqtt_client_config_t mcfg = {
            .broker.address.uri = cfg.mqtt_uri,
            .credentials.username = cfg.mqtt_user[0] ? cfg.mqtt_user : NULL,
            .credentials.authentication.password = cfg.mqtt_pass[0] ? cfg.mqtt_pass : NULL,
            .buffer.size = 1024,
        };
        s_mqtt = esp_mqtt_client_init(&mcfg);
        if (s_mqtt) {
            esp_mqtt_client_register_event(s_mqtt, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
            esp_mqtt_client_start(s_mqtt);
            ESP_LOGI(TAG, "Starting MQTT bridge -> %s", cfg.mqtt_uri);
        }
    }
}

uint8_t hub_devices_get_all(hub_device_t *out_list, uint8_t max_count)
{
    if (!out_list || max_count == 0) {
        return 0;
    }
    uint8_t copied = 0;
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(150)) == pdTRUE) {
        copied = s_device_count < max_count ? s_device_count : max_count;
        memcpy(out_list, s_devices, copied * sizeof(hub_device_t));
        xSemaphoreGive(s_lock);
    }
    return copied;
}

void hub_devices_get_summary(hub_devices_summary_t *out)
{
    if (!out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->mqtt_connected = s_mqtt_connected;
    out->ha_reachable = s_ha_reachable;
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(150)) == pdTRUE) {
        out->device_count = s_device_count;
        for (uint8_t i = 0; i < s_device_count; ++i) {
            if (s_devices[i].type != HUB_DEV_SENSOR && s_devices[i].state) {
                out->active_count++;
            }
        }
        xSemaphoreGive(s_lock);
    }
}

esp_err_t hub_devices_set(const char *id, bool state, int16_t level, bool update_level)
{
    if (!id) {
        return ESP_ERR_INVALID_ARG;
    }
    dev_cmd_t cmd = {0};
    strlcpy(cmd.id, id, sizeof(cmd.id));

    bool found = false;
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(200)) == pdTRUE) {
        int idx = find_device_idx_locked(id);
        if (idx >= 0 && s_devices[idx].type != HUB_DEV_SENSOR) {
            s_devices[idx].state = state;
            if (update_level) {
                s_devices[idx].level = level;
            }
            cmd.state = s_devices[idx].state;
            cmd.level = s_devices[idx].level;
            cmd.has_level = update_level;
            found = true;
        }
        xSemaphoreGive(s_lock);
    }
    if (!found) {
        return ESP_ERR_NOT_FOUND;
    }

    (void)xQueueSend(s_cmd_queue, &cmd, 0);
    return ESP_OK;
}

esp_err_t hub_devices_toggle(const char *id)
{
    if (!id) {
        return ESP_ERR_INVALID_ARG;
    }
    bool next_state = false;
    int16_t level = 0;
    bool found = false;
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(200)) == pdTRUE) {
        int idx = find_device_idx_locked(id);
        if (idx >= 0 && s_devices[idx].type != HUB_DEV_SENSOR) {
            next_state = !s_devices[idx].state;
            level = s_devices[idx].level;
            found = true;
        }
        xSemaphoreGive(s_lock);
    }
    if (!found) {
        return ESP_ERR_NOT_FOUND;
    }
    return hub_devices_set(id, next_state, level, false);
}

esp_err_t hub_devices_apply_scene(hub_scene_t scene)
{
    static hub_device_t snap[HUB_MAX_DEVICES];
    uint8_t n = hub_devices_get_all(snap, HUB_MAX_DEVICES);
    for (uint8_t i = 0; i < n; ++i) {
        if (snap[i].type == HUB_DEV_SENSOR) {
            continue;
        }
        switch (scene) {
        case HUB_SCENE_HOME:
            if (snap[i].type == HUB_DEV_DIMMER) {
                hub_devices_set(snap[i].id, true, 85, true);
            } else if (snap[i].type == HUB_DEV_THERMOSTAT) {
                hub_devices_set(snap[i].id, true, 215, true);
            } else {
                hub_devices_set(snap[i].id, true, snap[i].level, false);
            }
            break;
        case HUB_SCENE_RELAX:
            if (snap[i].type == HUB_DEV_DIMMER) {
                hub_devices_set(snap[i].id, true, 30, true);
            } else if (snap[i].type == HUB_DEV_LIGHT) {
                hub_devices_set(snap[i].id, false, 0, false);
            } else if (snap[i].type == HUB_DEV_THERMOSTAT) {
                hub_devices_set(snap[i].id, true, 210, true);
            }
            break;
        case HUB_SCENE_NIGHT:
            if (snap[i].type == HUB_DEV_THERMOSTAT) {
                hub_devices_set(snap[i].id, true, 185, true);
            } else {
                hub_devices_set(snap[i].id, false, snap[i].level, false);
            }
            break;
        case HUB_SCENE_ALL_OFF:
        default:
            hub_devices_set(snap[i].id, false, snap[i].level, false);
            break;
        }
    }
    ESP_LOGI(TAG, "Applied smart home scene %d", (int)scene);
    return ESP_OK;
}

esp_err_t hub_devices_upsert(const hub_device_t *dev)
{
    if (!dev || dev->id[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t err = ESP_OK;
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(200)) == pdTRUE) {
        int idx = find_device_idx_locked(dev->id);
        if (idx >= 0) {
            s_devices[idx] = *dev;
        } else if (s_device_count < HUB_MAX_DEVICES) {
            s_devices[s_device_count++] = *dev;
        } else {
            err = ESP_ERR_NO_MEM;
        }
        if (err == ESP_OK) {
            err = save_devices_nvs_locked();
        }
        xSemaphoreGive(s_lock);
    }
    return err;
}

esp_err_t hub_devices_delete(const char *id)
{
    if (!id) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t err = ESP_ERR_NOT_FOUND;
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(200)) == pdTRUE) {
        int idx = find_device_idx_locked(id);
        if (idx >= 0) {
            for (uint8_t j = (uint8_t)idx; j + 1 < s_device_count; ++j) {
                s_devices[j] = s_devices[j + 1];
            }
            s_device_count--;
            err = save_devices_nvs_locked();
        }
        xSemaphoreGive(s_lock);
    }
    return err;
}
