// Peripheral "panasonic-heatpump": Panasonic indoor unit on CN-CNT (9600 8E1) as a
// Matter Room Air Conditioner. On CN-TH a PWM feed shifts the room thermistor's voltage to the
// temperature of the sensor its Binding names (or REST); with the pin released the unit reads its own.
// Which voltage the unit reads as which temperature is measured, not configured: with the unit off
// the feed sweeps CN-TH up and down while the unit reports what it reads.
// Protocol details from esphome-panasonic-ac (DomiStyle, MIT) and ssjoholm/panasonic-cn-cnt.
#include "espm.h"
#include "espm_pac.h"

#include <cmath>
#include <cstdlib>
#include <math.h>
#include <string.h>
#include <driver/gpio.h>
#include <driver/ledc.h>
#include <driver/uart.h>
#include <esp_adc/adc_cali.h>
#include <esp_adc/adc_cali_scheme.h>
#include <esp_adc/adc_oneshot.h>
#include <esp_log.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>
#include <nvs.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <app/InteractionModelEngine.h>
#include <app/ReadClient.h>
#include <app/clusters/bindings/binding-table.h>
#include <app/server/Server.h>

using namespace esp_matter;
using namespace chip::app::Clusters;

static const char *TAG = "espm_pac";
#define PAC_UART UART_NUM_1
static const uint8_t POLL_HEADER = 0x70, CTRL_HEADER = 0xF0;
static const uint8_t FULL_LEN = 0x20;     // other lengths shift the bytes after 11
static const int64_t TX_GAP_US = 250000; // between two frames to the unit

static const int16_t NONE = INT16_MIN; // Matter's null of a nullable int16

// Feed: LEDC PWM, smoothed by the RC on the board and the unit's own filter.
#define PAC_LEDC_TIMER LEDC_TIMER_0
#define PAC_LEDC_CH LEDC_CHANNEL_0
static const int PWM_BITS = 12, PWM_MAX = (1 << PWM_BITS) - 1;
static const float VCC = 3.3f;   // feed high level
// Range the unit is ever fed: far from the open/short values that raise H14.
static const float FEED_MIN = 5, FEED_MAX = 35;
static const float CHECK_K = 3;  // own reading vs the unit's before feeding
static const float CORR_MAX = 3; // learned correction, °C

// Calibration: duty range and speed of the sweeps, and what ends one early.
static const float D_MIN = 0.05f, D_MAX = 0.95f;
static const float RAMP = 0.001f;                     // duty per second: 15 min per sweep
static const int CAL_T_MIN = 3, CAL_T_MAX = 37;       // °C the unit reports
static const float ADC_MAX = 2.9f, ADC_MIN = 0.1f;    // V, the ADC's usable range
static const int64_t CAL_HOLD_US = 120000000;         // at the low end, before sweeping up
static const int64_t CAL_TOP_US = 60000000;           // at the high end
static const int64_t CAL_OFF_US = 600000000;          // unit off this long: calibrate on its own
static const int64_t CAL_RETRY_US = 86400000000LL;    // after a failed one

enum Mode : uint8_t { M_AUTO, M_COOL, M_HEAT, M_DRY, M_FAN };
static const char *MODE_NAMES[] = {"auto", "cool", "heat", "dry", "fan"};
static const uint8_t MODE_CODES[] = {0x0, 0x3, 0x4, 0x2, 0x6};
/** Matter Thermostat SystemMode for each mode. */
static const uint8_t MODE_MATTER[] = {1, 3, 4, 8, 7};

struct State {
    bool valid, power;
    Mode mode;
    uint8_t target_x2; // 0.5 °C steps
    uint8_t fan;       // 0 auto, 1–5
    int8_t inside, outside;
};
static State s_state = {false, false, M_HEAT, 42, 0, -128, -128};

/** Read-only values from the full frame. */
struct Extra {
    bool valid;
    uint8_t status;  // operation state machine
    bool defrost;
    int8_t coil;     // indoor coil, -128 none
    uint8_t humidity; // %, 0 none
    uint16_t watts;  // outdoor unit, while running
    float amps;      // compressor, while running
};
static Extra s_ext;
static int64_t s_last_tx;
static uint8_t s_data[10];
static int64_t s_last_rx;
static uint16_t s_ep;

/** Pending change from Matter or REST, sent by the UART task. */
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static State s_want;
static bool s_dirty;

// Room temperature from elsewhere (0.01 °C), applied by the UART task. A REST value wins while fresh.
static int16_t s_sensor = NONE; // the bound sensor, while subscribed
static int16_t s_manual = NONE; // REST
static int64_t s_manual_at;     // µs
static bool s_active;           // feeding (UART task only)
static int16_t s_shown = NONE;  // remote value last published as LocalTemperature
static int64_t s_timeout_us;
static int64_t s_switched_at;   // µs, last start or stop of the feed
static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;
static adc_channel_t s_adc_ch;
static float s_volts = NAN;     // CN-TH SIG, averaged
static float s_duty;            // 0–1
static ledc_channel_config_t s_ch;
static bool s_ok;               // own reading matched the unit's
static float s_own = NAN;       // the unit's sensor, last read while not feeding
static float s_corr;            // unit reads this much more than the curve gives (UART task)
static float s_corr_saved;
static int64_t s_corr_saved_at; // µs

/** Measured: the unit reads c[i] °C at v[i] V on SIG. c ascending, v monotonic either way. */
static const int MAXP = 48;
struct Table {
    uint8_t n;
    float v[MAXP], c[MAXP];
};
static Table s_tab;

enum CalPhase : uint8_t { CAL_IDLE, CAL_TO_LOW, CAL_HOLD_LOW, CAL_UP, CAL_HOLD_HIGH, CAL_DOWN };
static const char *CAL_PHASES[] = {"", "to the low end", "settling", "sweeping up", "settling", "sweeping down"};
static CalPhase s_cal;            // UART task
static int64_t s_cal_at;          // µs, phase start
static int8_t s_cal_t0;           // unit's reading at the phase start
static int64_t s_cal_rx;          // last frame sampled
static float s_cal_lo;            // duty of the low end
static int8_t s_cal_request;      // REST: 1 start, -1 stop (s_lock)
static const char *s_cal_error;   // last failure
static int64_t s_off_since, s_cal_retry_at;
struct Sample {
    uint16_t mv;
    int8_t t;
};
static const int MAXS = 480; // a sweep at a 2 s poll
static Sample s_up[MAXS], s_down[MAXS];
static int s_nup, s_ndown;

/** Own changes: stored and reported without calling the write callback. */
static void set(uint32_t cluster, uint32_t attribute, esp_matter_attr_val_t val)
{
    espm_locked([&] { attribute::report(s_ep, cluster, attribute, &val); });
}

static uint8_t checksum(const uint8_t *d, size_t n)
{
    uint8_t s = 0;
    for (size_t i = 0; i < n; i++) s += d[i];
    return -s;
}

static void send(uint8_t header, const uint8_t *payload)
{
    uint8_t p[13] = {header, 10};
    memcpy(p + 2, payload, 10);
    p[12] = checksum(p, 12);
    uart_write_bytes(PAC_UART, p, sizeof(p));
    s_last_tx = esp_timer_get_time();
}

static bool can_send() { return esp_timer_get_time() - s_last_tx >= TX_GAP_US; }

/** Compressor on and the side it works on. */
static bool running() { return s_ext.valid && (s_ext.status & 0x0C) == 0x0C; }
/** Thermostat RunningState: bit 0 heat, 1 cool, 2 fan. */
static uint16_t running_state()
{
    if (!s_ext.valid) return 0;
    uint16_t r = s_ext.status & 0x08 ? 0x04 : 0;
    if (running() && !s_ext.defrost) r |= s_ext.status & 0x40 ? 0x01 : s_ext.status & 0x30 ? 0x02 : 0;
    return r;
}

/** The temperature the unit regulates on: the remote one while it's in use. */
static int16_t remote_value()
{
    portENTER_CRITICAL(&s_lock);
    int16_t v = s_manual != NONE ? s_manual : s_sensor;
    portEXIT_CRITICAL(&s_lock);
    return v;
}

static void publish_room()
{
    if (s_cal != CAL_IDLE) return; // the unit reports what the sweep feeds
    int16_t remote = remote_value();
    if (s_active && remote != NONE) {
        set(Thermostat::Id, Thermostat::Attributes::LocalTemperature::Id, esp_matter_nullable_int16(remote));
        espm_metric_set("temperature", "sensor=" ESPM_PAC_UID ",side=remote", "Cel", remote / 100.0);
    } else if (s_state.inside != -128) {
        set(Thermostat::Id, Thermostat::Attributes::LocalTemperature::Id, esp_matter_nullable_int16(s_state.inside * 100));
    }
}

static void publish()
{
    State s = s_state;
    set(OnOff::Id, OnOff::Attributes::OnOff::Id, esp_matter_bool(s.power));
    set(Thermostat::Id, Thermostat::Attributes::SystemMode::Id, esp_matter_enum8(s.power ? MODE_MATTER[s.mode] : 0));
    int16_t target = s.target_x2 * 50;
    set(Thermostat::Id, Thermostat::Attributes::OccupiedHeatingSetpoint::Id, esp_matter_int16(target));
    set(Thermostat::Id, Thermostat::Attributes::OccupiedCoolingSetpoint::Id, esp_matter_int16(target));
    // While feeding, the unit reports what it reads from the feed.
    if (s.inside != -128 && s_cal == CAL_IDLE)
        espm_metric_set("temperature", "sensor=" ESPM_PAC_UID ",side=inside", "Cel", s.inside);
    publish_room();
    if (s.outside != -128) {
        set(Thermostat::Id, Thermostat::Attributes::OutdoorTemperature::Id, esp_matter_nullable_int16(s.outside * 100));
        espm_metric_set("temperature", "sensor=" ESPM_PAC_UID ",side=outside", "Cel", s.outside);
    }
    set(FanControl::Id, FanControl::Attributes::FanMode::Id,
        esp_matter_enum8(s.fan == 0 ? 5 : s.fan <= 2 ? 1 : s.fan <= 4 ? 2 : 3));
    espm_metric_set("heatpump_power", "sensor=" ESPM_PAC_UID, "1", s.power, ESPM_STATE);
    if (!s_ext.valid) return;
    set(Thermostat::Id, Thermostat::Attributes::ThermostatRunningState::Id, esp_matter_bitmap16(running_state()));
    espm_metric_set("heatpump_running", "sensor=" ESPM_PAC_UID, "1", running(), ESPM_STATE);
    espm_metric_set("heatpump_defrost", "sensor=" ESPM_PAC_UID, "1", s_ext.defrost, ESPM_STATE);
    espm_metric_set("heatpump_outdoor_power", "sensor=" ESPM_PAC_UID, "W", s_ext.watts);
    espm_metric_set("heatpump_compressor_current", "sensor=" ESPM_PAC_UID, "A", s_ext.amps);
    if (s_ext.coil != -128) espm_metric_set("temperature", "sensor=" ESPM_PAC_UID ",side=coil", "Cel", s_ext.coil);
    if (s_ext.humidity) espm_metric_set("humidity", "sensor=" ESPM_PAC_UID, "%", s_ext.humidity);
}

static void parse(const uint8_t *rx, size_t len)
{
    if (len < 12 || rx[0] != POLL_HEADER || rx[1] != len - 3 || checksum(rx, len - 1) != rx[len - 1]) return;
    s_last_rx = esp_timer_get_time();
    memcpy(s_data, rx + 2, 10);
    const uint8_t *d = s_data;
    s_state.valid = true;
    s_state.power = (d[0] & 0x0F) != 0;
    for (int m = 0; m < 5; m++)
        if (MODE_CODES[m] == d[0] >> 4) s_state.mode = (Mode)m;
    s_state.target_x2 = d[1];
    s_state.fan = d[3] == 0xA0 ? 0 : (d[3] >= 0x30 && d[3] <= 0x70 ? (d[3] >> 4) - 2 : s_state.fan);
    bool full = rx[1] == FULL_LEN;
    auto temp = [&](size_t i) -> int8_t { return full && rx[i] != 0x80 ? (int8_t)rx[i] : -128; };
    s_state.inside = temp(18);
    s_state.outside = temp(19);
    s_ext.valid = full;
    if (full) {
        s_ext.status = rx[12];
        s_ext.defrost = rx[14] & 0x02;
        s_ext.coil = temp(21);
        s_ext.humidity = rx[20] > 0 && rx[20] <= 100 ? rx[20] : 0;
        // Constants while stopped, not measurements.
        bool run = running();
        s_ext.watts = run ? (uint16_t)lroundf((rx[28] | rx[29] << 8) * 1.10f) : 0;
        s_ext.amps = run ? rx[30] / 5.0f : 0;
    }
    portENTER_CRITICAL(&s_lock);
    bool dirty = s_dirty;
    portEXIT_CRITICAL(&s_lock);
    if (!dirty) publish();
}

static void apply_pending()
{
    portENTER_CRITICAL(&s_lock);
    if (!s_dirty || !s_state.valid || !can_send()) {
        portEXIT_CRITICAL(&s_lock);
        return;
    }
    State w = s_want;
    s_dirty = false;
    portEXIT_CRITICAL(&s_lock);
    uint8_t cmd[10];
    memcpy(cmd, s_data, 10);
    cmd[0] = (MODE_CODES[w.mode] << 4) | (w.power ? 0x04 : 0x00);
    cmd[1] = w.target_x2;
    cmd[3] = w.fan == 0 ? 0xA0 : (w.fan + 2) << 4;
    if (w.fan != s_state.fan) cmd[5] &= ~0x06; // a chosen fan ends quiet / powerful
    cmd[6] = cmd[7] = cmd[9] = 0;
    send(CTRL_HEADER, cmd);
    s_state.power = w.power;
    s_state.mode = w.mode;
    s_state.target_x2 = w.target_x2;
    s_state.fan = w.fan;
}

/** Start from what the unit reported and change some fields. */
template <typename F> static void change(F fn)
{
    portENTER_CRITICAL(&s_lock);
    if (!s_dirty) s_want = s_state;
    fn(s_want);
    s_dirty = true;
    portEXIT_CRITICAL(&s_lock);
}

// ---------------------------------------------------------------------------------------------
// Remote temperature on CN-TH
// ---------------------------------------------------------------------------------------------

/** y at x, linear between the points; NAN outside them. x monotonic either way. */
static float interp(const float *x, const float *y, int n, float at)
{
    for (int i = 0; i + 1 < n; i++)
        if ((at - x[i]) * (at - x[i + 1]) <= 0 && x[i] != x[i + 1])
            return y[i] + (y[i + 1] - y[i]) * (at - x[i]) / (x[i + 1] - x[i]);
    return NAN;
}
/** NAN outside the calibrated range (or not calibrated, or not wired). */
static float celsius_of(float volts) { return interp(s_tab.v, s_tab.c, s_tab.n, volts); }
/** Clamped to the calibrated range. */
static float volts_at(float celsius)
{
    const int n = s_tab.n;
    celsius = celsius < s_tab.c[0] ? s_tab.c[0] : celsius > s_tab.c[n - 1] ? s_tab.c[n - 1] : celsius;
    return interp(s_tab.c, s_tab.v, n, celsius);
}

static void feed_duty(float duty)
{
    s_duty = duty < 0 ? 0 : duty > 1 ? 1 : duty;
    if (!s_active && s_cal == CAL_IDLE) return; // applied by feed_enable()
    ledc_set_duty(LEDC_LOW_SPEED_MODE, PAC_LEDC_CH, (uint32_t)lroundf(s_duty * PWM_MAX));
    ledc_update_duty(LEDC_LOW_SPEED_MODE, PAC_LEDC_CH);
}

/** Output on (PWM) or off (floating, no pull): off, the unit reads its own sensor alone. */
static void feed_enable(bool on)
{
    if (!on) {
        gpio_set_direction((gpio_num_t)ESPM_PAC_PWM, GPIO_MODE_DISABLE); // also detaches the PWM
        return;
    }
    s_ch.duty = (uint32_t)lroundf(s_duty * PWM_MAX);
    if (ledc_channel_config(&s_ch) != ESP_OK) ESP_LOGE(TAG, "PWM on GPIO%d failed", ESPM_PAC_PWM);
}

/** CN-TH SIG in volts, smoothed; NAN without the ADC. */
static float sense()
{
    if (!s_adc) return NAN;
    int sum = 0, n = 0;
    for (int i = 0; i < 16; i++) {
        int raw, mv;
        if (adc_oneshot_read(s_adc, s_adc_ch, &raw) != ESP_OK) continue;
        if (s_cali) {
            if (adc_cali_raw_to_voltage(s_cali, raw, &mv) != ESP_OK) continue;
        } else {
            mv = raw * 3100 / 4095; // uncalibrated, 12 dB
        }
        sum += mv;
        n++;
    }
    if (!n) return NAN;
    float v = sum / (n * 1000.0f);
    s_volts = std::isnan(s_volts) ? v : s_volts + (v - s_volts) * 0.5f;
    return s_volts;
}

static void sense_init()
{
    adc_unit_t unit;
    if (adc_oneshot_io_to_channel(ESPM_PAC_SENSE, &unit, &s_adc_ch) != ESP_OK || unit != ADC_UNIT_1) {
        ESP_LOGE(TAG, "GPIO%d is no ADC1 pin: no remote temperature", ESPM_PAC_SENSE);
        return;
    }
    adc_oneshot_unit_init_cfg_t unit_cfg = {};
    unit_cfg.unit_id = ADC_UNIT_1;
    adc_oneshot_chan_cfg_t ch_cfg = {};
    ch_cfg.atten = ADC_ATTEN_DB_12;
    ch_cfg.bitwidth = ADC_BITWIDTH_12;
    if (adc_oneshot_new_unit(&unit_cfg, &s_adc) != ESP_OK ||
        adc_oneshot_config_channel(s_adc, s_adc_ch, &ch_cfg) != ESP_OK) {
        ESP_LOGE(TAG, "ADC on GPIO%d failed: no remote temperature", ESPM_PAC_SENSE);
        s_adc = nullptr;
        return;
    }
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t cali = {};
    cali.unit_id = ADC_UNIT_1;
    cali.chan = s_adc_ch;
    cali.atten = ADC_ATTEN_DB_12;
    cali.bitwidth = ADC_BITWIDTH_12;
    if (adc_cali_create_scheme_curve_fitting(&cali, &s_cali) != ESP_OK) s_cali = nullptr;
#elif ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
    adc_cali_line_fitting_config_t cali = {};
    cali.unit_id = ADC_UNIT_1;
    cali.atten = ADC_ATTEN_DB_12;
    cali.bitwidth = ADC_BITWIDTH_12;
    if (adc_cali_create_scheme_line_fitting(&cali, &s_cali) != ESP_OK) s_cali = nullptr;
#endif
    if (!s_cali) ESP_LOGW(TAG, "ADC not calibrated: readings drift more with the chip's temperature");
}

static void feed_init()
{
    // Floating before anything else: a reset pin may have a pull-up, which would shift the reading.
    gpio_config_t io = {};
    io.pin_bit_mask = 1ULL << ESPM_PAC_PWM;
    io.mode = GPIO_MODE_DISABLE;
    io.pull_up_en = GPIO_PULLUP_DISABLE;
    io.pull_down_en = GPIO_PULLDOWN_DISABLE;
    gpio_config(&io);
    ledc_timer_config_t timer = {};
    timer.speed_mode = LEDC_LOW_SPEED_MODE;
    timer.duty_resolution = (ledc_timer_bit_t)PWM_BITS;
    timer.timer_num = PAC_LEDC_TIMER;
    timer.freq_hz = 16000;
    timer.clk_cfg = LEDC_AUTO_CLK;
    if (ledc_timer_config(&timer) != ESP_OK) ESP_LOGE(TAG, "PWM timer failed");
    s_ch.gpio_num = ESPM_PAC_PWM;
    s_ch.speed_mode = LEDC_LOW_SPEED_MODE;
    s_ch.channel = PAC_LEDC_CH;
    s_ch.timer_sel = PAC_LEDC_TIMER;
}

/** NONE: none (any more); returns the previous value. Any task. */
static int16_t set_sensor(int16_t value)
{
    portENTER_CRITICAL(&s_lock);
    int16_t was = s_sensor;
    s_sensor = value;
    portEXIT_CRITICAL(&s_lock);
    return was;
}

static void set_manual(int16_t value)
{
    portENTER_CRITICAL(&s_lock);
    s_manual = value;
    s_manual_at = esp_timer_get_time();
    portEXIT_CRITICAL(&s_lock);
}

static void save_corr()
{
    nvs_handle_t h;
    if (nvs_open("espm_pac", NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_i32(h, "corr", (int32_t)lroundf(s_corr * 1000)) == ESP_OK && nvs_commit(h) == ESP_OK)
        s_corr_saved = s_corr;
    nvs_close(h);
}

static void load_corr()
{
    nvs_handle_t h;
    int32_t v = 0;
    if (nvs_open("espm_pac", NVS_READONLY, &h) != ESP_OK) return;
    if (nvs_get_i32(h, "corr", &v) == ESP_OK && fabsf(v / 1000.0f) <= CORR_MAX) s_corr = s_corr_saved = v / 1000.0f;
    nvs_close(h);
}

static void save_table()
{
    nvs_handle_t h;
    if (nvs_open("espm_pac", NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_blob(h, "cal", &s_tab, sizeof(s_tab)) != ESP_OK || nvs_commit(h) != ESP_OK)
        ESP_LOGE(TAG, "Calibration not saved");
    nvs_close(h);
}

static void load_table()
{
    nvs_handle_t h;
    Table t;
    size_t len = sizeof(t);
    if (nvs_open("espm_pac", NVS_READONLY, &h) != ESP_OK) return;
    if (nvs_get_blob(h, "cal", &t, &len) == ESP_OK && len == sizeof(t) && t.n >= 2 && t.n <= MAXP) s_tab = t;
    nvs_close(h);
}

/**
 * What the unit reports vs what SIG gives by the curve: before feeding a plausibility check, and
 * always a slowly learned correction (ADC, 5 V, tolerances). The unit reports whole degrees; as the
 * temperature drifts, the slow average gets finer than that.
 */
static void compare(int64_t now, float own)
{
    if (std::isnan(own) || !s_state.valid || s_state.inside == -128) return;
    if (now - s_switched_at < 120000000) return; // the unit's reading still settling
    float err = s_state.inside - (own + s_corr);
    if (!s_active) {
        bool ok = fabsf(err) <= CHECK_K;
        if (ok && !s_ok) ESP_LOGI(TAG, "CN-TH reads like the unit: feeding allowed");
        if (!ok && s_ok)
            ESP_LOGW(TAG, "CN-TH reads %.1f °C, the unit %d °C: check the wiring, or calibrate again", own + s_corr,
                     s_state.inside);
        s_ok = ok;
    } else if (fabsf(err) > CHECK_K + 1) {
        // Not reading what's fed (a loose wire?): release, check again.
        ESP_LOGW(TAG, "The unit reads %d °C, fed %.1f °C: feed stopped", s_state.inside, own + s_corr);
        s_ok = false;
    }
    if (fabsf(err) > CHECK_K) return;
    // Time constant about 30 min.
    s_corr += err / 1800;
    s_corr = s_corr < -CORR_MAX ? -CORR_MAX : s_corr > CORR_MAX ? CORR_MAX : s_corr;
    // To flash at most hourly, and only for a real change.
    if (now - s_corr_saved_at >= 3600000000LL && fabsf(s_corr - s_corr_saved) > 0.05f) {
        save_corr();
        s_corr_saved_at = now;
        ESP_LOGI(TAG, "CN-TH correction learned: %+.2f °C", s_corr);
        espm_metric_set("heatpump_feed_correction", "sensor=" ESPM_PAC_UID, "Cel", s_corr);
    }
}

/** Feeds the remote temperature while there is one and CN-TH checks out, else releases the line. */
static void remote_tick()
{
    const int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&s_lock);
    bool stale = s_manual != NONE && now - s_manual_at > s_timeout_us;
    if (stale) s_manual = NONE;
    portEXIT_CRITICAL(&s_lock);
    if (stale) ESP_LOGW(TAG, "REST room temperature older than %lld min: dropped", s_timeout_us / 60000000);
    if (s_cal != CAL_IDLE) return; // the sweep has the feed
    int16_t remote = remote_value();
    float own = celsius_of(s_volts);
    if (!s_active && !std::isnan(own)) s_own = own;
    bool use = remote != NONE && s_ok && !std::isnan(own);
    if (use != s_active) {
        if (use) {
            // Start from the duty that holds SIG where it is now.
            feed_duty(s_volts / VCC);
            feed_enable(true);
        } else {
            feed_enable(false);
        }
        s_active = use;
        s_switched_at = now;
        if (use) ESP_LOGI(TAG, "Room temperature from remote: %.2f °C", remote / 100.0);
        else ESP_LOGI(TAG, "Room temperature from the unit's sensor");
        // RemoteSensing bit 0: LocalTemperature is measured elsewhere.
        set(Thermostat::Id, Thermostat::Attributes::RemoteSensing::Id, esp_matter_bitmap8(use ? 1 : 0));
        espm_metric_set("heatpump_remote_active", "sensor=" ESPM_PAC_UID, "1", use, ESPM_STATE);
        publish_room();
    } else if (use && remote != s_shown) {
        publish_room();
    }
    s_shown = use ? remote : NONE;
    compare(now, own);
}

/** Holds SIG at the remote temperature (every 100 ms while feeding). */
static void regulate()
{
    float v = sense();
    if (!s_active || std::isnan(v) || !s_tab.n) return;
    int16_t remote = remote_value();
    if (remote == NONE) return;
    float want = remote / 100.0f - s_corr;
    want = want < FEED_MIN ? FEED_MIN : want > FEED_MAX ? FEED_MAX : want;
    // SIG follows about half the feed's change (10 kΩ against the divider): integral, settles in ~1 s.
    feed_duty(s_duty + 0.5f * (volts_at(want) - v) / VCC);
}

// ---------------------------------------------------------------------------------------------
// Calibration (UART task)
//
// With the unit off, the feed sweeps CN-TH slowly up and back down while the unit is polled. Each
// change of its whole-degree reading marks the voltage of a half degree (rounding assumed; the
// learned correction takes up the rest). The unit's filter lags the same both ways: the mean of the
// up and the down sweep cancels it.
// ---------------------------------------------------------------------------------------------

static const int KOFS = 20, KN = 80; // half degrees k + 0.5 for k -20 … 59

static void cal_phase(CalPhase p, int64_t now)
{
    s_cal = p;
    s_cal_at = now;
    s_cal_t0 = s_state.inside;
    ESP_LOGI(TAG, "Calibration: %s", CAL_PHASES[p]);
}

static void cal_end(int64_t now)
{
    feed_enable(false);
    s_cal = CAL_IDLE;
    s_switched_at = now; // the check waits for the unit's reading to settle
    s_ok = false;
    espm_metric_set("heatpump_calibrating", "sensor=" ESPM_PAC_UID, "1", 0, ESPM_STATE);
    publish_room();
}

/** retry: wait a day before calibrating on its own again. */
static void cal_fail(int64_t now, const char *why, bool retry)
{
    cal_end(now);
    s_cal_error = why;
    if (retry) s_cal_retry_at = now + CAL_RETRY_US;
    ESP_LOGW(TAG, "Calibration stopped: %s", why);
}

/** Where the reading crossed each half degree, going dir (+1 up, -1 down). The first crossing counts. */
static void crossings(const Sample *s, int n, int dir, float *at)
{
    if (!n) return;
    int last = s[0].t;
    float prev = s[0].mv / 1000.0f;
    for (int i = 1; i < n; i++) {
        float v = s[i].mv / 1000.0f;
        int steps = (s[i].t - last) * dir;
        for (int j = 1; j <= steps; j++) {
            int k = (dir > 0 ? last + j - 1 : last - j) + KOFS; // between k and k + 1
            // Between this poll and the one before; several at once spread over that span.
            if (k >= 0 && k < KN && std::isnan(at[k])) at[k] = prev + (v - prev) * (j - 0.5f) / steps;
        }
        if (steps > 0) last = s[i].t;
        prev = v;
    }
}

static void cal_finish(int64_t now)
{
    if (s_nup < 2) return cal_fail(now, "no readings from the unit", true);
    int net = s_up[s_nup - 1].t - s_up[0].t;
    if (abs(net) < 4)
        return cal_fail(now, "the unit's reading didn't follow CN-TH: check the wiring (or the unit reports no room "
                             "temperature while off)", true);
    int dir = net > 0 ? 1 : -1;
    static float up[KN], down[KN];
    for (int k = 0; k < KN; k++) up[k] = down[k] = NAN;
    crossings(s_up, s_nup, dir, up);
    crossings(s_down, s_ndown, -dir, down);
    Table t = {};
    float lag = 0;
    for (int k = 0; k < KN && t.n < MAXP; k++) {
        if (std::isnan(up[k]) || std::isnan(down[k])) continue;
        t.c[t.n] = k - KOFS + 0.5f;
        t.v[t.n] = (up[k] + down[k]) / 2;
        lag = fmaxf(lag, fabsf(up[k] - down[k]));
        t.n++;
    }
    if (t.n < 6 || t.c[t.n - 1] - t.c[0] < 8) return cal_fail(now, "too few points: the feed shifts CN-TH too little", true);
    for (int i = 2; i < t.n; i++)
        if ((t.v[i] - t.v[i - 1]) * (t.v[1] - t.v[0]) <= 0)
            return cal_fail(now, "the readings don't rise steadily: check the wiring, then calibrate again", true);
    s_tab = t;
    save_table();
    s_corr = 0;
    save_corr();
    s_cal_error = nullptr;
    ESP_LOGI(TAG, "Calibrated: %d points, %.1f to %.1f °C, %.3f to %.3f V (sweep lag up to %.0f mV)", t.n, t.c[0],
             t.c[t.n - 1], t.v[0], t.v[t.n - 1], lag * 1000);
    cal_end(now);
}

/** The sweep has reached a limit in the direction it moves (duty up: SIG up). */
static bool cal_limit(int dir)
{
    int8_t t = s_state.inside;
    if (dir > 0 ? s_volts > ADC_MAX : s_volts < ADC_MIN) return true;
    return (t >= CAL_T_MAX && t > s_cal_t0) || (t <= CAL_T_MIN && t < s_cal_t0);
}

static void sample(Sample *s, int &n)
{
    if (n < MAXS) s[n++] = {(uint16_t)lroundf(s_volts * 1000), s_state.inside};
}

/** Every second: starts a calibration when due, runs it. */
static void cal_tick(int64_t now)
{
    bool off = s_state.valid && !s_state.power && s_state.inside != -128;
    if (!off) s_off_since = now;
    portENTER_CRITICAL(&s_lock);
    int8_t request = s_cal_request;
    s_cal_request = 0;
    portEXIT_CRITICAL(&s_lock);

    if (s_cal == CAL_IDLE) {
        // On its own only until there is a table; again on request.
        bool due = request > 0 || (!s_tab.n && now - s_off_since >= CAL_OFF_US && now >= s_cal_retry_at);
        if (!due || !off || !s_adc || std::isnan(s_volts)) return;
        if (s_active) {
            s_active = false;
            set(Thermostat::Id, Thermostat::Attributes::RemoteSensing::Id, esp_matter_bitmap8(0));
            espm_metric_set("heatpump_remote_active", "sensor=" ESPM_PAC_UID, "1", 0, ESPM_STATE);
        } else {
            feed_duty(s_volts / VCC); // holds SIG where it is
        }
        s_nup = s_ndown = 0;
        s_cal_error = nullptr;
        s_cal_rx = s_last_rx;
        feed_enable(true);
        cal_phase(CAL_TO_LOW, now);
        ESP_LOGI(TAG, "Calibrating CN-TH, about 40 min: leave the unit off");
        espm_metric_set("heatpump_calibrating", "sensor=" ESPM_PAC_UID, "1", 1, ESPM_STATE);
        return;
    }
    if (request < 0) return cal_fail(now, "stopped over REST", false);
    if (!off)
        return cal_fail(now, s_state.valid && s_state.power ? "the unit was switched on" : "the unit went quiet", false);
    if (std::isnan(s_volts)) return cal_fail(now, "no CN-TH voltage", true);
    bool fresh = s_last_rx != s_cal_rx;
    s_cal_rx = s_last_rx;

    switch (s_cal) {
    case CAL_TO_LOW:
        if (s_duty <= D_MIN || cal_limit(-1)) {
            s_cal_lo = s_duty;
            cal_phase(CAL_HOLD_LOW, now);
        } else {
            feed_duty(s_duty - 3 * RAMP);
        }
        break;
    case CAL_HOLD_LOW:
        if (now - s_cal_at >= CAL_HOLD_US) cal_phase(CAL_UP, now);
        break;
    case CAL_UP:
        if (fresh) sample(s_up, s_nup);
        if (s_duty >= D_MAX || cal_limit(1)) cal_phase(CAL_HOLD_HIGH, now);
        else feed_duty(s_duty + RAMP);
        break;
    case CAL_HOLD_HIGH:
        if (now - s_cal_at >= CAL_TOP_US) cal_phase(CAL_DOWN, now);
        break;
    case CAL_DOWN:
        if (fresh) sample(s_down, s_ndown);
        if (s_duty <= s_cal_lo + 1e-4f || cal_limit(-1)) cal_finish(now);
        else feed_duty(s_duty - RAMP);
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------------------------------------
// The bound room sensor (Matter task)
// ---------------------------------------------------------------------------------------------

namespace bindings = chip::app::Clusters::Binding;
using chip::app::ReadClient;

struct Peer {
    chip::FabricIndex fabric;
    chip::NodeId node;
    chip::EndpointId ep;
    bool operator==(const Peer &o) const { return fabric == o.fabric && node == o.node && ep == o.ep; }
};
static bool s_bound;
static Peer s_peer;
static ReadClient *s_client;
static chip::app::AttributePathParams s_path;

/** Lost or not there yet: the unit's own sensor, until the next report. */
static void sensor_lost(const char *why)
{
    if (set_sensor(NONE) != NONE) ESP_LOGW(TAG, "Room sensor %s", why);
}

class SensorReports : public ReadClient::Callback {
    void OnAttributeData(const chip::app::ConcreteDataAttributePath &, chip::TLV::TLVReader *data,
                         const chip::app::StatusIB &status) override
    {
        chip::app::DataModel::Nullable<int16_t> v;
        if (!status.IsSuccess() || !data || chip::app::DataModel::Decode(*data, v) != CHIP_NO_ERROR) return;
        set_sensor(v.IsNull() ? NONE : v.Value());
    }
    void OnSubscriptionEstablished(chip::SubscriptionId) override
    {
        ESP_LOGI(TAG, "Following room sensor 0x%llx/%u", (unsigned long long)s_peer.node, s_peer.ep);
    }
    CHIP_ERROR OnResubscriptionNeeded(ReadClient *client, CHIP_ERROR cause) override
    {
        sensor_lost("gone");
        return ReadClient::Callback::OnResubscriptionNeeded(client, cause);
    }
    void OnDone(ReadClient *client) override
    {
        sensor_lost("given up");
        if (client == s_client) s_client = nullptr;
        chip::Platform::Delete(client);
    }
};
static SensorReports s_reports;

static void subscribe()
{
    s_path = chip::app::AttributePathParams(s_peer.ep, TemperatureMeasurement::Id,
                                            TemperatureMeasurement::Attributes::MeasuredValue::Id);
    s_client = chip::Platform::New<ReadClient>(chip::app::InteractionModelEngine::GetInstance(),
                                               &chip::Server::GetInstance().GetExchangeManager(), s_reports,
                                               ReadClient::InteractionType::Subscribe);
    if (!s_client) return;
    chip::app::ReadPrepareParams params;
    params.mpAttributePathParamsList = &s_path;
    params.mAttributePathParamsListSize = 1;
    params.mMinIntervalFloorSeconds = 10;
    params.mMaxIntervalCeilingSeconds = 300;
    params.mKeepSubscriptions = true;
    // The client finds the sensor, sets up the session and resubscribes on its own.
    if (s_client->SendAutoResubscribeRequest(chip::ScopedNodeId(s_peer.node, s_peer.fabric), std::move(params)) !=
        CHIP_NO_ERROR) {
        chip::Platform::Delete(s_client);
        s_client = nullptr;
    }
}

/** Follows the endpoint's Binding to a Temperature Measurement: a new one, a changed one or none. */
static void binding_tick(chip::System::Layer *, void *)
{
    bool bound = false;
    Peer peer = {};
    for (const auto &e : bindings::Table::GetInstance()) {
        if (e.type != bindings::MATTER_UNICAST_BINDING || e.local != s_ep) continue;
        if (e.clusterId && *e.clusterId != TemperatureMeasurement::Id) continue;
        bound = true;
        peer = {e.fabricIndex, e.nodeId, e.remote};
        break;
    }
    if (bound != s_bound || (bound && !(peer == s_peer))) {
        if (s_client) {
            chip::Platform::Delete(s_client);
            s_client = nullptr;
        }
        sensor_lost(bound ? "changed" : "unlinked");
        s_bound = bound;
        s_peer = peer;
        if (bound) subscribe();
    } else if (bound && !s_client) {
        subscribe(); // the last one gave up
    }
    chip::DeviceLayer::SystemLayer().StartTimer(chip::System::Clock::Seconds32(5), binding_tick, nullptr);
}

// ---------------------------------------------------------------------------------------------

static void task(void *)
{
    static const uint8_t poll[10] = {};
    uint8_t rx[64];
    int64_t last_poll = 0, last_remote = 0, last_feed = 0;
    // A hung task resets the chip, which releases the feed (the PWM runs on in hardware otherwise).
    if (esp_task_wdt_add(nullptr) != ESP_OK) ESP_LOGW(TAG, "Task watchdog not available");
    for (;;) {
        esp_task_wdt_reset();
        int64_t now = esp_timer_get_time() / 1000;
        // Faster while calibrating: finer steps of the unit's reading.
        int64_t every = s_cal != CAL_IDLE && ESPM_PAC_POLL_S > 2 ? 2000 : ESPM_PAC_POLL_S * 1000;
        if (now - last_poll >= every && can_send()) {
            send(POLL_HEADER, poll);
            last_poll = now;
        }
        // A packet ends when the line is quiet for 20 ms.
        int n = uart_read_bytes(PAC_UART, rx, sizeof(rx), pdMS_TO_TICKS(20));
        if (n > 0) parse(rx, n);
        apply_pending();
        if (now - last_feed >= 100) {
            regulate();
            last_feed = now;
        }
        if (now - last_remote >= 1000) {
            cal_tick(esp_timer_get_time());
            remote_tick();
            last_remote = now;
        }
        if (s_state.valid && esp_timer_get_time() - s_last_rx > 30000000) s_state.valid = false;
    }
}

static esp_err_t on_attr(uint16_t, uint32_t cluster, uint32_t attribute, esp_matter_attr_val_t *val, void *)
{
    if (cluster == OnOff::Id && attribute == OnOff::Attributes::OnOff::Id)
        change([&](State &w) { w.power = val->val.b; });
    else if (cluster == Thermostat::Id && attribute == Thermostat::Attributes::SystemMode::Id) {
        uint8_t m = val->val.u8;
        change([&](State &w) {
            w.power = m != 0;
            for (int i = 0; i < 5; i++)
                if (MODE_MATTER[i] == m) w.mode = (Mode)i;
        });
    } else if (cluster == Thermostat::Id && (attribute == Thermostat::Attributes::OccupiedHeatingSetpoint::Id ||
                                             attribute == Thermostat::Attributes::OccupiedCoolingSetpoint::Id)) {
        int x2 = (int)lroundf(val->val.i16 / 50.0f);
        change([&](State &w) { w.target_x2 = x2 < 32 ? 32 : x2 > 60 ? 60 : x2; });
    } else if (cluster == FanControl::Id && attribute == FanControl::Attributes::FanMode::Id) {
        static const uint8_t fan_of[] = {0, 1, 3, 5, 5, 0, 0};
        uint8_t m = val->val.u8;
        change([&](State &w) { w.fan = m < 7 ? fan_of[m] : 0; });
    }
    return ESP_OK;
}

#if ESPM_HTTP
static esp_err_t get_state(httpd_req_t *req)
{
    State s = s_state;
    portENTER_CRITICAL(&s_lock);
    int16_t sensor = s_sensor, manual = s_manual;
    int64_t age = esp_timer_get_time() - s_manual_at;
    portEXIT_CRITICAL(&s_lock);
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "uid", ESPM_PAC_UID);
    cJSON_AddStringToObject(json, "peripheral", "panasonic-heatpump");
    cJSON_AddBoolToObject(json, "online", s.valid);
    cJSON_AddBoolToObject(json, "power", s.power);
    cJSON_AddStringToObject(json, "mode", MODE_NAMES[s.mode]);
    cJSON_AddNumberToObject(json, "target", s.target_x2 / 2.0);
    if (s.fan) cJSON_AddNumberToObject(json, "fan", s.fan);
    else cJSON_AddStringToObject(json, "fan", "auto");
    if (s.inside != -128) cJSON_AddNumberToObject(json, "inside", s.inside);
    if (s.outside != -128) cJSON_AddNumberToObject(json, "outside", s.outside);
    Extra e = s_ext;
    if (e.valid) {
        uint16_t r = running_state();
        cJSON_AddStringToObject(json, "running", r & 0x01 ? "heat" : r & 0x02 ? "cool" : r & 0x04 ? "fan" : "idle");
        cJSON_AddBoolToObject(json, "defrost", e.defrost);
        if (e.coil != -128) cJSON_AddNumberToObject(json, "coil", e.coil);
        if (e.humidity) cJSON_AddNumberToObject(json, "humidity", e.humidity);
        cJSON_AddNumberToObject(json, "watts", e.watts);
        cJSON_AddNumberToObject(json, "amps", roundf(e.amps * 10) / 10);
    }
    cJSON *room = cJSON_AddObjectToObject(json, "room");
    cJSON_AddStringToObject(room, "source", !s_active ? "unit" : manual != NONE ? "manual" : "sensor");
    cJSON *cal = cJSON_AddObjectToObject(room, "calibration");
    CalPhase phase = s_cal;
    const char *error = s_cal_error;
    uint8_t n = s_tab.n;
    cJSON_AddStringToObject(cal, "state", phase != CAL_IDLE ? "running" : n ? "done" : "none");
    if (phase != CAL_IDLE) cJSON_AddStringToObject(cal, "phase", CAL_PHASES[phase]);
    if (n) {
        cJSON_AddNumberToObject(cal, "points", n);
        cJSON_AddNumberToObject(cal, "from", s_tab.c[0]);
        cJSON_AddNumberToObject(cal, "to", s_tab.c[n - 1]);
    }
    if (error) cJSON_AddStringToObject(cal, "error", error);
    cJSON_AddBoolToObject(room, "check", s_ok);
    if (!std::isnan(s_own)) cJSON_AddNumberToObject(room, "own", roundf((s_own + s_corr) * 10) / 10);
    cJSON_AddNumberToObject(room, "correction", roundf(s_corr * 100) / 100);
    if (!std::isnan(s_volts)) cJSON_AddNumberToObject(room, "volts", roundf(s_volts * 1000) / 1000);
    if (s_active) cJSON_AddNumberToObject(room, "duty", roundf(s_duty * 1000) / 1000);
    if (sensor != NONE) cJSON_AddNumberToObject(room, "sensor", sensor / 100.0);
    if (manual != NONE) {
        cJSON_AddNumberToObject(room, "manual", manual / 100.0);
        cJSON_AddNumberToObject(room, "age", (double)(age / 1000000));
    }
    return espm_send_json(req, json);
}

static esp_err_t post_state(httpd_req_t *req)
{
    cJSON *body = espm_read_json(req);
    if (!body) return ESP_FAIL;
    cJSON *power = cJSON_GetObjectItem(body, "power"), *mode = cJSON_GetObjectItem(body, "mode");
    cJSON *target = cJSON_GetObjectItem(body, "target"), *fan = cJSON_GetObjectItem(body, "fan");
    cJSON *room = cJSON_GetObjectItem(body, "room"), *calibrate = cJSON_GetObjectItem(body, "calibrate");
    if (room && !(cJSON_IsNull(room) || (cJSON_IsNumber(room) && fabs(room->valuedouble) < 300))) {
        cJSON_Delete(body);
        return espm_send_error(req, 400, "room: a temperature in °C, or null to drop it");
    }
    if (calibrate && !cJSON_IsBool(calibrate)) {
        cJSON_Delete(body);
        return espm_send_error(req, 400, "calibrate: true to start, false to stop");
    }
    if (cJSON_IsTrue(calibrate) && (!s_state.valid || s_state.power || s_state.inside == -128)) {
        cJSON_Delete(body);
        return espm_send_error(req, 409, "calibrate: the unit must be online and off");
    }
    if (calibrate) {
        portENTER_CRITICAL(&s_lock);
        s_cal_request = cJSON_IsTrue(calibrate) ? 1 : -1;
        portEXIT_CRITICAL(&s_lock);
    }
    if (power || mode || target || fan)
        change([&](State &w) {
            if (cJSON_IsBool(power)) w.power = cJSON_IsTrue(power);
            if (cJSON_IsString(mode))
                for (int i = 0; i < 5; i++)
                    if (!strcmp(mode->valuestring, MODE_NAMES[i])) w.mode = (Mode)i;
            if (cJSON_IsNumber(target)) {
                int x2 = (int)lround(target->valuedouble * 2);
                w.target_x2 = x2 < 32 ? 32 : x2 > 60 ? 60 : x2;
            }
            if (cJSON_IsNumber(fan) && fan->valuedouble >= 1 && fan->valuedouble <= 5) w.fan = (uint8_t)fan->valuedouble;
            else if (cJSON_IsString(fan)) w.fan = 0;
        });
    if (room) set_manual(cJSON_IsNull(room) ? NONE : (int16_t)lround(room->valuedouble * 100));
    cJSON_Delete(body);
    return espm_send_ok(req);
}
#endif

void espm_pac_init()
{
    // Released first: the unit keeps its own sensor until a remote value arrives.
    feed_init();

    endpoint::room_air_conditioner::config_t config;
    config.on_off.on_off = false;
    endpoint_t *ep = endpoint::room_air_conditioner::create(espm_node(), &config, ENDPOINT_FLAG_NONE, nullptr);
    s_ep = endpoint::get_id(ep);
    cluster::fan_control::config_t fan;
    cluster::fan_control::create(ep, &fan, CLUSTER_FLAG_SERVER);
    cluster_t *thermostat = cluster::get(ep, Thermostat::Id);
    cluster::thermostat::attribute::create_outdoor_temperature(thermostat, nullable<int16_t>());
    cluster::thermostat::attribute::create_remote_sensing(thermostat, 0);
    cluster::thermostat::attribute::create_thermostat_running_state(thermostat, 0);

    // The room sensor: a Binding names it, the Temperature Measurement client reads it.
    cluster::binding::config_t binding;
    cluster::binding::create(ep, &binding, CLUSTER_FLAG_SERVER);
    cluster::temperature_measurement::config_t temperature;
    cluster::temperature_measurement::create(ep, &temperature, CLUSTER_FLAG_CLIENT);

    espm_on_attribute(s_ep, on_attr, nullptr);
#if ESPM_HTTP
    espm_route(HTTP_GET, "/api/v1/peripherals/" ESPM_PAC_UID, get_state);
    espm_route(HTTP_POST, "/api/v1/peripherals/" ESPM_PAC_UID, post_state);
#endif
}

void espm_pac_start()
{
    s_timeout_us = (int64_t)(ESPM_PAC_TIMEOUT_MIN) * 60000000;
    load_corr();
    load_table();
    if (s_tab.n)
        ESP_LOGI(TAG, "CN-TH calibrated %.1f to %.1f °C, correction %+.2f °C", s_tab.c[0], s_tab.c[s_tab.n - 1], s_corr);
    else
        ESP_LOGI(TAG, "CN-TH not calibrated yet: starts once the unit has been off for 10 min");
    sense_init();

    uart_config_t uart = {};
    uart.baud_rate = 9600;
    uart.data_bits = UART_DATA_8_BITS;
    uart.parity = UART_PARITY_EVEN;
    uart.stop_bits = UART_STOP_BITS_1;
    uart.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    uart.source_clk = UART_SCLK_DEFAULT;
    uart_driver_install(PAC_UART, 256, 0, 0, nullptr, 0);
    uart_param_config(PAC_UART, &uart);
    uart_set_pin(PAC_UART, ESPM_PAC_TX, ESPM_PAC_RX, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    xTaskCreate(task, "espm_pac", 4096, nullptr, 4, nullptr);
    espm_locked([] { binding_tick(nullptr, nullptr); });
    ESP_LOGI(TAG, "CN-CNT on RX %d / TX %d, CN-TH feed GPIO%d, sense GPIO%d", ESPM_PAC_RX, ESPM_PAC_TX,
             ESPM_PAC_PWM, ESPM_PAC_SENSE);
}
