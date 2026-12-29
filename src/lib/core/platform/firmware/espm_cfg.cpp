// Device configuration partition. See espm_cfg.h.
#include "espm_cfg.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <esp_log.h>
#include <esp_partition.h>
#include <nvs.h>
#include <nvs_flash.h>

static const char *TAG = "espm_cfg";
static const char *PARTITION = "espm_cfg";

struct Value {
    std::string ns, key, text;
    int64_t number;
    bool is_text;
};

static std::vector<Value> *s_values;

static const esp_partition_t *partition()
{
    return esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, PARTITION);
}

static void load(nvs_entry_info_t &info)
{
    nvs_handle_t h;
    if (nvs_open_from_partition(PARTITION, info.namespace_name, NVS_READONLY, &h) != ESP_OK) return;
    Value v{info.namespace_name, info.key, "", 0, false};
    switch (info.type) {
    case NVS_TYPE_STR: {
        size_t len = 0;
        if (nvs_get_str(h, info.key, nullptr, &len) == ESP_OK && len > 0) {
            std::vector<char> buf(len);
            if (nvs_get_str(h, info.key, buf.data(), &len) == ESP_OK) v.text = buf.data();
        }
        v.is_text = true;
        break;
    }
    case NVS_TYPE_U8: {
        uint8_t x = 0;
        nvs_get_u8(h, info.key, &x);
        v.number = x;
        break;
    }
    case NVS_TYPE_I32: {
        int32_t x = 0;
        nvs_get_i32(h, info.key, &x);
        v.number = x;
        break;
    }
    default:
        nvs_close(h);
        return;
    }
    nvs_close(h);
    s_values->push_back(std::move(v));
}

void espm_cfg_init(void)
{
    if (s_values) return;
    s_values = new std::vector<Value>();
    esp_err_t err = nvs_flash_init_partition(PARTITION);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "No device configuration (%s)", esp_err_to_name(err));
        return;
    }
    nvs_iterator_t it = nullptr;
    for (err = nvs_entry_find(PARTITION, nullptr, NVS_TYPE_ANY, &it); err == ESP_OK; err = nvs_entry_next(&it)) {
        nvs_entry_info_t info;
        if (nvs_entry_info(it, &info) == ESP_OK) load(info);
    }
    nvs_release_iterator(it);
    if (s_values->empty())
        ESP_LOGW(TAG, "The device configuration is empty – flash the device from the app");
    else
        ESP_LOGI(TAG, "Device configuration: %u values", (unsigned)s_values->size());
}

bool espm_cfg_loaded(void)
{
    espm_cfg_init();
    return !s_values->empty();
}

static const Value *find(const char *ns, const char *key)
{
    espm_cfg_init();
    for (const auto &v : *s_values)
        if (v.ns == ns && v.key == key) return &v;
    return nullptr;
}

const char *espm_cfg_str(const char *ns, const char *key, const char *fallback)
{
    const Value *v = find(ns, key);
    return v && v->is_text ? v->text.c_str() : fallback;
}

int espm_cfg_int(const char *ns, const char *key, int fallback)
{
    const Value *v = find(ns, key);
    if (!v) return fallback;
    return v->is_text ? atoi(v->text.c_str()) : (int)v->number;
}

double espm_cfg_num(const char *ns, const char *key, double fallback)
{
    const Value *v = find(ns, key);
    if (!v) return fallback;
    return v->is_text ? strtod(v->text.c_str(), nullptr) : (double)v->number;
}

bool espm_cfg_bool(const char *ns, const char *key, bool fallback)
{
    const Value *v = find(ns, key);
    if (!v) return fallback;
    return v->is_text ? (v->text == "1" || v->text == "true") : v->number != 0;
}

const char *espm_hostname(void)
{
    static char host[33];
    if (host[0]) return host;
    const char *set = espm_cfg_str("espm", "host", "");
    const char *name = set[0] ? set : espm_cfg_str("espm", "name", "espmatter");
    size_t n = 0;
    bool dash = false;
    for (const char *p = name; *p && n < sizeof(host) - 1; p++) {
        if (isalnum((unsigned char)*p)) {
            if (dash && n) host[n++] = '-';
            if (n < sizeof(host) - 1) host[n++] = (char)tolower((unsigned char)*p);
            dash = false;
        } else dash = true;
    }
    host[n] = 0;
    if (!n) strlcpy(host, "espmatter", sizeof(host));
    return host;
}

// ---------------------------------------------------------------------------------------------
// GET/PUT/POST /api/v1/config: the app (API token) reads and writes all of it; admins of the web
// interface read and change the device settings only – identity, token, password and pairing stay
// the app's, secrets are never sent to them.
// ---------------------------------------------------------------------------------------------
#include "espm.h"

bool espm_nvs_fits(nvs_handle_t h, const char *key, size_t bytes)
{
    nvs_type_t type;
    size_t old = 0;
    if (nvs_find_key(h, key, &type) == ESP_OK) {
        if (type == NVS_TYPE_BLOB) nvs_get_blob(h, key, nullptr, &old);
        else if (type == NVS_TYPE_STR) nvs_get_str(h, key, nullptr, &old);
    }
    if (bytes <= old) return true;
    nvs_stats_t stats;
    if (nvs_get_stats(NVS_DEFAULT_PART_NAME, &stats) != ESP_OK) return true; // NVS itself will tell
    // Entries of 32 bytes: the data, a header per page it spans, a blob's index. The new value is
    // written before the old one goes: it takes all of its size until then.
    const size_t needed = (bytes + 31) / 32 + 2 + bytes / 4000;
    return stats.available_entries >= needed + ESPM_NVS_RESERVE / 32;
}

esp_err_t espm_nvs_save(const char *ns, const char *key, const void *data, size_t len)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(ns, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    if (len) err = espm_nvs_fits(h, key, len) ? nvs_set_blob(h, key, data, len) : ESP_ERR_NVS_NOT_ENOUGH_SPACE;
    else if ((err = nvs_erase_key(h, key)) == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

#if ESPM_HTTP
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

/** The caller uses the API token (the app), not a web interface session. */
static bool app_caller() { return espm_caller_user() == -1; }

/** `ns/key` is in a `;ns/key;…` list (generated from device-settings.ts). */
static bool listed(const char *list, const char *ns, const char *key)
{
    char id[64];
    int n = snprintf(id, sizeof id, ";%s/%s;", ns, key);
    return n > 0 && n < (int)sizeof id && strstr(list, id);
}

/** What web interface admins may read and change. */
static bool editable(const char *ns, const char *key) { return listed(ESPM_CFG_EDITABLE, ns, key); }

static bool secret(const char *ns, const char *key) { return listed(ESPM_CFG_SECRETS, ns, key); }

/**
 * `{"values": [{"ns", "key", "value", "set"?}]}`: what the device runs (loaded at boot). For web
 * interface sessions only the editable values, secrets empty with `set` telling whether there is one.
 */
static esp_err_t get_config(httpd_req_t *req)
{
    espm_cfg_init();
    bool app = app_caller();
    cJSON *json = cJSON_CreateObject();
    cJSON *list = cJSON_AddArrayToObject(json, "values");
    for (const auto &v : *s_values) {
        if (!app && !editable(v.ns.c_str(), v.key.c_str())) continue;
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "ns", v.ns.c_str());
        cJSON_AddStringToObject(item, "key", v.key.c_str());
        if (!app && secret(v.ns.c_str(), v.key.c_str())) {
            cJSON_AddStringToObject(item, "value", "");
            cJSON_AddBoolToObject(item, "set", !v.text.empty());
        } else if (v.is_text) cJSON_AddStringToObject(item, "value", v.text.c_str());
        else cJSON_AddNumberToObject(item, "value", (double)v.number);
        cJSON_AddItemToArray(list, item);
    }
    return espm_send_json(req, json);
}

/** One NVS handle per run of a namespace, committed when the namespace changes. */
struct Writer {
    std::string ns;
    nvs_handle_t h = 0;
    bool open = false;

    esp_err_t close()
    {
        if (!open) return ESP_OK;
        esp_err_t err = nvs_commit(h);
        nvs_close(h);
        open = false;
        return err;
    }

    esp_err_t handle(const char *name)
    {
        if (open && ns == name) return ESP_OK;
        esp_err_t err = close();
        if (err == ESP_OK) err = nvs_open_from_partition(PARTITION, name, NVS_READWRITE, &h);
        if (err == ESP_OK) open = true, ns = name;
        return err;
    }
};

static esp_err_t set_value(Writer &w, cJSON *item)
{
    cJSON *ns = cJSON_GetObjectItem(item, "ns");
    cJSON *key = cJSON_GetObjectItem(item, "key");
    cJSON *type = cJSON_GetObjectItem(item, "type");
    cJSON *value = cJSON_GetObjectItem(item, "value");
    if (!cJSON_IsString(ns) || !cJSON_IsString(key) || !cJSON_IsString(type) || !value)
        return ESP_ERR_INVALID_ARG;
    esp_err_t err = w.handle(ns->valuestring);
    if (err != ESP_OK) return err;
    nvs_handle_t h = w.h;
    const char *t = type->valuestring;
    if (!strcmp(t, "bool")) err = nvs_set_u8(h, key->valuestring, cJSON_IsTrue(value) ? 1 : 0);
    else if (!strcmp(t, "int")) err = nvs_set_i32(h, key->valuestring, (int32_t)cJSON_GetNumberValue(value));
    else if (cJSON_IsString(value)) err = nvs_set_str(h, key->valuestring, value->valuestring);
    else if (cJSON_IsNumber(value)) {
        // Numbers are stored as text, as the app writes them.
        char text[32];
        snprintf(text, sizeof(text), "%.10g", value->valuedouble);
        err = nvs_set_str(h, key->valuestring, text);
    } else err = ESP_ERR_INVALID_ARG;
    return err;
}

static void restart_task(void *)
{
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
}

/**
 * Write `{"values": [{"ns", "key", "type", "value"}]}` (types as in cfg.ts) – after erasing
 * everything when `replace` – then restart: values are read at boot.
 */
static esp_err_t write_config(httpd_req_t *req, bool replace)
{
    cJSON *body = espm_read_json(req, 12 * 1024);
    if (!body) return ESP_FAIL;
    cJSON *list = cJSON_GetObjectItem(body, "values");
    bool ok = cJSON_IsArray(list) && cJSON_GetArraySize(list);
    cJSON *item;
    if (ok && !app_caller()) {
        cJSON_ArrayForEach(item, list)
        {
            cJSON *ns = cJSON_GetObjectItem(item, "ns"), *key = cJSON_GetObjectItem(item, "key");
            if (!cJSON_IsString(ns) || !cJSON_IsString(key) || !editable(ns->valuestring, key->valuestring)) {
                ok = false;
                break;
            }
        }
    }
    if (!ok) {
        cJSON_Delete(body);
        return espm_send_error(req, 400, "values required (only editable ones)");
    }
    esp_err_t err = ESP_OK;
    if (replace) {
        const esp_partition_t *p = partition();
        err = p ? ESP_OK : ESP_ERR_NOT_FOUND;
        if (err == ESP_OK) {
            nvs_flash_deinit_partition(PARTITION);
            err = esp_partition_erase_range(p, 0, p->size);
        }
        if (err == ESP_OK) err = nvs_flash_init_partition(PARTITION);
    }
    Writer w;
    cJSON_ArrayForEach(item, list)
    {
        if (err != ESP_OK) break;
        err = set_value(w, item);
    }
    esp_err_t closed = w.close();
    if (err == ESP_OK) err = closed;
    cJSON_Delete(body);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Writing the configuration failed: %s", esp_err_to_name(err));
        return espm_send_error(req, 500, esp_err_to_name(err));
    }
    ESP_LOGI(TAG, "Device configuration written – restarting");
    espm_send_ok(req);
    xTaskCreate(restart_task, "restart", 2048, nullptr, 5, nullptr);
    return ESP_OK;
}

/** Replace the whole configuration: the app only. */
static esp_err_t put_config(httpd_req_t *req)
{
    if (!app_caller()) return espm_send_error(req, 403, "only the app replaces the configuration");
    return write_config(req, true);
}

/** Change the given values. */
static esp_err_t post_config(httpd_req_t *req) { return write_config(req, false); }

struct CfgRoutes {
    CfgRoutes()
    {
        espm_route(HTTP_GET, "/api/v1/config", get_config);
        espm_route(HTTP_PUT, "/api/v1/config", put_config);
        // Not with an account's API token: the device sends its own token to the app URL set here.
        espm_route(HTTP_POST, "/api/v1/config", post_config, ESPM_ADMIN | ESPM_LOGIN);
    }
};
static CfgRoutes s_routes;
#endif
