#include "hub_thread_br.h"

#include <stdio.h>
#include <string.h>
#include "esp_check.h"
#include "esp_coexist.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_openthread.h"
#include "esp_openthread_border_router.h"
#include "esp_openthread_lock.h"
#include "esp_openthread_netif_glue.h"
#include "esp_openthread_types.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hub_config.h"
#include "hub_wifi.h"
#include "openthread/border_agent.h"
#include "openthread/border_router.h"
#include "openthread/coap.h"
#include "openthread/commissioner.h"
#include "openthread/dataset.h"
#include "openthread/dataset_ftd.h"
#include "openthread/instance.h"
#include "openthread/ip6.h"
#include "openthread/link.h"
#include "openthread/nat64.h"
#include "openthread/srp_server.h"
#include "openthread/thread.h"
#include "openthread/thread_ftd.h"

static const char *TAG = "hub_thread_br";

static bool s_stack_started = false;
static bool s_br_initialized = false;
static bool s_coap_started = false;

static void bytes_to_hex(const uint8_t *in, size_t len, char *out, size_t out_size)
{
    size_t pos = 0;
    for (size_t i = 0; i < len && pos + 3 <= out_size; ++i) {
        pos += (size_t)snprintf(out + pos, out_size - pos, "%02x", in[i]);
    }
    if (out_size > 0) {
        out[pos < out_size ? pos : out_size - 1] = '\0';
    }
}

static const char *role_to_str(otDeviceRole role)
{
    switch (role) {
    case OT_DEVICE_ROLE_DISABLED: return "Disabled";
    case OT_DEVICE_ROLE_DETACHED: return "Detached";
    case OT_DEVICE_ROLE_CHILD:    return "Child";
    case OT_DEVICE_ROLE_ROUTER:   return "Router";
    case OT_DEVICE_ROLE_LEADER:   return "Leader";
    default:                      return "Unknown";
    }
}

static hub_config_t s_ot_cfg;
static otOperationalDataset s_ot_dataset;

static esp_err_t ensure_dataset_and_start_locked(otInstance *ot, bool force_new)
{
    if (!ot) {
        return ESP_ERR_INVALID_STATE;
    }

    hub_config_get(&s_ot_cfg);

    if (force_new || !otDatasetIsCommissioned(ot)) {
        memset(&s_ot_dataset, 0, sizeof(s_ot_dataset));

        otError ot_err = otDatasetCreateNewNetwork(ot, &s_ot_dataset);
        if (ot_err != OT_ERROR_NONE) {
            ESP_LOGE(TAG, "otDatasetCreateNewNetwork failed: %d", ot_err);
            return ESP_FAIL;
        }

        if (s_ot_cfg.thread_net_name[0] != '\0') {
            memset(s_ot_dataset.mNetworkName.m8, 0, sizeof(s_ot_dataset.mNetworkName.m8));
            strlcpy(s_ot_dataset.mNetworkName.m8, s_ot_cfg.thread_net_name, sizeof(s_ot_dataset.mNetworkName.m8));
            s_ot_dataset.mComponents.mIsNetworkNamePresent = true;
        }
        if (s_ot_cfg.thread_channel >= 11 && s_ot_cfg.thread_channel <= 26) {
            s_ot_dataset.mChannel = s_ot_cfg.thread_channel;
            s_ot_dataset.mComponents.mIsChannelPresent = true;
        }
        if (s_ot_cfg.thread_panid != 0 && s_ot_cfg.thread_panid != 0xFFFF) {
            s_ot_dataset.mPanId = s_ot_cfg.thread_panid;
            s_ot_dataset.mComponents.mIsPanIdPresent = true;
        }

        ot_err = otDatasetSetActive(ot, &s_ot_dataset);
        if (ot_err != OT_ERROR_NONE) {
            ESP_LOGE(TAG, "otDatasetSetActive failed: %d", ot_err);
            return ESP_FAIL;
        }
        ESP_LOGI(TAG, "Created new Thread network '%s' (ch=%u, pan=0x%04x)",
                 s_ot_dataset.mNetworkName.m8, s_ot_dataset.mChannel, s_ot_dataset.mPanId);
    } else {
        ESP_LOGI(TAG, "Using existing commissioned Thread dataset from NVS");
    }

    otIp6SetEnabled(ot, true);
    otThreadSetEnabled(ot, true);

    if (!s_coap_started) {
        if (otCoapStart(ot, OT_DEFAULT_COAP_PORT) == OT_ERROR_NONE) {
            s_coap_started = true;
            ESP_LOGI(TAG, "OpenThread CoAP client/server started on port %d", OT_DEFAULT_COAP_PORT);
        }
    }

    return ESP_OK;
}

esp_err_t hub_thread_br_init(void)
{
    if (s_stack_started) {
        return ESP_OK;
    }

    static esp_openthread_config_t config = {
        .netif_config = ESP_NETIF_DEFAULT_OPENTHREAD(),
        .platform_config = {
            .radio_config = {
                .radio_mode = RADIO_MODE_NATIVE,
            },
            .host_config = {
                .host_connection_mode = HOST_CONNECTION_MODE_NONE,
            },
            .port_config = {
                .storage_partition_name = "nvs",
                .netif_queue_size = 10,
                .task_queue_size = 10,
            },
        },
    };

    size_t free_heap = esp_get_free_heap_size();
    if (free_heap < 36 * 1024) {
        ESP_LOGE(TAG, "Insufficient free SRAM (%u B) to start OpenThread", (unsigned)free_heap);
        return ESP_ERR_NO_MEM;
    }

    ESP_RETURN_ON_ERROR(esp_openthread_start(&config), TAG, "esp_openthread_start failed");
    s_stack_started = true;

#if CONFIG_ESP_COEX_SW_COEXIST_ENABLE && CONFIG_SOC_IEEE802154_SUPPORTED
    esp_err_t coex_err = esp_coex_wifi_i154_enable();
    if (coex_err != ESP_OK) {
        ESP_LOGW(TAG, "esp_coex_wifi_i154_enable returned %s", esp_err_to_name(coex_err));
    } else {
        ESP_LOGI(TAG, "Wi-Fi + IEEE 802.15.4 software coexistence enabled");
    }
#endif

    ESP_LOGI(TAG, "Native OpenThread stack initialized on ESP32-C6 (free SRAM=%lu KB)",
             (unsigned long)(esp_get_free_heap_size() / 1024));
    return ESP_OK;
}

esp_err_t hub_thread_br_on_wifi_connected(void)
{
    if (!s_stack_started) {
        esp_err_t init_err = hub_thread_br_init();
        if (init_err != ESP_OK) {
            return init_err;
        }
    }
    if (s_br_initialized) {
        return ESP_OK;
    }

    esp_netif_t *backbone = hub_wifi_get_sta_netif();
    if (!backbone) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!esp_openthread_lock_acquire(pdMS_TO_TICKS(5000))) {
        return ESP_ERR_TIMEOUT;
    }

    esp_openthread_set_backbone_netif(backbone);
    (void)esp_openthread_set_meshcop_instance_name("Thread-Hub AMOLED");
    esp_err_t err = esp_openthread_border_router_init();
    if (err == ESP_OK || err == ESP_ERR_INVALID_STATE) {
        s_br_initialized = true;
        otInstance *ot = esp_openthread_get_instance();
        if (ot) {
            otSrpServerSetAutoEnableMode(ot, true);
            hub_config_get(&s_ot_cfg);
            if (s_ot_cfg.thread_auto_start) {
                (void)ensure_dataset_and_start_locked(ot, false);
            }
        }
        err = ESP_OK;
        ESP_LOGI(TAG, "Thread/Matter Border Router active on Wi-Fi backbone (NAT64 + SRP/mDNS)");
    } else {
        ESP_LOGE(TAG, "esp_openthread_border_router_init failed: %s", esp_err_to_name(err));
    }

    esp_openthread_lock_release();
    return err;
}

esp_err_t hub_thread_br_set_enabled(bool enable)
{
    if (!s_stack_started) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!esp_openthread_lock_acquire(pdMS_TO_TICKS(3000))) {
        return ESP_ERR_TIMEOUT;
    }

    otInstance *ot = esp_openthread_get_instance();
    esp_err_t err = ESP_OK;
    if (enable) {
        err = ensure_dataset_and_start_locked(ot, false);
    } else {
        otThreadSetEnabled(ot, false);
        otIp6SetEnabled(ot, false);
        ESP_LOGI(TAG, "Thread mesh paused by user");
    }

    esp_openthread_lock_release();
    return err;
}

esp_err_t hub_thread_br_form_new_network(void)
{
    if (!s_stack_started) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!esp_openthread_lock_acquire(pdMS_TO_TICKS(3000))) {
        return ESP_ERR_TIMEOUT;
    }

    otInstance *ot = esp_openthread_get_instance();
    otThreadSetEnabled(ot, false);
    otIp6SetEnabled(ot, false);
    esp_err_t err = ensure_dataset_and_start_locked(ot, true);

    esp_openthread_lock_release();
    return err;
}

esp_err_t hub_thread_br_open_commissioning(const char *pskd, uint16_t timeout_sec)
{
    if (!s_stack_started) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!pskd || pskd[0] == '\0') {
        pskd = "J01NME";
    }
    if (timeout_sec < 30 || timeout_sec > 600) {
        timeout_sec = 180;
    }

    if (!esp_openthread_lock_acquire(pdMS_TO_TICKS(3000))) {
        return ESP_ERR_TIMEOUT;
    }

    otInstance *ot = esp_openthread_get_instance();
    otError ot_err = OT_ERROR_NONE;
    if (otCommissionerGetState(ot) != OT_COMMISSIONER_STATE_ACTIVE) {
        ot_err = otCommissionerStart(ot, NULL, NULL, NULL);
    }
    if (ot_err == OT_ERROR_NONE || ot_err == OT_ERROR_ALREADY) {
        ot_err = otCommissionerAddJoiner(ot, NULL, pskd, timeout_sec);
    }

    esp_openthread_lock_release();

    if (ot_err != OT_ERROR_NONE) {
        ESP_LOGW(TAG, "OpenThread commissioning open failed: %d", ot_err);
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "Thread commissioning window opened for %us (PSKd=%s)", timeout_sec, pskd);
    return ESP_OK;
}

esp_err_t hub_thread_br_coap_put(const char *ipv6_addr, const char *uri_path, const char *payload)
{
    if (!s_stack_started || !ipv6_addr || !uri_path) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!esp_openthread_lock_acquire(pdMS_TO_TICKS(2000))) {
        return ESP_ERR_TIMEOUT;
    }

    otInstance *ot = esp_openthread_get_instance();
    esp_err_t ret = ESP_FAIL;

    otIp6Address dst;
    if (otIp6AddressFromString(ipv6_addr, &dst) != OT_ERROR_NONE) {
        ESP_LOGW(TAG, "Invalid Thread IPv6 address: %s", ipv6_addr);
        esp_openthread_lock_release();
        return ESP_ERR_INVALID_ARG;
    }

    otMessage *msg = otCoapNewMessage(ot, NULL);
    if (msg) {
        otCoapMessageInit(msg, OT_COAP_TYPE_NON_CONFIRMABLE, OT_COAP_CODE_PUT);
        otCoapMessageGenerateToken(msg, 2);

        const char *path = (uri_path[0] == '/') ? uri_path + 1 : uri_path;
        otError err = otCoapMessageAppendUriPathOptions(msg, path);
        if (err == OT_ERROR_NONE && payload && payload[0] != '\0') {
            err = otCoapMessageSetPayloadMarker(msg);
            if (err == OT_ERROR_NONE) {
                err = otMessageAppend(msg, payload, (uint16_t)strlen(payload));
            }
        }
        if (err == OT_ERROR_NONE) {
            otMessageInfo info;
            memset(&info, 0, sizeof(info));
            info.mPeerAddr = dst;
            info.mPeerPort = OT_DEFAULT_COAP_PORT;
            err = otCoapSendRequest(ot, msg, &info, NULL, NULL);
        }
        if (err == OT_ERROR_NONE) {
            ret = ESP_OK;
            ESP_LOGI(TAG, "Thread CoAP PUT [%s]/%s -> %s", ipv6_addr, path, payload ? payload : "");
        } else {
            otMessageFree(msg);
            ESP_LOGW(TAG, "Thread CoAP send failed: %d", err);
        }
    }

    esp_openthread_lock_release();
    return ret;
}

void hub_thread_br_get_status(hub_thread_status_t *out)
{
    if (!out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    strlcpy(out->role, "Disabled", sizeof(out->role));
    out->stack_started = s_stack_started;
    out->br_initialized = s_br_initialized;

    if (!s_stack_started) {
        return;
    }
    if (!esp_openthread_lock_acquire(pdMS_TO_TICKS(300))) {
        return;
    }

    otInstance *ot = esp_openthread_get_instance();
    if (ot) {
        otDeviceRole role = otThreadGetDeviceRole(ot);
        strlcpy(out->role, role_to_str(role), sizeof(out->role));
        out->thread_enabled = (role != OT_DEVICE_ROLE_DISABLED);

        const char *net_name = otThreadGetNetworkName(ot);
        if (net_name) {
            strlcpy(out->network_name, net_name, sizeof(out->network_name));
        }
        out->channel = otLinkGetChannel(ot);
        out->pan_id = otLinkGetPanId(ot);
        out->rloc16 = otThreadGetRloc16(ot);
        out->commissioner_active = (otCommissionerGetState(ot) == OT_COMMISSIONER_STATE_ACTIVE);

#if CONFIG_OPENTHREAD_BORDER_ROUTER
        out->nat64_active = (otNat64GetPrefixManagerState(ot) == OT_NAT64_STATE_ACTIVE);
#endif

        const otExtAddress *ext = otLinkGetExtendedAddress(ot);
        if (ext) {
            bytes_to_hex(ext->m8, OT_EXT_ADDRESS_SIZE, out->ext_addr_hex, sizeof(out->ext_addr_hex));
        }

        otBorderAgentId ba_id;
        if (otBorderAgentGetId(ot, &ba_id) == OT_ERROR_NONE) {
            bytes_to_hex(ba_id.mId, OT_BORDER_AGENT_ID_LENGTH, out->ba_id_hex, sizeof(out->ba_id_hex));
        } else {
            strlcpy(out->ba_id_hex, out->ext_addr_hex, sizeof(out->ba_id_hex));
        }

        const otIp6Address *ml_eid = otThreadGetMeshLocalEid(ot);
        if (ml_eid) {
            otIp6AddressToString(ml_eid, out->mesh_local_ip, sizeof(out->mesh_local_ip));
        }

        // Count active neighbors and average RSSI
        otNeighborInfoIterator n_iter = OT_NEIGHBOR_INFO_ITERATOR_INIT;
        otNeighborInfo n_info;
        int rssi_sum = 0;
        while (otThreadGetNextNeighborInfo(ot, &n_iter, &n_info) == OT_ERROR_NONE) {
            out->neighbor_count++;
            rssi_sum += n_info.mAverageRssi;
        }
        if (out->neighbor_count > 0) {
            out->avg_rssi = (int8_t)(rssi_sum / out->neighbor_count);
        }

        // Count children (FTD)
        uint16_t max_children = otThreadGetMaxAllowedChildren(ot);
        for (uint16_t idx = 0; idx < max_children; ++idx) {
            otChildInfo c_info;
            if (otThreadGetChildInfoByIndex(ot, idx, &c_info) == OT_ERROR_NONE) {
                out->child_count++;
            }
        }

        // Export Active Operational Dataset TLV hex
        otOperationalDatasetTlvs tlvs;
        if (otDatasetGetActiveTlvs(ot, &tlvs) == OT_ERROR_NONE && tlvs.mLength > 0) {
            bytes_to_hex(tlvs.mTlvs, tlvs.mLength, out->dataset_tlv_hex, sizeof(out->dataset_tlv_hex));
        }
    }

    esp_openthread_lock_release();
}
