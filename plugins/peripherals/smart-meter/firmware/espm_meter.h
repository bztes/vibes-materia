#pragma once

/** How the meter is read. */
enum espm_meter_source_t {
    ESPM_METER_PULSE, // LED or S0 output: one pulse per amount of energy
    ESPM_METER_IR,    // optical head on the infrared interface
    ESPM_METER_P1,    // P1 / H1 / HAN port with a logic-level serial output
    ESPM_METER_MBUS,  // HAN port with M-Bus levels, through an M-Bus slave module
    ESPM_METER_TIC,   // Linky's TIC, through an optocoupler
};

struct espm_meter_cfg_t {
    const char *uid;
    const char *name;
    espm_meter_source_t source;
    int rx;             // data or pulse pin
    int tx;             // to the optical head, -1: none
    int interval_s;     // between two reports
    const char *format; // "auto" or one of FORMATS
    const char *key;    // hex, "": not encrypted
    double pulses;      // per kWh
    double reading;     // kWh on the meter when set up
    int debounce_ms;
    bool active_high;
};

void espm_meter_add(const espm_meter_cfg_t &cfg);
/** Start reading, once Matter runs (further calls do nothing). */
void espm_meter_start();
