#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Start HTTP server on port 80 serving:
 *        - Web Configuration & Control Portal (GET /)
 *        - Hub JSON REST API (/api/status, /api/config, /api/devices, /api/thread/...)
 *        - OpenThread Border Router REST API (/node/state, /node/ba-id, /node/ext-address,
 *          /node/rloc16, /node/dataset/active, /node/dataset/pending) for Home Assistant
 */
esp_err_t hub_web_start(void);

#ifdef __cplusplus
}
#endif
