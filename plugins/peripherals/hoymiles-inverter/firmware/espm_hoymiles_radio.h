// The two radio modules Hoymiles inverters are reached with, as one interface. Both are driven by
// software SPI: frames have at most 32 bytes, and any free pins do.
#pragma once

#include <stddef.h>
#include <stdint.h>

struct hoy_pins_t {
    int clk;
    int data;   // nRF24: MOSI, CMT2300A: SDIO
    int cs;     // nRF24: CSN, CMT2300A: CSB
    int select; // nRF24: CE, CMT2300A: FCSB
    int miso;   // nRF24 only
};

/** How far a request got, as the module tells. */
enum hoy_sent_t {
    HOY_NOT_SENT, // the module takes commands but doesn't send: its select pin or its power
    HOY_SENT,
    HOY_HEARD, // the inverter acknowledged it (nRF24 only)
};

class HoyRadio {
public:
    virtual ~HoyRadio() = default;
    /** Set the module up. False: it doesn't answer (wiring). */
    virtual bool begin() = 0;
    /** Before asking an inverter that doesn't answer: call it to our channel. */
    virtual void wake() {}
    /** Send a frame and listen for the answer from then on. */
    virtual hoy_sent_t send(const uint8_t *frame, size_t n) = 0;
    /** A received frame's length, 0: none. Call at least every millisecond or two while waiting. */
    virtual size_t receive(uint8_t *frame) = 0;
    /** Transmit power, 0 (lowest) to POWERS - 1. */
    virtual void power(int level) = 0;
    static constexpr int POWERS = 4;
};

HoyRadio *hoy_radio_nrf24(const hoy_pins_t &pins, uint64_t inverter, uint64_t dtu);
HoyRadio *hoy_radio_cmt2300(const hoy_pins_t &pins, uint64_t inverter, uint64_t dtu);
