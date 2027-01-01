// HTTP server, REST router, token auth. See espm.h.
#include "espm.h"

#if ESPM_HTTP
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <vector>
#include <esp_log.h>
#include <esp_random.h>
#include <esp_timer.h>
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
    int user;         // -1: the device's API token
    Session *session; // null: with an API token, the device's or an account's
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
// session table of fixed layout; written on login and logout only). Last use is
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

void espm_random_token(char (&out)[33])
{
    for (int i = 0; i < 32; i += 8) snprintf(out + i, 9, "%08lx", (unsigned long)esp_random());
}

#if ESPM_USERS
// Login links: one per account at most, in memory only (a restart ends them).
struct Link {
    char token[33];
    int64_t until; // esp_timer, µs
};
static std::map<int, Link> s_links; // by account

const char *espm_link_create(int user, int seconds)
{
    Link &l = s_links[user];
    espm_random_token(l.token);
    l.until = esp_timer_get_time() + seconds * 1000000LL;
    return l.token;
}
#endif

/** End the account's sessions, except `keep`, and drop its login link. */
static void clear_sessions(int user, const Session *keep)
{
#if ESPM_USERS
    s_links.erase(user);
#endif
    load_sessions();
    bool changed = false;
    for (auto &s : s_sessions)
        if (s.token[0] && s.user == user && &s != keep) {
            s = {};
            changed = true;
        }
    if (changed) save_sessions();
}

void espm_session_clear(int user) { clear_sessions(user, nullptr); }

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
        return {true, (espm_caps_t)caps, s.user, &s};
    }
#if ESPM_USERS
    if (const int user = espm_tokens_user(token); user >= 0)
        if (const int caps = caps_of(user); caps >= 0) return {true, (espm_caps_t)caps, user};
#endif
    return {};
}

bool espm_caller_can(espm_caps_t caps)
{
    return s_caller.known && (s_caller.caps & caps) == caps;
}

int espm_caller_user() { return s_caller.known ? s_caller.user : -1; }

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
    if (route->access != ESPM_PUBLIC) {
        if (!s_caller.known) return espm_send_error(req, 401, "unauthorized");
        if ((route->access & ESPM_LOGIN) && s_caller.user >= 0 && !s_caller.session)
            return espm_send_error(req, 403, "log in to the web interface for this, an API token can't do it");
        if (!espm_caller_can((espm_caps_t)(route->access & ~ESPM_LOGIN)))
            return espm_send_error(req, 403, "not allowed for this account");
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

struct File {
    const char *uri, *type, *encoding;
    const uint8_t *start, *end;
};

static esp_err_t file_handler(httpd_req_t *req)
{
    auto *file = static_cast<File *>(req->user_ctx);
    httpd_resp_set_type(req, file->type);
    if (file->encoding) httpd_resp_set_hdr(req, "Content-Encoding", file->encoding);
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    return httpd_resp_send(req, (const char *)file->start, file->end - file->start);
}

static std::vector<File> s_files;

void espm_http_file(const char *uri, const char *type, const char *encoding, const uint8_t *start, const uint8_t *end)
{
    s_files.push_back({uri, type, encoding, start, end});
}

#if ESPM_UI
extern const uint8_t ui_start[] asm("_binary_ui_html_gz_start");
extern const uint8_t ui_end[] asm("_binary_ui_html_gz_end");
extern const uint8_t icon_start[] asm("_binary_ui_icon_png_start");
extern const uint8_t icon_end[] asm("_binary_ui_icon_png_end");

/**
 * GET /manifest.webmanifest: lets browsers install the web interface as an app. Made here, as the
 * name is the device's (one firmware, many devices).
 */
static esp_err_t manifest(httpd_req_t *req)
{
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "name", ESPM_DEVICE_NAME);
    cJSON_AddStringToObject(json, "id", "/");
    cJSON_AddStringToObject(json, "start_url", "/");
    cJSON_AddStringToObject(json, "display", "standalone");
    cJSON *icons = cJSON_AddArrayToObject(json, "icons");
    // The same picture as it is and for systems that cut it to their own shape.
    for (const char *purpose : {"any", "maskable"}) {
        cJSON *icon = cJSON_CreateObject();
        cJSON_AddStringToObject(icon, "src", "/icon.png");
        cJSON_AddStringToObject(icon, "sizes", "512x512");
        cJSON_AddStringToObject(icon, "type", "image/png");
        cJSON_AddStringToObject(icon, "purpose", purpose);
        cJSON_AddItemToArray(icons, icon);
    }
    return espm_send_json(req, json);
}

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
}

/**
 * A new session token of account `user` (0: the built-in admin). Up to MAX_SESSIONS at a time, the
 * one unused for longest goes first.
 */
static const char *create_session(int user)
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
    espm_random_token(s.token);
    s.user = user;
    save_sessions();
    return s.token;
}

/** Answers a login: a new session of the account. */
static esp_err_t send_session(httpd_req_t *req, int user)
{
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "token", create_session(user));
    add_identity(json, user);
    return espm_send_json(req, json);
}

/**
 * POST /api/v1/auth/login {"password"} → {"token", "user", "admin", "caps"}: a session of the
 * built-in admin, whose password is set in the app. Accounts log in with a link.
 */
static esp_err_t login(httpd_req_t *req)
{
    cJSON *body = espm_read_json(req, 256);
    if (!body) return ESP_FAIL;
    const char *pw = cJSON_GetStringValue(cJSON_GetObjectItem(body, "password"));
    // No configuration, no password: the built-in admin can't log in.
    const bool ok = pw && espm_password_check(ESPM_UI_PW_HASH, pw);
    cJSON_Delete(body);
    if (!ok) {
        vTaskDelay(pdMS_TO_TICKS(1000)); // slow down guessing
        return espm_send_error(req, 401, "wrong password");
    }
    return send_session(req, 0);
}

#if ESPM_USERS
/** The account of a login link, which is used up by this; -1: there is no such link (anymore). */
static int link_redeem(const char *token)
{
    for (auto it = s_links.begin(); it != s_links.end(); ++it) {
        if (!secret_eq(token, it->second.token)) continue;
        const int user = esp_timer_get_time() < it->second.until ? it->first : -1;
        s_links.erase(it);
        return user;
    }
    return -1;
}

/**
 * POST /api/v1/auth/link {"token"} → as /auth/login: a session of the account the login link is
 * for (espm_link_create). 410, not 401: a session the browser has already stays good.
 */
static esp_err_t link_login(httpd_req_t *req)
{
    cJSON *body = espm_read_json(req, 256);
    if (!body) return ESP_FAIL;
    const char *token = cJSON_GetStringValue(cJSON_GetObjectItem(body, "token"));
    const int user = token ? link_redeem(token) : -1;
    cJSON_Delete(body);
    if (user < 0 || caps_of(user) < 0)
        return espm_send_error(req, 410, "this login link was used already or is too old");
    return send_session(req, user);
}
#endif

/** Who is logged in. With the API token: the built-in admin. */
static esp_err_t me(httpd_req_t *req)
{
    cJSON *json = cJSON_CreateObject();
    cJSON_AddBoolToObject(json, "ok", true);
    add_identity(json, s_caller.user < 0 ? 0 : s_caller.user);
    return espm_send_json(req, json);
}

/** POST /api/v1/auth/logout {"others"?}: ends this session, or (`others`) all others of the account. */
static esp_err_t logout(httpd_req_t *req)
{
    cJSON *body = espm_read_json(req, 64);
    if (!body) return ESP_FAIL;
    const bool others = cJSON_IsTrue(cJSON_GetObjectItem(body, "others"));
    cJSON_Delete(body);
    if (!s_caller.session) return espm_send_ok(req); // API tokens aren't sessions
    if (others) clear_sessions(s_caller.user, s_caller.session);
    else {
        *s_caller.session = {};
        save_sessions();
    }
    return espm_send_ok(req);
}
#endif

void espm_http_start()
{
#if ESPM_UI
    espm_http_file("/", "text/html; charset=utf-8", "gzip", ui_start, ui_end);
    espm_http_file("/icon.png", "image/png", nullptr, icon_start, icon_end);
    espm_route(HTTP_GET, "/manifest.webmanifest", manifest, ESPM_PUBLIC);
    espm_route(HTTP_POST, "/api/v1/auth/login", login, ESPM_PUBLIC);
#if ESPM_USERS
    espm_route(HTTP_POST, "/api/v1/auth/link", link_login, ESPM_PUBLIC);
#endif
    espm_route(HTTP_GET, "/api/v1/auth/me", me, ESPM_ACCOUNT);
    espm_route(HTTP_POST, "/api/v1/auth/logout", logout, ESPM_ACCOUNT);
#endif
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.max_uri_handlers = s_routes->size() + s_files.size() + 2;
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
    for (auto &file : s_files) {
        httpd_uri_t uri = {};
        uri.uri = file.uri;
        uri.method = HTTP_GET;
        uri.handler = file_handler;
        uri.user_ctx = &file;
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
