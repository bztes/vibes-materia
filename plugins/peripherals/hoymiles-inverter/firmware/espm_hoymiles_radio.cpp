#include "espm_hoymiles_radio.h"
#include "espm_hoymiles_proto.h"

#include <driver/gpio.h>
#include <esp_rom_sys.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static void set(int pin, int level) { gpio_set_level((gpio_num_t)pin, level); }

static void output(int pin, int level)
{
    gpio_reset_pin((gpio_num_t)pin);
    set(pin, level);
    gpio_set_direction((gpio_num_t)pin, GPIO_MODE_OUTPUT);
}

static void wait_until(int64_t us)
{
    const int64_t left = us - esp_timer_get_time();
    if (left > 0) esp_rom_delay_us(left);
}

// ---------------------------------------------------------------------------------------------
// nRF24L01+: HM and HERF, 2.4 GHz
// ---------------------------------------------------------------------------------------------

/**
 * The inverter hops through five channels, two time slots on each. A request is repeated on one
 * channel, slot by slot, until the inverter comes by and acknowledges it. From then on we hop along.
 */
class Nrf24 : public HoyRadio {
public:
    Nrf24(const hoy_pins_t &p, uint64_t inverter, uint64_t dtu) : m_pins(p)
    {
        address(m_inverter, inverter);
        address(m_dtu, dtu);
    }

    bool begin() override
    {
        output(m_pins.cs, 1);
        output(m_pins.select, 0);
        output(m_pins.clk, 0);
        output(m_pins.data, 0);
        gpio_reset_pin((gpio_num_t)m_pins.miso);
        gpio_set_direction((gpio_num_t)m_pins.miso, GPIO_MODE_INPUT);
        vTaskDelay(pdMS_TO_TICKS(100)); // power-on reset
        write(SETUP_AW, 3);             // 5 byte addresses
        write(SETUP_RETR, 0x20);        // wait 750 µs for the acknowledgement, no retries of its own
        write(FEATURE, 0x04);           // payloads of any length
        write(DYNPD, 0x3F);
        write(EN_AA, 0x3F);
        write(RF_CH, CHANNELS[0]);
        if (read(SETUP_AW) != 3 || read(RF_CH) != CHANNELS[0] || read(FEATURE) != 0x04) return false;
        write(RX_ADDR_P1, m_dtu, 5);
        power(0);
        write(CONFIG, RX);
        vTaskDelay(pdMS_TO_TICKS(5));
        command(FLUSH_TX);
        command(FLUSH_RX);
        write(STATUS, 0x70);
        return true;
    }

    void power(int level) override { write(RF_SETUP, 0x20 | level << 1); } // 250 kbit/s

    hoy_sent_t send(const uint8_t *frame, size_t n) override
    {
        set(m_pins.select, 0);
        write(CONFIG, TX);
        write(EN_RXADDR, 0x03); // pipe 0 receives the acknowledgement
        write(TX_ADDR, m_inverter, 5);
        write(RX_ADDR_P0, m_inverter, 5);
        m_channel = (m_channel + 1) % N_CHANNELS;
        write(RF_CH, CHANNELS[m_channel]);

        bool sent = false, acknowledged = false;
        m_slot = esp_timer_get_time();
        for (int i = 0; i < 2 * N_CHANNELS && !acknowledged; i++) {
            if (i) wait_until(m_slot += SLOT_US);
            command(FLUSH_TX);
            write(STATUS, 0x70);
            write_command(W_TX_PAYLOAD, frame, n);
            set(m_pins.select, 1);
            uint8_t status = 0;
            while (!(status & 0x30) && esp_timer_get_time() - m_slot < SLOT_US) status = command(NOP);
            set(m_pins.select, 0);
            sent |= status & 0x30; // acknowledged or not
            acknowledged = status & 0x20;
        }
        m_synced = acknowledged;

        command(FLUSH_TX);
        command(FLUSH_RX);
        write(STATUS, 0x70);
        write(EN_RXADDR, 0x02);
        write(CONFIG, RX);
        set(m_pins.select, 1);
        return acknowledged ? HOY_HEARD : sent ? HOY_SENT : HOY_NOT_SENT;
    }

    size_t receive(uint8_t *frame) override
    {
        size_t n = 0;
        if (!(read(FIFO_STATUS) & 0x01)) {
            n = read(R_RX_PL_WID);
            if (n && n <= HOY_MAX_FRAME) {
                transfer_begin(R_RX_PAYLOAD);
                for (size_t i = 0; i < n; i++) frame[i] = transfer(0);
                transfer_end();
                // Not acknowledged, yet answered: the inverter's slot began when it started sending.
                if (!m_synced) m_slot = esp_timer_get_time() - (7 + n) * 32 - 450;
                m_synced = true;
            } else {
                n = 0;
                command(FLUSH_RX);
            }
            write(STATUS, 0x40);
        }
        const int64_t hops = (esp_timer_get_time() - m_slot) / (2 * SLOT_US);
        if (hops > 0) {
            m_slot += hops * 2 * SLOT_US;
            m_channel = (m_channel + hops) % N_CHANNELS;
            set(m_pins.select, 0);
            write(RF_CH, CHANNELS[m_channel]);
            set(m_pins.select, 1);
        }
        return n;
    }

private:
    enum : uint8_t {
        CONFIG = 0x00, EN_AA = 0x01, EN_RXADDR = 0x02, SETUP_AW = 0x03, SETUP_RETR = 0x04, RF_CH = 0x05,
        RF_SETUP = 0x06, STATUS = 0x07, RX_ADDR_P0 = 0x0A, RX_ADDR_P1 = 0x0B, TX_ADDR = 0x10,
        FIFO_STATUS = 0x17, DYNPD = 0x1C, FEATURE = 0x1D,
        W_REGISTER = 0x20, R_RX_PL_WID = 0x60, R_RX_PAYLOAD = 0x61, W_TX_PAYLOAD = 0xA0, FLUSH_TX = 0xE1,
        FLUSH_RX = 0xE2, NOP = 0xFF,
        TX = 0x0E, RX = 0x0F, // CONFIG: 16 bit CRC, powered up
    };
    static constexpr int N_CHANNELS = 5;
    static constexpr uint8_t CHANNELS[N_CHANNELS] = {3, 23, 40, 61, 75};
    static constexpr int64_t SLOT_US = 2596;

    /** 01 and the last 8 digits of the serial number; the module takes the lowest byte first. */
    static void address(uint8_t *out, uint64_t serial)
    {
        out[0] = 0x01;
        for (int i = 0; i < 4; i++) out[1 + i] = serial >> (24 - 8 * i);
    }

    uint8_t transfer(uint8_t out)
    {
        uint8_t in = 0;
        for (int i = 7; i >= 0; i--) {
            set(m_pins.data, out >> i & 1);
            set(m_pins.clk, 1);
            in = in << 1 | gpio_get_level((gpio_num_t)m_pins.miso);
            set(m_pins.clk, 0);
        }
        return in;
    }
    uint8_t transfer_begin(uint8_t cmd)
    {
        set(m_pins.cs, 0);
        return transfer(cmd);
    }
    void transfer_end() { set(m_pins.cs, 1); }

    uint8_t write_command(uint8_t cmd, const uint8_t *data, size_t n)
    {
        const uint8_t status = transfer_begin(cmd);
        while (n--) transfer(*data++);
        transfer_end();
        return status;
    }
    uint8_t command(uint8_t cmd) { return write_command(cmd, nullptr, 0); }
    void write(uint8_t reg, const uint8_t *data, size_t n) { write_command(W_REGISTER | reg, data, n); }
    void write(uint8_t reg, uint8_t value) { write(reg, &value, 1); }
    uint8_t read(uint8_t reg)
    {
        transfer_begin(reg);
        const uint8_t v = transfer(0);
        transfer_end();
        return v;
    }

    hoy_pins_t m_pins;
    uint8_t m_inverter[5], m_dtu[5];
    int m_channel = 0;
    int64_t m_slot = 0; // µs, start of the current time slot
    bool m_synced = false;
};

HoyRadio *hoy_radio_nrf24(const hoy_pins_t &pins, uint64_t inverter, uint64_t dtu)
{
    return new Nrf24(pins, inverter, dtu);
}

// ---------------------------------------------------------------------------------------------
// CMT2300A: HMS and HMT, 868 MHz
// ---------------------------------------------------------------------------------------------

/** Registers as made by the vendor's RFPDK: 860 MHz, GFSK 20 kbit/s, FEC, variable length (from OpenDTU). */
static const uint8_t CMT_BANK[] = {0x00, 0x66, 0xEC, 0x1C, 0x70, 0x80, 0x14, 0x08, 0x11, 0x02, 0x02, 0x00};
static const uint8_t SYSTEM_BANK[] = {0xAE, 0xE0, 0x35, 0x00, 0x00, 0xF4, 0x10, 0xE2, 0x42, 0x20, 0x0C, 0x81};
static const uint8_t FREQUENCY_BANK[] = {0x42, 0x32, 0xCF, 0x82, 0x42, 0x27, 0x76, 0x12};
static const uint8_t DATA_RATE_BANK[] = {0xA6, 0xC9, 0x20, 0x20, 0xD2, 0x35, 0x0C, 0x0A, 0x9F, 0x4B, 0x29, 0x29,
                                         0xC0, 0x14, 0x05, 0x53, 0x10, 0x00, 0xB4, 0x00, 0x00, 0x01, 0x00, 0x00};
static const uint8_t BASEBAND_BANK[] = {0x12, 0x1E, 0x00, 0xAA, 0x06, 0x00, 0x00, 0x00, 0x00, 0x48,
                                        0x5A, 0x48, 0x4D, 0x01, 0x1F, 0x00, 0x00, 0x00, 0x00, 0x00,
                                        0xC3, 0x00, 0x00, 0x60, 0xFF, 0x00, 0x00, 0x1F, 0x10};
static const uint8_t TX_BANK[] = {0x70, 0x4D, 0x06, 0x00, 0x07, 0x50, 0x00, 0x53, 0x09, 0x3F, 0x7F};

class Cmt2300 : public HoyRadio {
public:
    Cmt2300(const hoy_pins_t &p, uint64_t inverter, uint64_t dtu) : m_pins(p), m_inverter(inverter), m_dtu(dtu) {}

    bool begin() override
    {
        output(m_pins.cs, 1);
        output(m_pins.select, 1);
        output(m_pins.clk, 0);
        gpio_reset_pin((gpio_num_t)m_pins.data);
        gpio_set_direction((gpio_num_t)m_pins.data, GPIO_MODE_INPUT_OUTPUT);
        write(0x7F, 0xFF); // reset
        vTaskDelay(pdMS_TO_TICKS(20));
        if (!go(GO_STANDBY, STANDBY)) return false;
        write(PKT17, 0xAA);
        if (read(PKT17) != 0xAA) return false;
        write(MODE_STA, (read(MODE_STA) | 0x10) & ~0x20); // keep the settings asleep, no reset pin
        write(EN_CTL, read(EN_CTL) | 0x20);
        write(SYS2, read(SYS2) & ~0xE0); // no low-frequency oscillator
        clear_flags();
        bank(0x00, CMT_BANK, sizeof(CMT_BANK));
        bank(0x0C, SYSTEM_BANK, sizeof(SYSTEM_BANK));
        bank(0x18, FREQUENCY_BANK, sizeof(FREQUENCY_BANK));
        bank(0x20, DATA_RATE_BANK, sizeof(DATA_RATE_BANK));
        bank(0x38, BASEBAND_BANK, sizeof(BASEBAND_BANK));
        bank(0x55, TX_BANK, sizeof(TX_BANK));
        write(CMT10, (read(CMT10) & ~0x07) | 0x02);
        write(IO_SEL, 0x20);
        write(INT1_CTL, (read(INT1_CTL) & ~0x1F) | 0x0A); // sent
        write(INT2_CTL, (read(INT2_CTL) & ~0x1F) | 0x07); // received
        write(INT_EN, 0x3B);
        write(FREQ_OFS, 100);                   // channels of 100 × 2.5 kHz
        write(FIFO_CTL, read(FIFO_CTL) | 0x02); // one FIFO of 64 bytes
        power(0);
        return go(GO_SLEEP, SLEEP);
    }

    void power(int level) override
    {
        static const uint16_t LEVELS[POWERS] = {0x1002, 0x1F03, 0x3906, 0x5309}; // 0, 5, 10, 13 dBm
        write(TX8, LEVELS[level] >> 8);
        write(TX9, LEVELS[level] & 0xFF);
    }

    /** Without contact for a while the inverter listens on 868 MHz: tell it our channel there. */
    void wake() override
    {
        uint8_t frame[HOY_MAX_FRAME];
        transmit(frame, hoy_request_channel(frame, m_inverter, m_dtu, WORK_CHANNEL), START_CHANNEL);
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    hoy_sent_t send(const uint8_t *frame, size_t n) override
    {
        const bool sent = transmit(frame, n, WORK_CHANNEL);
        go(GO_STANDBY, STANDBY);
        clear_flags();
        write(FIFO_CTL, read(FIFO_CTL) & ~0x05); // FIFO to receive
        write(FIFO_CLR, 0x02);
        go(GO_RX, RECEIVING);
        return sent ? HOY_SENT : HOY_NOT_SENT;
    }

    size_t receive(uint8_t *frame) override
    {
        if (!(read(INT_FLAG) & 0x01)) return 0;
        uint8_t n = 0;
        read_fifo(&n, 1);
        if (n > HOY_MAX_FRAME) n = 0;
        read_fifo(frame, n);
        clear_flags();
        write(FIFO_CLR, 0x02);
        return hoy_is_to(frame, n, m_dtu) ? n : 0; // unlike the nRF24, the module takes every frame
    }

private:
    enum : uint8_t {
        CMT10 = 0x09, SYS2 = 0x0D, PKT15 = 0x46, PKT17 = 0x48, TX8 = 0x5C, TX9 = 0x5D, MODE_CTL = 0x60,
        MODE_STA = 0x61, EN_CTL = 0x62, FREQ_CHNL = 0x63, FREQ_OFS = 0x64, IO_SEL = 0x65, INT1_CTL = 0x66,
        INT2_CTL = 0x67, INT_EN = 0x68, FIFO_CTL = 0x69, INT_CLR1 = 0x6A, INT_CLR2 = 0x6B, FIFO_CLR = 0x6C,
        INT_FLAG = 0x6D,
        GO_STANDBY = 0x02, GO_RX = 0x08, GO_SLEEP = 0x10, GO_TX = 0x40,
        SLEEP = 1, STANDBY = 2, RECEIVING = 5,
    };
    static constexpr uint8_t WORK_CHANNEL = 20;  // 865 MHz
    static constexpr uint8_t START_CHANNEL = 32; // 868 MHz

    /** False: the module didn't send. */
    bool transmit(const uint8_t *frame, size_t n, uint8_t channel)
    {
        clear_flags();
        go(GO_SLEEP, SLEEP);
        write(FREQ_CHNL, channel);
        go(GO_STANDBY, STANDBY);
        clear_flags();
        write(FIFO_CTL, read(FIFO_CTL) | 0x05); // FIFO to send
        write(FIFO_CLR, 0x01);
        write(PKT15, n);
        write_fifo(frame, n);
        write(MODE_CTL, GO_TX);
        // 20 kbit/s with error correction: up to about 60 ms.
        bool sent = false;
        for (int i = 0; i < 100 && !(sent = read(INT_CLR1) & 0x08); i++) vTaskDelay(pdMS_TO_TICKS(1));
        clear_flags();
        go(GO_SLEEP, SLEEP);
        return sent;
    }

    bool go(uint8_t command, uint8_t state)
    {
        write(MODE_CTL, command);
        for (int i = 0; i < 100; i++) {
            esp_rom_delay_us(100);
            if ((read(MODE_STA) & 0x0F) == state) return true;
        }
        return false;
    }

    void clear_flags()
    {
        write(INT_CLR1, 0x07);
        write(INT_CLR2, 0x3F);
    }

    void bank(uint8_t at, const uint8_t *data, size_t n)
    {
        while (n--) write(at++, *data++);
    }

    // Three wires: data goes both ways, the clock rises in the middle of a bit.
    void out(uint8_t v)
    {
        for (int i = 7; i >= 0; i--) {
            set(m_pins.clk, 0);
            set(m_pins.data, v >> i & 1);
            esp_rom_delay_us(1);
            set(m_pins.clk, 1);
            esp_rom_delay_us(1);
        }
    }
    uint8_t in()
    {
        uint8_t v = 0;
        for (int i = 0; i < 8; i++) {
            set(m_pins.clk, 0);
            esp_rom_delay_us(1);
            set(m_pins.clk, 1);
            v = v << 1 | gpio_get_level((gpio_num_t)m_pins.data);
            esp_rom_delay_us(1);
        }
        return v;
    }
    void drive(bool on)
    {
        gpio_set_direction((gpio_num_t)m_pins.data, on ? GPIO_MODE_INPUT_OUTPUT : GPIO_MODE_INPUT);
    }
    void begin_transfer(int cs)
    {
        set(m_pins.clk, 0);
        set(cs, 0);
        esp_rom_delay_us(2);
    }
    void end_transfer(int cs)
    {
        set(m_pins.clk, 0);
        esp_rom_delay_us(3);
        set(cs, 1);
        esp_rom_delay_us(5); // the FIFO needs 4 µs between bytes
    }

    void write(uint8_t reg, uint8_t value)
    {
        begin_transfer(m_pins.cs);
        out(reg);
        out(value);
        end_transfer(m_pins.cs);
    }
    uint8_t read(uint8_t reg)
    {
        begin_transfer(m_pins.cs);
        out(0x80 | reg);
        drive(false); // before the clock falls: then the module drives the line
        const uint8_t v = in();
        end_transfer(m_pins.cs);
        drive(true);
        return v;
    }
    void write_fifo(const uint8_t *data, size_t n)
    {
        while (n--) {
            begin_transfer(m_pins.select);
            out(*data++);
            end_transfer(m_pins.select);
        }
    }
    void read_fifo(uint8_t *data, size_t n)
    {
        drive(false);
        while (n--) {
            begin_transfer(m_pins.select);
            *data++ = in();
            end_transfer(m_pins.select);
        }
        drive(true);
    }

    hoy_pins_t m_pins;
    uint64_t m_inverter, m_dtu;
};

HoyRadio *hoy_radio_cmt2300(const hoy_pins_t &pins, uint64_t inverter, uint64_t dtu)
{
    return new Cmt2300(pins, inverter, dtu);
}
