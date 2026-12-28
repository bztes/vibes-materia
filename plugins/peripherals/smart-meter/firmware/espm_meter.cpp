// Peripheral "smart-meter": an electricity meter as a Matter Electrical Meter. Whatever the meter's
// interface, it ends in espm_meter_values_t: pulses are counted here, serial data goes through
// EspmMeterDecoder. The line's speed, polarity and protocol are found by trying.
#include "espm.h"
#include "espm_meter.h"
#include "espm_meter_decode.h"

#include <math.h>
#include <string.h>
#include <string>
#include <vector>
#include <driver/gpio.h>
#include <driver/uart.h>
#include <esp_log.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <mbedtls/aes.h>
#include <nvs.h>
#include <soc/soc_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <app/AttributeAccessInterface.h>
#include <app/AttributeAccessInterfaceRegistry.h>
#include <app/EventLogging.h>
#include <app/reporting/reporting.h>

using namespace esp_matter;
using namespace chip::app::Clusters;
using chip::app::AttributeValueEncoder;
using chip::app::ConcreteReadAttributePath;

static const char *TAG = "espm_meter";
static const char *NVS_NS = "espm_meter";

static const int64_t SECOND = 1000000;               // µs
static const int64_t STALE_US = 90 * SECOND;         // no telegram for this long: offline
static const int64_t LOST_US = 120 * SECOND;         // … search for the line's settings again
static const int64_t SAVE_US = 600 * SECOND;         // counted energy to flash (wear)
static const int64_t EVENT_US = 900 * SECOND;        // CumulativeEnergyMeasured event

/** Serial settings. 7E1 is read as 8N1, the decoder checks the parity. */
struct Format {
    const char *id, *label;
    int baud;
    bool even;
    bool request; // the meter only answers (IEC 62056-21 mode A–C)
};
static const Format FORMATS[] = {
    {"9600n", "9600 8N1", 9600, false, false},       {"115200n", "115200 8N1", 115200, false, false},
    {"2400e", "2400 8E1", 2400, true, false},        {"2400n", "2400 8N1", 2400, false, false},
    {"38400n", "38400 8N1", 38400, false, false},    {"19200n", "19200 8N1", 19200, false, false},
    {"1200n", "1200 8N1", 1200, false, false},       {"300n", "300 8N1", 300, false, false},
    {"request", "on request", 300, false, true},
};
/** What to try on which interface, the usual ones first. */
static const char *const TRY_IR[] = {"9600n", "request", "2400n", "19200n", "300n", nullptr};
static const char *const TRY_P1[] = {"115200n", "9600n", "38400n", "2400e", "2400n", nullptr};
static const char *const TRY_MBUS[] = {"2400e", "2400n", "9600n", "115200n", "19200n", nullptr};
static const char *const TRY_TIC[] = {"1200n", "9600n", nullptr};

struct Meter;

/** Matter reads the measurements from here (esp-matter has no storage for them). */
class PowerAttrs : public chip::app::AttributeAccessInterface {
public:
    PowerAttrs(chip::EndpointId ep, Meter &m)
        : AttributeAccessInterface(chip::MakeOptional(ep), ElectricalPowerMeasurement::Id), m_meter(m)
    {
    }
    CHIP_ERROR Read(const ConcreteReadAttributePath &path, AttributeValueEncoder &encoder) override;

private:
    Meter &m_meter;
};
class EnergyAttrs : public chip::app::AttributeAccessInterface {
public:
    EnergyAttrs(chip::EndpointId ep, Meter &m)
        : AttributeAccessInterface(chip::MakeOptional(ep), ElectricalEnergyMeasurement::Id), m_meter(m)
    {
    }
    CHIP_ERROR Read(const ConcreteReadAttributePath &path, AttributeValueEncoder &encoder) override;

private:
    Meter &m_meter;
};

struct Meter {
    espm_meter_cfg_t cfg;
    std::string path;
    uint16_t endpoint = 0;

    // s_lock:
    espm_meter_values_t values;
    int64_t at = 0; // µs of the last telegram, 0: none

    // Matter stack lock: what Matter reads.
    double power = NAN, imported = NAN, exported = NAN;
    int64_t measured_at = 0;

    // Publishing task.
    int64_t published_at = 0, event_at = 0;

    // Serial.
    EspmMeterDecoder *decoder = nullptr;
    int port = -1;
    const Format *format = nullptr; // in use
    bool found = false;             // … and right
    unsigned bytes = 0;
    const char *error = nullptr;

    // Pulses. s_lock:
    uint32_t count = 0;
    int64_t pulse_at = 0, edge_at = 0;
    double energy = 0; // Wh on the meter
    bool unsaved = false;
    // Publishing task:
    uint32_t counted = 0;
    int64_t counted_at = 0, saved_at = 0;
};
static std::vector<Meter *> s_meters;
/** Not in Meter: that may be in PSRAM, where a spinlock can't be. */
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

// ---------------------------------------------------------------------------------------------
// Matter
// ---------------------------------------------------------------------------------------------

/** What measured (or `kElectricalEnergy`): a class 1 meter, ±1 %. `range` must outlive the struct. */
template <typename Accuracy, typename Range, typename Type>
static void accuracy(Accuracy &a, Range &range, Type type, int64_t min, int64_t max)
{
    range.rangeMin = min;
    range.rangeMax = max;
    range.percentMax.SetValue(100); // 0.01 %
    a.measurementType = type;
    a.measured = true;
    a.minMeasuredValue = min;
    a.maxMeasuredValue = max;
    a.accuracyRanges = {&range, 1};
}

CHIP_ERROR PowerAttrs::Read(const ConcreteReadAttributePath &path, AttributeValueEncoder &encoder)
{
    namespace P = ElectricalPowerMeasurement;
    switch (path.mAttributeId) {
    case P::Attributes::PowerMode::Id: return encoder.Encode(P::PowerModeEnum::kAc);
    case P::Attributes::NumberOfMeasurementTypes::Id: return encoder.Encode((uint8_t)1);
    case P::Attributes::Accuracy::Id:
        return encoder.EncodeList([](const auto &list) -> CHIP_ERROR {
            P::Structs::MeasurementAccuracyRangeStruct::Type range;
            P::Structs::MeasurementAccuracyStruct::Type a;
            accuracy(a, range, P::MeasurementTypeEnum::kActivePower, -100000000LL, 100000000LL); // ±100 kW
            return list.Encode(a);
        });
    case P::Attributes::ActivePower::Id:
        if (isnan(m_meter.power)) return encoder.EncodeNull();
        return encoder.Encode((int64_t)llround(m_meter.power * 1000)); // mW
    default: return CHIP_NO_ERROR; // revision and features: esp-matter's
    }
}

/** Energy in Wh as Matter's struct (mWh), up to now. */
static ElectricalEnergyMeasurement::Structs::EnergyMeasurementStruct::Type energy_struct(double wh, int64_t at)
{
    ElectricalEnergyMeasurement::Structs::EnergyMeasurementStruct::Type e;
    e.energy = llround(wh * 1000);
    e.endSystime.SetValue(at / 1000);
    return e;
}

CHIP_ERROR EnergyAttrs::Read(const ConcreteReadAttributePath &path, AttributeValueEncoder &encoder)
{
    namespace E = ElectricalEnergyMeasurement;
    switch (path.mAttributeId) {
    case E::Attributes::Accuracy::Id: {
        E::Structs::MeasurementAccuracyRangeStruct::Type range;
        E::Structs::MeasurementAccuracyStruct::Type a;
        accuracy(a, range, E::MeasurementTypeEnum::kElectricalEnergy, 0, 1000000000000000LL); // 1 TWh
        return encoder.Encode(a);
    }
    case E::Attributes::CumulativeEnergyImported::Id:
        if (isnan(m_meter.imported)) return encoder.EncodeNull();
        return encoder.Encode(energy_struct(m_meter.imported, m_meter.measured_at));
    case E::Attributes::CumulativeEnergyExported::Id:
        if (isnan(m_meter.exported)) return encoder.EncodeNull();
        return encoder.Encode(energy_struct(m_meter.exported, m_meter.measured_at));
    default: return CHIP_NO_ERROR;
    }
}

static void create_endpoint(Meter *m)
{
    namespace pf = cluster::electrical_power_measurement::feature;
    namespace ef = cluster::electrical_energy_measurement::feature;
    endpoint::electrical_meter::config_t config;
    config.electrical_power_measurement.feature_flags = pf::alternating_current::get_id();
    config.electrical_energy_measurement.feature_flags = ef::imported_energy::get_id() | ef::cumulative_energy::get_id();
    // Pulses don't tell the direction.
    if (m->cfg.source != ESPM_METER_PULSE)
        config.electrical_energy_measurement.feature_flags |= ef::exported_energy::get_id();
    m->endpoint = endpoint::get_id(endpoint::electrical_meter::create(espm_node(), &config, ENDPOINT_FLAG_NONE, m));
    auto &registry = chip::app::AttributeAccessInterfaceRegistry::Instance();
    if (!registry.Register(new PowerAttrs(m->endpoint, *m)) || !registry.Register(new EnergyAttrs(m->endpoint, *m)))
        ESP_LOGE(TAG, "%s: Matter attributes not registered", m->cfg.name);
}

/** Equal, or both unknown. */
static bool same(double a, double b) { return a == b || (isnan(a) && isnan(b)); }

static void report(Meter *m, const espm_meter_values_t &v, int64_t now)
{
    espm_locked([&] {
        const bool power = !same(m->power, v.power);
        const bool imported = !same(m->imported, v.imported), exported = !same(m->exported, v.exported);
        m->power = v.power;
        m->imported = v.imported;
        m->exported = v.exported;
        m->measured_at = now;
        namespace P = ElectricalPowerMeasurement;
        namespace E = ElectricalEnergyMeasurement;
        if (power) MatterReportingAttributeChangeCallback(m->endpoint, P::Id, P::Attributes::ActivePower::Id);
        if (imported)
            MatterReportingAttributeChangeCallback(m->endpoint, E::Id, E::Attributes::CumulativeEnergyImported::Id);
        if (exported)
            MatterReportingAttributeChangeCallback(m->endpoint, E::Id, E::Attributes::CumulativeEnergyExported::Id);

        if (now - m->event_at < EVENT_US || (isnan(v.imported) && isnan(v.exported))) return;
        m->event_at = now;
        E::Events::CumulativeEnergyMeasured::Type event;
        if (!isnan(v.imported)) event.energyImported.SetValue(energy_struct(v.imported, now));
        if (!isnan(v.exported)) event.energyExported.SetValue(energy_struct(v.exported, now));
        chip::EventNumber number;
        if (chip::app::LogEvent(event, m->endpoint, number) != CHIP_NO_ERROR) ESP_LOGW(TAG, "Energy event not logged");
    });
}

static void metrics(const Meter *m, const espm_meter_values_t &v)
{
    char labels[48];
    snprintf(labels, sizeof(labels), "sensor=%s", m->cfg.uid);
    auto set = [&](const char *name, const char *unit, double x, espm_metric_kind_t kind = ESPM_GAUGE) {
        if (!isnan(x)) espm_metric_set(name, labels, unit, x, kind);
    };
    set("power", "W", v.power);
    set("energy", "kWh", v.imported / 1000, ESPM_COUNTER);
    set("energy_exported", "kWh", v.exported / 1000, ESPM_COUNTER);
    for (int i = 0; i < 3; i++) {
        snprintf(labels, sizeof(labels), "sensor=%s,phase=%d", m->cfg.uid, i + 1);
        set("phase_power", "W", v.phase_power[i]);
        set("voltage", "V", v.voltage[i]);
        set("current", "A", v.current[i]);
    }
}

// ---------------------------------------------------------------------------------------------
// Pulses
// ---------------------------------------------------------------------------------------------

/**
 * A pulse starts with an edge to the active level after the line was quiet: neither bouncing at its
 * start nor at its end counts.
 */
static void on_edge(void *arg)
{
    Meter *m = (Meter *)arg;
    const int64_t now = esp_timer_get_time();
    const bool active = gpio_get_level((gpio_num_t)m->cfg.rx) == (m->cfg.active_high ? 1 : 0);
    portENTER_CRITICAL_ISR(&s_lock);
    if (active && now - m->edge_at >= m->cfg.debounce_ms * 1000LL) {
        m->count++;
        m->pulse_at = now;
    }
    m->edge_at = now;
    portEXIT_CRITICAL_ISR(&s_lock);
}

/** In flash: the energy counted, and the reading from the settings it started at. */
struct Stored {
    double energy, reading;
};

static void save(Meter *m)
{
    portENTER_CRITICAL(&s_lock);
    Stored s = {m->energy, m->cfg.reading};
    const bool unsaved = m->unsaved;
    m->unsaved = false;
    portEXIT_CRITICAL(&s_lock);
    if (!unsaved) return;
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = espm_nvs_fits(h, m->cfg.uid, sizeof(s)) ? nvs_set_blob(h, m->cfg.uid, &s, sizeof(s))
                                                      : ESP_ERR_NVS_NOT_ENOUGH_SPACE;
        if (err == ESP_OK) err = nvs_commit(h);
        nvs_close(h);
    }
    if (err != ESP_OK) ESP_LOGE(TAG, "%s: energy not saved: %s", m->cfg.name, esp_err_to_name(err));
}

/** Before a restart, e.g. for an update. */
static void save_all()
{
    for (Meter *m : s_meters)
        if (m->cfg.source == ESPM_METER_PULSE) save(m);
}

static void pulse_start(Meter *m)
{
    Stored s;
    size_t n = sizeof(s);
    nvs_handle_t h;
    bool stored = false;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        stored = nvs_get_blob(h, m->cfg.uid, &s, &n) == ESP_OK && n == sizeof(s);
        nvs_close(h);
    }
    // Another reading in the settings: start from that one.
    if (stored && s.reading == m->cfg.reading) {
        m->energy = s.energy;
    } else {
        m->energy = m->cfg.reading * 1000;
        m->unsaved = true;
        save(m);
    }

    const gpio_num_t pin = (gpio_num_t)m->cfg.rx;
    gpio_reset_pin(pin);
    gpio_set_direction(pin, GPIO_MODE_INPUT);
    gpio_set_pull_mode(pin, GPIO_PULLUP_ONLY);
    gpio_set_intr_type(pin, GPIO_INTR_ANYEDGE);
    esp_err_t err = gpio_install_isr_service(0);
    if (err == ESP_ERR_INVALID_STATE) err = ESP_OK; // installed by another peripheral
    if (err == ESP_OK) err = gpio_isr_handler_add(pin, on_edge, m);
    if (err != ESP_OK) {
        m->error = "the pulse pin can't be used";
        ESP_LOGE(TAG, "%s: GPIO%d: %s", m->cfg.name, m->cfg.rx, esp_err_to_name(err));
    }
}

/** New pulses → energy and power. */
static void pulse_update(Meter *m, int64_t now)
{
    const double wh = 1000 / m->cfg.pulses;
    portENTER_CRITICAL(&s_lock);
    const uint32_t n = m->count - m->counted;
    const int64_t last = m->pulse_at;
    if (n) {
        m->energy += n * wh;
        m->unsaved = true;
    }
    m->values.imported = m->energy;
    // The pulses since the last one seen before took this long. Without new ones, power is at
    // most what would have made the next one come by now.
    if (n && m->counted_at) m->values.power = n * wh * 3600 * SECOND / (last - m->counted_at);
    else if (!n && last) m->values.power = fmin(m->values.power, wh * 3600 * SECOND / (now - last));
    m->at = now;
    portEXIT_CRITICAL(&s_lock);
    if (n) {
        m->counted += n;
        m->counted_at = last;
    }
    if (now - m->saved_at >= SAVE_US) {
        m->saved_at = now;
        save(m);
    }
}

// ---------------------------------------------------------------------------------------------
// Serial
// ---------------------------------------------------------------------------------------------

static bool aes_ctr(const uint8_t key[16], const uint8_t counter[16], const uint8_t *in, size_t n, uint8_t *out)
{
    mbedtls_aes_context aes;
    mbedtls_aes_init(&aes);
    uint8_t ctr[16], stream[16];
    memcpy(ctr, counter, 16);
    size_t offset = 0;
    const bool ok = mbedtls_aes_setkey_enc(&aes, key, 128) == 0 &&
                    mbedtls_aes_crypt_ctr(&aes, n, &offset, ctr, stream, in, out) == 0;
    mbedtls_aes_free(&aes);
    return ok;
}

static void on_telegram(void *arg, const espm_meter_values_t &v)
{
    Meter *m = (Meter *)arg;
    portENTER_CRITICAL(&s_lock);
    m->values.merge(v);
    m->at = esp_timer_get_time();
    portEXIT_CRITICAL(&s_lock);
}

/** A UART nobody uses, the ones other peripherals ask for last. */
static int free_uart()
{
    for (int p = SOC_UART_HP_NUM - 1; p > 1; p--)
        if (!uart_is_driver_installed((uart_port_t)p)) return p;
#if !CONFIG_ESP_CONSOLE_UART
    if (!uart_is_driver_installed(UART_NUM_0)) return 0;
#endif
    return uart_is_driver_installed(UART_NUM_1) ? -1 : 1;
}

/**
 * The line's level between telegrams: that of the longest stretch without a change in 1.2 s.
 * Low means an inverted signal (P1). -1: too busy to tell.
 */
static int idle_level(int pin)
{
    int level = gpio_get_level((gpio_num_t)pin), longest = 0, result = -1;
    int64_t since = esp_timer_get_time();
    const int64_t end = since + 1200000;
    for (int64_t now = since; now < end;) {
        vTaskDelay(1);
        now = esp_timer_get_time();
        const int l = gpio_get_level((gpio_num_t)pin);
        const int ms = (now - since) / 1000;
        // Longer than any character: 10 bits at 300 baud take 33 ms.
        if (ms > 50 && ms > longest) {
            longest = ms;
            result = level;
        }
        if (l != level) {
            level = l;
            since = now;
        }
    }
    return result;
}

static void use_format(Meter *m, const Format &f)
{
    const uart_port_t port = (uart_port_t)m->port;
    uart_set_baudrate(port, f.baud);
    uart_set_parity(port, f.even ? UART_PARITY_EVEN : UART_PARITY_DISABLE);
    const int idle = idle_level(m->cfg.rx);
    if (idle >= 0) uart_set_line_inverse(port, idle ? UART_SIGNAL_INV_DISABLE : UART_SIGNAL_RXD_INV);
    uart_flush_input(port);
    m->decoder->reset();
    m->format = &f;
}

static int read(Meter *m, uint8_t *buf, size_t n, int ms)
{
    int got = uart_read_bytes((uart_port_t)m->port, buf, n, pdMS_TO_TICKS(ms));
    if (got > 0) m->bytes += got;
    return got > 0 ? got : 0;
}

/** Send as 7E1 on the 8N1 line. */
static void send7(Meter *m, const char *text)
{
    std::string s(text);
    for (char &c : s)
        if (__builtin_parity((uint8_t)c)) c |= 0x80;
    const uart_port_t port = (uart_port_t)m->port;
    uart_write_bytes(port, s.data(), s.size());
    uart_wait_tx_done(port, pdMS_TO_TICKS(1000));
    vTaskDelay(pdMS_TO_TICKS(20));
    uart_flush_input(port); // the head may hear itself
}

/** IEC 62056-21 mode A–C: ask, agree on a speed, read the telegram. */
static void request(Meter *m)
{
    const uart_port_t port = (uart_port_t)m->port;
    uart_set_baudrate(port, 300);
    m->decoder->reset();
    send7(m, "/?!\r\n");
    // "/ABC5…\r\n": manufacturer, then the speed it can do.
    std::string id;
    uint8_t b;
    while (id.size() < 64 && read(m, &b, 1, 2500)) {
        id += (char)(b & 0x7F);
        m->decoder->feed(&b, 1);
        if (id.back() == '\n') break;
    }
    const size_t start = id.find('/');
    if (id.empty() || id.back() != '\n' || start == std::string::npos || start + 4 >= id.size()) return;
    const char speed = id[start + 4];
    if (speed >= '0' && speed <= '6') { // mode C: confirm
        const char ack[] = {6, '0', speed, '0', '\r', '\n', 0};
        send7(m, ack);
        uart_set_baudrate(port, 300 << (speed - '0'));
    } else if (speed >= 'A' && speed <= 'F') { // mode B: it switches by itself
        uart_set_baudrate(port, 600 << (speed - 'A'));
    }
    const unsigned heard = m->decoder->heard;
    uint8_t buf[64];
    while (m->decoder->heard == heard) {
        int n = read(m, buf, sizeof(buf), 100);
        if (!n) n = read(m, buf, 1, 2500);
        if (!n) break;
        m->decoder->feed(buf, n);
    }
}

/** Reads with one format until it proves wrong. */
static void listen(Meter *m, const Format &f, int64_t patience)
{
    use_format(m, f);
    int64_t good = esp_timer_get_time(), byte_at = good;
    unsigned heard = m->decoder->heard;
    m->found = false;
    uint8_t buf[128];
    for (;;) {
        if (f.request) {
            request(m);
        } else {
            const int n = read(m, buf, sizeof(buf), 50);
            const int64_t now = esp_timer_get_time();
            if (n) {
                m->decoder->feed(buf, n);
                byte_at = now;
            } else {
                m->decoder->idle((now - byte_at) / 1000);
            }
        }
        const int64_t now = esp_timer_get_time();
        if (m->decoder->heard != heard) {
            heard = m->decoder->heard;
            good = now;
            if (!m->found) ESP_LOGI(TAG, "%s: found, %s", m->cfg.name, f.label);
            m->found = true;
        }
        if (now - good > (m->found ? LOST_US : patience)) return;
        // The next request; a meter that doesn't answer isn't asked again.
        if (f.request) {
            if (!m->found) return;
            vTaskDelay(pdMS_TO_TICKS(m->cfg.interval_s * 1000));
        }
    }
}

static void serial_task(void *arg)
{
    Meter *m = (Meter *)arg;
    std::vector<const Format *> formats;
    auto add = [&](const char *id) {
        for (const Format &f : FORMATS)
            if (!strcmp(f.id, id) && (!f.request || m->cfg.tx >= 0)) formats.push_back(&f);
    };
    add(m->cfg.format);
    if (formats.empty()) {
        const char *const *ids = m->cfg.source == ESPM_METER_IR     ? TRY_IR
                                 : m->cfg.source == ESPM_METER_P1   ? TRY_P1
                                 : m->cfg.source == ESPM_METER_MBUS ? TRY_MBUS
                                                                    : TRY_TIC;
        while (*ids) add(*ids++);
    }
    // Most meters send every 1 to 10 s.
    const int64_t patience = (formats.size() == 1 ? 60 : m->cfg.source == ESPM_METER_IR ? 12 : 22) * SECOND;
    for (size_t i = 0;; i = (i + 1) % formats.size()) {
        listen(m, *formats[i], patience);
        vTaskDelay(1);
    }
}

static void serial_start(Meter *m)
{
    m->port = free_uart();
    uart_config_t cfg = {};
    cfg.baud_rate = 9600;
    cfg.data_bits = UART_DATA_8_BITS;
    cfg.parity = UART_PARITY_DISABLE;
    cfg.stop_bits = UART_STOP_BITS_1;
    cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    cfg.source_clk = UART_SCLK_DEFAULT;
    const uart_port_t port = (uart_port_t)m->port;
    if (m->port < 0 || uart_driver_install(port, 2048, 0, 0, nullptr, 0) != ESP_OK ||
        uart_param_config(port, &cfg) != ESP_OK ||
        uart_set_pin(port, m->cfg.tx >= 0 ? m->cfg.tx : UART_PIN_NO_CHANGE, m->cfg.rx, UART_PIN_NO_CHANGE,
                     UART_PIN_NO_CHANGE) != ESP_OK) {
        m->error = "no free UART: too many serial peripherals for this chip";
        ESP_LOGE(TAG, "%s: %s", m->cfg.name, m->error);
        return;
    }
    // P1 and optocouplers only pull the line down.
    gpio_set_pull_mode((gpio_num_t)m->cfg.rx, GPIO_PULLUP_ONLY);
    m->decoder = new EspmMeterDecoder(m->cfg.source == ESPM_METER_TIC, aes_ctr, on_telegram, m);
    if (m->cfg.key[0] && !m->decoder->set_key(m->cfg.key)) ESP_LOGE(TAG, "%s: the key isn't 32 hex digits", m->cfg.name);
    xTaskCreate(serial_task, "espm_meter_rx", 5120, m, 5, nullptr);
}

// ---------------------------------------------------------------------------------------------

/** A telegram came lately; on request they come at the interval. */
static bool online(const Meter *m, int64_t at, int64_t now)
{
    if (m->cfg.source == ESPM_METER_PULSE) return !m->error;
    const bool slow = m->format && m->format->request;
    return at && now - at < STALE_US + (slow ? 2 * m->cfg.interval_s * SECOND : 0);
}

static void publish_task(void *)
{
    for (;;) {
        for (Meter *m : s_meters) {
            const int64_t now = esp_timer_get_time();
            if (m->published_at && now - m->published_at < m->cfg.interval_s * SECOND) continue;
            if (m->cfg.source == ESPM_METER_PULSE) pulse_update(m, now);
            portENTER_CRITICAL(&s_lock);
            espm_meter_values_t v = m->values;
            const int64_t at = m->at;
            portEXIT_CRITICAL(&s_lock);
            if (!at) continue; // the first telegram goes out right away
            m->published_at = now;
            if (online(m, at, now)) metrics(m, v);
            else v.power = NAN; // the energy stays true
            report(m, v, now);
        }
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

#if ESPM_HTTP
static void add_number(cJSON *o, const char *key, double v, double digits)
{
    if (!isnan(v)) cJSON_AddNumberToObject(o, key, round(v * digits) / digits);
}

static esp_err_t get_state(httpd_req_t *req)
{
    static const char *const SOURCES[] = {"pulse", "ir", "p1", "mbus", "tic"};
    Meter *m = (Meter *)espm_route_ctx(req);
    const int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&s_lock);
    const espm_meter_values_t v = m->values;
    const int64_t at = m->at;
    const uint32_t count = m->count;
    portEXIT_CRITICAL(&s_lock);
    const bool on = online(m, at, now);

    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "uid", m->cfg.uid);
    cJSON_AddStringToObject(json, "peripheral", "smart-meter");
    cJSON_AddStringToObject(json, "name", m->cfg.name);
    cJSON_AddStringToObject(json, "source", SOURCES[m->cfg.source]);
    cJSON_AddBoolToObject(json, "online", on);
    if (on) add_number(json, "power", v.power, 10);
    add_number(json, "energy", v.imported / 1000, 1000);
    add_number(json, "energyExported", v.exported / 1000, 1000);
    if (on) {
        int phases = 0;
        for (int i = 0; i < 3; i++)
            if (!isnan(v.phase_power[i]) || !isnan(v.voltage[i]) || !isnan(v.current[i])) phases = i + 1;
        if (phases) {
            cJSON *list = cJSON_AddArrayToObject(json, "phases");
            for (int i = 0; i < phases; i++) {
                cJSON *p = cJSON_CreateObject();
                add_number(p, "power", v.phase_power[i], 10);
                add_number(p, "voltage", v.voltage[i], 10);
                add_number(p, "current", v.current[i], 100);
                cJSON_AddItemToArray(list, p);
            }
        }
    }

    const char *problem = m->error;
    if (m->cfg.source == ESPM_METER_PULSE) {
        cJSON_AddNumberToObject(json, "pulses", count);
    } else if (const EspmMeterDecoder *d = m->decoder) {
        if (at) cJSON_AddNumberToObject(json, "age", (now - at) / SECOND);
        cJSON *line = cJSON_AddObjectToObject(json, "line");
        if (m->format) cJSON_AddStringToObject(line, "format", m->format->label);
        if (d->protocol) cJSON_AddStringToObject(line, "protocol", d->protocol);
        cJSON_AddBoolToObject(line, "found", m->found);
        cJSON_AddNumberToObject(line, "bytes", m->bytes);
        cJSON_AddNumberToObject(line, "telegrams", d->telegrams);
        cJSON_AddNumberToObject(line, "errors", d->errors);
        if (d->key_missing) problem = "the telegrams are encrypted: set the key";
        else if (d->key_wrong) problem = "the key doesn't fit";
        else if (!on && !m->bytes) problem = "nothing received: check the wiring";
        else if (!on) problem = "no readable telegram";
    }
    if (problem) cJSON_AddStringToObject(json, "problem", problem);
    return espm_send_json(req, json);
}

/** Pulses: what the meter shows now. */
static esp_err_t post_state(httpd_req_t *req)
{
    Meter *m = (Meter *)espm_route_ctx(req);
    cJSON *body = espm_read_json(req);
    if (!body) return ESP_FAIL;
    const cJSON *energy = cJSON_GetObjectItem(body, "energy");
    const bool ok = cJSON_IsNumber(energy) && energy->valuedouble >= 0 && energy->valuedouble <= 1e9;
    const double kwh = ok ? energy->valuedouble : 0;
    cJSON_Delete(body);
    if (!ok) return espm_send_error(req, 400, "energy must be the meter's reading in kWh");
    portENTER_CRITICAL(&s_lock);
    m->energy = m->values.imported = kwh * 1000;
    m->unsaved = true;
    portEXIT_CRITICAL(&s_lock);
    save(m);
    return espm_send_ok(req);
}
#endif

void espm_meter_add(const espm_meter_cfg_t &cfg)
{
    Meter *m = new Meter;
    m->cfg = cfg;
    if (m->cfg.interval_s < 1) m->cfg.interval_s = 1;
    if (!(m->cfg.pulses > 0)) m->cfg.pulses = 1000;
    m->path = std::string("/api/v1/peripherals/") + cfg.uid;
    create_endpoint(m);
    s_meters.push_back(m);
#if ESPM_HTTP
    espm_route(HTTP_GET, m->path.c_str(), get_state, ESPM_ADMIN, m);
    if (cfg.source == ESPM_METER_PULSE) espm_route(HTTP_POST, m->path.c_str(), post_state, ESPM_ADMIN, m);
#endif
    ESP_LOGI(TAG, "%s: endpoint %d", cfg.name, m->endpoint);
}

void espm_meter_start()
{
    static bool started;
    if (started) return;
    started = true;
    bool pulses = false;
    for (Meter *m : s_meters) {
        if (m->cfg.source == ESPM_METER_PULSE) pulses = true, pulse_start(m);
        else serial_start(m);
    }
    if (pulses) esp_register_shutdown_handler(save_all);
    xTaskCreate(publish_task, "espm_meter", 4096, nullptr, 4, nullptr);
}
