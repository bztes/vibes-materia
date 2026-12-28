// Decoders of the "smart-meter" peripheral. Every protocol ends in Obis::put(): OBIS codes
// (IEC 62056-61, e.g. 1-0:1.8.0 imported energy) name the values in nearly all of them.
#include "espm_meter_decode.h"

#include <ctype.h>
#include <memory>
#include <stdlib.h>
#include <string.h>

/** Longest telegram: P1 of a three-phase meter with gas and water is about 2 KB. */
static const size_t MAX_TELEGRAM = 4096;
static const int MAX_DEPTH = 8; // of nested structures

// ---------------------------------------------------------------------------------------------
// Values
// ---------------------------------------------------------------------------------------------

static void take(double &to, double from)
{
    if (!isnan(from)) to = from;
}

void espm_meter_values_t::merge(const espm_meter_values_t &v)
{
    take(power, v.power);
    take(imported, v.imported);
    take(exported, v.exported);
    for (int i = 0; i < 3; i++) {
        take(phase_power[i], v.phase_power[i]);
        take(voltage[i], v.voltage[i]);
        take(current[i], v.current[i]);
    }
}

bool espm_meter_values_t::any() const
{
    if (!isnan(power) || !isnan(imported) || !isnan(exported)) return true;
    for (int i = 0; i < 3; i++)
        if (!isnan(phase_power[i]) || !isnan(voltage[i]) || !isnan(current[i])) return true;
    return false;
}

/** Imported minus exported; NAN when neither is known. */
static double net(double in, double out)
{
    if (isnan(in) && isnan(out)) return NAN;
    return (isnan(in) ? 0 : in) - (isnan(out) ? 0 : out);
}

/** The values of one telegram by their OBIS code A-B:C.D.E*F. */
struct EspmMeterDecoder::Obis {
    espm_meter_values_t v;
    double in = NAN, out = NAN, sum = NAN, abs = NAN;  // total power
    double tariff_in = NAN, tariff_out = NAN;           // sums over the tariffs
    double phase_in[3] = {NAN, NAN, NAN}, phase_out[3] = {NAN, NAN, NAN};

    static bool electricity(const uint8_t *o) { return o[0] == 1 && o[1] <= 1 && o[5] == 255; }

    void put(int c, int d, int e, double x)
    {
        if (d == 8 && (c == 1 || c == 2)) {
            double &total = c == 1 ? v.imported : v.exported;
            double &tariffs = c == 1 ? tariff_in : tariff_out;
            if (e == 0) total = x;
            else if (e <= 8) tariffs = (isnan(tariffs) ? 0 : tariffs) + x;
            return;
        }
        if (d != 7 || e != 0) return;
        if (c == 1) in = x;
        else if (c == 2) out = x;
        else if (c == 15) abs = x;
        else if (c == 16) sum = x;
        else if (c > 20 && c < 80) { // 21–40 phase 1, 41–60 phase 2, 61–80 phase 3
            int phase = (c - 21) / 20, what = (c - 21) % 20 + 1;
            if (what == 1) phase_in[phase] = x;
            else if (what == 2) phase_out[phase] = x;
            else if (what == 11) v.current[phase] = x;
            else if (what == 12) v.voltage[phase] = x;
            else if (what == 16) v.phase_power[phase] = x;
        }
    }

    espm_meter_values_t result() const
    {
        espm_meter_values_t r = v;
        if (isnan(r.imported)) r.imported = tariff_in;
        if (isnan(r.exported)) r.exported = tariff_out;
        for (int i = 0; i < 3; i++)
            if (isnan(r.phase_power[i])) r.phase_power[i] = net(phase_in[i], phase_out[i]);
        r.power = !isnan(sum) ? sum : net(in, out);
        if (isnan(r.power)) r.power = abs;
        if (isnan(r.power))
            for (double p : r.phase_power)
                if (!isnan(p)) r.power = (isnan(r.power) ? 0 : r.power) + p;
        return r;
    }
};

// ---------------------------------------------------------------------------------------------
// Checksums
// ---------------------------------------------------------------------------------------------

/** Reflected CRC-16: polynomial 0x8408 (X.25, Kermit) or 0xA001 (ARC). */
static uint16_t crc16(uint16_t crc, uint8_t b, uint16_t poly)
{
    crc ^= b;
    for (int i = 0; i < 8; i++) crc = crc & 1 ? (crc >> 1) ^ poly : crc >> 1;
    return crc;
}

static uint16_t x25(const uint8_t *p, size_t n)
{
    uint16_t crc = 0xFFFF;
    while (n--) crc = crc16(crc, *p++, 0x8408);
    return crc ^ 0xFFFF;
}

static uint16_t le16(const uint8_t *p) { return p[0] | p[1] << 8; }

// ---------------------------------------------------------------------------------------------
// Finding telegrams
// ---------------------------------------------------------------------------------------------

static const uint8_t SML_START[8] = {0x1B, 0x1B, 0x1B, 0x1B, 1, 1, 1, 1};

bool EspmMeterDecoder::set_key(const char *hex)
{
    m_has_key = false;
    if (strlen(hex) != 32) return false;
    for (int i = 0; i < 16; i++) {
        char two[3] = {hex[2 * i], hex[2 * i + 1], 0}, *end;
        m_key[i] = strtoul(two, &end, 16);
        if (*end || two[0] == '-' || two[0] == '+' || two[0] == ' ') return false;
    }
    return m_has_key = true;
}

void EspmMeterDecoder::reset()
{
    m_state = SEARCH;
    m_buf.clear();
    m_apdu.clear();
    m_gbt.clear();
    memset(m_last, 0, sizeof(m_last));
}

void EspmMeterDecoder::idle(int ms)
{
    // Frames come in one go. Slow text (300 baud, or while the meter collects its registers) may pause.
    if (!m_tic && ms >= (m_state == TEXT ? 2000 : 150)) {
        m_state = SEARCH;
        m_buf.clear();
    }
}

void EspmMeterDecoder::feed(const uint8_t *data, size_t n)
{
    while (n--) m_tic ? tic_byte(*data++) : byte(*data++);
}

void EspmMeterDecoder::begin(State s, uint8_t b)
{
    m_state = s;
    m_buf.clear();
    m_buf.push_back(b);
}

void EspmMeterDecoder::fail()
{
    errors++;
    m_state = SEARCH;
}

/** Printable, or a control character of a text telegram (the top bit may be parity). */
static bool is_text(uint8_t b)
{
    b &= 0x7F;
    return (b >= 0x20 && b < 0x7F) || b == '\r' || b == '\n' || b == 2 || b == 3;
}

void EspmMeterDecoder::byte(uint8_t b)
{
    memmove(m_last, m_last + 1, 7);
    m_last[7] = b;
    if (!memcmp(m_last, SML_START, 8)) { // also after a broken telegram
        m_state = SML;
        m_buf.clear();
        m_crc = 0xFFFF;
        for (uint8_t s : SML_START) m_crc = crc16(m_crc, s, 0x8408);
        m_word = 0;
        m_escape = false;
        return;
    }
    if (m_state != SEARCH && m_buf.size() >= MAX_TELEGRAM) return fail();

    if (m_state == TEXT && !is_text(b)) m_state = SEARCH; // looked like one; `b` may start another
    if (m_state == SEARCH) {
        if ((b & 0x7F) == '/') begin(TEXT, b);
        else if (b == 0x7E) begin(HDLC, b);
        else if (b == 0x68) begin(MBUS, b);
        else if (b == 0xDB) begin(CIPHERED, b);
        return;
    }
    if (m_state == SML) return sml_byte(b);

    m_buf.push_back(b);
    const uint8_t *p = m_buf.data();
    const size_t n = m_buf.size();
    switch (m_state) {
    case TEXT: {
        // Ends with the line of the '!', which may carry a checksum.
        if ((b & 0x7F) != '\n') return;
        size_t i = n - 1;
        while (i > 0 && (p[i] & 0x7F) != '!' && n - i < 8) i--;
        if ((p[i] & 0x7F) != '!') return;
        m_state = SEARCH;
        return text_done();
    }
    case HDLC:
        // Flag, format type 3 with the length (without the flags), …, flag.
        if (n == 2) {
            if (b == 0x7E) m_buf.pop_back(); // end of one frame, start of the next
            else if ((b & 0xF0) != 0xA0) m_state = SEARCH;
            return;
        }
        if (n < 3 || n < ((p[1] & 7u) << 8 | p[2]) + 2u) return;
        m_state = SEARCH;
        return hdlc_done();
    case MBUS:
        // 68 L L 68, L bytes, checksum, 16.
        if (n == 4 && (p[1] != p[2] || p[3] != 0x68 || p[1] < 3)) m_state = SEARCH;
        if (n < 4 || n < p[1] + 6u) return;
        m_state = SEARCH;
        return mbus_done();
    case CIPHERED: {
        // On its own, without a frame around it (Luxembourg's P1): title, length, content.
        if (n == 2 && b != 8) m_state = SEARCH;
        if (n < 13) return;
        size_t len = p[10], head = 11;
        if (len == 0x81) len = p[11], head = 12;
        else if (len == 0x82) len = p[11] << 8 | p[12], head = 13;
        if (len < 17 || len > MAX_TELEGRAM) m_state = SEARCH;
        if (n < head + len) return;
        m_state = SEARCH;
        return apdu(p, n);
    }
    default: return;
    }
}

// ---------------------------------------------------------------------------------------------
// SML (Smart Message Language, German meters)
// ---------------------------------------------------------------------------------------------

/** One byte after the start: groups of four, 1B1B1B1B escapes the next group. */
void EspmMeterDecoder::sml_byte(uint8_t b)
{
    // The end (1A, padding, checksum): its checksum covers the bytes up to itself.
    const bool checksum = m_escape && m_word >= 2 && m_buf[m_buf.size() - m_word] == 0x1A;
    if (!checksum) m_crc = crc16(m_crc, b, 0x8408);
    m_buf.push_back(b);
    if (++m_word < 4) return;
    m_word = 0;
    const size_t n = m_buf.size();
    const uint8_t *w = m_buf.data() + n - 4;
    const bool esc = w[0] == 0x1B && w[1] == 0x1B && w[2] == 0x1B && w[3] == 0x1B;
    if (!m_escape) {
        m_escape = esc;
        if (esc) m_buf.resize(n - 4);
        return;
    }
    m_escape = false;
    if (esc) return; // 1B1B1B1B itself
    if (w[0] != 0x1A) return fail();
    uint16_t sent = le16(w + 2);
    m_buf.resize(n - 4);
    m_state = SEARCH;
    // X.25 as specified; some meters (Holley) send Kermit's: other start value, not inverted.
    if (sent != (uint16_t)~m_crc) {
        uint16_t kermit = 0;
        for (uint8_t s : SML_START) kermit = crc16(kermit, s, 0x8408);
        // Without escapes in the content (else it stays an error).
        for (uint8_t c : m_buf) kermit = crc16(kermit, c, 0x8408);
        for (int i = 0; i < 4; i++) kermit = crc16(kermit, 0x1B, 0x8408);
        kermit = crc16(kermit, 0x1A, 0x8408);
        kermit = crc16(kermit, m_last[5], 0x8408);
        if (sent != kermit && sent != (uint16_t)(kermit << 8 | kermit >> 8)) return fail();
    }
    sml_done();
}

namespace {
/** Reads SML's type-length-value tree and picks out the list entries. */
struct SmlReader {
    const uint8_t *p, *end;
    bool ok = true;

    struct Item {
        uint8_t type; // 0 octets, 4 bool, 5 signed, 6 unsigned, 7 list
        size_t len;   // bytes, or elements of a list
        const uint8_t *data;
    };

    Item next()
    {
        Item it = {0, 0, p};
        if (p >= end) return ok = false, it;
        uint8_t b = *p++;
        size_t head = 1;
        it.type = b >> 4 & 7;
        it.len = b & 15;
        while (b & 0x80) {
            if (p >= end || head > 3) return ok = false, it;
            b = *p++;
            head++;
            it.len = it.len << 4 | (b & 15);
        }
        it.data = p;
        if (it.type == 7) return it;
        if (it.len >= head) it.len -= head; // 00: end of a message
        else it.len = 0;
        if (it.len > (size_t)(end - p)) return ok = false, it;
        p += it.len;
        return it;
    }
    static double number(const Item &it)
    {
        if ((it.type != 5 && it.type != 6) || !it.len || it.len > 8) return NAN;
        uint64_t v = it.type == 5 && it.data[0] & 0x80 ? ~0ull : 0;
        for (size_t i = 0; i < it.len; i++) v = v << 8 | it.data[i];
        return it.type == 5 ? (double)(int64_t)v : (double)v;
    }
    void skip(const Item &it, int depth)
    {
        if (it.type != 7) return;
        if (depth > MAX_DEPTH) return void(ok = false);
        for (size_t i = 0; i < it.len && ok; i++) skip(next(), depth + 1);
    }

    /** List entries: 7 elements – OBIS code, status, time, unit, scaler, value, signature. */
    template <typename F> void walk(int depth, F entry)
    {
        Item it = next();
        if (!ok || it.type != 7) return;
        if (depth > MAX_DEPTH) return void(ok = false);
        const uint8_t *start = p;
        Item first = {0, 0, nullptr};
        if (it.len == 7) {
            first = next();
            // (A message body may look alike: 7 elements, first a client id of FFs.)
            if (ok && first.type == 0 && first.len == 6 && first.data[0] != 0xFF) {
                Item f[6];
                for (Item &x : f) {
                    x = next();
                    if (!ok) return;
                    skip(x, depth + 1);
                }
                double scaler = number(f[3]), value = number(f[4]);
                if (!isnan(value)) entry(first.data, isnan(scaler) ? value : value * pow(10, scaler));
                return;
            }
            p = start;
            ok = true;
        }
        for (size_t i = 0; i < it.len && ok; i++) walk(depth + 1, entry);
    }
};
} // namespace

void EspmMeterDecoder::sml_done()
{
    Obis o;
    SmlReader r{m_buf.data(), m_buf.data() + m_buf.size()};
    while (r.ok && r.p < r.end)
        r.walk(0, [&](const uint8_t *code, double value) {
            if (Obis::electricity(code)) o.put(code[2], code[3], code[4], value);
        });
    done(o, "SML");
}

// ---------------------------------------------------------------------------------------------
// Text: IEC 62056-21 (D0) and DSMR/P1
// ---------------------------------------------------------------------------------------------

void EspmMeterDecoder::text_done()
{
    // 7E1 read as 8N1: the top bit makes the number of ones even.
    bool parity = false, odd = false;
    for (uint8_t b : m_buf) {
        parity |= b & 0x80;
        odd |= __builtin_parity(b);
    }
    if (parity) {
        if (odd) return fail();
        for (uint8_t &b : m_buf) b &= 0x7F;
    }
    text(m_buf.data(), m_buf.size());
}

/** `[A-B:]C.D[.E][*F]`; false: something else, e.g. `F.F` or `C.1.0`. */
static bool parse_code(const char *s, size_t n, uint8_t o[6])
{
    o[0] = 1, o[1] = 0, o[4] = 0, o[5] = 255;
    int at = 2;
    if (memchr(s, ':', n)) at = 0;
    const char *end = s + n;
    while (s < end) {
        if (*s < '0' || *s > '9') return false;
        int v = 0;
        while (s < end && *s >= '0' && *s <= '9' && v < 256) v = v * 10 + *s++ - '0';
        if (v > 255 || at > 5) return false;
        o[at++] = v;
        if (s == end) break;
        char sep = *s++;
        if (sep == '-' && at == 1) continue;
        if (sep == ':' && at == 2) continue;
        if (sep == '.' && (at == 3 || at == 4)) continue;
        if ((sep == '*' || sep == '&') && at >= 4) at = 5;
        else return false;
    }
    return at >= 4;
}

void EspmMeterDecoder::text(const uint8_t *data, size_t n)
{
    const char *p = (const char *)data, *end = p + n;
    const char *bang = (const char *)memchr(p, '!', n);
    if (!bang) bang = end; // decrypted ones may lack it
    // DSMR 4 and later: CRC-16/ARC up to and with the '!', as hex. D0 has none.
    unsigned sent = 0;
    int digits = 0;
    for (const char *c = bang < end ? bang + 1 : end; c < end && digits < 4 && isxdigit((unsigned char)*c); c++, digits++)
        sent = sent << 4 | (*c <= '9' ? *c - '0' : (*c | 32) - 'a' + 10);
    if (digits == 4) {
        uint16_t crc = 0;
        for (const char *c = p; c <= bang; c++) crc = crc16(crc, *c, 0xA001);
        if (crc != sent) return fail();
    }

    Obis o;
    const char *code = p;
    while (p < bang) {
        if (*p == '\r' || *p == '\n' || *p == 2) {
            code = ++p;
            continue;
        }
        if (*p != '(') {
            p++;
            continue;
        }
        const char *open = p + 1, *close = (const char *)memchr(open, ')', bang - open);
        if (!close) break;
        uint8_t c[6];
        char num[24];
        size_t len = 0;
        while (open + len < close && open[len] != '*' && len < sizeof(num) - 1) num[len] = open[len], len++;
        num[len] = 0;
        char *rest;
        double v = strtod(num, &rest);
        if (len && !*rest && parse_code(code, p - code, c) && Obis::electricity(c)) {
            const char *unit = open + len < close ? open + len + 1 : "";
            // Without a unit: energy and power are in kWh and kW.
            const bool amount = c[3] == 8 || (c[3] == 7 && (c[2] <= 16 || (c[2] - 21) % 20 < 2));
            if (*unit == 'k' || *unit == 'K' || (!*unit && amount)) v *= 1000;
            else if (*unit == 'M') v *= 1e6;
            o.put(c[2], c[3], c[4], v);
        }
        code = p = close + 1;
    }
    done(o, digits == 4 ? "DSMR" : "IEC 62056-21");
}

// ---------------------------------------------------------------------------------------------
// DLMS/COSEM: frames
// ---------------------------------------------------------------------------------------------

void EspmMeterDecoder::hdlc_done()
{
    const uint8_t *p = m_buf.data() + 1; // after the flag
    const size_t n = m_buf.size() - 2;   // without both
    const bool good = m_buf.back() == 0x7E && n >= 7 && x25(p, n - 2) == le16(p + n - 2);
    if (!good) {
        m_apdu.clear();
        return fail();
    }
    // Addresses end at the byte with bit 0 set; then control and the header's checksum.
    size_t i = 2;
    for (int a = 0; a < 2; a++) {
        while (i < n && !(p[i] & 1)) i++;
        i++;
    }
    i += 3;
    if (i < n - 2) {
        if (m_apdu.size() + n > MAX_TELEGRAM) m_apdu.clear();
        m_apdu.insert(m_apdu.end(), p + i, p + n - 2);
        if (!(p[0] & 0x08)) { // the last segment
            std::vector<uint8_t> whole;
            whole.swap(m_apdu);
            apdu(whole.data(), whole.size());
        }
    }
    // The closing flag may open the next frame.
    begin(HDLC, 0x7E);
}

void EspmMeterDecoder::mbus_done()
{
    const uint8_t *p = m_buf.data();
    const size_t len = p[1];
    uint8_t sum = 0;
    for (size_t i = 0; i < len; i++) sum += p[4 + i];
    if (sum != p[4 + len] || p[5 + len] != 0x16) {
        m_apdu.clear();
        return fail();
    }
    if (len < 5) return;
    // C, A, CI: number of the segment and whether it's the last; source and destination.
    const uint8_t ci = p[6];
    if (ci & 0xE0) return;
    if (!(ci & 0x0F)) m_apdu.clear();
    if (m_apdu.size() + len > MAX_TELEGRAM) return fail();
    m_apdu.insert(m_apdu.end(), p + 9, p + 4 + len);
    if (!(ci & 0x10)) return;
    std::vector<uint8_t> whole;
    whole.swap(m_apdu);
    apdu(whole.data(), whole.size());
}

/** BER length at p[i], which moves behind it; SIZE_MAX: broken. */
static size_t ber_length(const uint8_t *p, size_t n, size_t &i)
{
    if (i >= n) return SIZE_MAX;
    size_t len = p[i++];
    if (len < 0x80) return len;
    int bytes = len & 0x7F;
    if (bytes > 2 || i + bytes > n) return SIZE_MAX;
    for (len = 0; bytes--;) len = len << 8 | p[i++];
    return len;
}

/** General Block Transfer (Landis+Gyr): a message in numbered blocks. */
void EspmMeterDecoder::block(const uint8_t *p, size_t n, int depth)
{
    if (n < 7) return fail();
    size_t i = 6, len = ber_length(p, n, i);
    if (len > n - i) return fail();
    if ((p[2] << 8 | p[3]) == 1) m_gbt.clear();
    else if (m_gbt.empty()) return; // joined in the middle
    if (m_gbt.size() + len > MAX_TELEGRAM) return m_gbt.clear();
    m_gbt.insert(m_gbt.end(), p + i, p + i + len);
    if (!(p[1] & 0x80)) return;
    std::vector<uint8_t> whole;
    whole.swap(m_gbt);
    apdu(whole.data(), whole.size(), depth + 1);
}

/** AES-128-GCM. The authentication key isn't asked for: readable content is the check. */
void EspmMeterDecoder::ciphered(const uint8_t *p, size_t n, int depth)
{
    if (n < 16 || p[1] != 8) return fail();
    heard++;
    key_missing = !m_has_key;
    if (key_missing) return;
    size_t i = 10, len = ber_length(p, n, i);
    if (len == SIZE_MAX || i + 5 > n) return fail();
    // Some meters count the frame's end into the length.
    if (len > n - i) len = n - i;
    const uint8_t security = p[i];
    const size_t tag = security & 0x10 ? 12 : 0;
    if (!(security & 0x20) || len < 5 + tag + 1) return fail();
    uint8_t counter[16];
    memcpy(counter, p + 2, 8);
    memcpy(counter + 8, p + i + 1, 4);
    counter[12] = counter[13] = counter[14] = 0;
    counter[15] = 2;
    std::vector<uint8_t> plain(len - 5 - tag);
    if (!m_ctr || !m_ctr(m_key, counter, p + i + 5, plain.size(), plain.data())) return fail();
    key_wrong = plain[0] != 0x0F && plain[0] != 0xE0 && plain[0] != 0xE6 && plain[0] != '/';
    if (key_wrong) return fail();
    apdu(plain.data(), plain.size(), depth + 1);
}

// ---------------------------------------------------------------------------------------------
// DLMS/COSEM: content
// ---------------------------------------------------------------------------------------------

/**
 * Walks a data notification. Meters lay it out differently: codes followed by values, with
 * (Aidon, Sagemcom) or without (Kamstrup) scaler and unit; all codes first (Landis+Gyr); or bare
 * values in a known order (Kaifa, Iskraemeco).
 */
struct EspmMeterDecoder::Dlms {
    struct Value {
        double number;       // NAN: none
        const uint8_t *text; // octets or a string
        size_t len;
    };
    const uint8_t *p, *end;
    Obis &o;
    bool ok = true;
    bool kamstrup = false;

    const uint8_t *code = nullptr; // waits for its value and scaler
    double pending = NAN;
    uint8_t columns[48][6]; // codes given up front
    int ncolumns = 0, column = 1; // the first one is the list itself
    Value list[36]; // bare values
    int nlist = 0;
    bool any_code = false;

    Dlms(const uint8_t *data, size_t n, Obis &obis) : p(data), end(data + n), o(obis) {}

    static bool is_code(const uint8_t *c) { return c[5] == 255 && c[0] <= 15; }

    void put(const uint8_t *c, double v)
    {
        if (!isnan(v) && Obis::electricity(c)) o.put(c[2], c[3], c[4], v);
    }
    static double volts(double v)
    {
        while (v > 500) v /= 10; // V, 0.1 V or 0.01 V
        return v;
    }
    /** Without scaler: W, Wh (Kamstrup: 10 Wh), 0.01 A. */
    double unscaled(const uint8_t *c, double v) const
    {
        const int what = c[2] > 20 && c[2] < 80 ? (c[2] - 21) % 20 + 1 : 0;
        if (c[3] == 8) return kamstrup ? v * 10 : v;
        if (c[3] == 7 && what == 11) return v / 100;
        if (c[3] == 7 && what == 12) return volts(v);
        return v;
    }
    /** The pending code's value is complete without a scaler. */
    void flush()
    {
        if (code && !isnan(pending)) put(code, unscaled(code, pending));
        code = nullptr;
        pending = NAN;
    }
    void value(const Value &v)
    {
        if (code) {
            if (!isnan(pending)) flush();
            else if (isnan(v.number)) code = nullptr;
            else pending = v.number;
        } else if (column < ncolumns) {
            if (!isnan(v.number)) put(columns[column], unscaled(columns[column], v.number));
            column++;
        } else if (nlist < (int)(sizeof(list) / sizeof(list[0]))) {
            list[nlist++] = v;
        }
    }
    const uint8_t *bytes(size_t n)
    {
        if (!ok || n > (size_t)(end - p)) return ok = false, nullptr;
        const uint8_t *at = p;
        p += n;
        return at;
    }
    size_t length()
    {
        size_t i = 0, len = ber_length(p, end - p, i);
        if (len == SIZE_MAX) return ok = false, 0;
        p += i;
        return len;
    }
    void number(size_t n, bool is_signed)
    {
        const uint8_t *b = bytes(n);
        if (!b) return;
        uint64_t v = is_signed && b[0] & 0x80 ? ~0ull : 0;
        for (size_t i = 0; i < n; i++) v = v << 8 | b[i];
        value({is_signed ? (double)(int64_t)v : (double)v, nullptr, 0});
    }

    void walk(int depth)
    {
        const uint8_t *tag = bytes(1);
        if (!tag) return;
        if (depth > MAX_DEPTH) return void(ok = false);
        switch (*tag) {
        case 0x00: return value({NAN, nullptr, 0});
        case 0x01:   // array
        case 0x02: { // structure
            size_t n = length();
            if (!ok) return;
            const size_t left = end - p;
            // {scaler: int8, unit: enum} of the value before.
            if (n == 2 && left >= 4 && p[0] == 0x0F && p[2] == 0x16) {
                if (code && !isnan(pending)) put(code, pending * pow(10, (int8_t)p[1]));
                code = nullptr;
                pending = NAN;
                p += 4;
                return;
            }
            // {class: uint16, code, attribute: int8, index: uint16}: names a value further down.
            if (n == 4 && left >= 16 && p[0] == 0x12 && p[3] == 0x09 && p[4] == 6 && p[11] == 0x0F && p[13] == 0x12) {
                flush();
                if (ncolumns < (int)(sizeof(columns) / sizeof(columns[0]))) {
                    memcpy(columns[ncolumns], p + 5, 6);
                    if (p[12] != 2) columns[ncolumns][0] = 0; // not the value
                    ncolumns++;
                }
                any_code = true;
                p += 16;
                return;
            }
            while (n-- && ok) walk(depth + 1);
            return;
        }
        case 0x09:   // octets
        case 0x0A:   // text
        case 0x0C: { // UTF-8
            size_t n = length();
            const uint8_t *b = bytes(n);
            if (!b) return;
            if (*tag != 0x09 && n >= 8 && !memcmp(b, "Kamstrup", 8)) kamstrup = true;
            if (*tag == 0x09 && n == 6 && is_code(b) && column >= ncolumns) {
                flush();
                code = b;
                any_code = true;
                return;
            }
            return value({NAN, b, n});
        }
        case 0x04: // bits
            bytes((length() + 7) / 8);
            return value({NAN, nullptr, 0});
        case 0x03:   // boolean
        case 0x11:   // uint8
        case 0x16:   // enum
            return number(1, false);
        case 0x0F: return number(1, true);
        case 0x10: return number(2, true);
        case 0x12: return number(2, false);
        case 0x05: return number(4, true);
        case 0x06: return number(4, false);
        case 0x14: return number(8, true);
        case 0x15: return number(8, false);
        case 0x17: { // float32
            const uint8_t *b = bytes(4);
            if (!b) return;
            uint32_t u = (uint32_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3];
            float f;
            memcpy(&f, &u, 4);
            return value({f, nullptr, 0});
        }
        case 0x19: // date and time
            bytes(12);
            return value({NAN, nullptr, 0});
        default: ok = false;
        }
    }

    /** Bare values: lists known by their layout. */
    void known_lists()
    {
        auto starts = [&](int i, const char *s) {
            return i < nlist && list[i].text && list[i].len >= strlen(s) && !memcmp(list[i].text, s, strlen(s));
        };
        auto num = [&](int i) { return i < nlist ? list[i].number : NAN; };
        espm_meter_values_t &v = o.v;
        if (nlist == 1) {
            o.sum = num(0); // Kaifa, every few seconds
        } else if (starts(0, "KFM") || starts(0, "Kfm")) {
            // Version, id, type, P+, P−, Q+, Q−, currents (mA), voltages (0.1 V), [time, A+, A−, R+, R−]
            const int phases = nlist >= 13 && nlist != 14 ? 3 : 1;
            o.in = num(3);
            o.out = num(4);
            for (int i = 0; i < phases; i++) {
                v.current[i] = num(7 + i) / 1000;
                v.voltage[i] = volts(num(7 + phases + i));
            }
            const int time = 7 + 2 * phases;
            if (nlist > time + 2) {
                v.imported = num(time + 1);
                v.exported = num(time + 2);
            }
        } else {
            // By the length of the list and of the id it starts with; -1: not in it.
            struct Layout {
                uint8_t n, id;
                bool text; // the second one is text, too
                int8_t in, out, imported, exported, volt, amp, phase_in, phase_out;
            };
            static const Layout LAYOUTS[] = {
                // Iskraemeco AM550, IE.5
                {18, 16, true, 2, 3, -1, -1, 6, 9, 12, 15},
                {9, 16, true, 2, 3, -1, -1, -1, -1, -1, -1},
                {9, 16, false, 1, 2, 3, 6, -1, -1, -1, -1},
                {4, 8, false, -1, -1, 2, 3, -1, -1, -1, -1},
                {22, 12, false, 1, 2, 5, 6, 13, 10, 16, 19},
                {28, 8, true, 9, 10, 3, 6, 17, 20, 11, 14},
                {33, 8, true, 13, 14, 3, 6, 22, 25, 16, 19},
                // Landis+Gyr E360
                {9, 12, false, 1, 2, 5, 6, -1, -1, -1, -1},
                {14, 12, false, -1, -1, -1, -1, 5, 1, 8, 11},
            };
            for (const Layout &l : LAYOUTS) {
                if (nlist != l.n || !list[0].text || list[0].len != l.id || (list[1].text != nullptr) != l.text) continue;
                auto at = [&](int i, int k = 0) { return i < 0 ? NAN : num(i + k); };
                o.in = at(l.in);
                o.out = at(l.out);
                v.imported = at(l.imported);
                v.exported = at(l.exported);
                for (int i = 0; i < 3; i++) {
                    v.voltage[i] = volts(at(l.volt, i));
                    v.current[i] = at(l.amp, i) / 100;
                    o.phase_in[i] = at(l.phase_in, i);
                    o.phase_out[i] = at(l.phase_out, i);
                }
                return;
            }
        }
    }
};

void EspmMeterDecoder::apdu(const uint8_t *p, size_t n, int depth)
{
    if (depth > 3) return;
    if (n > 3 && p[0] == 0xE6 && (p[1] == 0xE7 || p[1] == 0xE6)) p += 3, n -= 3; // LLC header
    if (n < 6) return;
    if (p[0] == 0xDB) return ciphered(p, n, depth);
    if (p[0] == 0xE0) return block(p, n, depth);
    if (p[0] == '/') return text(p, n);
    if (p[0] != 0x0F) return;
    // Data notification: number, time (with or without its type), then the data.
    size_t i = 5;
    if (p[i] == 0x09) i++;
    i += 1 + p[i];
    if (i >= n) return fail();
    Obis o;
    // On the heap: big for the stack of the reading task.
    std::unique_ptr<Dlms> d(new Dlms(p + i, n - i, o));
    while (d->ok && d->p < d->end) d->walk(0);
    d->flush();
    if (!d->any_code) d->known_lists();
    done(o, "DLMS");
}

// ---------------------------------------------------------------------------------------------
// TIC (Linky, France)
// ---------------------------------------------------------------------------------------------

void EspmMeterDecoder::tic_byte(uint8_t b)
{
    b &= 0x7F; // 7E1; every line has a checksum
    if (b == 2) { // start of a frame
        m_ticv = {};
        m_tic_sum = NAN;
        m_tic_broken = false;
        return;
    }
    if (b == 3) { // its end
        // A tariff missing would make the sum jump.
        if (isnan(m_ticv.imported) && !m_tic_broken) m_ticv.imported = m_tic_sum;
        if (m_ticv.any()) done(m_ticv, "TIC");
        m_ticv = {};
        m_tic_broken = true; // until the next start
        return;
    }
    if (b == '\n') return m_buf.clear();
    if (b != '\r') {
        if (m_buf.size() < 128) m_buf.push_back(b);
        return;
    }

    // Label, [time,] value, checksum – separated by spaces (historic mode) or tabs (standard mode).
    const size_t n = m_buf.size();
    if (n < 5) return;
    const char sep = m_buf[n - 2];
    if (sep != ' ' && sep != '\t') return;
    unsigned sum = 0;
    for (size_t i = 0; i < n - (sep == '\t' ? 1 : 2); i++) sum += m_buf[i];
    if ((sum & 0x3F) + 0x20 != m_buf[n - 1]) {
        errors++;
        m_tic_broken = true;
        return;
    }
    m_buf[n - 2] = 0;
    char *label = (char *)m_buf.data();
    char *value = strchr(label, sep);
    if (!value) return;
    *value++ = 0;
    if (char *last = strrchr(value, sep)) value = last + 1;
    char *rest;
    const double v = strtod(value, &rest);
    if (rest == value || *rest) return;
    auto is = [&](const char *l) { return !strcmp(label, l); };

    // Energy, Wh. Historic mode has one index per tariff.
    static const char *const TARIFFS[] = {"HCHC",    "HCHP",    "EJPHN",   "EJPHPM",  "BBRHCJB",
                                          "BBRHPJB", "BBRHCJW", "BBRHPJW", "BBRHCJR", "BBRHPJR"};
    if (is("BASE") || is("EAST")) m_ticv.imported = v;
    else if (is("EAIT")) m_ticv.exported = v;
    // The meter tells apparent power (VA) only.
    else if (is("PAPP") || is("SINSTS")) m_ticv.power = net(v, isnan(m_ticv.power) ? NAN : -m_ticv.power);
    else if (is("SINSTI")) m_ticv.power = net(isnan(m_ticv.power) ? NAN : m_ticv.power, v);
    else if (is("SINSTS1") || is("SINSTS2") || is("SINSTS3")) m_ticv.phase_power[label[6] - '1'] = v;
    else if (is("IINST") || is("IRMS1") || is("IINST1")) m_ticv.current[0] = v;
    else if (is("IRMS2") || is("IINST2")) m_ticv.current[1] = v;
    else if (is("IRMS3") || is("IINST3")) m_ticv.current[2] = v;
    else if (is("URMS1") || is("URMS2") || is("URMS3")) m_ticv.voltage[label[4] - '1'] = v;
    else
        for (const char *t : TARIFFS)
            if (is(t)) m_tic_sum = (isnan(m_tic_sum) ? 0 : m_tic_sum) + v;
}

// ---------------------------------------------------------------------------------------------

void EspmMeterDecoder::done(const Obis &o, const char *name) { done(o.result(), name); }

void EspmMeterDecoder::done(const espm_meter_values_t &v, const char *name)
{
    if (!v.any()) return;
    protocol = name;
    telegrams++;
    heard++;
    m_cb(m_arg, v);
}
