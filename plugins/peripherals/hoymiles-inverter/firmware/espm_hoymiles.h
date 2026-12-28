#pragma once

#include "espm_hoymiles_radio.h"

/**
 * A Hoymiles inverter read over radio, as a Matter Solar Power device and a temperature sensor.
 * `sub_ghz`: the module wired is a CMT2300A, else an nRF24L01+.
 */
void espm_hoymiles_init(const char *uid, const char *name, const char *serial, bool sub_ghz,
                        const hoy_pins_t &pins);
/** Start reading, once Matter runs. */
void espm_hoymiles_start();
