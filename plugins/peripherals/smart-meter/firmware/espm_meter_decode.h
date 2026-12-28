// Decoders of the "smart-meter" peripheral: bytes from a meter's serial interface → readings.
// Plain C++ without ESP-IDF, so it also builds on a PC.
#pragma once

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <vector>

/** What a telegram may tell, in W, Wh, V and A; NAN: not in it. */
struct espm_meter_values_t {
    double power = NAN;               // drawn from the grid, negative: fed in
    double imported = NAN, exported = NAN;
    double phase_power[3] = {NAN, NAN, NAN};
    double voltage[3] = {NAN, NAN, NAN};
    double current[3] = {NAN, NAN, NAN};

    bool any() const;
    /** Take over what `v` tells, keep the rest: meters send some values less often than others. */
    void merge(const espm_meter_values_t &v);
};

/** AES-128-CTR of `n` bytes; false: failed. */
typedef bool (*espm_meter_ctr_t)(const uint8_t key[16], const uint8_t counter[16], const uint8_t *in, size_t n,
                                 uint8_t *out);

/**
 * Finds the telegrams in a byte stream, whatever their protocol: SML, IEC 62056-21 (D0) and DSMR/P1
 * text, DLMS/COSEM pushes in HDLC or M-Bus frames (plain or encrypted), or Linky TIC.
 */
class EspmMeterDecoder {
public:
    typedef void (*callback_t)(void *arg, const espm_meter_values_t &values);

    /** `tic`: Linky TIC, which has no start mark of its own to tell it from the others. */
    EspmMeterDecoder(bool tic, espm_meter_ctr_t ctr, callback_t cb, void *arg)
        : m_tic(tic), m_ctr(ctr), m_cb(cb), m_arg(arg)
    {
    }
    /** 32 hex digits; false (and no key): anything else. */
    bool set_key(const char *hex);
    void feed(const uint8_t *data, size_t n);
    /** The line has been silent for `ms`: drop a telegram that was cut off. */
    void idle(int ms);
    /** Forget everything unfinished, e.g. after changing the baud rate. */
    void reset();

    /** Protocol of the last telegram, nullptr: none yet. */
    const char *protocol = nullptr;
    unsigned telegrams = 0; // with readings
    unsigned errors = 0;    // failed checksums and unreadable ones
    unsigned heard = 0;     // telegrams, also those that can't be decrypted: the line's settings are right
    /** Telegrams are encrypted and there is no key, or it doesn't fit. */
    bool key_missing = false, key_wrong = false;

private:
    enum State : uint8_t { SEARCH, SML, TEXT, HDLC, MBUS, CIPHERED };
    struct Obis;
    struct Dlms;

    void byte(uint8_t b);
    void begin(State s, uint8_t b);
    void fail();
    void sml_byte(uint8_t b);
    void tic_byte(uint8_t b);
    void sml_done();
    void text_done();
    void hdlc_done();
    void mbus_done();
    /** An application message: ciphered, a block of a bigger one, a push or text. */
    void apdu(const uint8_t *p, size_t n, int depth = 0);
    void ciphered(const uint8_t *p, size_t n, int depth);
    void block(const uint8_t *p, size_t n, int depth);
    void text(const uint8_t *p, size_t n);
    void done(const Obis &o, const char *protocol);
    void done(const espm_meter_values_t &v, const char *protocol);

    const bool m_tic;
    const espm_meter_ctr_t m_ctr;
    const callback_t m_cb;
    void *const m_arg;
    uint8_t m_key[16];
    bool m_has_key = false;

    State m_state = SEARCH;
    std::vector<uint8_t> m_buf;  // the frame being read
    std::vector<uint8_t> m_apdu; // message collected from several frames
    std::vector<uint8_t> m_gbt;  // … from several blocks
    uint8_t m_last[8] = {};      // to spot SML's start
    uint16_t m_crc = 0;          // SML
    uint8_t m_word = 0;          // SML: bytes into the current group of four
    bool m_escape = false;       // SML: the last group was an escape
    espm_meter_values_t m_ticv;
    double m_tic_sum = NAN;      // sum of the tariffs
    bool m_tic_broken = true;    // a line of this frame is missing
};
