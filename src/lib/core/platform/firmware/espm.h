// Platform API for plugin firmware. Part of every Matter firmware.
#pragma once

#include <cmath>
#include <stdint.h>
#include <string>
#include <esp_err.h>
#include <cJSON.h>
#include <esp_matter.h>

#include "espm_config.h"
#include <nvs.h>

// ---------------------------------------------------------------------------------------------
// Storage
// ---------------------------------------------------------------------------------------------

/**
 * Free space kept in the default NVS partition, which Matter (fabrics, keys), Wi-Fi and Thread
 * share with our data: what we store may not take it, so they can always write.
 */
static constexpr size_t ESPM_NVS_RESERVE = 8 * 1024;
/**
 * Writing `bytes` (a string or blob) as `key` leaves ESPM_NVS_RESERVE free in the default partition.
 * No larger than what is there already: always (it frees space). Else refuse the write with
 * ESP_ERR_NVS_NOT_ENOUGH_SPACE.
 */
bool espm_nvs_fits(nvs_handle_t h, const char *key, size_t bytes);
/**
 * Save a blob in the default partition, if it fits (espm_nvs_fits); no `len`: remove the key. NVS
 * leaves a blob alone that is the same already.
 */
esp_err_t espm_nvs_save(const char *ns, const char *key, const void *data, size_t len);
/** A failed save for the client: 409 the hub's storage is full (espm_nvs_fits), else 500. */
inline const char *espm_save_problem(esp_err_t err, int &status)
{
    status = err == ESP_ERR_NVS_NOT_ENOUGH_SPACE ? 409 : 500;
    return status == 409 ? "the hub's storage is full" : "saving failed";
}
/** With 409: no room for another access list (espm_resource_room). */
static constexpr const char *ESPM_NO_SHARE_ROOM = "the hub can't keep more shares";

#if ESPM_HTTP
#include <esp_http_server.h>

// ---------------------------------------------------------------------------------------------
// REST API
// ---------------------------------------------------------------------------------------------

typedef esp_err_t (*espm_handler_t)(httpd_req_t *req);

/** Prepare the HTTP server (routes can be added from now on). */
void espm_http_init();
/** Start serving: called last in app_main, after every plugin added its routes. */
void espm_http_start();

/**
 * Capabilities (hubs: ESPM_USERS), given to accounts and groups: an account has its own and those
 * of its groups. `admin` (ESPM_CAP_ADMIN) is the platform's; features declare theirs
 * (`out.capability()`), each a bit ESPM_CAP_<NAME> of this build in the generated espm_caps.h.
 * Bits differ between builds: accounts keep capabilities by name. Admins – the built-in one, the
 * API token, every session on devices without accounts, accounts with `admin` – have them all,
 * full access to everything, and alone manage accounts and groups, the network and the system.
 */
#include "espm_caps.h"
static_assert(ESPM_CAP_COUNT <= 30, "bits 30 and 31 of espm_access_t are ESPM_LOGIN and ESPM_PUBLIC");

/** A capability of this build: its name and the first letter of the resources it owns (0: none). */
struct espm_cap_info_t {
    const char *name;
    char resource;
};
/** Bit i is ESPM_CAPS[i]. */
extern const espm_cap_info_t ESPM_CAPS[ESPM_CAP_COUNT];
/** The bit of the capability called `name`, 0: none of this build. */
espm_caps_t espm_cap_named(const char *name);
/** The capabilities as a JSON array of names. */
cJSON *espm_caps_json(espm_caps_t caps);
/** A JSON array of names → capabilities; false: not one, or a name this build doesn't have. */
bool espm_caps_parse(const cJSON *json, espm_caps_t &caps);

/**
 * Who may call a route: ESPM_PUBLIC (anybody, no token), ESPM_ACCOUNT (any session: the handler
 * checks what the caller may see or do, espm_permission), or sessions with all the capabilities
 * given (ESPM_ADMIN, ESPM_CAP_…). With `| ESPM_LOGIN`: not with an account's API token.
 */
typedef uint32_t espm_access_t;
static constexpr espm_access_t ESPM_ACCOUNT = 0;
/** Admins: accounts and groups, network, system. */
static constexpr espm_access_t ESPM_ADMIN = ESPM_CAP_ADMIN;
/** Outside of every capability's bits. */
static constexpr espm_access_t ESPM_PUBLIC = 1u << 31;
/** For what gives access: a leaked API token can't make itself another one, deleting it is enough. */
static constexpr espm_access_t ESPM_LOGIN = 1u << 30;

/**
 * Add a route. Callers authenticate with `Authorization: Bearer <token>`. `uri` may end in `*`
 * (wildcard).
 */
void espm_route(httpd_method_t method, const char *uri, espm_handler_t handler,
                espm_access_t access = ESPM_ADMIN, void *ctx = nullptr);

/**
 * Access to resources (hubs: ESPM_USERS). Resources are names like `n17` (a paired device), `s3`
 * (a scene), `r5` (an automation), with children after a dot (`n17.2`, endpoint 2 of the device).
 * Every resource has an owner and is shared with accounts (`u<id>`), groups (`g<id>`) or everyone
 * (`*`) at a level; a child without a share of its own for someone has its parent's. The owner, admins
 * and accounts with the capability of the resource's kind (espm_resource_cap) have full access.
 */
/** Unix-like permission bits; shares are `r--` (4), `r-x` (5) or `rwx` (7). */
typedef uint8_t espm_perm_t;
enum : espm_perm_t {
    /** Run it: control a device, run a scene, run an automation's actions by hand. */
    ESPM_PERM_X = 1,
    /** Change it: rename and tag a device; a scene's or automation's settings, switch an automation on or off. */
    ESPM_PERM_W = 2,
    /** See it: a device's state and history, a scene, an automation. */
    ESPM_PERM_R = 4,
    /** Owners, admins and capabilities: also share, give to another owner, delete. */
    ESPM_PERM_OWN = 8,

    ESPM_PERM_NONE = 0,
    ESPM_PERM_VIEW = ESPM_PERM_R,
    ESPM_PERM_RUN = ESPM_PERM_R | ESPM_PERM_X,
    ESPM_PERM_EDIT = ESPM_PERM_R | ESPM_PERM_W | ESPM_PERM_X,
    ESPM_PERM_FULL = ESPM_PERM_EDIT | ESPM_PERM_OWN,
};
/** `have` has every bit of `need`. */
inline bool espm_perm_has(espm_perm_t have, espm_perm_t need) { return (have & need) == need; }

/** The capability that gives full access to every resource like this one (ESPM_CAP_ALL: none does). */
inline espm_caps_t espm_resource_cap(const char *resource)
{
    for (int i = 0; i < ESPM_CAP_COUNT; i++)
        if (ESPM_CAPS[i].resource && ESPM_CAPS[i].resource == resource[0]) return 1u << i;
    return ESPM_CAP_ALL;
}

/** What the caller of the current request may do with `resource` (admins and the API token: everything). */
espm_perm_t espm_permission(const char *resource);
/** The caller may see `resource` or one of its children (`n17` shared only with `n17.2`). */
bool espm_permission_any(const char *resource);
/** What account `user` (0: the built-in admin) may do with `resource`, from any task. */
espm_perm_t espm_access(int user, const char *resource);
/** The caller of the current request has all of `caps` (admins and the API token: everything). */
bool espm_caller_can(espm_caps_t caps);
/** The account of the current request (its session or API token): 0 the built-in admin, -1 the device's API token or none. */
int espm_caller_user();
/** The caller's account for owning things: the API token counts as the built-in admin. */
inline int espm_caller_owner()
{
    int user = espm_caller_user();
    return user < 0 ? 0 : user;
}
/** The owner of `resource` (0: the built-in admin, also when it has none). */
int espm_owner(const char *resource);
/** The account still exists (0, the built-in admin, always does). */
bool espm_account_exists(int user);
/** A new resource belongs to `owner` and is shared with nobody. Check espm_resource_room first. */
void espm_resource_created(const char *resource, int owner);
/** The hub can keep the access list of a new resource of `owner` (the built-in admin's need none). */
bool espm_resource_room(int owner);
/** Drop the owner and shares of `resource` and its children, e.g. of a removed node. */
void espm_resource_removed(const char *resource);
/**
 * Add `owner` (name and `ownerId`), `mine`, `access` (the caller's) and, with full access, `share`
 * (`{"u3": 5, "g1": 4, "*": 4}`) of `resource` to `o`.
 */
void espm_resource_json(cJSON *o, const char *resource);
/** The shares of `resource` alone (no owner), e.g. of an endpoint. */
cJSON *espm_shares_json(const char *resource);
/**
 * From a request body: `owner` (an account id: with the capability of the kind) and `share`
 * (replaces all shares; with full access) of `resource`. Null: done (or nothing to do), else the
 * problem and its HTTP status.
 */
const char *espm_resource_apply(const char *resource, cJSON *body, int &status);
/** Replace the shares of `resource` (a child, e.g. `n17.2`) with `share`; full access to `parent` needed. */
const char *espm_shares_apply(const char *resource, const char *parent, cJSON *share, int &status);

/** Context passed to espm_route (e.g. the peripheral instance). */
void *espm_route_ctx(httpd_req_t *req);

/** Send JSON and free it. */
esp_err_t espm_send_json(httpd_req_t *req, cJSON *json, int status = 200);
esp_err_t espm_send_error(httpd_req_t *req, int status, const char *message);
esp_err_t espm_send_ok(httpd_req_t *req);
/** Add `v` to `o`, rounded to 1/`digits` (10: one decimal); NAN: left out. */
inline void espm_json_number(cJSON *o, const char *key, double v, double digits)
{
    if (!std::isnan(v)) cJSON_AddNumberToObject(o, key, std::round(v * digits) / digits);
}

/** A name for display from a request: not empty, fits `size` (with the end), no control characters. */
inline bool espm_valid_name(const char *name, size_t size)
{
    const size_t n = strlen(name);
    if (!n || n >= size) return false;
    for (const char *p = name; *p; p++)
        if ((unsigned char)*p < 0x20) return false;
    return true;
}

/** Read a JSON body (sends 400 and returns null if it isn't one). Free with cJSON_Delete. */
cJSON *espm_read_json(httpd_req_t *req, size_t max_len = 4096);

/** 128 random bits as hex, for a secret. */
void espm_random_token(char (&out)[33]);
/** End all web interface sessions of account `user` (0: the built-in admin) and drop its login link. */
void espm_session_clear(int user);
/** `password` matches `stored` (`pbkdf2-sha256$<iterations>$<salt hex>$<hash hex>`), in constant time. */
bool espm_password_check(const char *stored, const char *password);

#if ESPM_USERS
// Accounts (espm_users.cpp), stored in the default NVS partition: configuration updates don't touch them.
/** The account's capabilities (ESPM_CAP_…, its own and its groups'), -1: no such account (deleted). */
int espm_users_caps(int user);
/** The account's name, "" if there is none. */
std::string espm_users_name(int user);
espm_perm_t espm_users_access(int user, const char *resource);
bool espm_users_access_any(int user, const char *resource);
int espm_users_owner(const char *resource);
void espm_users_created(const char *resource, int owner);
bool espm_users_room(int owner);
void espm_users_removed(const char *resource);
/** Owner, `mine`, `access` and `share` for the caller (see espm_resource_json). */
void espm_users_resource_json(cJSON *o, const char *resource, int caller);
cJSON *espm_users_shares_json(const char *resource);
const char *espm_users_apply(const char *resource, cJSON *body, int caller, int &status);
const char *espm_users_shares_apply(const char *resource, const char *parent, cJSON *share, int caller, int &status);

/**
 * The token of a login link for account `user` (POST /api/v1/auth/link): works once, for `seconds`
 * and at most until the next restart. Replaces the account's earlier link.
 */
const char *espm_link_create(int user, int seconds);

// API tokens of accounts (espm_tokens.cpp).
/** The account whose API token this is, or -1. */
int espm_tokens_user(const char *token);
/** Delete all API tokens of a deleted account. */
void espm_tokens_forget(int user);
#endif

/** Serve an embedded file at `uri`, to anybody. `encoding`: how it is compressed (`gzip`), or null. */
void espm_http_file(const char *uri, const char *type, const char *encoding, const uint8_t *start, const uint8_t *end);
#endif

// ---------------------------------------------------------------------------------------------
// Matter
// ---------------------------------------------------------------------------------------------

/**
 * On a Matter device (ESPM_MATTER_SERVER): creates the root node; plugins add their endpoints
 * afterwards (`init('matter', …)`). A hub is only a controller and has no node.
 */
void espm_matter_init();
void espm_matter_event(const ChipDeviceEvent *event, intptr_t arg);

/** Run `fn` with the Matter stack lock held (re-entrant: fine from the Matter task too). */
template <typename F> auto espm_locked(F fn)
{
    esp_matter::lock::ScopedChipStackLock guard(portMAX_DELAY);
    return fn();
}

#if ESPM_MATTER_SERVER
esp_matter::node_t *espm_node();

/** Called (from the Matter task) when a controller writes an attribute of `endpoint`. */
typedef esp_err_t (*espm_attr_cb_t)(uint16_t endpoint, uint32_t cluster, uint32_t attribute,
                                    esp_matter_attr_val_t *val, void *ctx);
void espm_on_attribute(uint16_t endpoint, espm_attr_cb_t cb, void *ctx);

/** Called when a controller asks an endpoint to identify itself. */
typedef void (*espm_identify_cb_t)(uint16_t endpoint, bool start, void *ctx);
void espm_on_identify(uint16_t endpoint, espm_identify_cb_t cb, void *ctx);

/** Update an attribute from any task (takes the Matter stack lock). */
esp_err_t espm_attr_update(uint16_t endpoint, uint32_t cluster, uint32_t attribute,
                           esp_matter_attr_val_t val);
#endif

/** Defined in the generated app_main.cpp: plugins' code for "the device is online". */
void espm_app_on_network();

/** Start SNTP with `server` (once: later calls are ignored). Call when on the network. */
void espm_time_sync(const char *server);
/** The clock has the real time. */
bool espm_time_valid();
/** Local time for localtime(): a POSIX TZ rule, e.g. `CET-1CEST,M3.5.0,M10.5.0/3`. */
void espm_time_zone(const char *posix);

/** The device's IPv4 address as text, or "". */
const char *espm_ip();
/** Got an IP address (v4 or v6) since boot. */
bool espm_online();

// ---------------------------------------------------------------------------------------------
// Metrics: values peripherals publish – served at /api/v1/metrics, exported by OpenTelemetry if enabled.
// ---------------------------------------------------------------------------------------------

void espm_metrics_init();
/** Gauge: a reading. Counter: only grows (exported as a monotonic sum). State: one of distinct values. */
enum espm_metric_kind_t : uint8_t { ESPM_GAUGE, ESPM_COUNTER, ESPM_STATE };
inline const char *espm_metric_kind_name(espm_metric_kind_t k)
{
    return k == ESPM_COUNTER ? "counter" : k == ESPM_STATE ? "state" : "gauge";
}
/** Set a value, e.g. espm_metric_set("temperature", "sensor=k3f9a1", "Cel", 21.4). Any task. */
void espm_metric_set(const char *name, const char *labels, const char *unit, double value,
                     espm_metric_kind_t kind = ESPM_GAUGE);

struct espm_metric_t {
    char name[32];
    char labels[48];
    char unit[12];
    espm_metric_kind_t kind;
    double value;
    int64_t updated_us;
};
/** Copy up to `max` metrics, returns the count. */
int espm_metrics_snapshot(espm_metric_t *out, int max);

/**
 * Metrics of other devices, e.g. the nodes a Matter controller follows. Exporters report each
 * one as a device (resource) of its own.
 */
struct espm_metric_sink_t {
    /** Starts a device; the metrics until the next call belong to it. `id` is globally unique. */
    void (*device)(void *arg, const char *id, const char *name, const char *matter_node_id);
    void (*metric)(void *arg, const char *name, const char *labels, const char *unit, double value,
                   espm_metric_kind_t kind);
    void *arg;
};
struct espm_metric_source_t {
    int (*count)();
    /** Report device `index` (< count()): one device() call, then its metric() calls. */
    void (*report)(int index, const espm_metric_sink_t *sink);
};
/** Register a source (static lifetime; up to 4). */
void espm_metrics_add_source(const espm_metric_source_t *source);
/** This device as one device() call, then its own values (uptime, memory, Wi-Fi) and the registry. */
void espm_metrics_own_report(const espm_metric_sink_t *sink);
/** The devices of all sources. */
int espm_metrics_remote_count();
void espm_metrics_remote_report(int index, const espm_metric_sink_t *sink);

// ---------------------------------------------------------------------------------------------
// Updates
// ---------------------------------------------------------------------------------------------

void espm_ota_init();
/** Look for an update now (the hub's provider, or the app for a hub). False: not now / not at all. */
bool espm_ota_check_now();

#if ESPM_HTTP
/** Tell the app what runs on `slot` and how an update goes (`downloading`, `installed`, `failed`, `running`). */
void espm_update_report(const char *slot, const char *state, int version, int running, const char *message);
#if ESPM_MATTER_OTA
/** A Matter update changed state (kOtaStateChanged): reported to the app. Matter task. */
void espm_ota_matter_event(const ChipDeviceEvent *event);
#endif
#endif

// ---------------------------------------------------------------------------------------------
// Boards the main board flashes over a wire (SlotDef.flashOverWire, espm_slotflash.cpp)
// ---------------------------------------------------------------------------------------------

#if ESPM_SLOTFLASH
/**
 * Wait until the main board is done flashing `slot` at boot (if its firmware changed). A plugin
 * calls this before it uses the wires to the board – the flasher needs them meanwhile.
 */
void espm_slot_wait(const char *slot);
#else
inline void espm_slot_wait(const char *) {}
#endif
