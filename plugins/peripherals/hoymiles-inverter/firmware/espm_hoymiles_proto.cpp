#include "espm_hoymiles_proto.h"

#include <string.h>

// name, sub-GHz, panels, DC power, total, today, V, Hz, W, A, phases, °C
static const hoy_model_t HM1 = {"HM-300/350/400", false, 1, {6}, {8}, {12}, 14, 16, 18, 22, 1, 26};
static const hoy_model_t HM2 = {"HM-600/700/800", false, 2, {6, 12}, {14, 18}, {22, 24}, 26, 28, 30, 34, 1, 38};
static const hoy_model_t HM4 = {"HM-1000/1200/1500", false, 4, {8, 10, 30, 32}, {12, 16, 34, 38}, {20, 22, 42, 44},
                                46, 48, 50, 54, 1, 58};
static const hoy_model_t HERF1 = {"HERF-300", false, 1, {10}, {14}, {22}, 26, 28, 30, 34, 1, 38};
static const hoy_model_t HERF2 = {"HERF-600/800", false, 2, {10, 12}, {14, 18}, {22, 24}, 26, 28, 30, 34, 1, 38};
static const hoy_model_t HERF4 = {"HERF-1600/1800", false, 4, {8, 10, 30, 32}, {12, 16, 34, 38}, {20, 22, 42, 44},
                                  46, 48, 50, 54, 1, 58};
static const hoy_model_t HMS1 = {"HMS-300/350/400/450/500", true, 1, {6}, {8}, {12}, 14, 16, 18, 22, 1, 26};
static const hoy_model_t HMS1V2 = {"HMS-450/500 v2", true, 1, {10}, {14}, {22}, 26, 28, 30, 34, 1, 38};
static const hoy_model_t HMS2 = {"HMS-600/700/800/900/1000", true, 2, {10, 12}, {14, 18}, {22, 24}, 26, 28, 30, 34, 1, 38};
static const hoy_model_t HMS4 = {"HMS-1600/1800/2000", true, 4, {10, 12, 34, 36}, {14, 18, 38, 42}, {22, 24, 46, 48},
                                 50, 52, 54, 58, 1, 62};
static const hoy_model_t HMT4 = {"HMT-1600/1800/2000", true, 4, {8, 10, 30, 32}, {12, 16, 34, 38}, {20, 22, 42, 44},
                                 68, 80, 82, 86, 3, 94};
static const hoy_model_t HMT6 = {"HMT-1800/2250", true, 6, {8, 10, 30, 32, 52, 54}, {12, 16, 34, 38, 56, 60},
                                 {20, 22, 42, 44, 64, 66}, 68, 80, 82, 86, 3, 94};

uint64_t hoy_serial(const char *text)
{
    uint64_t v = 0;
    int n = 0;
    for (; text[n]; n++) {
        const char c = text[n];
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0 || n >= 12) return 0;
        v = v << 4 | d;
    }
    return n == 12 ? v : 0;
}

const hoy_model_t *hoy_model(uint64_t serial)
{
    const uint16_t prefix = serial >> 32;
    switch (prefix) {
    case 0x1361: return &HMT4;
    case 0x1382: return &HMT6;
    case 0x1164: case 0x1166: case 0x1420: case 0x1421: return &HMS4;
    case 0x1143: case 0x1144: case 0x1146: case 0x114A: case 0x1410: return &HMS2;
    case 0x1124: return &HMS1;
    case 0x1125: case 0x1400: return &HMS1V2;
    case 0x2841: return &HERF1;
    case 0x2821: return &HERF2;
    case 0x2801: return &HERF4;
    case 0x1022: return &HM1;
    case 0x1042: return &HM2;
    case 0x1062: return &HM4;
    }
    switch (prefix >> 4) {
    case 0x112: return &HM1;
    case 0x114: return &HM2;
    case 0x116: return &HM4;
    }
    return nullptr;
}

static uint8_t crc8(const uint8_t *data, size_t n)
{
    uint8_t crc = 0;
    while (n--) {
        crc ^= *data++;
        for (int b = 0; b < 8; b++) crc = (crc << 1) ^ (crc & 0x80 ? 0x01 : 0);
    }
    return crc;
}

static uint16_t crc16(const uint8_t *data, size_t n)
{
    uint16_t crc = 0xFFFF;
    while (n--) {
        crc ^= *data++;
        for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ (crc & 1 ? 0xA001 : 0);
    }
    return crc;
}

static void put16(uint8_t *out, uint16_t v)
{
    out[0] = v >> 8;
    out[1] = v;
}

static void put32(uint8_t *out, uint32_t v)
{
    put16(out, v >> 16);
    put16(out + 2, v);
}

/** Frames name both ends by the last 8 digits of their serial numbers. */
static void start(uint8_t *out, uint8_t command, uint64_t inverter, uint64_t dtu)
{
    memset(out, 0, HOY_MAX_FRAME);
    out[0] = command;
    put32(out + 1, inverter);
    put32(out + 5, dtu);
}

static size_t finish(uint8_t *out, size_t n)
{
    out[n] = crc8(out, n);
    return n + 1;
}

size_t hoy_request_data(uint8_t *out, uint64_t inverter, uint64_t dtu, hoy_data_t what, uint32_t time)
{
    start(out, 0x15, inverter, dtu);
    out[9] = 0x80;
    out[10] = what;
    put32(out + 12, time);
    put16(out + 24, crc16(out + 10, 14));
    return finish(out, 26);
}

size_t hoy_request_part(uint8_t *out, uint64_t inverter, uint64_t dtu, uint8_t id)
{
    start(out, 0x15, inverter, dtu);
    out[9] = 0x80 | id;
    return finish(out, 10);
}

size_t hoy_request_limit(uint8_t *out, uint64_t inverter, uint64_t dtu, const hoy_model_t &model, double watts,
                         bool permanent)
{
    start(out, 0x51, inverter, dtu);
    out[9] = 0x81;
    out[10] = 0x0B; // limit the power
    put16(out + 12, lround(watts * 10));
    // In watts (bit 0: percent), and whether to keep it: the 868 MHz models have another bit for that.
    put16(out + 14, !permanent ? 0 : model.sub_ghz ? 0x0002 : 0x0100);
    put16(out + 16, crc16(out + 10, 6));
    return finish(out, 18);
}

size_t hoy_request_channel(uint8_t *out, uint64_t inverter, uint64_t dtu, uint8_t channel)
{
    start(out, 0x56, inverter, dtu);
    out[9] = 0x02; // EU
    out[10] = 0x15;
    out[11] = 0x21;
    out[12] = channel;
    out[13] = 0x14;
    return finish(out, 14);
}

static bool has_id(const uint8_t *at, uint64_t serial)
{
    uint8_t id[4];
    put32(id, serial);
    return !memcmp(at, id, 4);
}

bool hoy_is_to(const uint8_t *frame, size_t n, uint64_t dtu) { return n >= 9 && has_id(frame + 5, dtu); }

void HoyAnswer::add(const uint8_t *frame, size_t n)
{
    // Command, inverter, DTU (HM, HERF: the inverter again), part number, data …, checksum.
    if (n < 12 || n > HOY_MAX_FRAME || crc8(frame, n - 1) != frame[n - 1]) return;
    if (frame[0] != m_command || !has_id(frame + 1, m_inverter)) return;
    const int id = frame[9] & 0x7F;
    if (id < 1 || id > MAX_PARTS) return;
    m_len[id - 1] = n - 11;
    memcpy(m_data[id - 1], frame + 10, n - 11);
    m_seen |= 1 << (id - 1);
    if (frame[9] & 0x80) m_last = id;
}

uint8_t HoyAnswer::missing() const
{
    for (int i = 0; i < MAX_PARTS; i++) {
        if (m_last && i >= m_last) return 0;
        if (!(m_seen & (1 << i))) return i + 1;
    }
    return 0;
}

size_t HoyAnswer::join(uint8_t *b) const
{
    if (!m_last || missing()) return 0;
    size_t n = 0;
    for (int i = 0; i < m_last; i++) {
        memcpy(b + n, m_data[i], m_len[i]);
        n += m_len[i];
    }
    if (n < 3 || crc16(b, n - 2) != (b[n - 2] << 8 | b[n - 1])) return 0;
    return n - 2;
}

bool HoyAnswer::decode_limit(double &percent) const
{
    uint8_t b[MAX_PARTS * HOY_MAX_FRAME];
    if (join(b) < 4) return false;
    percent = fmin(100, (b[2] << 8 | b[3]) / 10.0);
    return true;
}

bool HoyAnswer::decode_rated(int &watts) const
{
    /** The hardware's part number starts with these three bytes. */
    static const struct {
        uint32_t part;
        uint16_t watts;
    } RATED[] = {
        // HM
        {0x101010, 300}, {0x101020, 350}, {0x101030, 400}, {0x101040, 400}, {0x101110, 600}, {0x101120, 700},
        {0x101130, 800}, {0x101140, 800}, {0x101210, 1200}, {0x100230, 1500}, {0x101230, 1500},
        // HMS
        {0x102011, 300}, {0x102021, 350}, {0x102041, 400}, {0x101051, 450}, {0x102051, 450}, {0x101071, 500},
        {0x102071, 500}, {0x102111, 600}, {0x102121, 700}, {0x102141, 800}, {0x101141, 800}, {0x101151, 900},
        {0x102151, 900}, {0x102171, 1000}, {0x101171, 1000}, {0x102241, 1600}, {0x101251, 1800}, {0x102251, 1800},
        {0x101271, 2000}, {0x102271, 2000},
        // HMT
        {0x103241, 1600}, {0x103251, 1800}, {0x103271, 2000}, {0x103311, 1800}, {0x103331, 2250},
        // HERF
        {0xF10110, 600}, {0xF10114, 800}, {0xF10124, 1600}, {0xF10122, 1800},
    };
    uint8_t b[MAX_PARTS * HOY_MAX_FRAME];
    if (join(b) < 6) return false;
    const uint32_t part = b[2] << 16 | b[3] << 8 | b[4];
    watts = 0;
    for (const auto &r : RATED)
        if (r.part == part) watts = r.watts;
    if (part == 0x101010 && b[5] == 0x15) watts = 210; // HM-300 limited to 70 % in the factory
    return true;
}

bool HoyAnswer::decode(const hoy_model_t &m, hoy_values_t &out) const
{
    uint8_t b[MAX_PARTS * HOY_MAX_FRAME];
    // With little sun the inverter sends short answers whose checksum is right.
    if (join(b) < m.temperature + 2u) return false;

    auto u16 = [&](int at) { return (uint16_t)(b[at] << 8 | b[at + 1]); };
    out = hoy_values_t();
    out.power = u16(m.power) / 10.0;
    out.voltage = u16(m.voltage) / 10.0;
    out.frequency = u16(m.frequency) / 100.0;
    out.temperature = (int16_t)u16(m.temperature) / 10.0;
    out.current = out.total = out.today = 0;
    for (int i = 0; i < m.phases; i++) out.current += u16(m.current + 2 * i) / 100.0;
    out.panels = m.panels;
    for (int i = 0; i < m.panels; i++) {
        out.panel_power[i] = u16(m.dc_power[i]) / 10.0;
        out.total += (uint32_t)u16(m.total[i]) << 16 | u16(m.total[i] + 2);
        out.today += u16(m.today[i]);
    }
    return true;
}
