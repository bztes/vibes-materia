// HTTP server, REST router, token auth. See espm.h.
#include "espm.h"

#if ESPM_HTTP
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include <esp_log.h>
#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <mbedtls/md.h>
#include <mbedtls/pkcs5.h>
#include <nvs.h>

static const char *TAG = "espm_http";

struct Route {
    httpd_method_t method;
    const char *uri;
    espm_handler_t handler;
    espm_access_t access;
    void *ctx;
};

static std::vector<Route> *s_routes;
static httpd_handle_t s_server;

struct Session {
    char token[33];
    int user;
};
static constexpr int MAX_SESSIONS = 32;
static Session s_sessions[MAX_SESSIONS];
/** When each session was last used (a counter): a new login replaces the least recently used. */
static uint32_t s_used[MAX_SESSIONS];
static uint32_t s_clock;

/** The caller of the request being handled (the server runs one request at a time, in its task). */
struct Caller {
    bool known;
    espm_caps_t caps;
    int user; // -1: the API token
};
static Caller s_caller;

/** Same time whatever the input (no timing hints about secrets). */
static bool secret_eq(const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    unsigned char diff = la != lb;
    for (size_t i = 0; i < la; i++) diff |= (unsigned char)a[i] ^ (unsigned char)b[i % (lb ? lb : 1)];
    return diff == 0;
}

static bool parse_hex(const char *in, uint8_t *out, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        unsigned v;
        if (!isxdigit((unsigned char)in[2 * i]) || !isxdigit((unsigned char)in[2 * i + 1]) ||
            sscanf(in + 2 * i, "%2x", &v) != 1)
            return false;
        out[i] = (uint8_t)v;
    }
    return true;
}

bool espm_password_check(const char *stored, const char *password)
{
    static const char PREFIX[] = "pbkdf2-sha256$";
    if (!stored || !password || strncmp(stored, PREFIX, sizeof(PREFIX) - 1)) return false;
    char *end;
    long iterations = strtol(stored + sizeof(PREFIX) - 1, &end, 10);
    uint8_t salt[16], expected[32], hash[32];
    // Bounded: a login must not keep the server busy for long.
    if (iterations < 1 || iterations > 100000 || *end != '$' || strlen(end + 1) != 32 + 1 + 64 ||
        !parse_hex(end + 1, salt, 16) || end[33] != '$' || !parse_hex(end + 34, expected, 32))
        return false;
    if (mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256, (const unsigned char *)password, strlen(password), salt,
                                      sizeof(salt), (unsigned)iterations, sizeof(hash), hash))
        return false;
    uint8_t diff = 0;
    for (size_t i = 0; i < sizeof(hash); i++) diff |= hash[i] ^ expected[i];
    return !diff;
}

// Sessions are kept in the default NVS partition too, so a reboot doesn't log everybody out (a
// session table of fixed layout; written on login, logout and password changes only). Last use is
// tracked in memory and saved along with them. An older, shorter table is taken as it is.
static const char *SESSION_NS = "espm_http";
static bool s_sessions_loaded;

static void load_sessions()
{
    if (s_sessions_loaded) return;
    s_sessions_loaded = true;
    nvs_handle_t h;
    if (nvs_open(SESSION_NS, NVS_READONLY, &h) != ESP_OK) return;
    // A buffer bigger than the stored blob is fine: the read sets len to what was stored.
    size_t len = sizeof(s_sessions);
    if (nvs_get_blob(h, "sessions", s_sessions, &len) == ESP_OK) {
        if (len % sizeof(Session)) memset(s_sessions, 0, sizeof(s_sessions));
        for (auto &s : s_sessions) s.token[sizeof(s.token) - 1] = 0;
        len = sizeof(s_used);
        if (nvs_get_blob(h, "used", s_used, &len) == ESP_OK && len % sizeof(uint32_t))
            memset(s_used, 0, sizeof(s_used));
        for (uint32_t u : s_used)
            if (u > s_clock) s_clock = u;
    }
    nvs_close(h);
}

static void save_sessions()
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(SESSION_NS, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = nvs_set_blob(h, "sessions", s_sessions, sizeof(s_sessions));
        if (err == ESP_OK) err = nvs_set_blob(h, "used", s_used, sizeof(s_used));
        if (err == ESP_OK) err = nvs_commit(h);
        nvs_close(h);
    }
    if (err != ESP_OK) ESP_LOGW(TAG, "Saving sessions failed: %s", esp_err_to_name(err));
}

const char *espm_session_create(int user)
{
    load_sessions();
    // A free slot, else the session unused for longest (not one somebody is still using).
    int slot = 0;
    for (int i = 0; i < MAX_SESSIONS; i++) {
        if (!s_sessions[i].token[0]) {
            slot = i;
            break;
        }
        if (s_used[i] < s_used[slot]) slot = i;
    }
    Session &s = s_sessions[slot];
    s_used[slot] = ++s_clock;
    for (int i = 0; i < 32; i += 8) snprintf(s.token + i, 9, "%08lx", (unsigned long)esp_random());
    s.user = user;
    save_sessions();
    return s.token;
}

void espm_session_clear(int user)
{
    load_sessions();
    bool changed = false;
    for (auto &s : s_sessions)
        if (s.token[0] && (user < 0 || s.user == user)) {
            s = {};
            changed = true;
        }
    if (changed) save_sessions();
}

const espm_cap_info_t ESPM_CAPS[ESPM_CAP_COUNT] = ESPM_CAP_TABLE;

espm_caps_t espm_cap_named(const char *name)
{
    for (int i = 0; i < ESPM_CAP_COUNT; i++)
        if (!strcmp(name, ESPM_CAPS[i].name)) return 1u << i;
    return 0;
}

cJSON *espm_caps_json(espm_caps_t caps)
{
    cJSON *arr = cJSON_CreateArray();
    for (int i = 0; i < ESPM_CAP_COUNT; i++)
        if (caps & (1u << i)) cJSON_AddItemToArray(arr, cJSON_CreateString(ESPM_CAPS[i].name));
    return arr;
}

bool espm_caps_parse(const cJSON *json, espm_caps_t &caps)
{
    if (!cJSON_IsArray(json)) return false;
    espm_caps_t out = 0;
    const cJSON *item;
    cJSON_ArrayForEach(item, json)
    {
        espm_caps_t cap = cJSON_IsString(item) ? espm_cap_named(item->valuestring) : 0;
        if (!cap) return false;
        out |= cap;
    }
    caps = out;
    return true;
}

/** The account's capabilities, -1: gone. */
static int caps_of(int user)
{
    if (user == 0) return ESPM_CAP_ALL;
#if ESPM_USERS
    return espm_users_caps(user);
#else
    return -1;
#endif
}

static Caller identify(httpd_req_t *req)
{
    char header[96] = {};
    if (httpd_req_get_hdr_value_str(req, "Authorization", header, sizeof(header)) != ESP_OK ||
        strncmp(header, "Bearer ", 7) != 0 || !header[7])
        return {};
    const char *token = header + 7;
    if (ESPM_API_TOKEN[0] && secret_eq(token, ESPM_API_TOKEN)) return {true, ESPM_CAP_ALL, -1};
    load_sessions();
    for (auto &s : s_sessions) {
        if (!s.token[0] || !secret_eq(token, s.token)) continue;
        s_used[&s - s_sessions] = ++s_clock;
        int caps = caps_of(s.user);
        if (caps < 0) return {};
        return {true, (espm_caps_t)caps, s.user};
    }
    return {};
}

bool espm_caller_can(espm_caps_t caps)
{
    return s_caller.known && (s_caller.caps & caps) == caps;
}

int espm_caller_user() { return s_caller.known ? s_caller.user : -1; }

/** The caller has a generated password to change: then only these routes. */
static bool must_change_password()
{
#if ESPM_USERS
    return s_caller.known && s_caller.user > 0 && espm_users_must_change(s_caller.user);
#else
    return false;
#endif
}
static const char *const WHILE_CHANGING[] = {"/api/v1/auth/me", "/api/v1/auth/logout", "/api/v1/auth/password"};

espm_perm_t espm_permission(const char *resource)
{
    if (!s_caller.known) return ESPM_PERM_NONE;
    if (espm_caller_can(espm_resource_cap(resource))) return ESPM_PERM_FULL;
#if ESPM_USERS
    return espm_users_access(s_caller.user, resource);
#else
    return ESPM_PERM_NONE;
#endif
}

bool espm_permission_any(const char *resource)
{
    if (!s_caller.known) return false;
    if (espm_caller_can(espm_resource_cap(resource))) return true;
#if ESPM_USERS
    return espm_users_access_any(s_caller.user, resource);
#else
    return false;
#endif
}

espm_perm_t espm_access(int user, const char *resource)
{
    if (user <= 0) return ESPM_PERM_FULL;
#if ESPM_USERS
    return espm_users_access(user, resource);
#else
    return ESPM_PERM_NONE;
#endif
}

int espm_owner(const char *resource)
{
#if ESPM_USERS
    return espm_users_owner(resource);
#else
    return 0;
#endif
}

bool espm_account_exists(int user)
{
#if ESPM_USERS
    return user == 0 || espm_users_caps(user) >= 0;
#else
    return user == 0;
#endif
}

void espm_resource_created(const char *resource, int owner)
{
#if ESPM_USERS
    espm_users_created(resource, owner);
#endif
}

bool espm_resource_room(int owner)
{
#if ESPM_USERS
    return espm_users_room(owner);
#else
    return true;
#endif
}

void espm_resource_removed(const char *resource)
{
#if ESPM_USERS
    espm_users_removed(resource);
#endif
}

void espm_resource_json(cJSON *o, const char *resource)
{
    const int me = espm_caller_owner();
#if ESPM_USERS
    espm_users_resource_json(o, resource, me);
#else
    cJSON_AddStringToObject(o, "owner", "admin");
    cJSON_AddNumberToObject(o, "ownerId", 0);
    cJSON_AddBoolToObject(o, "mine", me == 0);
    cJSON_AddNumberToObject(o, "access", ESPM_PERM_FULL);
#endif
}

cJSON *espm_shares_json(const char *resource)
{
#if ESPM_USERS
    return espm_users_shares_json(resource);
#else
    return cJSON_CreateObject();
#endif
}

const char *espm_resource_apply(const char *resource, cJSON *body, int &status)
{
#if ESPM_USERS
    return espm_users_apply(resource, body, espm_caller_owner(), status);
#else
    if (!cJSON_GetObjectItem(body, "owner") && !cJSON_GetObjectItem(body, "share")) return nullptr;
    status = 400;
    return "this device has no accounts";
#endif
}

const char *espm_shares_apply(const char *resource, const char *parent, cJSON *share, int &status)
{
#if ESPM_USERS
    return espm_users_shares_apply(resource, parent, share, espm_caller_owner(), status);
#else
    status = 400;
    return "this device has no accounts";
#endif
}

static void cors(httpd_req_t *req)
{
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Headers", "Authorization, Content-Type");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
}

static esp_err_t dispatch(httpd_req_t *req)
{
    auto *route = static_cast<Route *>(req->user_ctx);
    cors(req);
    s_caller = identify(req);
    if (route->access != ESPM_PUBLIC && !s_caller.known) return espm_send_error(req, 401, "unauthorized");
    if (route->access != ESPM_PUBLIC && !espm_caller_can((espm_caps_t)route->access))
        return espm_send_error(req, 403, "not allowed for this account");
    if (route->access != ESPM_PUBLIC && must_change_password()) {
        bool allowed = false;
        for (auto *uri : WHILE_CHANGING) allowed |= !strcmp(route->uri, uri);
        if (!allowed) return espm_send_error(req, 403, "change your password first");
    }
    esp_err_t err = route->handler(req);
    s_caller = {};
    return err;
}

static esp_err_t options(httpd_req_t *req)
{
    cors(req);
    httpd_resp_set_status(req, "204 No Content");
    return httpd_resp_send(req, nullptr, 0);
}

void *espm_route_ctx(httpd_req_t *req) { return static_cast<Route *>(req->user_ctx)->ctx; }

void espm_http_init()
{
    if (!s_routes) s_routes = new std::vector<Route>();
}

void espm_route(httpd_method_t method, const char *uri, espm_handler_t handler, espm_access_t access, void *ctx)
{
    espm_http_init();
    s_routes->push_back({method, uri, handler, access, ctx});
}

struct Page {
    const uint8_t *start, *end;
};

static esp_err_t page_handler(httpd_req_t *req)
{
    auto *page = static_cast<Page *>(req->user_ctx);
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    return httpd_resp_send(req, (const char *)page->start, page->end - page->start);
}

static std::vector<std::pair<const char *, Page *>> s_pages;

void espm_http_page(const char *uri, const uint8_t *start, const uint8_t *end)
{
    s_pages.push_back({uri, new Page{start, end}});
}

#if ESPM_UI
extern const uint8_t ui_start[] asm("_binary_ui_html_gz_start");
extern const uint8_t ui_end[] asm("_binary_ui_html_gz_end");

static void add_identity(cJSON *json, int user)
{
#if ESPM_USERS
    cJSON_AddStringToObject(json, "user", user > 0 ? espm_users_name(user).c_str() : "admin");
#else
    cJSON_AddStringToObject(json, "user", "admin");
#endif
    cJSON_AddNumberToObject(json, "id", user);
    int caps = caps_of(user);
    cJSON_AddBoolToObject(json, "admin", caps == ESPM_CAP_ALL);
    cJSON_AddItemToObject(json, "caps", espm_caps_json(caps < 0 ? 0 : caps));
#if ESPM_USERS
    if (user > 0 && espm_users_must_change(user)) cJSON_AddBoolToObject(json, "mustChange", true);
#endif
}

/**
 * POST /api/v1/auth/login {"user", "password"} → {"token", "user", "admin", "caps", "mustChange"?}: a
 * session for the web interface. `user` "admin" (or none) is the built-in admin with the password
 * set in the app. `mustChange`: a generated password – the session may only change it.
 */
static esp_err_t login(httpd_req_t *req)
{
    cJSON *body = espm_read_json(req, 256);
    if (!body) return ESP_FAIL;
    cJSON *name = cJSON_GetObjectItem(body, "user");
    cJSON *pw = cJSON_GetObjectItem(body, "password");
    int user = -1;
    if (cJSON_IsString(pw)) {
        bool builtin = !cJSON_IsString(name) || !name->valuestring[0] || !strcmp(name->valuestring, "admin");
        // No configuration, no password: the built-in admin can't log in.
        if (builtin) user = espm_password_check(ESPM_UI_PW_HASH, pw->valuestring) ? 0 : -1;
#if ESPM_USERS
        else user = espm_users_login(name->valuestring, pw->valuestring);
#endif
    }
    cJSON_Delete(body);
    if (user < 0) {
        vTaskDelay(pdMS_TO_TICKS(1000)); // slow down guessing
        return espm_send_error(req, 401, "wrong user or password");
    }
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "token", espm_session_create(user));
    add_identity(json, user);
    return espm_send_json(req, json);
}

/** Who is logged in. With the API token: the built-in admin. */
static esp_err_t me(httpd_req_t *req)
{
    cJSON *json = cJSON_CreateObject();
    cJSON_AddBoolToObject(json, "ok", true);
    add_identity(json, s_caller.user < 0 ? 0 : s_caller.user);
    return espm_send_json(req, json);
}

static esp_err_t logout(httpd_req_t *req)
{
    char header[96] = {};
    bool changed = false;
    if (httpd_req_get_hdr_value_str(req, "Authorization", header, sizeof(header)) == ESP_OK)
        for (auto &s : s_sessions)
            if (s.token[0] && secret_eq(header + 7, s.token)) {
                s = {};
                changed = true;
            }
    if (changed) save_sessions();
    return espm_send_ok(req);
}
#endif

void espm_http_start()
{
#if ESPM_UI
    espm_http_page("/", ui_start, ui_end);
    espm_route(HTTP_POST, "/api/v1/auth/login", login, ESPM_PUBLIC);
    espm_route(HTTP_GET, "/api/v1/auth/me", me, ESPM_ACCOUNT);
    espm_route(HTTP_POST, "/api/v1/auth/logout", logout, ESPM_ACCOUNT);
#endif
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.max_uri_handlers = s_routes->size() + s_pages.size() + 2;
    config.uri_match_fn = httpd_uri_match_wildcard;
    config.stack_size = 8192;
    config.lru_purge_enable = true;
    if (httpd_start(&s_server, &config) != ESP_OK) {
        ESP_LOGE(TAG, "HTTP server failed to start");
        return;
    }
    for (auto &route : *s_routes) {
        httpd_uri_t uri = {};
        uri.uri = route.uri;
        uri.method = route.method;
        uri.handler = dispatch;
        uri.user_ctx = &route;
        httpd_register_uri_handler(s_server, &uri);
    }
    for (auto &[path, page] : s_pages) {
        httpd_uri_t uri = {};
        uri.uri = path;
        uri.method = HTTP_GET;
        uri.handler = page_handler;
        uri.user_ctx = page;
        httpd_register_uri_handler(s_server, &uri);
    }
    httpd_uri_t opt = {};
    opt.uri = "/*";
    opt.method = HTTP_OPTIONS;
    opt.handler = options;
    httpd_register_uri_handler(s_server, &opt);
    ESP_LOGI(TAG, "REST API on port 80 (%d routes)", (int)s_routes->size());
}

esp_err_t espm_send_json(httpd_req_t *req, cJSON *json, int status)
{
    char *text = cJSON_PrintUnformatted(json);
    cJSON_Delete(json);
    char line[32];
    snprintf(line, sizeof(line), "%d %s", status, status == 200 ? "OK" : "Error");
    httpd_resp_set_status(req, line);
    httpd_resp_set_type(req, "application/json");
    esp_err_t err = httpd_resp_send(req, text ? text : "{}", HTTPD_RESP_USE_STRLEN);
    cJSON_free(text);
    return err;
}

esp_err_t espm_send_error(httpd_req_t *req, int status, const char *message)
{
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "error", message);
    return espm_send_json(req, json, status);
}

esp_err_t espm_send_ok(httpd_req_t *req)
{
    cJSON *json = cJSON_CreateObject();
    cJSON_AddBoolToObject(json, "ok", true);
    return espm_send_json(req, json);
}

cJSON *espm_read_json(httpd_req_t *req, size_t max_len)
{
    if (req->content_len == 0) return cJSON_CreateObject();
    if (req->content_len > max_len) {
        espm_send_error(req, 413, "body too large");
        return nullptr;
    }
    char *buf = (char *)malloc(req->content_len + 1);
    size_t got = 0;
    while (got < req->content_len) {
        int n = httpd_req_recv(req, buf + got, req->content_len - got);
        if (n <= 0) {
            free(buf);
            espm_send_error(req, 400, "body incomplete");
            return nullptr;
        }
        got += n;
    }
    buf[got] = 0;
    cJSON *json = cJSON_Parse(buf);
    free(buf);
    if (!json) espm_send_error(req, 400, "invalid JSON");
    return json;
}
#endif
