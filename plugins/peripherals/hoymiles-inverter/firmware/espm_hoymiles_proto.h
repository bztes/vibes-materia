// The Hoymiles radio protocol, without the radio: frames, models, measurements. No ESP-IDF here, so
// it can be tested on a computer. Protocol as worked out by the OpenDTU project
// (https://github.com/tbnobody/OpenDTU, GPL-2.0-or-later).
#pragma once

#include <math.h>
#include <stddef.h>
#include <stdint.h>

static constexpr size_t HOY_MAX_FRAME = 32;
static constexpr int HOY_MAX_PANELS = 6;

/** Where a model's answer has what: byte offsets, all values big endian. */
struct hoy_model_t {
    const char *name;
    bool sub_ghz; // CMT2300A at 868 MHz, else nRF24L01+ at 2.4 GHz
    uint8_t panels;
    uint8_t dc_power[HOY_MAX_PANELS]; // 0.1 W
    uint8_t total[HOY_MAX_PANELS];    // Wh, 4 bytes
    uint8_t today[HOY_MAX_PANELS];    // Wh
    uint8_t voltage;                  // 0.1 V (three-phase: L1)
    uint8_t frequency;                // 0.01 Hz
    uint8_t power;                    // 0.1 W
    uint8_t current;                  // 0.01 A
    uint8_t phases;                   // currents in a row
    uint8_t temperature;              // 0.1 °C, signed; the last value we need
};

struct hoy_values_t {
    double power = NAN;       // W, AC
    double voltage = NAN;     // V
    double current = NAN;     // A, sum of the phases
    double frequency = NAN;   // Hz
    double temperature = NAN; // °C
    double total = NAN;       // Wh since the inverter was made
    double today = NAN;       // Wh
    int panels = 0;
    double panel_power[HOY_MAX_PANELS] = {}; // W, DC
};

/** 12 hex digits as printed on the inverter; 0: not one. */
uint64_t hoy_serial(const char *text);
/** By the serial number's first four digits; null: unknown. */
const hoy_model_t *hoy_model(uint64_t serial);

// Requests: each writes a frame (up to HOY_MAX_FRAME) and returns its length.
/** What to ask for. */
enum hoy_data_t : uint8_t { HOY_HARDWARE = 0x00, HOY_LIMIT = 0x05, HOY_VALUES = 0x0B };
/** "Send this"; the inverter sets its clock to `time` (Unix). */
size_t hoy_request_data(uint8_t *out, uint64_t inverter, uint64_t dtu, hoy_data_t what, uint32_t time);
/** "Make at most `watts`"; `permanent`: also after the next night. */
size_t hoy_request_limit(uint8_t *out, uint64_t inverter, uint64_t dtu, const hoy_model_t &model, double watts,
                         bool permanent);
/** "Send part `id` again." */
size_t hoy_request_part(uint8_t *out, uint64_t inverter, uint64_t dtu, uint8_t id);
/** HMS/HMT: "listen on `channel`" (EU band, 860 MHz + channel × 250 kHz). */
size_t hoy_request_channel(uint8_t *out, uint64_t inverter, uint64_t dtu, uint8_t channel);

/** Whether an HMS/HMT inverter's frame is to us. HM and HERF name themselves twice instead. */
bool hoy_is_to(const uint8_t *frame, size_t n, uint64_t dtu);

/** Collects the parts of an answer. */
class HoyAnswer {
public:
    /** To a request frame: its first byte, the command, comes back with bit 7 set. */
    HoyAnswer(uint64_t inverter, uint8_t command) : m_inverter(inverter), m_command(command | 0x80) {}
    /** A received frame. Ignored if broken, or not from our inverter. That it is to us, the radio checks. */
    void add(const uint8_t *frame, size_t n);
    bool empty() const { return m_seen == 0; }
    /** The part to ask for again, 0: complete. */
    uint8_t missing() const;
    /** Decode a complete answer. False: checksum wrong or too short. */
    bool decode(const hoy_model_t &model, hoy_values_t &out) const;
    /** … to HOY_LIMIT: percent of the rated power, the inverter doesn't tell watts. */
    bool decode_limit(double &percent) const;
    /** … to HOY_HARDWARE: the rated power in W, 0: unknown hardware. */
    bool decode_rated(int &watts) const;

private:
    /** Joins the parts and checks the checksum: the length without it, 0: broken. */
    size_t join(uint8_t *out) const;
    static constexpr int MAX_PARTS = 12;
    uint64_t m_inverter;
    uint8_t m_command;
    uint8_t m_data[MAX_PARTS][HOY_MAX_FRAME];
    uint8_t m_len[MAX_PARTS] = {};
    uint16_t m_seen = 0; // bit i: part i + 1
    uint8_t m_last = 0;  // number of the final part, 0: not seen
};
