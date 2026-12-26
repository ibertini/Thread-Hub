#include "hub_web.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hub_bsp.h"
#include "hub_config.h"
#include "hub_devices.h"
#include "hub_services.h"
#include "hub_thread_br.h"
#include "hub_wifi.h"

static const char *TAG = "hub_web";
static httpd_handle_t s_server = NULL;

/* Stored in flash (.rodata) -> 0 bytes SRAM overhead */
static const char k_portal_html[] =
"<!DOCTYPE html><html lang='it'><head><meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>Thread-Hub AMOLED</title><style>"
":root{--bg:#0b0f17;--card:#131a26;--bd:#232f44;--tx:#eef3fb;--mut:#8b9bb4;--ac:#00d4aa;--er:#ff5c77}"
"*{box-sizing:border-box}body{margin:0;padding:16px;background:var(--bg);color:var(--tx);font-family:system-ui,-apple-system,sans-serif;max-width:860px;margin:auto}"
"h1{font-size:1.35rem;margin:0 0 12px;display:flex;align-items:center;gap:10px}"
".badge{background:#12332c;color:var(--ac);padding:3px 9px;border-radius:99px;font-size:.75rem;font-weight:600}"
".grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(260px,1fr));gap:14px;margin-bottom:16px}"
".card{background:var(--card);border:1px solid var(--bd);border-radius:14px;padding:14px}"
"h2{font-size:1rem;margin:0 0 10px;color:#bfe9ff}label{display:block;font-size:.78rem;color:var(--mut);margin:8px 0 3px}"
"input,select,textarea{width:100%;padding:8px 10px;border-radius:8px;border:1px solid var(--bd);background:#0c111b;color:var(--tx);font-size:.88rem}"
"button{background:var(--ac);color:#041a15;border:0;border-radius:9px;padding:9px 14px;font-weight:700;cursor:pointer;margin-top:10px}"
"button.sec{background:#1f2a3d;color:var(--tx)}button.dng{background:var(--er);color:#fff}"
".row{display:flex;gap:8px;flex-wrap:wrap;align-items:center}.dev{display:flex;justify-content:space-between;align-items:center;padding:8px 0;border-bottom:1px solid var(--bd)}"
".mono{font-family:monospace;font-size:.78rem;word-break:break-all;color:#9ed0ff}"
"#msg{position:fixed;bottom:14px;right:14px;background:#163029;border:1px solid var(--ac);padding:10px 14px;border-radius:10px;display:none;max-width:90vw;z-index:99}"
"</style></head><body>"
"<h1>ESP32-C6 Thread-Hub <span class='badge' id='trole'>...</span></h1>"
"<div class='grid'>"
"<div class='card'><h2>Stato Border Router Thread / Matter</h2>"
"<div id='tinfo' class='mono'>Caricamento...</div>"
"<label>Active Dataset TLV (per Home Assistant / Matter)</label>"
"<textarea id='tlv' rows='3' readonly class='mono'></textarea>"
"<div class='row'>"
"<button onclick=\"post('/api/thread/pair')\">Pairing 180s</button>"
"<button class='sec' onclick=\"post('/api/thread/toggle')\">Avvia/Ferma</button>"
"<button class='dng' onclick=\"if(confirm('Rigenerare rete Thread?'))post('/api/thread/form')\">Nuova Rete</button>"
"</div></div>"
"<div class='card'><h2>Dispositivi Smart</h2><div id='devs'></div>"
"<details style='margin-top:10px'><summary style='cursor:pointer;color:var(--ac)'>+ Aggiungi / Modifica Dispositivo</summary>"
"<label>ID univoco</label><input id='d_id' placeholder='es. salotto_led'>"
"<label>Nome</label><input id='d_name' placeholder='es. Lampada Salotto'>"
"<label>Stanza</label><input id='d_room' placeholder='Soggiorno'>"
"<label>Tipo</label><select id='d_type'><option value='0'>Luce</option><option value='1'>Dimmer</option><option value='2'>Presa</option><option value='3'>Termostato</option><option value='4'>Sensore</option></select>"
"<label>Protocollo</label><select id='d_proto'><option value='1'>Thread CoAP</option><option value='2'>Home Assistant / Matter</option><option value='3'>MQTT</option><option value='0'>Locale</option></select>"
"<label>Target (IPv6|/path o entity_id o topic)</label><input id='d_tgt' placeholder='fd00::1|/light oppure light.salotto'>"
"<button onclick='saveDev()'>Salva Dispositivo</button></details></div>"
"</div>"
"<div class='card'><h2>Configurazione Rete, Meteo, Borse &amp; Bridge</h2>"
"<div class='grid'>"
"<div><label>Wi-Fi SSID</label><input id='w_ssid' autocomplete='off' placeholder='Nome rete Wi-Fi 2.4 GHz'>"
"<label>Wi-Fi Password (lascia vuoto per mantenere quella salvata)</label><input id='w_pass' type='password' autocomplete='off'>"
"<label>Timezone POSIX</label><input id='tz'>"
"<label>Citta rapida (opzionale)</label><select id='m_preset' onchange='pickCity(this.value)'>"
"<option value=''>-- Seleziona o scrivi sotto --</option>"
"<option value='Milano|45.4642|9.1900'>Milano</option>"
"<option value='Roma|41.9028|12.4964'>Roma</option>"
"<option value='Torino|45.0703|7.6869'>Torino</option>"
"<option value='Firenze|43.7696|11.2558'>Firenze</option>"
"<option value='Bologna|44.4949|11.3426'>Bologna</option>"
"<option value='Napoli|40.8518|14.2681'>Napoli</option>"
"<option value='Venezia|45.4408|12.3155'>Venezia</option>"
"<option value='Palermo|38.1157|13.3615'>Palermo</option>"
"<option value='Berlino|52.5200|13.4050'>Berlino</option>"
"<option value='Monaco|48.1351|11.5820'>Monaco di Baviera</option>"
"<option value='Londra|51.5074|-0.1278'>Londra</option>"
"<option value='Parigi|48.8566|2.3522'>Parigi</option>"
"<option value='New York|40.7128|-74.0060'>New York</option>"
"</select>"
"<label>Citta Meteo (lascia Lat/Lon vuote per ricerca automatica)</label><input id='m_city' oninput='cityEdited()'>"
"<div class='row'><div style='flex:1'><label>Latitudine</label><input id='m_lat'></div>"
"<div style='flex:1'><label>Longitudine</label><input id='m_lon'></div></div></div>"
"<div><label>Home Assistant URL (opzionale)</label><input id='ha_url' placeholder='http://homeassistant.local:8123'>"
"<label>Home Assistant Token</label><input id='ha_tok' type='password'>"
"<label>MQTT Broker URI (opzionale)</label><input id='mq_uri' placeholder='mqtt://192.168.1.50:1883'>"
"<div class='row'><div style='flex:1'><label>MQTT User</label><input id='mq_u'></div>"
"<div style='flex:1'><label>MQTT Pass</label><input id='mq_p' type='password'></div></div>"
"<label>Luminosita AMOLED (%)</label><input id='bri' type='number' min='10' max='100'></div>"
"</div>"
"<label>Ticker Borse (6 voci: SIMBOLO=Nome, separati da virgola)</label>"
"<input id='tks' placeholder='FTSEMIB.MI=FTSE MIB,^GSPC=S&P 500,...'>"
"<div class='row'><button id='btn_save' onclick='saveCfg()'>Salva Configurazione</button>"
"<button class='sec' onclick='loadConfig()'>Ricarica Campi</button>"
"<button class='sec' onclick=\"post('/api/refresh')\">Aggiorna Meteo/Borse</button>"
"<button class='dng' onclick=\"if(confirm('Riavviare?'))post('/api/reboot')\">Riavvia</button></div></div>"
"<div id='msg'></div><script>"
"const $=id=>document.getElementById(id);"
"let origCity='',origLat='',origLon='';"
"function toast(t,err){const m=$('msg');m.textContent=t;m.style.borderColor=err?'#ff5c77':'#00d4aa';m.style.display='block';setTimeout(()=>m.style.display='none',5000)}"
"function pickCity(v){if(!v)return;const p=v.split('|');$('m_city').value=p[0];$('m_lat').value=p[1];$('m_lon').value=p[2];}"
"function cityEdited(){if($('m_city').value.trim()!==origCity&&$('m_lat').value===origLat&&$('m_lon').value===origLon){$('m_lat').value='';$('m_lon').value='';}}"
"async function post(u,b){try{const r=await fetch(u,{method:'POST',headers:{'Content-Type':'application/json'},body:b?JSON.stringify(b):'{}'});"
"let j={};try{j=await r.json();}catch(_){}"
"if(r.ok){toast(j.msg||'Operazione eseguita');setTimeout(loadStatus,500);return j;}"
"toast('Errore HTTP '+r.status,true);return null;}catch(e){toast('Connessione interrotta: '+e.message,true);return null;}}"
"async function loadStatus(){try{"
"const st=await(await fetch('/api/status',{cache:'no-store'})).json();"
"$('trole').textContent='Thread: '+st.thread.role;"
"$('tinfo').innerHTML=`Rete: ${st.thread.network} | Ch: ${st.thread.channel} | PAN: 0x${st.thread.pan_id.toString(16)}<br>NAT64: ${st.thread.nat64?'ON':'OFF'} | Vicini: ${st.thread.neighbors} | Figli: ${st.thread.children}<br>Wi-Fi: ${st.wifi.connected?(st.wifi.ssid+' ('+st.wifi.ip+')'):'AP 192.168.4.1'} | Heap: ${(st.heap/1024).toFixed(0)} KB`;"
"$('tlv').value=st.thread.dataset_tlv||'';"
"const dl=await(await fetch('/api/devices',{cache:'no-store'})).json();"
"$('devs').innerHTML=dl.map(d=>`<div class='dev'><div><b>${d.name}</b> <span class='mono'>[${d.room} · ${d.proto_str}]</span></div><div class='row'>"
"<button class='${d.state?'':'sec'}' style='margin:0;padding:5px 10px' onclick=\"post('/api/devices/toggle',{id:'${d.id}'})\">${d.state?'ON':'OFF'}</button>"
"<button class='dng' style='margin:0;padding:5px 9px' onclick=\"fetch('/api/devices?id=${d.id}',{method:'DELETE'}).then(loadStatus)\">X</button></div></div>`).join('');"
"}catch(_){}}"
"async function loadConfig(){try{"
"const c=await(await fetch('/api/config',{cache:'no-store'})).json();"
"$('w_ssid').value=c.wifi_ssid||'';$('w_pass').value='';$('tz').value=c.timezone||'';"
"$('m_city').value=c.weather_city||'';$('m_lat').value=c.weather_lat||'';$('m_lon').value=c.weather_lon||'';"
"origCity=$('m_city').value;origLat=$('m_lat').value;origLon=$('m_lon').value;"
"$('ha_url').value=c.ha_url||'';$('mq_uri').value=c.mqtt_uri||'';$('mq_u').value=c.mqtt_user||'';"
"$('bri').value=c.brightness||85;"
"$('tks').value=(c.tickers||[]).map(x=>x.symbol+'='+x.label).join(',');"
"}catch(e){toast('Errore caricamento config',true);}}"
"async function saveCfg(){"
"const tks=$('tks').value.split(',').map(s=>{const p=s.split('=');return{symbol:(p[0]||'').trim(),label:(p[1]||p[0]||'').trim()}}).filter(x=>x.symbol);"
"const res=await post('/api/config',{wifi_ssid:$('w_ssid').value.trim(),wifi_pass:$('w_pass').value,timezone:$('tz').value.trim(),"
"weather_city:$('m_city').value.trim(),weather_lat:$('m_lat').value.trim(),weather_lon:$('m_lon').value.trim(),"
"ha_url:$('ha_url').value.trim(),ha_token:$('ha_tok').value,mqtt_uri:$('mq_uri').value.trim(),mqtt_user:$('mq_u').value.trim(),mqtt_pass:$('mq_p').value,"
"brightness:parseInt($('bri').value)||85,tickers:tks});"
"if(res&&res.ok){if(!res.wifi_reconnecting){setTimeout(loadConfig,400);}}"
"}"
"async function saveDev(){"
"await post('/api/devices',{id:$('d_id').value.trim(),name:$('d_name').value.trim(),room:$('d_room').value.trim(),"
"type:parseInt($('d_type').value),proto:parseInt($('d_proto').value),target:$('d_tgt').value.trim()});"
"}"
"loadConfig();loadStatus();setInterval(loadStatus,6000);"
"</script></body></html>";

static void delayed_wifi_reconnect_task(void *arg)
{
    (void)arg;
    // Wait so HTTP 200 JSON response is fully transmitted before dropping SoftAP
    vTaskDelay(pdMS_TO_TICKS(900));
    ESP_LOGI(TAG, "Applying updated Wi-Fi configuration...");
    (void)hub_wifi_reconnect();
    vTaskDelete(NULL);
}

static void delayed_reboot_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
    vTaskDelete(NULL);
}

static esp_err_t read_body(httpd_req_t *req, char *buf, size_t buf_size)
{
    int len = req->content_len;
    if (len <= 0 || (size_t)len >= buf_size) {
        ESP_LOGW(TAG, "Invalid request body length: %d (max %u)", len, (unsigned)buf_size - 1);
        return ESP_ERR_INVALID_SIZE;
    }
    int received = 0;
    int retries = 0;
    while (received < len) {
        int r = httpd_req_recv(req, buf + received, len - received);
        if (r == HTTPD_SOCK_ERR_TIMEOUT) {
            if (++retries > 5) {
                return ESP_ERR_TIMEOUT;
            }
            continue;
        }
        if (r <= 0) {
            return ESP_FAIL;
        }
        received += r;
    }
    buf[received] = '\0';
    return ESP_OK;
}

static esp_err_t send_json(httpd_req_t *req, cJSON *root)
{
    char *str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!str) {
        httpd_resp_send_500(req);
        return ESP_ERR_NO_MEM;
    }
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t err = httpd_resp_sendstr(req, str);
    free(str);
    return err;
}

static esp_err_t portal_get_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, k_portal_html, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t api_status_handler(httpd_req_t *req)
{
    static hub_wifi_status_t wifi;
    static hub_thread_status_t thr;
    static hub_power_info_t pwr;
    hub_wifi_get_status(&wifi);
    hub_thread_br_get_status(&thr);
    (void)hub_bsp_get_power_info(&pwr);

    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "heap", (double)esp_get_free_heap_size());

    cJSON *jw = cJSON_AddObjectToObject(root, "wifi");
    cJSON_AddBoolToObject(jw, "connected", wifi.connected);
    cJSON_AddStringToObject(jw, "ssid", wifi.ssid);
    cJSON_AddStringToObject(jw, "ip", wifi.ip_str);
    cJSON_AddNumberToObject(jw, "rssi", wifi.rssi);

    cJSON *jt = cJSON_AddObjectToObject(root, "thread");
    cJSON_AddStringToObject(jt, "role", thr.role);
    cJSON_AddStringToObject(jt, "network", thr.network_name);
    cJSON_AddNumberToObject(jt, "channel", thr.channel);
    cJSON_AddNumberToObject(jt, "pan_id", thr.pan_id);
    cJSON_AddBoolToObject(jt, "nat64", thr.nat64_active);
    cJSON_AddNumberToObject(jt, "neighbors", thr.neighbor_count);
    cJSON_AddNumberToObject(jt, "children", thr.child_count);
    cJSON_AddStringToObject(jt, "dataset_tlv", thr.dataset_tlv_hex);

    cJSON *jp = cJSON_AddObjectToObject(root, "power");
    cJSON_AddBoolToObject(jp, "battery", pwr.battery_present);
    cJSON_AddNumberToObject(jp, "mv", pwr.battery_mv);
    cJSON_AddNumberToObject(jp, "pct", pwr.battery_pct);
    cJSON_AddBoolToObject(jp, "charging", pwr.charging);

    return send_json(req, root);
}

static esp_err_t api_config_get_handler(httpd_req_t *req)
{
    hub_config_t *cfg = calloc(1, sizeof(hub_config_t));
    if (!cfg) {
        httpd_resp_send_500(req);
        return ESP_ERR_NO_MEM;
    }
    hub_config_get(cfg);

    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "wifi_ssid", cfg->wifi_ssid);
    cJSON_AddStringToObject(root, "timezone", cfg->timezone);
    cJSON_AddStringToObject(root, "weather_city", cfg->weather_city);
    cJSON_AddStringToObject(root, "weather_lat", cfg->weather_lat);
    cJSON_AddStringToObject(root, "weather_lon", cfg->weather_lon);
    cJSON_AddStringToObject(root, "ha_url", cfg->ha_url);
    cJSON_AddBoolToObject(root, "ha_enabled", cfg->ha_enabled);
    cJSON_AddStringToObject(root, "mqtt_uri", cfg->mqtt_uri);
    cJSON_AddStringToObject(root, "mqtt_user", cfg->mqtt_user);
    cJSON_AddBoolToObject(root, "mqtt_enabled", cfg->mqtt_enabled);
    cJSON_AddNumberToObject(root, "brightness", cfg->brightness);

    cJSON *arr = cJSON_AddArrayToObject(root, "tickers");
    for (int i = 0; i < HUB_MAX_TICKERS; ++i) {
        if (cfg->tickers[i].symbol[0] != '\0') {
            cJSON *it = cJSON_CreateObject();
            cJSON_AddStringToObject(it, "symbol", cfg->tickers[i].symbol);
            cJSON_AddStringToObject(it, "label", cfg->tickers[i].label);
            cJSON_AddItemToArray(arr, it);
        }
    }
    free(cfg);
    return send_json(req, root);
}

static esp_err_t api_config_post_handler(httpd_req_t *req)
{
    char *body = malloc(2048);
    if (!body) {
        httpd_resp_send_500(req);
        return ESP_ERR_NO_MEM;
    }
    if (read_body(req, body, 2048) != ESP_OK) {
        free(body);
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid body");
        return ESP_FAIL;
    }
    cJSON *root = cJSON_Parse(body);
    free(body);
    if (!root) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid JSON");
        return ESP_FAIL;
    }

    hub_config_t *cfg = calloc(1, sizeof(hub_config_t));
    if (!cfg) {
        cJSON_Delete(root);
        httpd_resp_send_500(req);
        return ESP_ERR_NO_MEM;
    }
    hub_config_get(cfg);
    bool wifi_changed = false;

    cJSON *v;
    if ((v = cJSON_GetObjectItem(root, "wifi_ssid")) && cJSON_IsString(v) && v->valuestring[0]) {
        if (strcmp(cfg->wifi_ssid, v->valuestring) != 0) wifi_changed = true;
        strlcpy(cfg->wifi_ssid, v->valuestring, sizeof(cfg->wifi_ssid));
    }
    if ((v = cJSON_GetObjectItem(root, "wifi_pass")) && cJSON_IsString(v) && v->valuestring[0]) {
        if (strcmp(cfg->wifi_pass, v->valuestring) != 0) wifi_changed = true;
        strlcpy(cfg->wifi_pass, v->valuestring, sizeof(cfg->wifi_pass));
    }
    if ((v = cJSON_GetObjectItem(root, "timezone")) && cJSON_IsString(v) && v->valuestring[0]) {
        strlcpy(cfg->timezone, v->valuestring, sizeof(cfg->timezone));
    }
    if ((v = cJSON_GetObjectItem(root, "weather_city")) && cJSON_IsString(v) && v->valuestring[0]) {
        strlcpy(cfg->weather_city, v->valuestring, sizeof(cfg->weather_city));
    }
    if ((v = cJSON_GetObjectItem(root, "weather_lat")) && cJSON_IsString(v)) {
        strlcpy(cfg->weather_lat, v->valuestring, sizeof(cfg->weather_lat));
    }
    if ((v = cJSON_GetObjectItem(root, "weather_lon")) && cJSON_IsString(v)) {
        strlcpy(cfg->weather_lon, v->valuestring, sizeof(cfg->weather_lon));
    }
    if ((v = cJSON_GetObjectItem(root, "ha_url")) && cJSON_IsString(v)) {
        strlcpy(cfg->ha_url, v->valuestring, sizeof(cfg->ha_url));
    }
    if ((v = cJSON_GetObjectItem(root, "ha_token")) && cJSON_IsString(v) && v->valuestring[0]) {
        strlcpy(cfg->ha_token, v->valuestring, sizeof(cfg->ha_token));
    }
    cfg->ha_enabled = (cfg->ha_url[0] != '\0' && cfg->ha_token[0] != '\0');

    if ((v = cJSON_GetObjectItem(root, "mqtt_uri")) && cJSON_IsString(v)) {
        strlcpy(cfg->mqtt_uri, v->valuestring, sizeof(cfg->mqtt_uri));
    }
    if ((v = cJSON_GetObjectItem(root, "mqtt_user")) && cJSON_IsString(v)) {
        strlcpy(cfg->mqtt_user, v->valuestring, sizeof(cfg->mqtt_user));
    }
    if ((v = cJSON_GetObjectItem(root, "mqtt_pass")) && cJSON_IsString(v) && v->valuestring[0]) {
        strlcpy(cfg->mqtt_pass, v->valuestring, sizeof(cfg->mqtt_pass));
    }
    cfg->mqtt_enabled = (cfg->mqtt_uri[0] != '\0');

    if ((v = cJSON_GetObjectItem(root, "brightness")) && cJSON_IsNumber(v)) {
        int b = v->valueint;
        if (b < 10) b = 10;
        if (b > 100) b = 100;
        cfg->brightness = (uint8_t)b;
        if (hub_bsp_lvgl_lock(200)) {
            hub_bsp_set_power_policy(cfg->brightness, cfg->dim_timeout_sec);
            hub_bsp_lvgl_unlock();
        }
    }

    cJSON *tks = cJSON_GetObjectItem(root, "tickers");
    if (cJSON_IsArray(tks) && cJSON_GetArraySize(tks) > 0) {
        memset(cfg->tickers, 0, sizeof(cfg->tickers));
        int cnt = cJSON_GetArraySize(tks);
        if (cnt > HUB_MAX_TICKERS) cnt = HUB_MAX_TICKERS;
        for (int i = 0; i < cnt; ++i) {
            cJSON *it = cJSON_GetArrayItem(tks, i);
            cJSON *sym = cJSON_GetObjectItem(it, "symbol");
            cJSON *lbl = cJSON_GetObjectItem(it, "label");
            if (cJSON_IsString(sym)) {
                strlcpy(cfg->tickers[i].symbol, sym->valuestring, sizeof(cfg->tickers[i].symbol));
                strlcpy(cfg->tickers[i].label,
                        cJSON_IsString(lbl) ? lbl->valuestring : sym->valuestring,
                        sizeof(cfg->tickers[i].label));
            }
        }
    }

    cJSON_Delete(root);

    esp_err_t save_err = hub_config_save(cfg);
    bool has_ssid = (cfg->wifi_ssid[0] != '\0');
    free(cfg);

    if (save_err != ESP_OK) {
        ESP_LOGE(TAG, "hub_config_save failed: %s", esp_err_to_name(save_err));
        httpd_resp_send_500(req);
        return save_err;
    }

    // Immediately sync UI city/ticker labels and queue refresh
    hub_services_request_all_refresh();

    // Check if we are still in AP-only mode with an SSID now configured -> connect!
    hub_wifi_status_t wst;
    hub_wifi_get_status(&wst);
    bool should_reconnect = wifi_changed || (has_ssid && !wst.connected);

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "ok", true);
    cJSON_AddBoolToObject(resp, "wifi_reconnecting", should_reconnect);
    cJSON_AddStringToObject(resp, "msg",
                            should_reconnect
                            ? "Salvato! Connessione al Wi-Fi in corso (controlla lo schermo per il nuovo IP)."
                            : "Configurazione salvata in NVS!");
    esp_err_t send_err = send_json(req, resp);

    if (should_reconnect) {
        xTaskCreate(delayed_wifi_reconnect_task, "wifi_apply", 3072, NULL, 4, NULL);
    } else {
        hub_devices_on_network_ready();
    }
    return send_err;
}

static esp_err_t api_devices_get_handler(httpd_req_t *req)
{
    hub_device_t *list = calloc(HUB_MAX_DEVICES, sizeof(hub_device_t));
    if (!list) {
        httpd_resp_send_500(req);
        return ESP_ERR_NO_MEM;
    }
    uint8_t n = hub_devices_get_all(list, HUB_MAX_DEVICES);
    cJSON *arr = cJSON_CreateArray();
    for (uint8_t i = 0; i < n; ++i) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "id", list[i].id);
        cJSON_AddStringToObject(o, "name", list[i].name);
        cJSON_AddStringToObject(o, "room", list[i].room);
        cJSON_AddNumberToObject(o, "type", list[i].type);
        cJSON_AddNumberToObject(o, "proto", list[i].proto);
        cJSON_AddStringToObject(o, "proto_str", hub_device_proto_str(list[i].proto));
        cJSON_AddStringToObject(o, "target", list[i].target);
        cJSON_AddBoolToObject(o, "state", list[i].state);
        cJSON_AddNumberToObject(o, "level", list[i].level);
        cJSON_AddItemToArray(arr, o);
    }
    free(list);
    return send_json(req, arr);
}

static esp_err_t api_devices_post_handler(httpd_req_t *req)
{
    char body[512];
    if (read_body(req, body, sizeof(body)) != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid body");
        return ESP_FAIL;
    }
    cJSON *root = cJSON_Parse(body);
    if (!root) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid JSON");
        return ESP_FAIL;
    }
    hub_device_t dev = {0};
    dev.online = true;
    dev.level = 80;

    cJSON *v;
    if ((v = cJSON_GetObjectItem(root, "id")) && cJSON_IsString(v)) strlcpy(dev.id, v->valuestring, sizeof(dev.id));
    if ((v = cJSON_GetObjectItem(root, "name")) && cJSON_IsString(v)) strlcpy(dev.name, v->valuestring, sizeof(dev.name));
    if ((v = cJSON_GetObjectItem(root, "room")) && cJSON_IsString(v)) strlcpy(dev.room, v->valuestring, sizeof(dev.room));
    if ((v = cJSON_GetObjectItem(root, "target")) && cJSON_IsString(v)) strlcpy(dev.target, v->valuestring, sizeof(dev.target));
    if ((v = cJSON_GetObjectItem(root, "type")) && cJSON_IsNumber(v)) dev.type = (hub_device_type_t)v->valueint;
    if ((v = cJSON_GetObjectItem(root, "proto")) && cJSON_IsNumber(v)) dev.proto = (hub_device_proto_t)v->valueint;
    if (dev.type == HUB_DEV_THERMOSTAT) dev.level = 210;
    cJSON_Delete(root);

    esp_err_t err = hub_devices_upsert(&dev);
    if (err != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Save failed");
        return ESP_FAIL;
    }
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true,\"msg\":\"Dispositivo salvato\"}");
}

static esp_err_t api_devices_delete_handler(httpd_req_t *req)
{
    char query[64] = {0};
    char id[24] = {0};
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK &&
        httpd_query_key_value(query, "id", id, sizeof(id)) == ESP_OK) {
        hub_devices_delete(id);
    }
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t api_devices_toggle_handler(httpd_req_t *req)
{
    char body[128];
    if (read_body(req, body, sizeof(body)) == ESP_OK) {
        cJSON *root = cJSON_Parse(body);
        if (root) {
            cJSON *id = cJSON_GetObjectItem(root, "id");
            if (cJSON_IsString(id)) {
                hub_devices_toggle(id->valuestring);
            }
            cJSON_Delete(root);
        }
    }
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t api_thread_pair_handler(httpd_req_t *req)
{
    esp_err_t err = hub_thread_br_open_commissioning("J01NME", 180);
    httpd_resp_set_type(req, "application/json");
    if (err == ESP_OK) {
        return httpd_resp_sendstr(req, "{\"ok\":true,\"msg\":\"Pairing aperto 180s (PSKd: J01NME)\"}");
    }
    return httpd_resp_sendstr(req, "{\"ok\":false,\"msg\":\"Avvia prima Thread (richiede Wi-Fi STA)\"}");
}

static esp_err_t api_thread_toggle_handler(httpd_req_t *req)
{
    static hub_thread_status_t st;
    hub_thread_br_get_status(&st);
    if (!st.stack_started) {
        hub_thread_br_init();
        hub_thread_br_set_enabled(true);
    } else {
        hub_thread_br_set_enabled(!st.thread_enabled);
    }
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true,\"msg\":\"Stato Thread aggiornato\"}");
}

static esp_err_t api_thread_form_handler(httpd_req_t *req)
{
    hub_thread_br_form_new_network();
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true,\"msg\":\"Nuova rete Thread creata\"}");
}

static esp_err_t api_refresh_handler(httpd_req_t *req)
{
    hub_services_request_all_refresh();
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true,\"msg\":\"Aggiornamento richiesto\"}");
}

static esp_err_t api_reboot_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "application/json");
    esp_err_t err = httpd_resp_sendstr(req, "{\"ok\":true,\"msg\":\"Riavvio in corso...\"}");
    xTaskCreate(delayed_reboot_task, "reboot_tsk", 2048, NULL, 4, NULL);
    return err;
}

/* ---------- Home Assistant OTBR-Compatible REST Endpoints ---------- */

static esp_err_t otbr_node_state_get(httpd_req_t *req)
{
    static hub_thread_status_t st;
    hub_thread_br_get_status(&st);
    char out[32];
    snprintf(out, sizeof(out), "\"%s\"", st.role);
    for (char *p = out; *p; ++p) {
        if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
    }
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, out);
}

static esp_err_t otbr_node_state_put(httpd_req_t *req)
{
    char body[64] = {0};
    if (read_body(req, body, sizeof(body)) == ESP_OK) {
        if (strstr(body, "enable") != NULL) {
            hub_thread_br_set_enabled(true);
        } else if (strstr(body, "disable") != NULL) {
            hub_thread_br_set_enabled(false);
        }
    }
    httpd_resp_set_status(req, "200 OK");
    return httpd_resp_send(req, NULL, 0);
}

static esp_err_t otbr_node_ba_id_get(httpd_req_t *req)
{
    static hub_thread_status_t st;
    hub_thread_br_get_status(&st);
    char out[48];
    snprintf(out, sizeof(out), "\"%s\"", st.ba_id_hex);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, out);
}

static esp_err_t otbr_node_ext_addr_get(httpd_req_t *req)
{
    static hub_thread_status_t st;
    hub_thread_br_get_status(&st);
    char out[32];
    snprintf(out, sizeof(out), "\"%s\"", st.ext_addr_hex);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, out);
}

static esp_err_t otbr_node_rloc16_get(httpd_req_t *req)
{
    static hub_thread_status_t st;
    hub_thread_br_get_status(&st);
    char out[16];
    snprintf(out, sizeof(out), "%u", st.rloc16);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, out);
}

static esp_err_t otbr_dataset_active_get(httpd_req_t *req)
{
    static hub_thread_status_t st;
    hub_thread_br_get_status(&st);
    if (st.dataset_tlv_hex[0] == '\0') {
        httpd_resp_set_status(req, "204 No Content");
        return httpd_resp_send(req, NULL, 0);
    }

    char accept[64] = {0};
    if (httpd_req_get_hdr_value_str(req, "Accept", accept, sizeof(accept)) == ESP_OK &&
        strstr(accept, "text/plain") != NULL) {
        httpd_resp_set_type(req, "text/plain");
        return httpd_resp_sendstr(req, st.dataset_tlv_hex);
    }

    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "NetworkName", st.network_name);
    cJSON_AddNumberToObject(root, "Channel", st.channel);
    cJSON_AddNumberToObject(root, "PanId", st.pan_id);
    cJSON_AddStringToObject(root, "ActiveDatasetTlv", st.dataset_tlv_hex);
    return send_json(req, root);
}

static esp_err_t otbr_dataset_pending_get(httpd_req_t *req)
{
    httpd_resp_set_status(req, "204 No Content");
    return httpd_resp_send(req, NULL, 0);
}

esp_err_t hub_web_start(void)
{
    if (s_server) {
        return ESP_OK;
    }

    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.max_uri_handlers = 20;
    cfg.stack_size = 5120;
    cfg.lru_purge_enable = true;

    esp_err_t err = httpd_start(&s_server, &cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start HTTP server: %s", esp_err_to_name(err));
        return err;
    }

    static const httpd_uri_t uris[] = {
        {.uri = "/",                     .method = HTTP_GET,    .handler = portal_get_handler},
        {.uri = "/api/status",           .method = HTTP_GET,    .handler = api_status_handler},
        {.uri = "/api/config",           .method = HTTP_GET,    .handler = api_config_get_handler},
        {.uri = "/api/config",           .method = HTTP_POST,   .handler = api_config_post_handler},
        {.uri = "/api/devices",          .method = HTTP_GET,    .handler = api_devices_get_handler},
        {.uri = "/api/devices",          .method = HTTP_POST,   .handler = api_devices_post_handler},
        {.uri = "/api/devices",          .method = HTTP_DELETE, .handler = api_devices_delete_handler},
        {.uri = "/api/devices/toggle",   .method = HTTP_POST,   .handler = api_devices_toggle_handler},
        {.uri = "/api/thread/pair",      .method = HTTP_POST,   .handler = api_thread_pair_handler},
        {.uri = "/api/thread/toggle",    .method = HTTP_POST,   .handler = api_thread_toggle_handler},
        {.uri = "/api/thread/form",      .method = HTTP_POST,   .handler = api_thread_form_handler},
        {.uri = "/api/refresh",          .method = HTTP_POST,   .handler = api_refresh_handler},
        {.uri = "/api/reboot",           .method = HTTP_POST,   .handler = api_reboot_handler},
        // OTBR REST API (compatible with Home Assistant OpenThread Border Router integration)
        {.uri = "/node/state",           .method = HTTP_GET,    .handler = otbr_node_state_get},
        {.uri = "/node/state",           .method = HTTP_PUT,    .handler = otbr_node_state_put},
        {.uri = "/node/ba-id",           .method = HTTP_GET,    .handler = otbr_node_ba_id_get},
        {.uri = "/node/ext-address",     .method = HTTP_GET,    .handler = otbr_node_ext_addr_get},
        {.uri = "/node/rloc16",          .method = HTTP_GET,    .handler = otbr_node_rloc16_get},
        {.uri = "/node/dataset/active",  .method = HTTP_GET,    .handler = otbr_dataset_active_get},
        {.uri = "/node/dataset/pending", .method = HTTP_GET,    .handler = otbr_dataset_pending_get},
    };

    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); ++i) {
        ESP_ERROR_CHECK_WITHOUT_ABORT(httpd_register_uri_handler(s_server, &uris[i]));
    }

    ESP_LOGI(TAG, "Web Portal & OTBR REST API started on port %u", cfg.server_port);
    return ESP_OK;
}
