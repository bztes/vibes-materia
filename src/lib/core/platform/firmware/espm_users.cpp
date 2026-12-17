// Accounts of the web interface (hubs) and who may do what. Besides the built-in admin (password
// from the app, in espm_cfg), accounts are created on the device itself. Accounts and groups have
// capabilities (ESPM_CAP_…, by name); an account has its own and those of its groups. Every resource – a
// device `n<node>` (and its endpoints `n<node>.<ep>`), a scene `s<id>`, an automation `r<id>` – has an
// owner and is shared with accounts, groups or everyone at a level (espm_perm_t): its access list.
// Admins (every capability) manage accounts and groups. Capabilities are stored by name: names this
// build doesn't have (a feature switched off, a newer firmware) stay with an account or group, unused,
// and are saved again. Passwords: PBKDF2-SHA256.
// New accounts and password resets get a random password (shown once to the admin) that the user
// must change at the next login; until then the session may only do that (espm_http.cpp).
// Stored as JSON in the default NVS partition, which configuration updates from the app leave alone,
// never taking the space kept free there for Matter, Wi-Fi and Thread (ESPM_NVS_RESERVE). Access
// lists are split into a few blobs, so a change rewrites only a small one. A change that can't be
// saved is undone.
// Read from other tasks too (automations run with their owner's access): s_mutex guards it all. It
// never takes the Matter stack lock, so callers may hold that one.
#include "espm.h"

#if ESPM_HTTP && ESPM_USERS
#include <algorithm>
#include <mutex>
#include <optional>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <string>
#include <vector>
#include <esp_log.h>
#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs.h>
#include <mbedtls/md.h>
#include <mbedtls/pkcs5.h>

static const char *TAG = "espm_users";
static const char *NS = "espm_users";

/**
 * The stored format. 1: an admin flag and grants (read 1, write 2) per account, made capabilities
 * and shares on loading. 2: capabilities (names), groups, access lists. Newer ones are read as far as known.
 */
static constexpr int VERSION = 2;
static constexpr int MAX_ACCOUNTS = 16;
static constexpr int MAX_GROUPS = 8;
/** Ids are never reused (a deleted account still owns its things); principals go up to this. */
static constexpr int MAX_ID = 0xFFFF;
/** Access lists: one per device, endpoint with its own shares, scene and automation. */
static constexpr int MAX_RESOURCES = 200;
static constexpr int MAX_SHARES = 12;
/** Access lists are kept in this many blobs (`acl0`…), by a hash of the resource. */
static constexpr int ACL_BLOBS = 8;
static constexpr int ITERATIONS = 2000;
static constexpr int NAME_LEN = 24;
static constexpr int RES_LEN = 16;

struct Group {
    int id;
    char name[NAME_LEN];
    espm_caps_t caps;
    /** Names of capabilities this build doesn't have: kept, not used. */
    std::vector<std::string> other_caps;
};

struct Account {
    int id;
    char name[NAME_LEN];
    /** Its own (see Group::caps); its groups add theirs. */
    espm_caps_t caps;
    std::vector<std::string> other_caps;
    std::vector<uint16_t> groups;
    /** Has a generated password: must change it before doing anything else. */
    bool must_change;
    uint8_t salt[16];
    uint8_t hash[32];
};

/** Who a share is for: an account (`u`), a group (`g`) or everyone (`*`). */
struct Share {
    char kind;
    int id;
    espm_perm_t level;
};

/** A resource's access list. Children (`n17.2`) have no owner (-1): their parent's counts. */
struct Acl {
    char res[RES_LEN];
    int owner;
    std::vector<Share> shares;
};

static std::vector<Account> *s_accounts;
static std::vector<Group> s_groups;
static std::vector<Acl> s_acls;
static int s_next_id = 1, s_next_group = 1;
static std::recursive_mutex s_mutex;
using Guard = std::lock_guard<std::recursive_mutex>;

// ---------------------------------------------------------------------------------------------
// Storage
// ---------------------------------------------------------------------------------------------

static void hex(const uint8_t *in, size_t n, char *out)
{
    for (size_t i = 0; i < n; i++) sprintf(out + 2 * i, "%02x", in[i]);
}

static bool unhex(const char *in, uint8_t *out, size_t n)
{
    if (!in || strlen(in) != 2 * n) return false;
    for (size_t i = 0; i < n; i++) {
        unsigned v;
        if (sscanf(in + 2 * i, "%2x", &v) != 1) return false;
        out[i] = (uint8_t)v;
    }
    return true;
}

static bool valid_resource(const char *res)
{
    size_t n = strlen(res);
    if (!n || n >= RES_LEN) return false;
    for (const char *p = res; *p; p++)
        if (!isalnum((unsigned char)*p) && *p != '.' && *p != '_' && *p != '-') return false;
    return true;
}

static cJSON *read_blob(nvs_handle_t h, const char *key)
{
    size_t len = 0;
    std::string text;
    if (nvs_get_blob(h, key, nullptr, &len) != ESP_OK || !len) return nullptr;
    text.resize(len);
    nvs_get_blob(h, key, text.data(), &len);
    return cJSON_ParseWithLength(text.data(), text.size());
}

/** Save `json` (and free it); null: remove the key. NVS leaves a blob alone that is the same already. */
static esp_err_t write_blob(const char *key, cJSON *json)
{
    char *text = nullptr;
    if (json) {
        text = cJSON_PrintUnformatted(json);
        cJSON_Delete(json);
        if (!text) return ESP_ERR_NO_MEM;
    }
    nvs_handle_t h;
    esp_err_t err = nvs_open(NS, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        if (text) err = espm_nvs_fits(h, key, strlen(text)) ? nvs_set_blob(h, key, text, strlen(text))
                                                            : ESP_ERR_NVS_NOT_ENOUGH_SPACE;
        else if ((err = nvs_erase_key(h, key)) == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
        if (err == ESP_OK) err = nvs_commit(h);
        nvs_close(h);
    }
    cJSON_free(text);
    if (err != ESP_OK) ESP_LOGE(TAG, "Saving %s failed: %s", key, esp_err_to_name(err));
    return err;
}

static int number(cJSON *o, const char *key, int fallback)
{
    cJSON *v = cJSON_GetObjectItem(o, key);
    return cJSON_IsNumber(v) ? v->valueint : fallback;
}

/** Stored capabilities: names; those this build doesn't have go to `other`. */
static espm_caps_t caps_from(cJSON *o, std::vector<std::string> &other)
{
    espm_caps_t caps = 0;
    cJSON *item;
    cJSON_ArrayForEach(item, cJSON_GetObjectItem(o, "caps"))
    {
        if (!cJSON_IsString(item)) continue;
        if (espm_caps_t cap = espm_cap_named(item->valuestring)) caps |= cap;
        else other.push_back(item->valuestring);
    }
    return caps;
}

static void caps_to(cJSON *o, espm_caps_t caps, const std::vector<std::string> &other)
{
    cJSON *arr = espm_caps_json(caps);
    for (auto &name : other) cJSON_AddItemToArray(arr, cJSON_CreateString(name.c_str()));
    cJSON_AddItemToObject(o, "caps", arr);
}

/** `u3`, `g1`, `*` → a share's kind and id; false: not one. */
static bool parse_principal(const char *key, char &kind, int &id)
{
    if (!strcmp(key, "*")) {
        kind = '*';
        id = 0;
        return true;
    }
    if ((key[0] != 'u' && key[0] != 'g') || !isdigit((unsigned char)key[1])) return false;
    char *end;
    long v = strtol(key + 1, &end, 10);
    if (*end || v < 0 || v > MAX_ID) return false;
    kind = key[0];
    id = (int)v;
    return true;
}

static void principal_key(const Share &s, char *out, size_t n)
{
    if (s.kind == '*') strlcpy(out, "*", n);
    else snprintf(out, n, "%c%d", s.kind, s.id);
}

/** A share's bits: what can be shared, `r` with any other bit. */
static espm_perm_t share_level(int bits)
{
    bits &= ESPM_PERM_EDIT;
    return (espm_perm_t)(bits ? bits | ESPM_PERM_R : 0);
}

static Acl *find_acl(const char *res);

/** The access list of `res`, made (without owner) if there is none and there is room. */
static Acl *acl_for(const char *res)
{
    if (Acl *acl = find_acl(res)) return acl;
    if ((int)s_acls.size() >= MAX_RESOURCES) return nullptr;
    Acl fresh = {};
    strlcpy(fresh.res, res, sizeof(fresh.res));
    fresh.owner = -1;
    s_acls.push_back(std::move(fresh));
    return &s_acls.back();
}

static void load_acls(cJSON *json)
{
    cJSON *item;
    cJSON_ArrayForEach(item, json)
    {
        if (!cJSON_IsObject(item) || !valid_resource(item->string) || find_acl(item->string) ||
            (int)s_acls.size() >= MAX_RESOURCES)
            continue;
        Acl acl = {};
        strlcpy(acl.res, item->string, sizeof(acl.res));
        acl.owner = number(item, "o", -1);
        cJSON *share;
        cJSON_ArrayForEach(share, cJSON_GetObjectItem(item, "s"))
        {
            Share sh = {};
            if (!cJSON_IsNumber(share) || !parse_principal(share->string, sh.kind, sh.id) ||
                (int)acl.shares.size() >= MAX_SHARES)
                continue;
            sh.level = share_level(share->valueint);
            acl.shares.push_back(sh);
        }
        s_acls.push_back(std::move(acl));
    }
}

/** Format 1: grants of the account (`{"n17": 1}`, read 1 or write 2) → shares for it: view, run. */
static void load_grants(int user, cJSON *grants)
{
    cJSON *g;
    cJSON_ArrayForEach(g, grants)
    {
        if (!cJSON_IsNumber(g) || g->valueint <= 0 || !valid_resource(g->string)) continue;
        Acl *acl = acl_for(g->string);
        if (!acl || (int)acl->shares.size() >= MAX_SHARES) continue;
        acl->shares.push_back({'u', user, g->valueint >= 2 ? ESPM_PERM_RUN : ESPM_PERM_VIEW});
    }
}

/** Which access-list blobs to save: one (0…ACL_BLOBS-1), all or none. */
static constexpr int ALL_ACLS = -1, NO_ACLS = -2;

static esp_err_t save();
static esp_err_t save_acls(int blob = ALL_ACLS);

static void load()
{
    if (s_accounts) return;
    s_accounts = new std::vector<Account>();
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) return;
    cJSON *json = read_blob(h, "accounts");
    const int version = json ? number(json, "v", 1) : VERSION;
    if (version > VERSION) ESP_LOGW(TAG, "Accounts saved by newer firmware (format %d): reading what this one knows", version);
    // Format 2 before the access lists were split into blobs: one `acl`.
    cJSON *single = version >= 2 ? read_blob(h, "acl") : nullptr;
    if (single) load_acls(single);
    cJSON_Delete(single);
    for (int i = 0; i < ACL_BLOBS; i++) {
        char key[8];
        snprintf(key, sizeof(key), "acl%d", i);
        if (cJSON *acl = read_blob(h, key)) {
            load_acls(acl);
            cJSON_Delete(acl);
        }
    }
    nvs_close(h);
    if (!json) return;
    s_next_id = number(json, "next", 1);
    s_next_group = number(json, "nextGroup", 1);
    cJSON *item;
    cJSON_ArrayForEach(item, cJSON_GetObjectItem(json, "groups"))
    {
        Group g = {};
        const char *name = cJSON_GetStringValue(cJSON_GetObjectItem(item, "name"));
        g.id = number(item, "id", -1);
        if (g.id <= 0 || g.id > MAX_ID || !name || (int)s_groups.size() >= MAX_GROUPS) continue;
        strlcpy(g.name, name, sizeof(g.name));
        g.caps = caps_from(item, g.other_caps);
        s_groups.push_back(g);
        if (s_next_group <= g.id) s_next_group = g.id + 1;
    }
    cJSON_ArrayForEach(item, cJSON_GetObjectItem(json, "accounts"))
    {
        Account a = {};
        cJSON *id = cJSON_GetObjectItem(item, "id"), *name = cJSON_GetObjectItem(item, "name");
        if (!cJSON_IsNumber(id) || id->valueint <= 0 || id->valueint > MAX_ID || !cJSON_IsString(name)) continue;
        a.id = id->valueint;
        strlcpy(a.name, name->valuestring, sizeof(a.name));
        if (version >= 2) {
            a.caps = caps_from(item, a.other_caps);
            cJSON *g;
            cJSON_ArrayForEach(g, cJSON_GetObjectItem(item, "groups"))
            {
                if (cJSON_IsNumber(g) && g->valueint > 0 && g->valueint <= MAX_ID) a.groups.push_back((uint16_t)g->valueint);
            }
        } else {
            a.caps = cJSON_IsTrue(cJSON_GetObjectItem(item, "admin")) ? ESPM_CAP_ADMIN : 0;
            load_grants(a.id, cJSON_GetObjectItem(item, "grants"));
        }
        a.must_change = cJSON_IsTrue(cJSON_GetObjectItem(item, "change"));
        if (!unhex(cJSON_GetStringValue(cJSON_GetObjectItem(item, "salt")), a.salt, sizeof(a.salt)) ||
            !unhex(cJSON_GetStringValue(cJSON_GetObjectItem(item, "hash")), a.hash, sizeof(a.hash)))
            continue;
        s_accounts->push_back(std::move(a));
        if (s_next_id <= s_accounts->back().id) s_next_id = s_accounts->back().id + 1;
    }
    cJSON_Delete(json);
    ESP_LOGI(TAG, "%d accounts, %d groups, %d access lists", (int)s_accounts->size(), (int)s_groups.size(),
             (int)s_acls.size());
    if (version < VERSION || single) {
        // In the current format, so it never needs converting again.
        bool ok = save() == ESP_OK && save_acls() == ESP_OK;
        if (ok && single) write_blob("acl", nullptr);
        ESP_LOGI(TAG, "Converted to format %d%s", VERSION, ok ? "" : " (saving failed: again next time)");
    }
}

static esp_err_t save()
{
    cJSON *json = cJSON_CreateObject();
    cJSON_AddNumberToObject(json, "v", VERSION);
    cJSON_AddNumberToObject(json, "next", s_next_id);
    cJSON_AddNumberToObject(json, "nextGroup", s_next_group);
    cJSON *groups = cJSON_AddArrayToObject(json, "groups");
    for (auto &g : s_groups) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "id", g.id);
        cJSON_AddStringToObject(o, "name", g.name);
        caps_to(o, g.caps, g.other_caps);
        cJSON_AddItemToArray(groups, o);
    }
    cJSON *list = cJSON_AddArrayToObject(json, "accounts");
    for (auto &a : *s_accounts) {
        char salt[33], hash[65];
        hex(a.salt, sizeof(a.salt), salt);
        hex(a.hash, sizeof(a.hash), hash);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "id", a.id);
        cJSON_AddStringToObject(o, "name", a.name);
        caps_to(o, a.caps, a.other_caps);
        cJSON *ag = cJSON_AddArrayToObject(o, "groups");
        for (uint16_t g : a.groups) cJSON_AddItemToArray(ag, cJSON_CreateNumber(g));
        if (a.must_change) cJSON_AddBoolToObject(o, "change", true);
        cJSON_AddStringToObject(o, "salt", salt);
        cJSON_AddStringToObject(o, "hash", hash);
        cJSON_AddItemToArray(list, o);
    }
    return write_blob("accounts", json);
}

/** Which blob keeps the access list of `res`: by its root, so a device and its endpoints share one. */
static int blob_of(const char *res)
{
    uint32_t h = 2166136261u; // FNV-1a
    for (const char *p = res; *p && *p != '.'; p++) h = (h ^ (uint8_t)*p) * 16777619u;
    return (int)(h % ACL_BLOBS);
}

/** One blob, or every one; NVS writes only those that changed. */
static esp_err_t save_acls(int blob)
{
    esp_err_t result = ESP_OK;
    for (int i = 0; i < ACL_BLOBS; i++) {
        if (blob != ALL_ACLS && blob != i) continue;
        cJSON *json = cJSON_CreateObject();
        for (auto &acl : s_acls) {
            if (blob_of(acl.res) != i) continue;
            cJSON *o = cJSON_CreateObject();
            if (acl.owner >= 0) cJSON_AddNumberToObject(o, "o", acl.owner);
            cJSON *shares = cJSON_AddObjectToObject(o, "s");
            for (auto &sh : acl.shares) {
                char key[8];
                principal_key(sh, key, sizeof(key));
                cJSON_AddNumberToObject(shares, key, sh.level);
            }
            cJSON_AddItemToObject(json, acl.res, o);
        }
        char key[8];
        snprintf(key, sizeof(key), "acl%d", i);
        const bool empty = !cJSON_GetArraySize(json);
        esp_err_t err = write_blob(key, empty ? nullptr : json);
        if (empty) cJSON_Delete(json);
        if (err != ESP_OK && result == ESP_OK) result = err;
    }
    return result;
}

/** Everything as it was before a change, to undo it if it can't be saved. */
struct Snapshot {
    std::vector<Account> accounts = *s_accounts;
    std::vector<Group> groups = s_groups;
    std::vector<Acl> acls = s_acls;
    int next_id = s_next_id, next_group = s_next_group;

    void restore()
    {
        *s_accounts = std::move(accounts);
        s_groups = std::move(groups);
        s_acls = std::move(acls);
        s_next_id = next_id;
        s_next_group = next_group;
    }
};

/**
 * Save a change (of the accounts and groups, of access lists – `acls`: the blob, ALL_ACLS or
 * NO_ACLS – or both); if that fails, undo it (and save that, as far as it went). Null: saved, else
 * the problem and its HTTP status.
 */
static const char *keep(Snapshot &before, bool accounts, int acls, int &status)
{
    esp_err_t err = accounts ? save() : ESP_OK;
    if (err == ESP_OK && acls != NO_ACLS) err = save_acls(acls);
    if (err == ESP_OK) return nullptr;
    before.restore();
    if (accounts) save();
    if (acls != NO_ACLS) save_acls(acls);
    if (err == ESP_ERR_NVS_NOT_ENOUGH_SPACE) {
        status = 409;
        return "the hub's storage for accounts and shares is full";
    }
    status = 500;
    return "saving failed";
}

static Account *find(int id)
{
    load();
    for (auto &a : *s_accounts)
        if (a.id == id) return &a;
    return nullptr;
}

static Account *find(const char *name)
{
    load();
    for (auto &a : *s_accounts)
        if (!strcmp(a.name, name)) return &a;
    return nullptr;
}

static Group *find_group(int id)
{
    load();
    for (auto &g : s_groups)
        if (g.id == id) return &g;
    return nullptr;
}

static Acl *find_acl(const char *res)
{
    load();
    for (auto &acl : s_acls)
        if (!strcmp(acl.res, res)) return &acl;
    return nullptr;
}

/** The account's capabilities with those of its groups; `admin`: all. */
static espm_caps_t caps_of(const Account &a)
{
    espm_caps_t caps = a.caps;
    for (uint16_t id : a.groups)
        if (Group *g = find_group(id)) caps |= g->caps;
    return caps & ESPM_CAP_ADMIN ? ESPM_CAP_ALL : caps;
}

static bool in_group(const Account &a, int group)
{
    return std::find(a.groups.begin(), a.groups.end(), (uint16_t)group) != a.groups.end();
}

/** The share is for this account: it, one of its groups, or everyone. */
static bool applies(const Share &sh, const Account &a)
{
    return sh.kind == '*' || (sh.kind == 'u' && sh.id == a.id) || (sh.kind == 'g' && in_group(a, sh.id));
}

/** `res` is `resource` or one of its children. */
static bool within(const char *res, const char *resource, size_t n)
{
    return !strncmp(res, resource, n) && (!res[n] || res[n] == '.');
}

/** The resource without its children's part: `n17.2` → `n17`. */
static void root_of(const char *resource, char *out)
{
    strlcpy(out, resource, RES_LEN);
    if (char *dot = strchr(out, '.')) *dot = 0;
}

// ---------------------------------------------------------------------------------------------
// Passwords
// ---------------------------------------------------------------------------------------------

static void derive(const char *password, const uint8_t *salt, uint8_t *out)
{
    mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256, (const unsigned char *)password, strlen(password), salt, 16,
                                  ITERATIONS, 32, out);
}

static void set_password(Account &a, const char *password)
{
    esp_fill_random(a.salt, sizeof(a.salt));
    derive(password, a.salt, a.hash);
}

/** `password` is the account's. Same work whether or not there is an account. */
static bool check_password(const Account *a, const char *password)
{
    static const uint8_t dummy[16] = {};
    uint8_t hash[32];
    derive(password, a ? a->salt : dummy, hash);
    if (!a) return false;
    uint8_t diff = 0;
    for (int i = 0; i < 32; i++) diff |= hash[i] ^ a->hash[i];
    return !diff;
}

/** A random password for the admin to pass on (no look-alike characters), and the change flag. */
static std::string generate_password(Account &a)
{
    static const char CHARS[] = "abcdefghijkmnpqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    std::string pw(14, ' ');
    for (auto &c : pw) c = CHARS[esp_random() % (sizeof(CHARS) - 1)];
    set_password(a, pw.c_str());
    a.must_change = true;
    return pw;
}

int espm_users_login(const char *name, const char *password)
{
    std::optional<Account> a;
    {
        Guard g(s_mutex);
        if (Account *found = find(name)) a = *found;
    }
    // Hashing takes a while: not with the lock held.
    return check_password(a ? &*a : nullptr, password) ? a->id : -1;
}

bool espm_users_must_change(int user)
{
    Guard g(s_mutex);
    Account *a = find(user);
    return a && a->must_change;
}

int espm_users_caps(int user)
{
    Guard g(s_mutex);
    Account *a = find(user);
    return a ? caps_of(*a) : -1;
}

std::string espm_users_name(int user)
{
    Guard g(s_mutex);
    Account *a = find(user);
    return a ? a->name : "";
}

// ---------------------------------------------------------------------------------------------
// Access
// ---------------------------------------------------------------------------------------------

/** Who of the account a share is for, as a bit: 0 the account, 1 everyone, 2… its groups; -1 someone else. */
static int principal_bit(const Share &sh, const Account &a)
{
    if (sh.kind == 'u') return sh.id == a.id ? 0 : -1;
    if (sh.kind == '*') return 1;
    for (size_t i = 0; i < a.groups.size() && i < 30; i++) // a bit each in a uint32_t
        if (a.groups[i] == sh.id) return 2 + (int)i;
    return -1;
}

/** What the shares give the account, per share for it the most specific one (`n17.2` before `n17`); their bits together. */
static espm_perm_t shared(const Account &a, const char *resource)
{
    espm_perm_t best = ESPM_PERM_NONE;
    uint32_t done = 0; // principals with a share on a more specific level
    char res[RES_LEN];
    strlcpy(res, resource, sizeof(res));
    for (;;) {
        uint32_t here = 0;
        if (Acl *acl = find_acl(res))
            for (auto &sh : acl->shares) {
                const int bit = principal_bit(sh, a);
                if (bit < 0 || (done >> bit & 1)) continue;
                best |= sh.level;
                here |= 1u << bit;
            }
        done |= here;
        char *dot = strrchr(res, '.');
        if (!dot) break;
        *dot = 0;
    }
    return best;
}

espm_perm_t espm_users_access(int user, const char *resource)
{
    if (user == 0) return ESPM_PERM_FULL;
    Guard g(s_mutex);
    Account *a = find(user);
    if (!a) return ESPM_PERM_NONE;
    const espm_caps_t cap = espm_resource_cap(resource);
    if ((caps_of(*a) & cap) == cap) return ESPM_PERM_FULL;
    char root[RES_LEN];
    root_of(resource, root);
    Acl *acl = find_acl(root);
    if (acl && acl->owner == user) return ESPM_PERM_FULL;
    return shared(*a, resource);
}

bool espm_users_access_any(int user, const char *resource)
{
    Guard g(s_mutex);
    if (espm_users_access(user, resource)) return true;
    Account *a = find(user);
    if (!a) return false;
    size_t n = strlen(resource);
    for (auto &acl : s_acls)
        if (within(acl.res, resource, n))
            for (auto &sh : acl.shares)
                if (sh.level && applies(sh, *a)) return true;
    return false;
}

int espm_users_owner(const char *resource)
{
    Guard g(s_mutex);
    char root[RES_LEN];
    root_of(resource, root);
    Acl *acl = find_acl(root);
    return acl && acl->owner >= 0 ? acl->owner : 0;
}

/** Drop the access lists of `resource` and its children; true: there were some. */
static bool drop_acls(const char *resource)
{
    size_t n = strlen(resource), before = s_acls.size();
    s_acls.erase(std::remove_if(s_acls.begin(), s_acls.end(), [&](const Acl &acl) { return within(acl.res, resource, n); }),
                 s_acls.end());
    return s_acls.size() != before;
}

void espm_users_created(const char *resource, int owner)
{
    Guard g(s_mutex);
    load();
    if (!valid_resource(resource)) return;
    Snapshot before;
    const bool dropped = drop_acls(resource); // ids are reused
    if (owner != 0) { // without an access list it's the built-in admin's
        if ((int)s_acls.size() >= MAX_RESOURCES) {
            ESP_LOGE(TAG, "No room for the access list of %s: the admin's", resource);
            return;
        }
        Acl acl = {};
        strlcpy(acl.res, resource, sizeof(acl.res));
        acl.owner = owner;
        s_acls.push_back(std::move(acl));
    } else if (!dropped) {
        return;
    }
    int status;
    if (keep(before, false, blob_of(resource), status)) ESP_LOGE(TAG, "Saving the owner of %s failed: the admin's", resource);
}

bool espm_users_room(int owner)
{
    Guard g(s_mutex);
    load();
    return owner == 0 || (int)s_acls.size() < MAX_RESOURCES;
}

void espm_users_removed(const char *resource)
{
    Guard g(s_mutex);
    load();
    // If it can't be saved, it stays in memory too: a new resource with the id drops it (created).
    Snapshot before;
    int status;
    if (drop_acls(resource)) keep(before, false, blob_of(resource), status);
}

cJSON *espm_users_shares_json(const char *resource)
{
    Guard g(s_mutex);
    cJSON *o = cJSON_CreateObject();
    if (Acl *acl = find_acl(resource))
        for (auto &sh : acl->shares) {
            char key[8];
            principal_key(sh, key, sizeof(key));
            cJSON_AddNumberToObject(o, key, sh.level);
        }
    return o;
}

void espm_users_resource_json(cJSON *o, const char *resource, int caller)
{
    Guard g(s_mutex);
    const int owner = espm_users_owner(resource);
    const std::string name = owner ? espm_users_name(owner) : "admin";
    cJSON_AddStringToObject(o, "owner", name.empty() ? "deleted account" : name.c_str());
    cJSON_AddNumberToObject(o, "ownerId", owner);
    cJSON_AddBoolToObject(o, "mine", owner == caller);
    const espm_perm_t level = espm_users_access(caller, resource);
    cJSON_AddNumberToObject(o, "access", level);
    if (level == ESPM_PERM_FULL) cJSON_AddItemToObject(o, "share", espm_users_shares_json(resource));
}

/** `{"u3": 5, "g1": 4, "*": 0}` → shares; null or the problem. */
static const char *parse_shares(cJSON *share, std::vector<Share> &out)
{
    if (!cJSON_IsObject(share)) return "share: an object of accounts (u<id>), groups (g<id>) or everyone (*) and levels";
    if (cJSON_GetArraySize(share) > MAX_SHARES) return "share: up to 12 accounts or groups";
    out.clear();
    cJSON *item;
    cJSON_ArrayForEach(item, share)
    {
        Share sh = {};
        if (!parse_principal(item->string, sh.kind, sh.id)) return "share: accounts u<id>, groups g<id>, everyone *";
        if ((sh.kind == 'u' && !find(sh.id)) || (sh.kind == 'g' && !find_group(sh.id))) return "share: no such account or group";
        if (!cJSON_IsNumber(item) || item->valueint < 0 || item->valueint > ESPM_PERM_EDIT)
            return "share: Unix permission bits 0–7 (r 4, w 2, x 1)";
        sh.level = share_level(item->valueint);
        out.push_back(sh);
    }
    return nullptr;
}

/** Replace the shares of `resource` (its access list made or dropped as needed). */
static const char *set_shares(const char *resource, std::vector<Share> shares, int &status)
{
    Acl *acl = acl_for(resource);
    if (!acl) {
        status = 409;
        return ESPM_NO_SHARE_ROOM;
    }
    acl->shares = std::move(shares);
    if (acl->owner < 0 && acl->shares.empty()) drop_acls(resource);
    return nullptr;
}

/** The account (0: the built-in admin) has all of `caps`. */
static bool has_caps(int user, espm_caps_t caps)
{
    if (user == 0) return true;
    Account *a = find(user);
    return a && (caps_of(*a) & caps) == caps;
}

const char *espm_users_apply(const char *resource, cJSON *body, int caller, int &status)
{
    cJSON *owner = cJSON_GetObjectItem(body, "owner"), *share = cJSON_GetObjectItem(body, "share");
    if (!owner && !share) return nullptr;
    Guard g(s_mutex);
    load();
    status = 403;
    if (!espm_perm_has(espm_users_access(caller, resource), ESPM_PERM_OWN)) return "only its owner can share it";
    status = 400;
    std::vector<Share> shares;
    if (share)
        if (const char *err = parse_shares(share, shares)) return err;
    if (owner) {
        if (!has_caps(caller, espm_resource_cap(resource))) {
            status = 403;
            return "only accounts that manage all of them can give it to another owner";
        }
        if (!cJSON_IsNumber(owner) || (owner->valueint != 0 && !find(owner->valueint))) return "owner: no such account";
    }
    Snapshot before;
    // None: made before access lists, the admin's.
    Acl *acl = acl_for(resource);
    if (!acl) {
        status = 409;
        return ESPM_NO_SHARE_ROOM;
    }
    if (owner) acl->owner = owner->valueint;
    if (share) acl->shares = std::move(shares);
    return keep(before, false, blob_of(resource), status);
}

const char *espm_users_shares_apply(const char *resource, const char *parent, cJSON *share, int caller, int &status)
{
    Guard g(s_mutex);
    load();
    if (!valid_resource(resource) || !within(resource, parent, strlen(parent))) {
        status = 400;
        return "invalid resource";
    }
    if (!espm_perm_has(espm_users_access(caller, parent), ESPM_PERM_OWN)) {
        status = 403;
        return "only its owner can share it";
    }
    std::vector<Share> shares;
    status = 400;
    if (const char *err = parse_shares(share, shares)) return err;
    if (!find_acl(resource) && shares.empty()) return nullptr; // nothing to change
    Snapshot before;
    if (const char *err = set_shares(resource, std::move(shares), status)) return err;
    return keep(before, false, blob_of(resource), status);
}

/** Drop every share for the account or group (`kind` `u`/`g`) that is deleted (saved by the caller). */
static void forget_principal(char kind, int id)
{
    for (auto &acl : s_acls)
        acl.shares.erase(std::remove_if(acl.shares.begin(), acl.shares.end(),
                                        [&](const Share &sh) { return sh.kind == kind && sh.id == id; }),
                         acl.shares.end());
    s_acls.erase(std::remove_if(s_acls.begin(), s_acls.end(), [](const Acl &acl) { return acl.owner < 0 && acl.shares.empty(); }),
                 s_acls.end());
}

// ---------------------------------------------------------------------------------------------
// REST API (admins; the list of names: every account, to share with)
// ---------------------------------------------------------------------------------------------

#if ESPM_UI
static bool valid_name(const char *name)
{
    size_t n = strlen(name);
    if (!n || n >= NAME_LEN || !strcmp(name, "admin")) return false;
    for (const char *p = name; *p; p++)
        if (!islower((unsigned char)*p) && !isdigit((unsigned char)*p) && *p != '.' && *p != '_' && *p != '-')
            return false;
    return true;
}

static bool valid_group_name(const char *name)
{
    size_t n = strlen(name);
    if (!n || n >= NAME_LEN) return false;
    for (const char *p = name; *p; p++)
        if ((unsigned char)*p < 0x20) return false;
    return true;
}

static bool valid_password(cJSON *pw) { return cJSON_IsString(pw) && strlen(pw->valuestring) >= 8 && strlen(pw->valuestring) <= 64; }

/** Everything about an account (`full`: for admins), else its name. */
static cJSON *account_json(const Account &a, bool full)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "id", a.id);
    cJSON_AddStringToObject(o, "name", a.name);
    if (!full) return o;
    const espm_caps_t caps = caps_of(a);
    cJSON_AddBoolToObject(o, "admin", caps == ESPM_CAP_ALL);
    cJSON_AddItemToObject(o, "caps", espm_caps_json(a.caps));
    cJSON_AddItemToObject(o, "allCaps", espm_caps_json(caps));
    cJSON *groups = cJSON_AddArrayToObject(o, "groups");
    for (uint16_t g : a.groups)
        if (find_group(g)) cJSON_AddItemToArray(groups, cJSON_CreateNumber(g));
    cJSON_AddBoolToObject(o, "mustChange", a.must_change);
    return o;
}

static cJSON *group_json(const Group &g, bool full)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "id", g.id);
    cJSON_AddStringToObject(o, "name", g.name);
    if (!full) return o;
    cJSON_AddItemToObject(o, "caps", espm_caps_json(g.caps));
    cJSON *members = cJSON_AddArrayToObject(o, "members");
    for (auto &a : *s_accounts)
        if (in_group(a, g.id)) cJSON_AddItemToArray(members, cJSON_CreateNumber(a.id));
    return o;
}

/** The account and, once, its new generated password. */
static esp_err_t send_with_password(httpd_req_t *req, const Account &a, const std::string &pw)
{
    cJSON *o = account_json(a, true);
    cJSON_AddStringToObject(o, "password", pw.c_str());
    return espm_send_json(req, o);
}

static const char *const CAPS_PROBLEM = "caps: a list of capabilities of this hub";

/**
 * The account's own capabilities from `caps` (names; those this build doesn't have stay) and its
 * groups from `groups` (ids); missing ones stay.
 */
static const char *apply_account(Account &a, cJSON *body)
{
    cJSON *caps = cJSON_GetObjectItem(body, "caps"), *groups = cJSON_GetObjectItem(body, "groups");
    if (caps && !espm_caps_parse(caps, a.caps)) return CAPS_PROBLEM;
    if (groups) {
        if (!cJSON_IsArray(groups)) return "groups: a list of group ids";
        std::vector<uint16_t> next;
        cJSON *g;
        cJSON_ArrayForEach(g, groups)
        {
            Group *group = cJSON_IsNumber(g) ? find_group(g->valueint) : nullptr;
            if (!group) return "groups: no such group";
            if (std::find(next.begin(), next.end(), (uint16_t)group->id) == next.end()) next.push_back((uint16_t)group->id);
        }
        a.groups = std::move(next);
    }
    return nullptr;
}

/** Accounts and groups: everything for admins, else their names (to share with). */
static esp_err_t list(httpd_req_t *req)
{
    const bool full = espm_caller_can(ESPM_ADMIN);
    Guard g(s_mutex);
    load();
    cJSON *json = cJSON_CreateObject();
    cJSON *arr = cJSON_AddArrayToObject(json, "accounts");
    cJSON *builtin = cJSON_CreateObject();
    cJSON_AddNumberToObject(builtin, "id", 0);
    cJSON_AddStringToObject(builtin, "name", "admin");
    if (full) {
        cJSON_AddBoolToObject(builtin, "admin", true);
        cJSON_AddItemToObject(builtin, "caps", espm_caps_json(ESPM_CAP_ALL));
        cJSON_AddItemToObject(builtin, "allCaps", espm_caps_json(ESPM_CAP_ALL));
        cJSON_AddItemToObject(builtin, "groups", cJSON_CreateArray());
    }
    cJSON_AddBoolToObject(builtin, "builtin", true);
    cJSON_AddItemToArray(arr, builtin);
    for (auto &a : *s_accounts) cJSON_AddItemToArray(arr, account_json(a, full));
    cJSON *groups = cJSON_AddArrayToObject(json, "groups");
    for (auto &grp : s_groups) cJSON_AddItemToArray(groups, group_json(grp, full));
    return espm_send_json(req, json);
}

static esp_err_t create(httpd_req_t *req)
{
    Guard g(s_mutex);
    load();
    cJSON *body = espm_read_json(req, 2048);
    if (!body) return ESP_FAIL;
    cJSON *name = cJSON_GetObjectItem(body, "name");
    const char *problem = nullptr;
    Account a = {};
    if ((int)s_accounts->size() >= MAX_ACCOUNTS || s_next_id > MAX_ID) problem = "account limit reached";
    else if (!cJSON_IsString(name) || !valid_name(name->valuestring))
        problem = "name: 1–23 lowercase letters, digits, . _ - (not \"admin\")";
    else if (find(name->valuestring)) problem = "an account with this name exists";
    else problem = apply_account(a, body);
    if (problem) {
        cJSON_Delete(body);
        return espm_send_error(req, 400, problem);
    }
    Snapshot before;
    a.id = s_next_id++;
    strlcpy(a.name, name->valuestring, sizeof(a.name));
    std::string pw = generate_password(a);
    cJSON_Delete(body);
    s_accounts->push_back(std::move(a));
    int status;
    if (const char *err = keep(before, true, NO_ACLS, status)) return espm_send_error(req, status, err);
    return send_with_password(req, s_accounts->back(), pw);
}

static int id_of(httpd_req_t *req) { return atoi(strrchr(req->uri, '/') + 1); }

static esp_err_t update(httpd_req_t *req)
{
    Guard g(s_mutex);
    Account *a = find(id_of(req));
    if (!a) return espm_send_error(req, 404, "no such account");
    cJSON *body = espm_read_json(req, 2048);
    if (!body) return ESP_FAIL;
    bool reset = cJSON_IsTrue(cJSON_GetObjectItem(body, "resetPassword"));
    Account changed = *a;
    const char *problem = apply_account(changed, body);
    if (problem) {
        cJSON_Delete(body);
        return espm_send_error(req, 400, problem);
    }
    std::string pw = reset ? generate_password(changed) : "";
    cJSON_Delete(body);
    Snapshot before;
    *a = std::move(changed);
    int status;
    if (const char *err = keep(before, true, NO_ACLS, status)) return espm_send_error(req, status, err);
    if (reset) espm_session_clear(a->id); // a new password logs the account out everywhere
    return reset ? send_with_password(req, *a, pw) : espm_send_json(req, account_json(*a, true));
}

static esp_err_t drop(httpd_req_t *req)
{
    Guard g(s_mutex);
    load();
    int id = id_of(req);
    auto it = std::find_if(s_accounts->begin(), s_accounts->end(), [&](const Account &a) { return a.id == id; });
    if (it == s_accounts->end()) return espm_send_error(req, 404, "no such account");
    Snapshot before;
    s_accounts->erase(it);
    // What it owns stays (and its automations stop): an owner of them gives them to someone else.
    forget_principal('u', id);
    int status;
    if (const char *err = keep(before, true, ALL_ACLS, status)) return espm_send_error(req, status, err);
    espm_session_clear(id);
    return espm_send_ok(req);
}

/** Name, capabilities and members (account ids) of a group from a request; missing ones stay. */
static const char *apply_group(Group &grp, cJSON *body, std::optional<std::vector<int>> &members)
{
    cJSON *name = cJSON_GetObjectItem(body, "name"), *caps = cJSON_GetObjectItem(body, "caps");
    cJSON *list = cJSON_GetObjectItem(body, "members");
    if (name) {
        if (!cJSON_IsString(name) || !valid_group_name(name->valuestring)) return "name: 1–23 characters";
        for (auto &other : s_groups)
            if (other.id != grp.id && !strcasecmp(other.name, name->valuestring)) return "a group with this name exists";
        strlcpy(grp.name, name->valuestring, sizeof(grp.name));
    }
    if (caps && !espm_caps_parse(caps, grp.caps)) return CAPS_PROBLEM;
    if (list) {
        if (!cJSON_IsArray(list)) return "members: a list of account ids";
        members.emplace();
        cJSON *m;
        cJSON_ArrayForEach(m, list)
        {
            if (!cJSON_IsNumber(m) || !find(m->valueint)) return "members: no such account";
            members->push_back(m->valueint);
        }
    }
    return nullptr;
}

/** Make exactly `members` (if given) members of the group. */
static void set_members(int group, const std::vector<int> &members)
{
    for (auto &a : *s_accounts) {
        const bool want = std::find(members.begin(), members.end(), a.id) != members.end();
        if (want && !in_group(a, group)) a.groups.push_back((uint16_t)group);
        if (!want) a.groups.erase(std::remove(a.groups.begin(), a.groups.end(), (uint16_t)group), a.groups.end());
    }
}

static esp_err_t create_group(httpd_req_t *req)
{
    Guard g(s_mutex);
    load();
    cJSON *body = espm_read_json(req, 2048);
    if (!body) return ESP_FAIL;
    Group grp = {};
    std::optional<std::vector<int>> members;
    const char *problem = nullptr;
    if ((int)s_groups.size() >= MAX_GROUPS || s_next_group > MAX_ID) problem = "group limit reached";
    else if (!cJSON_IsString(cJSON_GetObjectItem(body, "name"))) problem = "name: 1–23 characters";
    else problem = apply_group(grp, body, members);
    cJSON_Delete(body);
    if (problem) return espm_send_error(req, 400, problem);
    Snapshot before;
    grp.id = s_next_group++;
    s_groups.push_back(grp);
    if (members) set_members(grp.id, *members);
    int status;
    if (const char *err = keep(before, true, NO_ACLS, status)) return espm_send_error(req, status, err);
    return espm_send_json(req, group_json(s_groups.back(), true));
}

static esp_err_t update_group(httpd_req_t *req)
{
    Guard g(s_mutex);
    Group *grp = find_group(id_of(req));
    if (!grp) return espm_send_error(req, 404, "no such group");
    cJSON *body = espm_read_json(req, 2048);
    if (!body) return ESP_FAIL;
    Group changed = *grp;
    std::optional<std::vector<int>> members;
    const char *problem = apply_group(changed, body, members);
    cJSON_Delete(body);
    if (problem) return espm_send_error(req, 400, problem);
    Snapshot before;
    *grp = changed;
    if (members) set_members(grp->id, *members);
    int status;
    if (const char *err = keep(before, true, NO_ACLS, status)) return espm_send_error(req, status, err);
    grp = find_group(changed.id);
    return espm_send_json(req, group_json(*grp, true));
}

static esp_err_t drop_group(httpd_req_t *req)
{
    Guard g(s_mutex);
    load();
    int id = id_of(req);
    Group *grp = find_group(id);
    if (!grp) return espm_send_error(req, 404, "no such group");
    Snapshot before;
    s_groups.erase(s_groups.begin() + (grp - s_groups.data()));
    set_members(id, {});
    forget_principal('g', id);
    int status;
    if (const char *err = keep(before, true, ALL_ACLS, status)) return espm_send_error(req, status, err);
    return espm_send_ok(req);
}

/**
 * POST /api/v1/auth/password {"current", "password"} → {"token"}: change your own password (any
 * account but the built-in admin, whose password is set in the app). Ends all sessions of the
 * account and returns a new one.
 */
static esp_err_t change_password(httpd_req_t *req)
{
    int id = espm_caller_user();
    std::optional<Account> copy;
    {
        Guard g(s_mutex);
        if (Account *found = id > 0 ? find(id) : nullptr) copy = *found;
    }
    if (!copy) return espm_send_error(req, 409, "the admin password is set in the app");
    cJSON *body = espm_read_json(req, 256);
    if (!body) return ESP_FAIL;
    cJSON *current = cJSON_GetObjectItem(body, "current"), *pw = cJSON_GetObjectItem(body, "password");
    const char *problem = nullptr;
    int status = 400;
    if (!cJSON_IsString(current) || !check_password(&*copy, current->valuestring)) {
        problem = "the current password is wrong";
        status = 403;
    } else if (!valid_password(pw)) problem = "password: 8–64 characters";
    else if (!strcmp(pw->valuestring, current->valuestring)) problem = "choose a different password";
    if (problem) {
        cJSON_Delete(body);
        if (status == 403) vTaskDelay(pdMS_TO_TICKS(1000)); // slow down guessing
        return espm_send_error(req, status, problem);
    }
    set_password(*copy, pw->valuestring);
    cJSON_Delete(body);
    {
        Guard g(s_mutex);
        Account *a = find(id);
        if (!a) return espm_send_error(req, 404, "no such account");
        Snapshot before;
        memcpy(a->salt, copy->salt, sizeof(a->salt));
        memcpy(a->hash, copy->hash, sizeof(a->hash));
        a->must_change = false;
        if (const char *err = keep(before, true, NO_ACLS, status)) return espm_send_error(req, status, err);
    }
    espm_session_clear(id);
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "token", espm_session_create(id));
    return espm_send_json(req, json);
}

struct UserRoutes {
    UserRoutes()
    {
        espm_route(HTTP_GET, "/api/v1/auth/accounts", list, ESPM_ACCOUNT);
        espm_route(HTTP_POST, "/api/v1/auth/accounts", create, ESPM_ADMIN);
        espm_route(HTTP_PUT, "/api/v1/auth/accounts/*", update, ESPM_ADMIN);
        espm_route(HTTP_DELETE, "/api/v1/auth/accounts/*", drop, ESPM_ADMIN);
        espm_route(HTTP_POST, "/api/v1/auth/groups", create_group, ESPM_ADMIN);
        espm_route(HTTP_PUT, "/api/v1/auth/groups/*", update_group, ESPM_ADMIN);
        espm_route(HTTP_DELETE, "/api/v1/auth/groups/*", drop_group, ESPM_ADMIN);
        espm_route(HTTP_POST, "/api/v1/auth/password", change_password, ESPM_ACCOUNT);
    }
};
static UserRoutes s_routes;
#endif
#endif
