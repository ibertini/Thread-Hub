# ESP32-C6 Thread-Hub AMOLED 2.16

Firmware completo in **ESP-IDF v6.1.1 + LVGL 9.6** per la scheda **Waveshare ESP32-C6-Touch-AMOLED-2.16** (`ESP32-C6-Touch-AMOLED-2.16` / `ESP32-C6-Touch-AMOLED-2.16-EN`).

Trasforma la board in un **Thread / Matter Border Router nativo single-chip** e **Smart Home Hub touchscreen** con interfaccia OLED dark-mode a 6 schermate, portale Web integrato, API REST OTBR compatibili con Home Assistant, pagina **Borse Valori** con grafici sparkline e pagina **Meteo** con previsioni a 4 giorni.

---

## Hardware Supportato

Basato sul board pack ufficiale Waveshare (`waveshare/waveshare_boards ==0.4.1`, board `esp32_c6_touch_amoled_2_16`):

| Periferica | Chip | Interfaccia / Pin | Utilizzo nel Firmware |
|---|---|---|---|
| MCU | **ESP32-C6** (RISC-V 160 MHz, 512 KB SRAM, 16 MB Flash) | Wi-Fi 6 + IEEE 802.15.4 | Coesistenza Wi-Fi 6 + OpenThread Border Router nativo |
| Display | **2.16" AMOLED 480×480** (CO5300 / SH8601) | QSPI (`CS=15`, `SCLK=0`, `D0-D3=1..4`, `RST=ALDO3`) | Interfaccia LVGL 9.6 dark OLED, luminosità regolabile + auto-dim |
| Touch | **CST9220 / CST9217** Capacitivo | I2C (`SCL=7`, `SDA=8`, `RST=11`, `INT=5`) | Swipe orizzontale tra schermate + controllo touch + slider |
| PMU | **AXP2101** | I2C (`0x34`) | Alimentazione display (`ALDO3`), telemetria USB / Batteria LiPo |
| RTC | **PCF85063A** | I2C (`0x51`) | Orologio hardware sincronizzato via SNTP e fallback offline |

---

## Funzionalità Principali

### 1. Thread / Matter Border Router Nativo (Single-Chip ESP32-C6)
- Stack **OpenThread Border Router** nativo su radio IEEE 802.15.4 interna (`CONFIG_OPENTHREAD_RADIO_NATIVE=y`) con coesistenza software Wi-Fi 6 (`esp_coex_wifi_i154_enable()`).
- **IPv6 Border Routing**, **NAT64 Translator**, **SRP Server / mDNS Proxy** e **Border Agent (`_meshcop._udp`)** per instradare e commissionare dispositivi **Matter-over-Thread** (es. IKEA, Eve, Nanoleaf, Aqara) direttamente sulla rete LAN.
- **API REST OTBR integrate** sulla porta 80 (`/node/state`, `/node/ba-id`, `/node/ext-address`, `/node/rloc16`, `/node/dataset/active`, `/node/dataset/pending`): collegabile direttamente all'integrazione **OpenThread Border Router** di Home Assistant senza necessità di container `otbr-proxy`.
- Gestione completa dal touchscreen e dalla Web UI: Avvia/Ferma Thread, apertura finestra di **Pairing / Commissioning 180s** (`PSKd: J01NME`), generazione nuova rete, export **Active Dataset TLV**.

### 2. Smart Home Hub Multi-Protocollo
- Controllo diretto dal touchscreen con filtri per stanza (*Tutti*, *Soggiorno*, *Camera*, *Cucina*, *Ufficio*), toggle istantaneo, **modal slider** per dimmer (0–100%) e termostati (15–27 °C) e **4 Scene Rapide** (*Casa*, *Relax*, *Notte*, *Off*).
- Supporta 4 backend configurabili per ogni dispositivo:
  - **Thread CoAP (`PROTO_THREAD`)**: invio diretto di comandi CoAP PUT su IPv6 nella mesh Thread (`fd00::x|/light`).
  - **Home Assistant / Matter (`PROTO_HA`)**: chiamate REST `/api/services/...` con Long-Lived Access Token.
  - **MQTT (`PROTO_MQTT`)**: client MQTT integrato (`<prefix>/<target>/set` e sottoscrizione `<prefix>/+/state`) compatibile con Zigbee2MQTT, Tasmota, Shelly, Matterbridge.
  - **Locale (`PROTO_LOCAL`)**: dispositivi locali / demo pronti all'uso dal primo avvio e personalizzabili via Web UI.

### 3. Interfaccia Touch AMOLED (6 Schermate Swipe + Dock)
1. **Dashboard Home**: Orologio & data (SNTP + PCF85063A), pillola stato Thread BR, card sintesi Meteo e Borse, contatore dispositivi attivi e 4 pulsanti Scena Rapida.
2. **Dispositivi Smart**: Filtri per stanza, griglia 2 colonne di card interattive con badge protocollo e modal slider per dimmer/termostati.
3. **Borse Valori**: Andamento live da **Yahoo Finance** (senza API key) per 6 indici/asset configurabili (default: **FTSE MIB**, **S&P 500**, **NASDAQ**, **DAX 40**, **EURO STOXX**, **Bitcoin**), con **grafico sparkline 1M** interattivo per ogni titolo selezionato.
4. **Meteo**: Condizioni attuali e **previsioni a 4 giorni** da **Open-Meteo** (gratuito, senza API key; default *Milano*, configurabile da Web UI) con temperatura, percepita, umidità, vento e probabilità pioggia.
5. **Thread / Matter BR**: Ruolo mesh (`Leader` / `Router` / `Detached`), canale, PAN ID, stato NAT64, conteggio vicini/figli, IPv6 Mesh-Local, URL portale Web/OTBR e pulsanti rapidi *Pairing 180s*, *Avvia/Ferma*, *Nuova Rete*.
6. **Impostazioni & Sistema**: Slider luminosità AMOLED CO5300 in tempo reale (salvato in NVS), attivazione *Setup AP*, stato bridge MQTT/HA, telemetria AXP2101 (USB/Batteria), SRAM libera, uptime e riavvio.

---

## Compilazione e Flash

### Prerequisiti
- **ESP-IDF v6.1.1** (versione ufficiale supportata da Waveshare per questa board)
- Strumento Board Manager: `python -m pip install --upgrade esp-bmgr-assist`

### Comandi di Build & Flash
```bash
# 1. Attiva ambiente ESP-IDF v6.1.1
source $IDF_PATH/export.sh

# 2. (Opzionale) Imposta credenziali Wi-Fi / città default da menuconfig
#    In alternativa configura tutto comodamente dalla Web UI al primo avvio!
idf.py menuconfig

# 3. Genera configurazione hardware Waveshare ESP32-C6-Touch-AMOLED-2.16
idf.py bmgr -b esp32_c6_touch_amoled_2_16

# 4. Compila il firmware
idf.py build

# 5. Collega la board via USB-C e flasha (es. /dev/ttyACM0 o COMx)
idf.py -p /dev/ttyACM0 flash monitor
```

> **Nota sul primo flash**: Se il chip non risponde su USB Serial/JTAG, tieni premuto il pulsante **BOOT**, premi reset / ricollega il cavo USB-C e rilascia **BOOT**, quindi rilancia `idf.py flash`.

---

## Primo Avvio e Configurazione Web

1. Se non hai impostato SSID/Password Wi-Fi in `menuconfig`, all'avvio la board crea automaticamente un Access Point chiamato **`ThreadHub-Setup`**.
2. Connettiti da smartphone o PC a `ThreadHub-Setup` e apri **`http://192.168.4.1/`**.
3. Inserisci **Wi-Fi SSID / Password**, città/coordinate **Meteo**, eventuali **Ticker Borse**, URL/Token **Home Assistant** o broker **MQTT**, e clicca **Salva Configurazione**.
4. Una volta connessa al Wi-Fi, l'interfaccia è raggiungibile su **`http://thread-hub.local/`** (o l'IP mostrato nelle schermate *Thread* e *Sistema*).

### Collegamento a Home Assistant (Thread & Matter)
1. In Home Assistant vai su **Impostazioni → Dispositivi e Servizi → Aggiungi Integrazione → OpenThread Border Router**.
2. Inserisci l'URL del tuo ESP32-C6: `http://<IP-DELLA-BOARD>` (es. `http://192.168.1.42`).
3. Home Assistant rileverà automaticamente lo stato del Border Router e l'**Active Dataset TLV** (che puoi sincronizzare sull'app Companion per commissionare dispositivi Matter-over-Thread).

---

## Struttura del Progetto

```text
Thread-Hub/
├── CMakeLists.txt
├── partitions.csv                # Tabella partizioni 16MB (NVS 64KB, ota_0/ota_1 5MB, SPIFFS 2MB)
├── sdkconfig.defaults            # Coesistenza Wi-Fi/802.15.4, OpenThread BR nativo, lwIP IPv6, LVGL 9
├── main/
│   ├── app_main.c                # Orchestrazione boot & callback rete
│   ├── Kconfig.projbuild         # Menu di configurazione compile-time
│   └── idf_component.yml         # Dipendenze Waveshare Boards 0.4.1 + LVGL 9.6.1
└── components/
    ├── hub_bsp/                  # CO5300 AMOLED, CST9220 Touch, AXP2101 PMU, PCF85063A RTC, auto-dim
    ├── hub_config/               # Persistenza configurazione in NVS
    ├── hub_wifi/                 # Wi-Fi STA + SoftAP setup fallback, SNTP -> RTC, mDNS
    ├── hub_thread_br/            # OpenThread / Matter Border Router nativo + CoAP client
    ├── hub_devices/              # Registro dispositivi NVS, scene, Thread CoAP / HA REST / MQTT
    ├── hub_services/             # Client HTTPS serializzato Open-Meteo & Yahoo Finance
    ├── hub_web/                  # Portale Web dark-mode + JSON API + OTBR REST API
    └── hub_ui/                   # UI LVGL 9 a 6 schermate per display 480×480 AMOLED
```
