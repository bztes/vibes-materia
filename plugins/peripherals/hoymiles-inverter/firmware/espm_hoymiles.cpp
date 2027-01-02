// Peripheral "hoymiles-inverter": asks the inverter for its measurements every few seconds, like
// Hoymiles' own DTU, and shows them as a Matter Solar Power device. Over the API and
// the web interface its power can be limited.
#include "espm.h"
#include "espm_energy.h"
#include "espm_hoymiles.h"
#include "espm_hoymiles_proto.h"

#include <iterator>
#include <math.h>
#include <string>
#include <time.h>
#include <esp_log.h>
#include <esp_mac.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

using namespace esp_matter;
using namespace chip::app::Clusters;
using chip::app::AttributeValueEncoder;
using chip::app::ConcreteReadAttributePath;
namespace P = ElectricalPowerMeasurement;

static const char *TAG = "espm_hoymiles";

static const int64_t SECOND = 1000000;         // µs
static const int64_t POLL_US = 5 * SECOND;     // between two requests
static const int64_t SLEEP_US = 30 * SECOND;   // … at night
static const int64_t ONLINE_US = 120 * SECOND; // without an answer for longer: asleep
static const int64_t CLOCK_US = 60 * SECOND;   // how long to wait for the time from the network
static const int64_t LIMIT_US = 300 * SECOND;  // between two looks at the limit
static const int64_t SETTLE_US = 60 * SECOND;  // after a change the inverter still tells the old limit
static const int MAX_LIMIT = 2500;            // W, more than any model makes
static const int LIMIT_ROUNDS = 3;             // polls to try a new limit in

static std::string s_uid, s_name, s_serial, s_path;
static uint64_t s_inverter, s_dtu;
static const hoy_model_t *s_model;
static HoyRadio *s_radio; // null: the serial number is missing or wrong, see s_setup_problem
static const char *s_setup_problem;
static uint16_t s_endpoint, s_temperature;
static EspmEnergyAttrs *s_energy;

// Matter stack lock (also taken by the API):
static hoy_values_t s_values;     // last measurements; asleep: no power, the energy stays
static int64_t s_answered_at = 0; // µs, 0: never
static bool s_online = false;
static const char *s_radio_problem; // null: the radio works, as far as we know

/** The power limit, in W. */
enum limit_state_t { LIMIT_OK, LIMIT_PENDING, LIMIT_FAILED };
static double s_limit = NAN; // the inverter's, NAN: not known
static int s_rated = 0;      // rated power in W, 0: not known
static double s_wanted = 0;  // the new one
static bool s_permanent = false;
static limit_state_t s_limit_state = LIMIT_OK;
static unsigned s_limit_change = 0; // counts the requests: a newer one replaces one being sent

static TaskHandle_t s_task;

// ---------------------------------------------------------------------------------------------
// Matter
// ---------------------------------------------------------------------------------------------

static const uint16_t ACCURACY = 500; // 0.01 %

/** Matter reads the measurements from here, the energy from EspmEnergyAttrs. */
class SolarPowerAttrs : public chip::app::AttributeAccessInterface {
public:
    explicit SolarPowerAttrs(chip::EndpointId ep) : AttributeAccessInterface(chip::MakeOptional(ep), P::Id) {}
    CHIP_ERROR Read(const ConcreteReadAttributePath &path, AttributeValueEncoder &encoder) override
    {
        using T = P::MeasurementTypeEnum;
        struct Limit {
            T type;
            int64_t min, max;
        };
        static const Limit LIMITS[] = {{T::kActivePower, -5000000, 0},
                                       {T::kVoltage, 0, 500000},
                                       {T::kActiveCurrent, -30000, 0},
                                       {T::kFrequency, 0, 70000}};
        switch (path.mAttributeId) {
        case P::Attributes::PowerMode::Id: return encoder.Encode(P::PowerModeEnum::kAc);
        case P::Attributes::NumberOfMeasurementTypes::Id: return encoder.Encode((uint8_t)std::size(LIMITS));
        case P::Attributes::Accuracy::Id:
            return encoder.EncodeList([](const auto &list) -> CHIP_ERROR {
                for (const Limit &l : LIMITS) {
                    P::Structs::MeasurementAccuracyRangeStruct::Type range;
                    P::Structs::MeasurementAccuracyStruct::Type a;
                    espm_accuracy(a, range, l.type, l.min, l.max, ACCURACY);
                    ReturnErrorOnFailure(list.Encode(a));
                }
                return CHIP_NO_ERROR;
            });
        // Matter counts what a device gives as negative.
        case P::Attributes::ActivePower::Id: return espm_encode_milli(encoder, -s_values.power);
        case P::Attributes::ActiveCurrent::Id: return espm_encode_milli(encoder, -s_values.current);
        case P::Attributes::Voltage::Id: return espm_encode_milli(encoder, s_values.voltage);
        case P::Attributes::Frequency::Id: return espm_encode_milli(encoder, s_values.frequency);
        default: return CHIP_NO_ERROR; // revision and features: esp-matter's
        }
    }
};

static void create_endpoints()
{
    endpoint::solar_power::config_t solar;
    endpoint_t *ep = endpoint::solar_power::create(espm_node(), &solar, ENDPOINT_FLAG_NONE, nullptr);
    s_endpoint = endpoint::get_id(ep);
    cluster::electrical_power_measurement::attribute::create_frequency(cluster::get(ep, P::Id), nullable<int64_t>());
    s_energy = new EspmEnergyAttrs(s_endpoint, ACCURACY);
    auto &registry = chip::app::AttributeAccessInterfaceRegistry::Instance();
    if (!registry.Register(new SolarPowerAttrs(s_endpoint)) || !registry.Register(s_energy))
        ESP_LOGE(TAG, "Matter attributes not registered");

    endpoint::temperature_sensor::config_t temperature;
    s_temperature = endpoint::get_id(
        endpoint::temperature_sensor::create(espm_node(), &temperature, ENDPOINT_FLAG_NONE, nullptr));
}

static void report()
{
    static hoy_values_t shown; // what Matter was told last
    int status;
    double celsius;
    espm_locked([&] {
        auto changed = [](uint32_t id, double before, double now) {
            if (!espm_same(before, now)) MatterReportingAttributeChangeCallback(s_endpoint, P::Id, id);
        };
        changed(P::Attributes::ActivePower::Id, shown.power, s_values.power);
        changed(P::Attributes::ActiveCurrent::Id, shown.current, s_values.current);
        changed(P::Attributes::Voltage::Id, shown.voltage, s_values.voltage);
        changed(P::Attributes::Frequency::Id, shown.frequency, s_values.frequency);
        shown = s_values;
        s_energy->set(NAN, s_values.total, s_answered_at);
        using S = PowerSource::PowerSourceStatusEnum;
        status = (int)(!s_online ? S::kUnavailable : s_values.power > 0 ? S::kActive : S::kStandby);
        celsius = s_values.temperature;
    });
    espm_attr_update(s_endpoint, PowerSource::Id, PowerSource::Attributes::Status::Id, esp_matter_enum8(status));
    espm_attr_update(s_temperature, TemperatureMeasurement::Id, TemperatureMeasurement::Attributes::MeasuredValue::Id,
                     isnan(celsius) ? esp_matter_nullable_int16(nullable<int16_t>())
                                    : esp_matter_nullable_int16((int16_t)lround(celsius * 100)));
}

static void metrics(const hoy_values_t &v)
{
    char labels[48];
    snprintf(labels, sizeof(labels), "sensor=%s", s_uid.c_str());
    auto set = [&](const char *name, const char *unit, double x, espm_metric_kind_t kind = ESPM_GAUGE) {
        if (!isnan(x)) espm_metric_set(name, labels, unit, x, kind);
    };
    set("power", "W", 0 - v.power); // as in Matter: negative is given
    set("energy_exported", "kWh", v.total / 1000, ESPM_COUNTER);
    set("voltage", "V", v.voltage);
    set("current", "A", v.current);
    set("frequency", "Hz", v.frequency);
    set("temperature", "Cel", v.temperature);
    for (int i = 0; i < v.panels; i++) {
        snprintf(labels, sizeof(labels), "sensor=%s,panel=%d", s_uid.c_str(), i + 1);
        set("panel_power", "W", v.panel_power[i]);
    }
}

// ---------------------------------------------------------------------------------------------
// Reading
// ---------------------------------------------------------------------------------------------

/** Collect parts until the answer is complete or `ms` have passed. */
static void listen(HoyAnswer &answer, int ms)
{
    uint8_t frame[HOY_MAX_FRAME];
    const int64_t end = esp_timer_get_time() + ms * 1000LL;
    while (esp_timer_get_time() < end) {
        if (const size_t n = s_radio->receive(frame)) {
            answer.add(frame, n);
            if (!answer.missing()) return;
        } else {
            vTaskDelay(1);
        }
    }
}

/**
 * The inverter sets its clock by our requests and starts "today" anew at midnight. Without a time
 * from the network (e.g. Thread without internet) any plausible one does: only "today" is off then.
 */
static uint32_t clock_time()
{
    return espm_time_valid() ? time(nullptr) : 1767268800 + esp_timer_get_time() / SECOND;
}

/** Ask for data, and again for what got lost. `reached`: how far the best request got. */
static HoyAnswer ask(hoy_data_t what, hoy_sent_t *reached = nullptr)
{
    uint8_t frame[HOY_MAX_FRAME];
    const size_t n = hoy_request_data(frame, s_inverter, s_dtu, what, clock_time());
    HoyAnswer answer(s_inverter, frame[0]);
    for (int tries = 0; tries < 5 && answer.empty(); tries++) {
        const hoy_sent_t sent = s_radio->send(frame, n);
        if (reached && sent > *reached) *reached = sent;
        listen(answer, 500);
    }
    for (int tries = 0; tries < 5 && !answer.empty() && answer.missing(); tries++) {
        s_radio->send(frame, hoy_request_part(frame, s_inverter, s_dtu, answer.missing()));
        listen(answer, 100);
    }
    return answer;
}

/** Send a new limit, or look at the current one now and then. The inverter has just answered. */
static void update_limit()
{
    static int64_t read_at = 0; // µs, when to read it next
    static unsigned change = 0;
    static int rounds = 0;
    // Once: the rated power, the inverter tells its limit only in % of it.
    static int asked = 0;
    if (!s_rated && asked < 5) {
        const HoyAnswer answer = ask(HOY_HARDWARE);
        int rated;
        if (answer.decode_rated(rated)) {
            asked = 5;
            espm_locked([&] { s_rated = rated; });
            if (!rated) ESP_LOGW(TAG, "Unknown hardware: the current limit can't be shown");
        } else {
            asked++;
        }
    }
    double wanted;
    bool permanent, pending;
    espm_locked([&] {
        pending = s_limit_state == LIMIT_PENDING;
        wanted = s_wanted;
        permanent = s_permanent;
        if (change != s_limit_change) rounds = 0;
        change = s_limit_change;
    });
    if (pending) {
        uint8_t frame[HOY_MAX_FRAME];
        const size_t n = hoy_request_limit(frame, s_inverter, s_dtu, *s_model, wanted, permanent);
        HoyAnswer answer(s_inverter, frame[0]);
        s_radio->send(frame, n);
        listen(answer, 2000);
        const bool ok = !answer.empty();
        rounds++;
        espm_locked([&] {
            if (ok) s_limit = wanted;
            if (change == s_limit_change && (ok || rounds >= LIMIT_ROUNDS)) s_limit_state = ok ? LIMIT_OK : LIMIT_FAILED;
        });
        if (ok) ESP_LOGI(TAG, "Limit set to %.1f W", wanted);
        else ESP_LOGW(TAG, "Limit not confirmed");
        read_at = esp_timer_get_time() + SETTLE_US;
    } else if (esp_timer_get_time() >= read_at) {
        const HoyAnswer answer = ask(HOY_LIMIT);
        double percent;
        const bool ok = answer.decode_limit(percent);
        if (ok && s_rated)
            espm_locked([&] {
                // In steps of 0.1 %: the limit we set comes back a little off.
                const double limit = percent / 100 * s_rated;
                if (!(fabs(s_limit - limit) <= s_rated / 1000.0)) s_limit = round(limit);
            });
        read_at = esp_timer_get_time() + (ok ? LIMIT_US : SETTLE_US);
    }
}

/** What an unanswered request tells about the radio; null: nothing, the inverter may just sleep. */
static const char *radio_problem(hoy_sent_t reached)
{
    switch (reached) {
    case HOY_NOT_SENT: return "the radio module doesn't send: check its enable wire (CE / FCSB) and its power supply";
    case HOY_HEARD: return "the inverter hears us, but its answers don't arrive: move the radio module closer to it";
    default: return nullptr;
    }
}

static void task(void *)
{
    while (!espm_time_valid() && esp_timer_get_time() < CLOCK_US) vTaskDelay(pdMS_TO_TICKS(500));
    int power = 0, unanswered = 0;
    for (;;) {
        // Setting the module up again helps if it lost its power.
        if (!s_answered_at || unanswered) {
            const bool ok = s_radio->begin();
            if (!ok) {
                static const char *const PROBLEM = "the radio module doesn't answer: check the wiring";
                espm_locked([&] { s_radio_problem = PROBLEM; });
                ESP_LOGE(TAG, "%s", PROBLEM);
                vTaskDelay(pdMS_TO_TICKS(10000));
                continue;
            }
            s_radio->power(power);
        }
        const int64_t started = esp_timer_get_time();
        if (!s_online) s_radio->wake();
        hoy_values_t v;
        hoy_sent_t reached = HOY_NOT_SENT;
        const HoyAnswer answer = ask(HOY_VALUES, &reached);
        const bool answered = answer.decode(*s_model, v);
        const char *problem = answer.missing() ? radio_problem(reached) : nullptr; // with little sun answers are short
        if (problem) ESP_LOGW(TAG, "%s", problem);
        const int64_t now = esp_timer_get_time();
        bool changed = answered;
        espm_locked([&] {
            s_radio_problem = problem;
            if (answered) {
                // Waking up, the inverter may say 0 for a moment; the meter never runs backwards.
                if (s_values.total > v.total) v.total = s_values.total;
                s_values = v;
                s_answered_at = now;
                s_online = true;
            } else if (s_online && now - s_answered_at > ONLINE_US) {
                // No sun: it makes nothing and switches its radio off.
                hoy_values_t asleep;
                asleep.power = asleep.current = 0;
                asleep.total = s_values.total;
                s_values = asleep;
                s_online = false;
                s_limit = NAN; // one that isn't permanent ends here
                if (s_limit_state == LIMIT_PENDING) s_limit_state = LIMIT_FAILED;
                changed = true;
                ESP_LOGI(TAG, "%s sleeps", s_name.c_str());
            }
            v = s_values;
        });
        if (changed) {
            metrics(v);
            report();
        }
        if (answered) update_limit();
        // As much transmit power as it takes.
        unanswered = answered ? 0 : unanswered + 1;
        if (!answered) power = (power + 1) % HoyRadio::POWERS;
        // After a start, try all levels at the normal pace before assuming that it sleeps.
        const bool awake = s_online || (!s_answered_at && unanswered <= 2 * HoyRadio::POWERS);
        const int64_t rest = started + (awake ? POLL_US : SLEEP_US) - esp_timer_get_time();
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(rest > 100000 ? rest / 1000 : 100)); // or a new limit
    }
}

// ---------------------------------------------------------------------------------------------

#if ESPM_HTTP
static esp_err_t get_state(httpd_req_t *req)
{
    hoy_values_t v;
    int64_t at;
    bool online;
    const char *radio;
    double limit;
    int rated;
    limit_state_t limit_state;
    espm_locked([&] {
        v = s_values;
        at = s_answered_at;
        online = s_online;
        radio = s_radio_problem;
        limit = s_limit;
        rated = s_rated;
        limit_state = s_limit_state;
    });
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "uid", s_uid.c_str());
    cJSON_AddStringToObject(json, "peripheral", "hoymiles-inverter");
    cJSON_AddStringToObject(json, "name", s_name.c_str());
    cJSON_AddStringToObject(json, "serial", s_serial.c_str());
    if (s_model) cJSON_AddStringToObject(json, "model", s_model->name);
    cJSON_AddBoolToObject(json, "online", online);
    espm_json_number(json, "power", v.power, 10);
    espm_json_number(json, "energy", v.total / 1000, 1000);
    espm_json_number(json, "today", v.today / 1000, 1000);
    espm_json_number(json, "voltage", v.voltage, 10);
    espm_json_number(json, "current", v.current, 100);
    espm_json_number(json, "frequency", v.frequency, 100);
    espm_json_number(json, "temperature", v.temperature, 10);
    if (v.panels) {
        cJSON *panels = cJSON_AddArrayToObject(json, "panels");
        for (int i = 0; i < v.panels; i++) cJSON_AddItemToArray(panels, cJSON_CreateNumber(round(v.panel_power[i] * 10) / 10));
    }
    static const char *const STATES[] = {"ok", "pending", "failed"};
    if (rated) cJSON_AddNumberToObject(json, "rated", rated);
    espm_json_number(json, "limit", limit, 10);
    cJSON_AddStringToObject(json, "limitState", STATES[limit_state]);
    if (at) cJSON_AddNumberToObject(json, "age", (esp_timer_get_time() - at) / SECOND);
    const char *problem = s_setup_problem ? s_setup_problem
                          : radio ? radio
                          : !at   ? "no answer from the inverter yet: it only answers while the sun shines and within radio range"
                                  : nullptr;
    if (problem) cJSON_AddStringToObject(json, "problem", problem);
    return espm_send_json(req, json);
}

/** A new power limit: sent by the task, `limitState` tells how it went. */
static esp_err_t post_state(httpd_req_t *req)
{
    cJSON *body = espm_read_json(req);
    if (!body) return ESP_FAIL;
    const cJSON *limit = cJSON_GetObjectItem(body, "limit"), *permanent = cJSON_GetObjectItem(body, "permanent");
    int max;
    espm_locked([&] { max = s_rated ? s_rated : MAX_LIMIT; });
    const bool valid = cJSON_IsNumber(limit) && limit->valuedouble >= 0 && limit->valuedouble <= max &&
                       (!permanent || cJSON_IsBool(permanent));
    const double watts = valid ? limit->valuedouble : 0;
    const bool keep = cJSON_IsTrue(permanent);
    cJSON_Delete(body);
    if (!valid) return espm_send_error(req, 400, "limit must be watts, from 0 to the rated power; permanent true or false");
    bool online;
    espm_locked([&] {
        online = s_online;
        if (!online) return;
        s_wanted = watts;
        s_permanent = keep;
        s_limit_state = LIMIT_PENDING;
        s_limit_change++;
    });
    if (!online) return espm_send_error(req, 409, "the inverter doesn't answer: it sleeps without sun");
    xTaskNotifyGive(s_task);
    return espm_send_ok(req);
}
#endif

void espm_hoymiles_init(const char *uid, const char *name, const char *serial, bool sub_ghz,
                        const hoy_pins_t &pins)
{
    s_uid = uid;
    s_name = name;
    s_serial = serial;
    s_path = "/api/v1/peripherals/" + s_uid;
    s_inverter = hoy_serial(serial);
    s_model = hoy_model(s_inverter);

    // Our own serial number: 8 decimal digits from the MAC address, different on every device.
    uint8_t mac[8] = {};
    esp_read_mac(mac, ESP_MAC_BASE);
    uint32_t n = (uint32_t)mac[2] << 24 | mac[3] << 16 | mac[4] << 8 | mac[5];
    s_dtu = 8;
    for (int i = 0; i < 7; i++, n /= 10) s_dtu = s_dtu << 4 | n % 10;

    create_endpoints();
    // The serial number can be changed on the device: it may not fit the module.
    if (!serial[0]) s_setup_problem = "no serial number: enter the inverter's in the settings";
    else if (!s_model) s_setup_problem = "the serial number is not one of a supported inverter";
    else if (s_model->sub_ghz != sub_ghz)
        s_setup_problem = sub_ghz ? "this serial number is of an HM or HERF inverter, the firmware is for HMS and HMT"
                                  : "this serial number is of an HMS or HMT inverter, the firmware is for HM and HERF";
    if (s_setup_problem) ESP_LOGE(TAG, "%s", s_setup_problem);
    else
        s_radio = sub_ghz ? hoy_radio_cmt2300(pins, s_inverter, s_dtu) : hoy_radio_nrf24(pins, s_inverter, s_dtu);
#if ESPM_HTTP
    espm_route(HTTP_GET, s_path.c_str(), get_state, ESPM_ADMIN);
    espm_route(HTTP_POST, s_path.c_str(), post_state, ESPM_ADMIN);
#endif
    ESP_LOGI(TAG, "%s: %s, endpoint %d", name, s_model ? s_model->name : "unknown model", s_endpoint);
}

void espm_hoymiles_start()
{
    // Above the network tasks: the nRF24 hops every 5 ms.
    if (s_radio) xTaskCreate(task, "espm_hoymiles", 5120, nullptr, 10, &s_task);
}
