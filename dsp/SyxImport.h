/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (HOLYMOLY) */
/* LOAD SYX / SAVE SYX: Poly Evolver (and Evolver) program dumps, both ways. HOLYMOLY ships none of the original's
 * sounds; this reads the ones its owner has.
 *
 *   program dump      F0 01 20 01 02 bank prog <220 packed bytes> F7
 *   edit buffer dump  F0 01 20 01 03 <220 packed bytes> F7
 *   name dump         F0 01 20 01 11 bank prog <16 bytes> F7 (after a program dump: its name)
 *
 * The 220 bytes are 192 in "packed MS bit" form: 128 program bytes (the manual's table) and 64 sequence steps. */
#pragma once
#include "Params.h"
#include <cstddef>
#include <cstdint>
#include <vector>
namespace hm
{
/* WAVESHAPE DUMPS (F0 01 20 01 0A n <293 packed bytes> F7): 128 16-bit points each. An owner's Evolver sends any of
 * its 128 waves, the VS's included - HOLYMOLY plays them in place of its own (it ships none of them) */
struct WaveDump {
    int number;               /* 0..127 (the Evolver's 1..128) */
    float data[128];          /* -1..1 */
};
std::vector<WaveDump> importEvolverWaves(const uint8_t *data, size_t size);
/* every program in the bytes, in order (a name dump right after a program names it); none: empty */
std::vector<Program> importEvolverSyx(const uint8_t *data, size_t size);
/* SAVE SYX: a program as an edit buffer dump (program < 0: the hardware plays it, overwrites nothing) or as a program
 * dump into bank 0..3 / program 0..127, followed by its name */
std::vector<uint8_t> exportEvolverSyx(const Program &p, int bank = -1, int program = -1);
/* the 192 raw bytes and a program, both ways (the tests) */
void programFromRaw(const uint8_t raw[192], Program &out);
void programToRaw(const Program &p, uint8_t raw[192]);
} // namespace hm
