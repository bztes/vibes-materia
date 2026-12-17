// Wi-Fi station: credentials from the device configuration (changed in its settings), REST status.
#include "espm.h"

#include <string.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_wifi.h>
#include <platform/CHIPDeviceLayer.h>

static const char *TAG = "espm_wifi";

static void apply(const char *ssid, const char *password)
{
    wifi_config_t cfg = {};
    strlcpy((char *)cfg.sta.ssid, ssid, sizeof(cfg.sta.ssid));
    strlcpy((char *)cfg.sta.password, password, sizeof(cfg.sta.password));
    cfg.sta.threshold.authmode = password[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    esp_wifi_set_config(WIFI_IF_STA, &cfg);
    esp_wifi_disconnect();
    esp_wifi_connect();
}

void espm_wifi_start()
{
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (netif) esp_netif_set_hostname(netif, espm_hostname());
    // Station only: the Wi-Fi mode is kept in NVS, so a device once flashed with the Matter SDK's
    // SoftAP enabled would otherwise keep its open "ESP_XXXXXX" network across updates.
    wifi_mode_t mode;
    if (esp_wifi_get_mode(&mode) == ESP_OK && mode != WIFI_MODE_STA) {
        ESP_LOGI(TAG, "Disabling the access point");
        esp_wifi_set_mode(WIFI_MODE_STA);
    }
    esp_wifi_set_ps(ESPM_WIFI_PS_NONE ? WIFI_PS_NONE : WIFI_PS_MIN_MODEM);

    wifi_config_t current = {};
    esp_wifi_get_config(WIFI_IF_STA, &current);
    // The configured network wins over one handed over while pairing; without one, that stays.
    if (ESPM_WIFI_SSID[0] && (strncmp((const char *)current.sta.ssid, ESPM_WIFI_SSID, sizeof(current.sta.ssid)) ||
                              strncmp((const char *)current.sta.password, ESPM_WIFI_PASSWORD,
                                      sizeof(current.sta.password)))) {
        ESP_LOGI(TAG, "Connecting to %s", ESPM_WIFI_SSID);
        apply(ESPM_WIFI_SSID, ESPM_WIFI_PASSWORD);
        chip::DeviceLayer::ConnectivityMgr().SetWiFiStationMode(
            chip::DeviceLayer::ConnectivityManager::kWiFiStationMode_Enabled);
    }
}

#if ESPM_HTTP
static esp_err_t status(httpd_req_t *req)
{
    cJSON *json = cJSON_CreateObject();
    wifi_ap_record_t ap;
    bool connected = esp_wifi_sta_get_ap_info(&ap) == ESP_OK;
    cJSON_AddBoolToObject(json, "connected", connected);
    if (connected) {
        cJSON_AddStringToObject(json, "ssid", (const char *)ap.ssid);
        cJSON_AddNumberToObject(json, "rssi", ap.rssi);
        cJSON_AddNumberToObject(json, "channel", ap.primary);
    }
    cJSON_AddStringToObject(json, "ip", espm_ip());
    uint8_t mac[6];
    char mac_s[18];
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    snprintf(mac_s, sizeof(mac_s), "%02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    cJSON_AddStringToObject(json, "mac", mac_s);
    return espm_send_json(req, json);
}

struct WifiRoutes {
    WifiRoutes()
    {
        espm_route(HTTP_GET, "/api/v1/wifi", status, ESPM_ADMIN);
    }
};
static WifiRoutes s_routes;
#endif
