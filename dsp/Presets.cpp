/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (HOLYMOLY) */
#include "Presets.h"
#include <cstdio>
#include <vector>

namespace hm
{
namespace
{
struct Set {
    int p, v;
};
Program make(const char *name, std::initializer_list<Set> sets)
{
    Program p;
    programInit(p);
    std::snprintf(p.name, NAME_LEN, "%s", name);
    for (auto &s : sets)
        p.p[s.p] = (int16_t)s.v;
    return p;
}
std::vector<Program> build()
{
    std::vector<Program> v;
    v.push_back(make("Init Patch", {}));
    /* SIGNATURE 1, the poly: a saw and a narrow pulse (left, right), a formant wave (FmtAOh) an octave up and a warm bell
       (WmBell) under it; envelope 3 kicks the FM 4>3 at the start of each note (the attack's glassy bite), the filter breathes
       with velocity, a little distortion for weight, a dotted delay; mod wheel: vibrato, pressure: opens it */
    v.push_back(make("SIG Glass Choir", {
        {oscP(0, OSC_SHAPE), 0}, {oscP(0, OSC_LEVEL), 62},
        {oscP(1, OSC_SHAPE), 43}, {oscP(1, OSC_FINE), 7}, {oscP(1, OSC_LEVEL), 55},
        {oscP(2, OSC_FREQ), 72}, {oscP(2, OSC_SHAPE), 9}, {oscP(2, OSC_LEVEL), 30}, {oscP(2, OSC_FM), 6},
        {oscP(3, OSC_SHAPE), 3}, {oscP(3, OSC_FINE), -6}, {oscP(3, OSC_LEVEL), 22},
        {P_LP_FREQ, 108}, {P_LP_RES, 22}, {P_LP_ENV, 34}, {P_LP_VEL, 45}, {P_LP_KEY, 36},
        {P_LP_ATT, 0}, {P_LP_DEC, 58}, {P_LP_SUS, 35}, {P_LP_REL, 52},
        {P_VCA_ATT, 2}, {P_VCA_DEC, 60}, {P_VCA_SUS, 70}, {P_VCA_REL, 50}, {P_VCA_VEL, 40}, {P_PAN, PN_ST2},
        {P_E3_DEST, MD_FM43}, {P_E3_AMT, 34}, {P_E3_DEC, 46}, {P_E3_SUS, 0}, {P_E3_REL, 30},
        {lfoP(0, LFO_FREQ), 32}, {lfoP(0, LFO_AMT), 14}, {lfoP(0, LFO_DEST), MD_O2_PW},
        {lfoP(2, LFO_FREQ), 80}, {lfoP(2, LFO_DEST), MD_OALL_FREQ},
        {fixP(FX_MODWHEEL, FIX_AMT), 10}, {fixP(FX_MODWHEEL, FIX_DST), MD_L3_AMT},
        {fixP(FX_PRESSURE, FIX_AMT), 25}, {fixP(FX_PRESSURE, FIX_DST), MD_LP},
        {P_DIST, 8}, {tapP(0, TAP_TIME), 121}, {tapP(0, TAP_AMT), 20}, {P_DFB1, 30}, {P_SLOP, 2}, {P_VOICE_VOL, 72}}));
    /* SIGNATURE 2, the pad: two saws a touch apart, two formant waves; the filters split left and right and an LFO
       moves the split (the stereo breathes), the tuned feedback low under it for depth, a high pass against the mud,
       two delay taps feeding back; slow envelopes; pressure: brighter, mod wheel: more movement */
    v.push_back(make("SIG Drift Cathedral", {
        {oscP(0, OSC_SHAPE), 0}, {oscP(0, OSC_LEVEL), 52},
        {oscP(1, OSC_SHAPE), 0}, {oscP(1, OSC_FINE), 9}, {oscP(1, OSC_LEVEL), 52},
        {oscP(2, OSC_SHAPE), 40}, {oscP(2, OSC_LEVEL), 40}, {oscP(3, OSC_FREQ), 72}, {oscP(3, OSC_SHAPE), 43}, {oscP(3, OSC_LEVEL), 30},
        {P_LP_FREQ, 100}, {P_LP_RES, 30}, {P_LP_ENV, 26}, {P_LP_KEY, 30}, {P_LP_SPLIT, 14},
        {P_LP_ATT, 80}, {P_LP_DEC, 85}, {P_LP_SUS, 50}, {P_LP_REL, 80},
        {P_VCA_ATT, 70}, {P_VCA_DEC, 80}, {P_VCA_SUS, 88}, {P_VCA_REL, 82}, {P_PAN, PN_ST1},
        {P_HP_FREQ, 8}, {P_FB_FREQ, 24}, {P_FB_LEVEL, 26},
        {lfoP(0, LFO_FREQ), 22}, {lfoP(0, LFO_AMT), 24}, {lfoP(0, LFO_DEST), MD_LPSPLIT},
        {lfoP(1, LFO_FREQ), 15}, {lfoP(1, LFO_SHAPE), LS_TRI}, {lfoP(1, LFO_AMT), 18}, {lfoP(1, LFO_DEST), MD_O3_LEV},
        {fixP(FX_MODWHEEL, FIX_AMT), 30}, {fixP(FX_MODWHEEL, FIX_DST), MD_L1_AMT},
        {fixP(FX_PRESSURE, FIX_AMT), 20}, {fixP(FX_PRESSURE, FIX_DST), MD_LP},
        {tapP(0, TAP_TIME), 130}, {tapP(0, TAP_AMT), 26}, {tapP(1, TAP_TIME), 141}, {tapP(1, TAP_AMT), 16}, {P_DFB1, 42},
        {P_SLOP, 3}, {P_VOICE_VOL, 92}}));
    /* SIGNATURE 3, the bass: mono, a triangle synced to a saw an octave below it, envelope 3 sweeping the synced
       triangle's pitch down (the growl), a digital square-ish wave two octaves down as the floor; the 4-pole filter
       with velocity, distortion with its gate, fingered glide; mod wheel: a fast LFO on the cutoff */
    v.push_back(make("SIG Sync Monster", {
        {P_KEYMODE, KG_MONO * NKEYPRIO + KP_LAST},
        {oscP(0, OSC_FREQ), 72}, {oscP(0, OSC_SHAPE), 1}, {oscP(0, OSC_LEVEL), 70}, {oscP(0, OSC_GLIDE), 112},
        {oscP(1, OSC_FREQ), 48}, {oscP(1, OSC_SHAPE), 0}, {oscP(1, OSC_LEVEL), 45}, {oscP(1, OSC_GLIDE), 112},
        {oscP(2, OSC_FREQ), 36}, {oscP(2, OSC_SHAPE), 2}, {oscP(2, OSC_LEVEL), 34}, {oscP(2, OSC_GLIDE), 112},
        {oscP(3, OSC_LEVEL), 0}, {P_SYNC, 1},
        {P_LP_FREQ, 88}, {P_LP_RES, 36}, {P_LP_ENV, 48}, {P_LP_VEL, 55}, {P_LP_KEY, 50},
        {P_LP_ATT, 0}, {P_LP_DEC, 45}, {P_LP_SUS, 20}, {P_LP_REL, 30},
        {P_VCA_ATT, 0}, {P_VCA_DEC, 55}, {P_VCA_SUS, 80}, {P_VCA_REL, 22}, {P_VCA_VEL, 30}, {P_PAN, PN_MONO},
        {P_E3_DEST, MD_O1_FREQ}, {P_E3_AMT, 45}, {P_E3_DEC, 40}, {P_E3_SUS, 0}, {P_E3_REL, 20},
        {lfoP(0, LFO_FREQ), 100}, {lfoP(0, LFO_DEST), MD_LP},
        {fixP(FX_MODWHEEL, FIX_AMT), 25}, {fixP(FX_MODWHEEL, FIX_DST), MD_L1_AMT},
        {P_DIST, 28}, {P_FB_FREQ, 12}, {P_FB_LEVEL, 14}, {P_VOICE_VOL, 100}}));
    return v;
}
const std::vector<Program> ALL = build();
} // namespace
const int NFACTORY = (int)ALL.size();
const Program *const FACTORY = ALL.data();
} // namespace hm
