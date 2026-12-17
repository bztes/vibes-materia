// Scenes: named states of several endpoints ("Movie night"), set at once from
// the dashboard or by automations. Activate only, like Matter's RecallScene; a scene counts as
// active while all its members are as it sets them.
//
// Every account makes its own and shares it (`s<id>`, espm_perm_t): view, run or edit; its
// owner and accounts with the scenes capability have full access. A scene runs with the access of
// whoever runs it, skipping endpoints they may not control. Each scene is a JSON document
// in NVS (`s<id>`), so new member fields (e.g. setpoints) need no migration. Stack lock held throughout.
#include "espm.h"
#include "espm_automations.h"
#include "espm_controller.h"

#include <math.h>
#include <string.h>
#include <vector>
#include <algorithm>
#include <esp_log.h>
#include <nvs.h>
#include <app-common/zap-generated/cluster-objects.h>
#include <esp_matter_controller_cluster_command.h>

using namespace esp_matter;
using namespace chip::app::Clusters;

static const char *TAG = "espm_scenes";
static const char *NS = "espm_scenes";

static constexpr size_t MAX_SCENES = 16;
static constexpr size_t MAX_MEMBERS = 12;
static constexpr int NAME_LEN = 32;
/** Transitions in 1/10 s: a short fade instead of a hard switch. */
static constexpr int TRANSITION = 5;

struct Member {
    uint64_t node;
    uint16_t ep;
    bool on;
    uint8_t level;   // 1–254, 0: leave it
    uint16_t mireds; // 0: leave it
};

struct Scene {
    uint16_t id;
    char name[NAME_LEN];
    std::vector<Member> members;
};

static std::vector<Scene> s_scenes;
static uint16_t s_next_id = 1;

static Scene *find(uint16_t id)
{
    for (auto &s : s_scenes)
        if (s.id == id) return &s;
    return nullptr;
}

/** The scene's NVS key, also its resource (access list). */
static void key_of(uint16_t id, char *key) { snprintf(key, 8, "s%u", id); }

espm_perm_t espm_scene_access(int user, uint16_t id)
{
    if (!find(id)) return ESPM_PERM_NONE;
    if (user == 0) return ESPM_PERM_FULL;
#if ESPM_HTTP
    char res[8];
    key_of(id, res);
    return espm_access(user, res);
#else
    return ESPM_PERM_NONE;
#endif
}

bool espm_scene_usable(int user, uint16_t id) { return espm_perm_has(espm_scene_access(user, id), ESPM_PERM_RUN); }

// ---------------------------------------------------------------------------------------------
// JSON and persistence: one document per scene
// ---------------------------------------------------------------------------------------------

static bool get_uint(cJSON *o, const char *key, double max, uint64_t &out)
{
    cJSON *v = cJSON_GetObjectItem(o, key);
    if (!cJSON_IsNumber(v) || v->valuedouble < 0 || v->valuedouble > max) return false;
    out = (uint64_t)v->valuedouble;
    return true;
}

static cJSON *scene_json(const Scene &s)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "id", s.id);
    cJSON_AddStringToObject(o, "name", s.name);
    cJSON *list = cJSON_AddArrayToObject(o, "members");
    for (auto &m : s.members) {
        cJSON *mo = cJSON_CreateObject();
        cJSON_AddNumberToObject(mo, "node", (double)m.node);
        cJSON_AddNumberToObject(mo, "endpoint", m.ep);
        cJSON_AddBoolToObject(mo, "on", m.on);
        if (m.level) cJSON_AddNumberToObject(mo, "level", m.level);
        if (m.mireds) cJSON_AddNumberToObject(mo, "colorTemperature", m.mireds);
        cJSON_AddItemToArray(list, mo);
    }
    return o;
}

static const char *parse_members(cJSON *list, std::vector<Member> &out)
{
    if (!cJSON_IsArray(list) || !cJSON_GetArraySize(list)) return "members: at least one";
    if (cJSON_GetArraySize(list) > (int)MAX_MEMBERS) return "members: at most 12";
    out.clear();
    cJSON *item;
    cJSON_ArrayForEach(item, list)
    {
        Member m = {};
        uint64_t n;
        if (!get_uint(item, "node", 1e15, m.node) || !get_uint(item, "endpoint", 0xFFFE, n))
            return "a member needs node and endpoint";
        m.ep = n;
        for (auto &o : out)
            if (o.node == m.node && o.ep == m.ep) return "an endpoint is in the scene twice";
        m.on = !cJSON_IsFalse(cJSON_GetObjectItem(item, "on"));
        if (cJSON_GetObjectItem(item, "level")) {
            if (!get_uint(item, "level", 254, n) || !n) return "level: 1–254";
            m.level = n;
        }
        if (cJSON_GetObjectItem(item, "colorTemperature")) {
            if (!get_uint(item, "colorTemperature", 1000, n) || n < 50) return "colorTemperature: 50–1000 mireds";
            m.mireds = n;
        }
        out.push_back(m);
    }
    return nullptr;
}

/** ESP_ERR_NVS_NOT_ENOUGH_SPACE: the hub's storage is full (espm_nvs_fits). */
static esp_err_t save(const Scene &s)
{
    cJSON *json = scene_json(s);
    char *text = cJSON_PrintUnformatted(json), key[8];
    cJSON_Delete(json);
    if (!text) return ESP_ERR_NO_MEM;
    key_of(s.id, key);
    nvs_handle_t h;
    esp_err_t err = nvs_open(NS, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = espm_nvs_fits(h, key, strlen(text) + 1) ? nvs_set_str(h, key, text) : ESP_ERR_NVS_NOT_ENOUGH_SPACE;
        if (err == ESP_OK) err = nvs_set_u16(h, "next", s_next_id);
        if (err == ESP_OK) err = nvs_commit(h);
        nvs_close(h);
    }
    cJSON_free(text);
    if (err != ESP_OK) ESP_LOGE(TAG, "Saving scene %u failed: %s", s.id, esp_err_to_name(err));
    return err;
}

static void erase(uint16_t id)
{
    char key[8];
    key_of(id, key);
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_erase_key(h, key);
    nvs_commit(h);
    nvs_close(h);
}

static bool parse_scene(const char *text, Scene &s)
{
    cJSON *o = cJSON_Parse(text);
    if (!o) return false;
    uint64_t n;
    bool ok = get_uint(o, "id", 0xFFFF, n);
    s.id = n;
    strlcpy(s.name, cJSON_GetStringValue(cJSON_GetObjectItem(o, "name")) ?: "", sizeof(s.name));
    // A scene whose devices were all removed has no members – keep it.
    cJSON *members = cJSON_GetObjectItem(o, "members");
    ok = ok && (!cJSON_GetArraySize(members) || !parse_members(members, s.members));
    cJSON_Delete(o);
    return ok;
}

void espm_scenes_start()
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) return;
    nvs_get_u16(h, "next", &s_next_id);
    nvs_iterator_t it = nullptr;
    esp_err_t res = nvs_entry_find(NVS_DEFAULT_PART_NAME, NS, NVS_TYPE_STR, &it);
    while (res == ESP_OK) {
        nvs_entry_info_t info;
        nvs_entry_info(it, &info);
        size_t len = 0;
        if (nvs_get_str(h, info.key, nullptr, &len) == ESP_OK && len) {
            std::vector<char> text(len);
            Scene s = {};
            if (nvs_get_str(h, info.key, text.data(), &len) == ESP_OK && parse_scene(text.data(), s))
                s_scenes.push_back(std::move(s));
            else ESP_LOGW(TAG, "Skipping unreadable scene %s", info.key);
        }
        res = nvs_entry_next(&it);
    }
    nvs_release_iterator(it);
    nvs_close(h);
    for (auto &s : s_scenes)
        if (s.id >= s_next_id) s_next_id = s.id + 1;
    std::sort(s_scenes.begin(), s_scenes.end(), [](const Scene &a, const Scene &b) { return a.id < b.id; });
    ESP_LOGI(TAG, "%u scenes", (unsigned)s_scenes.size());
}

void espm_scenes_node_removed(uint64_t node)
{
    for (auto &s : s_scenes) {
        auto before = s.members.size();
        s.members.erase(std::remove_if(s.members.begin(), s.members.end(), [&](const Member &m) { return m.node == node; }),
                        s.members.end());
        if (s.members.size() != before) save(s);
    }
}

// ---------------------------------------------------------------------------------------------
// Running scenes
// ---------------------------------------------------------------------------------------------

static void send(const Member &m, uint32_t cluster, uint32_t command, const char *data = nullptr)
{
    esp_err_t err = controller::send_invoke_cluster_command(m.node, m.ep, cluster, command, data);
    if (err != ESP_OK)
        ESP_LOGW(TAG, "Command 0x%lx/0x%lx to node 0x%llx/%u failed: %s", (unsigned long)cluster,
                 (unsigned long)command, (unsigned long long)m.node, m.ep, esp_err_to_name(err));
}

/** Bring the endpoint to how the member sets it. */
static void apply(const Member &m)
{
    char data[80];
    if (!m.on) return send(m, OnOff::Id, OnOff::Commands::Off::Id);
    // ExecuteIfOff, so the color is right when the light comes on.
    if (m.mireds) {
        snprintf(data, sizeof(data), "{\"0:U16\":%u,\"1:U16\":%d,\"2:U8\":1,\"3:U8\":1}", m.mireds, TRANSITION);
        send(m, ColorControl::Id, ColorControl::Commands::MoveToColorTemperature::Id, data);
    }
    if (m.level) {
        snprintf(data, sizeof(data), "{\"0:U8\":%u,\"1:U16\":%d,\"2:U8\":0,\"3:U8\":0}", m.level, TRANSITION);
        send(m, LevelControl::Id, LevelControl::Commands::MoveToLevelWithOnOff::Id, data);
    } else {
        send(m, OnOff::Id, OnOff::Commands::On::Id);
    }
}

/** The endpoint is as the member sets it (unknown: not). */
static bool matches(const Member &m)
{
    float v;
    if (!espm_controller_value(m.node, m.ep, "on", &v) || (v != 0) != m.on) return false;
    if (!m.on) return true;
    // Some slack: devices round levels and mireds.
    if (m.level && (!espm_controller_value(m.node, m.ep, "level", &v) || fabsf(v - m.level) > 3)) return false;
    if (m.mireds && (!espm_controller_value(m.node, m.ep, "colorTemperature", &v) || fabsf(v - m.mireds) > 5))
        return false;
    return true;
}

static bool is_active(const Scene &s)
{
    return !s.members.empty() && std::all_of(s.members.begin(), s.members.end(), matches);
}

int espm_scene_run(uint16_t id, int user)
{
    Scene *s = find(id);
    if (!s || !espm_scene_usable(user, id)) return -1;
    int skipped = 0;
    for (size_t i = 0; i < s->members.size(); i++) {
        const Member &m = s->members[i];
        if (!espm_auto_allowed(user, m.node, m.ep, ESPM_PERM_RUN)) {
            skipped++;
            continue;
        }
        apply(m);
    }
    ESP_LOGI(TAG, "Scene %u activated (%d endpoints skipped)", id, skipped);
    return skipped;
}

// ---------------------------------------------------------------------------------------------
// REST API (every account: the scenes it may see)
// ---------------------------------------------------------------------------------------------

#if ESPM_HTTP
/** The scene of `/api/v1/controller/scenes/<id>[/…]` if the caller may do `need` with it. */
static Scene *find_visible(httpd_req_t *req, espm_perm_t need)
{
    const char *p = req->uri + strlen("/api/v1/controller/scenes/");
    Scene *s = find((uint16_t)strtoul(p, nullptr, 10));
    return s && espm_perm_has(espm_scene_access(espm_caller_owner(), s->id), need) ? s : nullptr;
}

static esp_err_t list(httpd_req_t *req)
{
    cJSON *json = cJSON_CreateObject();
    cJSON *scenes = cJSON_AddArrayToObject(json, "scenes");
    const int me = espm_caller_owner();
    espm_locked([&] {
        for (const Scene &s : s_scenes) {
            if (!espm_scene_access(me, s.id)) continue;
            cJSON *o = scene_json(s);
            char res[8];
            key_of(s.id, res);
            espm_resource_json(o, res);
            cJSON_AddBoolToObject(o, "active", is_active(s));
            cJSON_AddItemToArray(scenes, o);
        }
    });
    cJSON_AddNumberToObject(json, "max", MAX_SCENES);
    return espm_send_json(req, json);
}

/** Name and members from a request (missing ones stay); 400 text or null. */
static const char *apply_body(cJSON *body, Scene &s, bool create)
{
    cJSON *name = cJSON_GetObjectItem(body, "name"), *members = cJSON_GetObjectItem(body, "members");
    if (name || create) {
        if (!cJSON_IsString(name) || !name->valuestring[0] || strlen(name->valuestring) >= NAME_LEN)
            return "name: 1–31 characters";
        strlcpy(s.name, name->valuestring, sizeof(s.name));
    }
    if (members || create)
        if (const char *err = parse_members(members, s.members)) return err;
    return nullptr;
}

static const char *forbidden(const Scene &s, int user)
{
    for (auto &m : s.members) {
        if (!espm_auto_allowed(user, m.node, m.ep, ESPM_PERM_RUN)) return "you may not control a device of the scene";
        if (!espm_controller_has_endpoint(m.node, m.ep)) return "no such device";
    }
    return nullptr;
}

static esp_err_t add(httpd_req_t *req)
{
    cJSON *body = espm_read_json(req);
    if (!body) return ESP_FAIL;
    Scene s = {};
    const int owner = espm_caller_owner();
    const char *err = apply_body(body, s, true);
    cJSON_Delete(body);
    if (err) return espm_send_error(req, 400, err);
    int status = 0;
    espm_locked([&] {
        if ((err = forbidden(s, owner))) status = 403;
        else if (s_scenes.size() >= MAX_SCENES) {
            status = 409;
            err = "too many scenes";
        } else if (!espm_resource_room(owner)) {
            status = 409;
            err = ESPM_NO_SHARE_ROOM;
        } else {
            s.id = s_next_id++;
            if (!s_next_id) s_next_id = 1;
            if (esp_err_t e = save(s)) {
                err = espm_save_problem(e, status);
            } else {
                s_scenes.push_back(s);
            }
        }
    });
    if (err) return espm_send_error(req, status, err);
    char res[8];
    key_of(s.id, res);
    espm_resource_created(res, owner);
    cJSON *json = cJSON_CreateObject();
    cJSON_AddBoolToObject(json, "ok", true);
    cJSON_AddNumberToObject(json, "id", s.id);
    return espm_send_json(req, json);
}

static esp_err_t change(httpd_req_t *req)
{
    cJSON *body = espm_read_json(req);
    if (!body) return ESP_FAIL;
    const char *err = nullptr;
    int status = 400;
    const bool edits = cJSON_GetObjectItem(body, "name") || cJSON_GetObjectItem(body, "members");
    espm_locked([&] {
        Scene *s = find_visible(req, ESPM_PERM_VIEW);
        if (!s) {
            status = 404;
            err = "no such scene";
            return;
        }
        if (edits && !espm_perm_has(espm_scene_access(espm_caller_owner(), s->id), ESPM_PERM_EDIT)) {
            status = 403;
            err = "you may not change this scene";
            return;
        }
        Scene changed = *s;
        if ((err = apply_body(body, changed, false))) return;
        if (cJSON_GetObjectItem(body, "members")) {
            if ((err = forbidden(changed, espm_caller_owner()))) {
                status = 403;
                return;
            }
        }
        char res[8];
        key_of(s->id, res);
        if ((err = espm_resource_apply(res, body, status))) return;
        if (!edits) return;
        if (esp_err_t e = save(changed)) {
            err = espm_save_problem(e, status);
            return;
        }
        *s = std::move(changed);
    });
    cJSON_Delete(body);
    return err ? espm_send_error(req, status, err) : espm_send_ok(req);
}

/** POST /api/v1/controller/scenes/<id>/activate */
static esp_err_t run(httpd_req_t *req)
{
    if (strcmp(strrchr(req->uri, '/') + 1, "activate")) return espm_send_error(req, 404, "activate");
    const int me = espm_caller_owner();
    int skipped = espm_locked([&] {
        Scene *s = find_visible(req, ESPM_PERM_RUN);
        return s ? espm_scene_run(s->id, me) : -1;
    });
    if (skipped < 0) return espm_send_error(req, 404, "no such scene");
    cJSON *json = cJSON_CreateObject();
    cJSON_AddBoolToObject(json, "ok", true);
    cJSON_AddNumberToObject(json, "skipped", skipped);
    return espm_send_json(req, json);
}

static esp_err_t remove(httpd_req_t *req)
{
    int id = espm_locked([&] {
        Scene *s = find_visible(req, ESPM_PERM_VIEW);
        if (!s) return -1;
        if (!espm_perm_has(espm_scene_access(espm_caller_owner(), s->id), ESPM_PERM_OWN)) return -2;
        const int removed = s->id;
        erase(s->id);
        s_scenes.erase(s_scenes.begin() + (s - s_scenes.data()));
        return removed;
    });
    if (id == -2) return espm_send_error(req, 403, "only its owner can delete it");
    if (id < 0) return espm_send_error(req, 404, "no such scene");
    char res[8];
    key_of((uint16_t)id, res);
    espm_resource_removed(res);
    return espm_send_ok(req);
}

struct SceneRoutes {
    SceneRoutes()
    {
        espm_route(HTTP_GET, "/api/v1/controller/scenes", list, ESPM_ACCOUNT);
        espm_route(HTTP_POST, "/api/v1/controller/scenes", add, ESPM_ACCOUNT);
        espm_route(HTTP_POST, "/api/v1/controller/scenes/*", run, ESPM_ACCOUNT);
        espm_route(HTTP_PUT, "/api/v1/controller/scenes/*", change, ESPM_ACCOUNT);
        espm_route(HTTP_DELETE, "/api/v1/controller/scenes/*", remove, ESPM_ACCOUNT);
    }
};
static SceneRoutes s_routes;
#endif
