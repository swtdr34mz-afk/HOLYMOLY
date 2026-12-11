/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (HOLYMOLY) */
#include "SyxImport.h"
#include <cstdio>
#include <cstring>

namespace hm
{
namespace
{
/* the 128 program bytes: which parameter each one is and how it is stored */
enum Map { M_PLAIN, M_SIGNED, M_FINE, M_NONE };
struct Slot {
    int p;
    Map m;
};
#define O(o, f) oscP(o, f)
const Slot SLOTS[128] = {
    {O(0, OSC_FREQ), M_PLAIN}, {O(0, OSC_FINE), M_FINE}, {O(0, OSC_SHAPE), M_PLAIN}, {O(0, OSC_LEVEL), M_PLAIN},   // 0
    {O(1, OSC_FREQ), M_PLAIN}, {O(1, OSC_FINE), M_FINE}, {O(1, OSC_SHAPE), M_PLAIN}, {O(1, OSC_LEVEL), M_PLAIN},   // 4
    {O(2, OSC_FREQ), M_PLAIN}, {O(2, OSC_FINE), M_FINE}, {O(2, OSC_SHAPE), M_PLAIN}, {O(2, OSC_LEVEL), M_PLAIN},   // 8
    {O(3, OSC_FREQ), M_PLAIN}, {O(3, OSC_FINE), M_FINE}, {O(3, OSC_SHAPE), M_PLAIN}, {O(3, OSC_LEVEL), M_PLAIN},   // 12
    {P_LP_FREQ, M_PLAIN},   {P_LP_ENV, M_SIGNED},  {P_LP_ATT, M_PLAIN},    {P_LP_DEC, M_PLAIN},                   // 16
    {P_LP_SUS, M_PLAIN},    {P_LP_REL, M_PLAIN},   {P_LP_RES, M_PLAIN},    {P_LP_KEY, M_PLAIN},                   // 20
    {P_VCA_LEVEL, M_PLAIN}, {P_VCA_ENV, M_PLAIN},  {P_VCA_ATT, M_PLAIN},   {P_VCA_DEC, M_PLAIN},                  // 24
    {P_VCA_SUS, M_PLAIN},   {P_VCA_REL, M_PLAIN},  {P_PAN, M_PLAIN},       {P_VOICE_VOL, M_PLAIN},                // 28
    {P_FB_FREQ, M_PLAIN},   {P_FB_LEVEL, M_PLAIN}, {P_FB_GRUNGE, M_PLAIN}, {tapP(0, TAP_TIME), M_PLAIN},          // 32
    {tapP(0, TAP_AMT), M_PLAIN}, {P_DFB1, M_PLAIN}, {P_DFB2, M_PLAIN},    {P_HACK, M_PLAIN},                      // 36
    {lfoP(0, LFO_FREQ), M_PLAIN}, {lfoP(0, LFO_SHAPE), M_PLAIN}, {lfoP(0, LFO_AMT), M_NONE}, {lfoP(0, LFO_DEST), M_PLAIN}, // 40
    {lfoP(1, LFO_FREQ), M_PLAIN}, {lfoP(1, LFO_SHAPE), M_PLAIN}, {lfoP(1, LFO_AMT), M_NONE}, {lfoP(1, LFO_DEST), M_PLAIN}, // 44
    {P_E3_AMT, M_SIGNED},   {P_E3_DEST, M_PLAIN},  {P_E3_ATT, M_PLAIN},    {P_E3_DEC, M_PLAIN},                   // 48
    {P_E3_SUS, M_PLAIN},    {P_E3_REL, M_PLAIN},   {P_TRIGGER, M_PLAIN},   {P_XPOSE, M_PLAIN},                    // 52
    {P_SEQ1_DEST, M_PLAIN}, {P_SEQ1_DEST + 1, M_PLAIN}, {P_SEQ1_DEST + 2, M_PLAIN}, {P_SEQ1_DEST + 3, M_PLAIN},  // 56
    {P_NOISE, M_PLAIN},     {P_EXTIN, M_PLAIN},    {P_INMODE, M_PLAIN},    {P_INHACK, M_PLAIN},                   // 60
    {O(0, OSC_GLIDE), M_PLAIN}, {P_SYNC, M_PLAIN}, {P_BPM, M_PLAIN},       {P_CLKDIV, M_PLAIN},                   // 64
    {O(1, OSC_GLIDE), M_PLAIN}, {P_SLOP, M_PLAIN}, {P_PWRANGE, M_PLAIN},   {P_KEYMODE, M_PLAIN},                  // 68
    {O(2, OSC_GLIDE), M_PLAIN}, {O(2, OSC_FM), M_PLAIN}, {O(2, OSC_SHSEQ), M_PLAIN}, {O(2, OSC_RING), M_PLAIN},   // 72
    {O(3, OSC_GLIDE), M_PLAIN}, {O(3, OSC_FM), M_PLAIN}, {O(3, OSC_SHSEQ), M_PLAIN}, {O(3, OSC_RING), M_PLAIN},   // 76
    {P_LP_4POLE, M_PLAIN},  {P_LP_VEL, M_PLAIN},   {P_LP_AUDIO, M_PLAIN},  {P_LP_SPLIT, M_PLAIN},                 // 80
    {P_HP_FREQ, M_NONE},    {modP(0, MOD_SRC), M_PLAIN}, {modP(0, MOD_AMT), M_SIGNED}, {modP(0, MOD_DST), M_PLAIN}, // 84
    {P_ENVSHAPE, M_PLAIN},  {P_VCA_VEL, M_PLAIN},  {modP(1, MOD_SRC), M_PLAIN}, {modP(1, MOD_AMT), M_SIGNED},     // 88
    {modP(1, MOD_DST), M_PLAIN}, {modP(2, MOD_SRC), M_PLAIN}, {modP(2, MOD_AMT), M_SIGNED}, {modP(2, MOD_DST), M_PLAIN}, // 92
    {modP(3, MOD_SRC), M_PLAIN}, {modP(3, MOD_AMT), M_SIGNED}, {modP(3, MOD_DST), M_PLAIN}, {tapP(1, TAP_TIME), M_PLAIN}, // 96
    {tapP(1, TAP_AMT), M_PLAIN}, {tapP(2, TAP_TIME), M_PLAIN}, {tapP(2, TAP_AMT), M_PLAIN}, {P_DIST, M_NONE},    // 100
    {lfoP(2, LFO_FREQ), M_PLAIN}, {lfoP(2, LFO_SHAPE), M_PLAIN}, {lfoP(2, LFO_AMT), M_NONE}, {lfoP(2, LFO_DEST), M_PLAIN}, // 104
    {lfoP(3, LFO_FREQ), M_PLAIN}, {lfoP(3, LFO_SHAPE), M_PLAIN}, {lfoP(3, LFO_AMT), M_NONE}, {lfoP(3, LFO_DEST), M_PLAIN}, // 108
    {P_E3_DELAY, M_PLAIN},  {P_E3_VEL, M_PLAIN},   {fixP(FX_INPEAK, FIX_AMT), M_SIGNED}, {fixP(FX_INPEAK, FIX_DST), M_PLAIN}, // 112
    {fixP(FX_INENV, FIX_AMT), M_SIGNED}, {fixP(FX_INENV, FIX_DST), M_PLAIN}, {fixP(FX_VELOCITY, FIX_AMT), M_SIGNED}, {fixP(FX_VELOCITY, FIX_DST), M_PLAIN}, // 116
    {fixP(FX_MODWHEEL, FIX_AMT), M_SIGNED}, {fixP(FX_MODWHEEL, FIX_DST), M_PLAIN}, {fixP(FX_PRESSURE, FIX_AMT), M_SIGNED}, {fixP(FX_PRESSURE, FIX_DST), M_PLAIN}, // 120
    {fixP(FX_BREATH, FIX_AMT), M_SIGNED}, {fixP(FX_BREATH, FIX_DST), M_PLAIN}, {fixP(FX_FOOT, FIX_AMT), M_SIGNED}, {fixP(FX_FOOT, FIX_DST), M_PLAIN}, // 124
};
#undef O
const int LFO_AMT_BYTE[NLFO] = {42, 46, 106, 110};

int clampP(int p, int v)
{
    const ParamDef &d = PARAMS[p];
    return v < d.lo ? d.lo : v > d.hi ? d.hi : v;
}

void unpack(const uint8_t *in, int nIn, uint8_t *out, int nOut)
{
    int o = 0;
    for (int i = 0; i + 1 < nIn && o < nOut; i += 8) {
        uint8_t ms = in[i];
        for (int k = 0; k < 7 && i + 1 + k < nIn && o < nOut; k++)
            out[o++] = (uint8_t)((in[i + 1 + k] & 0x7f) | (((ms >> k) & 1) << 7));
    }
}
void pack(const uint8_t *in, int nIn, std::vector<uint8_t> &out)
{
    for (int i = 0; i < nIn; i += 7) {
        uint8_t ms = 0;
        int n = nIn - i < 7 ? nIn - i : 7;
        for (int k = 0; k < n; k++)
            ms |= (uint8_t)(((in[i + k] >> 7) & 1) << k);
        out.push_back(ms);
        for (int k = 0; k < n; k++)
            out.push_back((uint8_t)(in[i + k] & 0x7f));
    }
}
} // namespace

void programFromRaw(const uint8_t raw[192], Program &out)
{
    programInit(out);
    std::snprintf(out.name, NAME_LEN, "Evolver Sound");
    for (int b = 0; b < 128; b++) {
        const Slot &s = SLOTS[b];
        int v = raw[b];
        switch (s.m) {
        case M_PLAIN: out.p[s.p] = (int16_t)clampP(s.p, v); break;
        case M_SIGNED: out.p[s.p] = (int16_t)clampP(s.p, v - 99); break;
        case M_FINE: out.p[s.p] = (int16_t)clampP(s.p, v - 50); break;
        case M_NONE: break;
        }
    }
    /* the bytes that hold two things */
    for (int l = 0; l < NLFO; l++) {
        int v = raw[LFO_AMT_BYTE[l]];
        out.p[lfoP(l, LFO_AMT)] = (int16_t)(v > 100 ? v - 100 : v);
        out.p[lfoP(l, LFO_KEYSYNC)] = (int16_t)(v > 100 ? 1 : 0);
    }
    int hp = raw[84], ds = raw[103];
    out.p[P_HP_FREQ] = (int16_t)(hp % 100);
    out.p[P_HP_PRE] = (int16_t)(hp >= 100);
    out.p[P_DIST] = (int16_t)(ds % 100);
    out.p[P_DIST_PRE] = (int16_t)(ds >= 100);
    for (int s = 0; s < NSEQ; s++)
        for (int st = 0; st < NSTEP; st++)
            out.p[stepP(s, st)] = (int16_t)clampP(stepP(s, st), raw[128 + s * NSTEP + st]);
}

void programToRaw(const Program &p, uint8_t raw[192])
{
    std::memset(raw, 0, 192);
    for (int b = 0; b < 128; b++) {
        const Slot &s = SLOTS[b];
        int v = p.p[s.p];
        switch (s.m) {
        case M_PLAIN: raw[b] = (uint8_t)v; break;
        case M_SIGNED: raw[b] = (uint8_t)(v + 99); break;
        case M_FINE: raw[b] = (uint8_t)(v + 50); break;
        case M_NONE: break;
        }
    }
    for (int l = 0; l < NLFO; l++)
        raw[LFO_AMT_BYTE[l]] = (uint8_t)(p.p[lfoP(l, LFO_AMT)] + (p.p[lfoP(l, LFO_KEYSYNC)] ? 100 : 0));
    raw[84] = (uint8_t)(p.p[P_HP_FREQ] + (p.p[P_HP_PRE] ? 100 : 0));
    raw[103] = (uint8_t)(p.p[P_DIST] + (p.p[P_DIST_PRE] ? 100 : 0));
    for (int s = 0; s < NSEQ; s++)
        for (int st = 0; st < NSTEP; st++)
            raw[128 + s * NSTEP + st] = (uint8_t)p.p[stepP(s, st)];
}

std::vector<Program> importEvolverSyx(const uint8_t *data, size_t size)
{
    std::vector<Program> out;
    int lastBank = -1, lastProg = -1;
    for (size_t i = 0; i < size; i++) {
        if (data[i] != 0xF0)
            continue;
        size_t e = i + 1;
        while (e < size && data[e] != 0xF7)
            e++;
        if (e >= size)
            break;
        const uint8_t *m = data + i;
        size_t len = e - i + 1;
        if (len >= 6 && m[1] == 0x01 && m[2] == 0x20 && m[3] == 0x01) {
            int cmd = m[4];
            if ((cmd == 0x02 && len >= 8) || cmd == 0x03) {
                int at = cmd == 0x02 ? 7 : 5;
                uint8_t raw[192] = {};
                unpack(m + at, (int)(len - at - 1), raw, 192);
                Program p;
                programFromRaw(raw, p);
                if (cmd == 0x02)
                    std::snprintf(p.name, NAME_LEN, "Evolver %d-%03d", m[5] + 1, m[6] + 1);
                out.push_back(p);
                lastBank = cmd == 0x02 ? m[5] : -1;
                lastProg = cmd == 0x02 ? m[6] : -1;
            } else if (cmd == 0x11 && len >= 8 && !out.empty() && m[5] == lastBank && m[6] == lastProg) {
                char nm[NAME_LEN] = {};
                int n = 0;
                for (size_t k = 7; k + 1 < len && n < 16; k++, n++)
                    nm[n] = (char)(m[k] >= 32 && m[k] < 127 ? m[k] : ' ');
                while (n > 0 && nm[n - 1] == ' ')
                    nm[--n] = 0;
                if (n > 0)
                    std::snprintf(out.back().name, NAME_LEN, "%s", nm);
            }
        }
        i = e;
    }
    return out;
}

std::vector<WaveDump> importEvolverWaves(const uint8_t *data, size_t size)
{
    std::vector<WaveDump> out;
    for (size_t i = 0; i + 6 < size; i++) {
        if (data[i] != 0xF0 || data[i + 1] != 0x01 || data[i + 2] != 0x20 || data[i + 4] != 0x0A)
            continue;
        size_t e = i + 1;
        while (e < size && data[e] != 0xF7)
            e++;
        if (e >= size)
            break;
        uint8_t raw[256] = {};
        unpack(data + i + 6, (int)(e - i - 6), raw, 256);
        WaveDump w;
        w.number = data[i + 5] & 0x7f;
        for (int k = 0; k < 128; k++)
            w.data[k] = (float)(int16_t)(uint16_t)(raw[2 * k] | (raw[2 * k + 1] << 8)) / 32768.0f;
        out.push_back(w);
        i = e;
    }
    return out;
}

std::vector<uint8_t> exportEvolverSyx(const Program &p, int bank, int program)
{
    uint8_t raw[192];
    programToRaw(p, raw);
    std::vector<uint8_t> out = {0xF0, 0x01, 0x20, 0x01};
    bool prog = bank >= 0 && program >= 0;
    if (prog) {
        out.push_back(0x02);
        out.push_back((uint8_t)(bank & 3));
        out.push_back((uint8_t)(program & 0x7f));
    } else
        out.push_back(0x03);
    pack(raw, 192, out);
    out.push_back(0xF7);
    if (prog) {
        uint8_t nm[] = {0xF0, 0x01, 0x20, 0x01, 0x11, (uint8_t)(bank & 3), (uint8_t)(program & 0x7f)};
        out.insert(out.end(), nm, nm + sizeof nm);
        for (int k = 0; k < 16; k++) {
            char c = k < NAME_LEN && p.name[k] ? p.name[k] : ' ';
            out.push_back((uint8_t)(c >= 32 && c < 127 ? c : ' '));
        }
        out.push_back(0xF7);
    }
    return out;
}
} // namespace hm
