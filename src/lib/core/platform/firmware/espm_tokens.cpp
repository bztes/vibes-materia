// API tokens of accounts (hubs), for scripts and other systems: each has a name and exactly the
// rights of its account, and works until it is deleted (or its account is) – apart from the sessions
// of the web interface (espm_http.cpp), which logging out ends. Only the hash is kept: the token is
// shown once. The device's own API token (ESPM_API_TOKEN, from the app) is another one.
// Kept in the default NVS partition as a table of fixed layout. Used by the HTTP server's task only.
#include "espm.h"

#if ESPM_HTTP && ESPM_USERS
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <esp_log.h>
#include <nvs.h>
#include <mbedtls/sha256.h>

static const char *TAG = "espm_tokens";
static const char *NS = "espm_tokens";
static const char *KEY = "tokens";

static constexpr int MAX_TOKENS = 32;
/** So that one account can't take them all. */
static constexpr int MAX_PER_ACCOUNT = 8;
static constexpr char PREFIX[] = "mat_";

/** As stored. */
struct Token {
    uint16_t id;
    uint16_t user; // 0: the built-in admin
    char name[32];
    uint8_t hash[32];
};
static_assert(sizeof(Token) == 68);

static std::vector<Token> s_tokens;
static bool s_loaded;

static void load()
{
    if (s_loaded) return;
    s_loaded = true;
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) return;
    size_t len = 0;
    if (nvs_get_blob(h, KEY, nullptr, &len) == ESP_OK && len && len % sizeof(Token) == 0) {
        s_tokens.resize(len / sizeof(Token));
        if (nvs_get_blob(h, KEY, s_tokens.data(), &len) != ESP_OK) s_tokens.clear();
        for (auto &t : s_tokens) t.name[sizeof(t.name) - 1] = 0;
    }
    nvs_close(h);
}

/** Change the table to `next`. Null: saved; else the problem and its HTTP status, and the table stays as it was. */
static const char *save(std::vector<Token> next, int &status)
{
    if (esp_err_t err = espm_nvs_save(NS, KEY, next.data(), next.size() * sizeof(Token)); err != ESP_OK) {
        ESP_LOGE(TAG, "Saving failed: %s", esp_err_to_name(err));
        return espm_save_problem(err, status);
    }
    s_tokens = std::move(next);
    return nullptr;
}

/** The tokens without those `gone` says yes to. */
template <typename F> static std::vector<Token> without(F gone)
{
    std::vector<Token> next;
    for (auto &t : s_tokens)
        if (!gone(t)) next.push_back(t);
    return next;
}

static void hash_of(const char *token, uint8_t (&out)[32])
{
    mbedtls_sha256((const unsigned char *)token, strlen(token), out, 0);
}

int espm_tokens_user(const char *token)
{
    if (strncmp(token, PREFIX, sizeof(PREFIX) - 1)) return -1;
    load();
    uint8_t hash[32];
    hash_of(token, hash);
    for (auto &t : s_tokens)
        if (!memcmp(hash, t.hash, sizeof(hash))) return t.user;
    return -1;
}

void espm_tokens_forget(int user)
{
    load();
    std::vector<Token> next = without([&](const Token &t) { return t.user == user; });
    // Not saved: the tokens don't work anyway, as their account is gone and ids aren't reused.
    int status;
    if (next.size() != s_tokens.size()) save(std::move(next), status);
}

static cJSON *token_json(const Token &t)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "id", t.id);
    cJSON_AddStringToObject(o, "name", t.name);
    cJSON_AddNumberToObject(o, "account", t.user);
    return o;
}

/** GET /api/v1/auth/tokens → {"tokens": [{"id", "name", "account"}]}: the own ones; admins: all. */
static esp_err_t list(httpd_req_t *req)
{
    load();
    const bool all = espm_caller_can(ESPM_ADMIN);
    cJSON *json = cJSON_CreateObject();
    cJSON *arr = cJSON_AddArrayToObject(json, "tokens");
    for (auto &t : s_tokens)
        if (all || t.user == espm_caller_owner()) cJSON_AddItemToArray(arr, token_json(t));
    return espm_send_json(req, json);
}

/**
 * POST /api/v1/auth/tokens {"name", "account"?} → {"id", "name", "account", "token"}: for the own
 * account or, as an admin, any. The only time the token is told.
 */
static esp_err_t create(httpd_req_t *req)
{
    load();
    cJSON *body = espm_read_json(req, 256);
    if (!body) return ESP_FAIL;
    cJSON *account = cJSON_GetObjectItem(body, "account");
    const char *name = cJSON_GetStringValue(cJSON_GetObjectItem(body, "name"));
    const int me = espm_caller_owner(), user = cJSON_IsNumber(account) ? account->valueint : me;
    const char *problem = nullptr;
    int status = 400;
    if (user != me && !espm_caller_can(ESPM_ADMIN)) {
        problem = "not allowed for this account";
        status = 403;
    } else if (user < 0 || !espm_account_exists(user)) {
        problem = "no such account";
        status = 404;
    } else if (!name || !espm_valid_name(name, sizeof(Token::name))) problem = "name: 1–31 characters";
    else if ((int)s_tokens.size() >= MAX_TOKENS ||
             std::count_if(s_tokens.begin(), s_tokens.end(), [&](const Token &t) { return t.user == user; }) >= MAX_PER_ACCOUNT) {
        problem = "too many API tokens: delete one that isn't used anymore";
        status = 409;
    }
    if (problem) {
        cJSON_Delete(body);
        return espm_send_error(req, status, problem);
    }
    Token t = {};
    for (auto &other : s_tokens) t.id = std::max(t.id, other.id);
    t.id++;
    t.user = (uint16_t)user;
    strlcpy(t.name, name, sizeof(t.name));
    cJSON_Delete(body);
    char secret[33], token[sizeof(PREFIX) + 32];
    espm_random_token(secret);
    snprintf(token, sizeof(token), "%s%s", PREFIX, secret);
    hash_of(token, t.hash);
    std::vector<Token> next = s_tokens;
    next.push_back(t);
    if (const char *err = save(std::move(next), status)) return espm_send_error(req, status, err);
    cJSON *json = token_json(t);
    cJSON_AddStringToObject(json, "token", token);
    return espm_send_json(req, json);
}

/** DELETE /api/v1/auth/tokens/<id>: an own one; admins: any. */
static esp_err_t drop(httpd_req_t *req)
{
    load();
    const int id = atoi(strrchr(req->uri, '/') + 1);
    const bool all = espm_caller_can(ESPM_ADMIN);
    const int me = espm_caller_owner();
    std::vector<Token> next = without([&](const Token &t) { return t.id == id && (all || t.user == me); });
    if (next.size() == s_tokens.size())
        return espm_send_error(req, 404, "no such API token");
    int status;
    if (const char *err = save(std::move(next), status)) return espm_send_error(req, status, err);
    return espm_send_ok(req);
}

struct TokenRoutes {
    TokenRoutes()
    {
        espm_route(HTTP_GET, "/api/v1/auth/tokens", list, ESPM_ACCOUNT);
        espm_route(HTTP_POST, "/api/v1/auth/tokens", create, ESPM_ACCOUNT | ESPM_LOGIN);
        espm_route(HTTP_DELETE, "/api/v1/auth/tokens/*", drop, ESPM_ACCOUNT | ESPM_LOGIN);
    }
};
static TokenRoutes s_routes;
#endif
