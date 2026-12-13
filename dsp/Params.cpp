/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (HOLYMOLY) */
#include "Params.h"
#include <cstdio>
#include <cmath>
#include <cstring>

namespace hm
{
static const char *const ONOFF[] = {"Off", "On"};
static const char *const POLES[] = {"2 Pole", "4 Pole"};
static const char *const PREPOST[] = {"Post", "Pre"};
static const char *const ENVSHAPE[] = {"Exponential", "Linear"};
static const char *const DMDIST[] = {"Tube", "Fold", "Hard Clip"};
const char *const LFOSHAPE_NAME[NLFOSHAPE] = {"Triangle", "Rev Saw", "Sawtooth", "Square", "Random"};
const char *const PAN_NAME[NPANMODE] = {"Stereo 1", "Stereo 2", "Stereo 3", "Mono", "Rev Stereo 1", "Rev Stereo 2",
                                        "Rev Stereo 3"};
const char *const TRIGGER_NAME[NTRIGGER] = {
    "Seq or Key",      "Seq Only",         "Key Only",        "Key, Resets Seq", "Key, Gates Seq",
    "KeyGates SeqRst", "Ext Audio In",     "ExtIn ResetsSeq", "ExtIn Gates Seq", "ExtIn GateSeqRst",
    "Key GatesSeqOnce", "Key GateSeqOnceR", "ExtIn Steps Seq", "Key Steps Seq"};
const char *const INMODE_NAME[NINPUTMODE] = {"Stereo", "Mono Left", "Mono Right", "LCon RAudio"};
const char *const CLOCKDIV_NAME[NCLOCKDIV] = {"Half", "Quarter", "Eighth", "8 half", "8 swing", "8 trip", "16th",
                                              "16 half", "16 swing", "16 trip", "32nd", "32 trip", "64 trip"};
const char *const SYNC_NAME[16] = {"32 Steps", "16 Steps", "8 Steps",  "4 Steps",  "2 Steps",  "1 Step",
                                   "1/2 Step", "1/4 Step", "1/8 Step", "1/16Step", "6 Steps",  "3 Steps",
                                   "1.5 Step", "2/3 Step", "1/3 Step", "1/6 Step"};
const char *const FIXED_NAME[NFIXED] = {"Mod Wheel", "Pressure", "Breath", "Velocity", "Foot Ctrl", "In Peak", "In Env Follow"};
const char *const MODSRC_NAME[NMODSRC] = {
    "Off",       "Sequence 1", "Sequence 2", "Sequence 3", "Sequence 4", "LFO 1",     "LFO 2",
    "LFO 3",     "LFO 4",      "Filter Env", "VCA Env",    "Envelope 3", "ExtIn Peak", "ExtIn EnvFol",
    "Pitch Bend", "Mod Wheel", "Pressure",   "Breath",     "Foot Ctrl",  "Velocity",  "Key Number",
    "Expression", "Noise",     "Osc 3",      "Osc 4"};
const char *const MODDST_NAME[NMODDST] = {
    "Off",         "Osc 1 Freq",   "Osc 2 Freq",   "Osc 3 Freq",   "Osc 4 Freq",   "Osc All Freq", "Osc 1 Level",
    "Osc 2 Level", "Osc 3 Level",  "Osc 4 Level",  "Osc All Level", "Noise Level", "ExtIn Level",  "Osc 1 PW",
    "Osc 2 PW",    "Osc All PW",   "FM Osc 4>3",   "FM Osc 3>4",   "RM Osc 4>3",   "RM Osc 3>4",   "Low Pass",
    "LP Split",    "Resonance",    "High Pass",    "VCA Level",    "Output Pan",   "FBack Freq",   "FBack Amt",
    "Delay 1 Time", "Delay 2 Time", "Delay 3 Time", "Delay All Time", "Delay 1 Amt", "Delay 2 Amt", "Delay 3 Amt",
    "Delay All Amt", "Delay FB 1",  "Delay FB 2",   "LFO 1 Freq",   "LFO 2 Freq",   "LFO 3 Freq",   "LFO 4 Freq",
    "LFO All Freq", "LFO 1 Amt",    "LFO 2 Amt",    "LFO 3 Amt",    "LFO 4 Amt",    "LFO All Amt",  "Env 1 Amt",
    "Env 2 Amt",   "Env 3 Amt",    "Env All Amt",  "Env 1 Attack", "Env 2 Attack", "Env 3 Attack", "Env All Att",
    "Env 1 Decay", "Env 2 Decay",  "Env 3 Decay",  "Env All Dec",  "Env 1 Release", "Env 2 Release",
    "Env 3 Release", "Env All Rel", "Left LP Freq", "Right LP Freq", "Left LP Res",  "Right LP Res", "Distortion",
    "Seq Clock"};

#define N(id, name, lo, hi, def) {id, name, lo, hi, def, K_NUM, nullptr}
#define S(id, name, lo, hi, def) {id, name, lo, hi, def, K_SIGNED, nullptr}
#define C(id, name, n, def, list) {id, name, 0, (n) - 1, def, K_CHOICE, list}
#define B(id, name, def) {id, name, 0, 1, def, K_ONOFF, ONOFF}
#define OSC(n, shapeKind, shapeHi, shapeDef, freq, lev)                                                                \
    {"o" #n "_freq", "Osc " #n " Frequency", 0, 120, freq, K_NOTE, nullptr},                                          \
        S("o" #n "_fine", "Osc " #n " Fine", -50, 50, 0),                                                              \
        {"o" #n "_shape", "Osc " #n " Shape", 0, shapeHi, shapeDef, shapeKind, nullptr},                              \
        N("o" #n "_level", "Osc " #n " Level", 0, 100, lev),                                                           \
        {"o" #n "_glide", "Osc " #n " Glide", 0, 200, 0, K_GLIDE, nullptr},                                            \
        N("o" #n "_fm", "Osc " #n " FM", 0, 100, 0), N("o" #n "_ring", "Osc " #n " Ring Mod", 0, 100, 0),            \
        {"o" #n "_shseq", "Osc " #n " Shape Seq", 0, 4, 0, K_OFFSEQ, nullptr}
#define TAP(n, def) {"d" #n "_time", "Delay " #n " Time", 0, 150 + DLY_SYNC_N, def, K_DLYTIME, nullptr},                \
        N("d" #n "_amt", "Delay " #n " Amount", 0, 100, 0)
#define LFO(n, dest)                                                                                                    \
    {"lfo" #n "_freq", "LFO " #n " Frequency", 0, 150 + LFO_SYNC_N, 70, K_LFOFREQ, nullptr},                            \
        C("lfo" #n "_shape", "LFO " #n " Shape", NLFOSHAPE, 0, LFOSHAPE_NAME),                                         \
        N("lfo" #n "_amt", "LFO " #n " Amount", 0, 100, 0),                                                            \
        C("lfo" #n "_dest", "LFO " #n " Destination", NMODDST, dest, MODDST_NAME),                                     \
        B("lfo" #n "_ksync", "LFO " #n " Key Sync", 0)
#define MOD(n)                                                                                                          \
    C("mod" #n "_src", "Mod " #n " Source", NMODSRC, 0, MODSRC_NAME), S("mod" #n "_amt", "Mod " #n " Amount", -99, 99, 0), \
        C("mod" #n "_dst", "Mod " #n " Destination", NMODDST, 0, MODDST_NAME)
#define DMOD(n)                                                                                                         \
    C("dmod" #n "_src", "HM Mod " #n " Source", NMODSRC, 0, MODSRC_NAME), S("dmod" #n "_amt", "HM Mod " #n " Amount", -99, 99, 0), \
        C("dmod" #n "_dst", "HM Mod " #n " Destination", NMODDST, 0, MODDST_NAME)
#define FIX(id, name, amt, dst)                                                                                         \
    S(id "_amt", name " Amount", -99, 99, amt), C(id "_dst", name " Destination", NMODDST, dst, MODDST_NAME)
#define STEP(s, n) {"seq" #s "_" #n, "Seq " #s " Step " #n, 0, (s) == 1 ? STEP_REST : STEP_RESET, 0, K_STEP, nullptr}
#define ROW(s)                                                                                                          \
    STEP(s, 1), STEP(s, 2), STEP(s, 3), STEP(s, 4), STEP(s, 5), STEP(s, 6), STEP(s, 7), STEP(s, 8), STEP(s, 9),         \
        STEP(s, 10), STEP(s, 11), STEP(s, 12), STEP(s, 13), STEP(s, 14), STEP(s, 15), STEP(s, 16)

const ParamDef PARAMS[NPARAM] = {
    OSC(1, K_ASHAPE, 102, 0, 60, 50),
    OSC(2, K_ASHAPE, 102, 0, 60, 50),
    OSC(3, K_DSHAPE, 127, 0, 60, 0),
    OSC(4, K_DSHAPE, 127, 0, 60, 0),
    B("sync", "Sync 2>1", 0),
    N("noise", "Noise Level", 0, 100, 0),
    N("extin", "External In Level", 0, 100, 0),
    {"lp_4pole", "LP 4/2 Pole", 0, 1, 1, K_CHOICE, POLES},
    N("lp_freq", "LP Frequency", 0, 164, 164),
    N("lp_res", "LP Resonance", 0, 100, 0),
    S("lp_env", "LP Env Amount", -99, 99, 0),
    N("lp_vel", "LP Velocity", 0, 100, 0),
    N("lp_key", "LP Key Amount", 0, 100, 0),
    N("lp_att", "LP Attack", 0, 110, 0),
    N("lp_dec", "LP Decay", 0, 110, 0),
    N("lp_sus", "LP Sustain", 0, 100, 0),
    N("lp_rel", "LP Release", 0, 110, 0),
    N("lp_audio", "LP Audio Mod", 0, 100, 0),
    N("lp_split", "LP L/R Split", 0, 100, 0),
    N("vca_level", "VCA Level", 0, 100, 0),
    N("vca_env", "VCA Env Amount", 0, 100, 100),
    N("vca_vel", "VCA Velocity", 0, 100, 0),
    N("vca_att", "VCA Attack", 0, 110, 0),
    N("vca_dec", "VCA Decay", 0, 110, 0),
    N("vca_sus", "VCA Sustain", 0, 100, 100),
    N("vca_rel", "VCA Release", 0, 110, 20),
    C("pan", "Output Pan", NPANMODE, PN_ST3, PAN_NAME),
    N("hp_freq", "HP Frequency", 0, 99, 0),
    {"hp_pre", "HP Pre/Post", 0, 1, 0, K_CHOICE, PREPOST},
    {"fb_freq", "Feedback Frequency", 0, 48, 0, K_FBFREQ, nullptr},
    N("fb_level", "Feedback Level", 0, 100, 0),
    B("fb_grunge", "Feedback Grunge", 0),
    N("dist", "Distortion", 0, 99, 0),
    {"dist_pre", "Distortion Pre/Post", 0, 1, 0, K_CHOICE, PREPOST},
    TAP(1, 60), TAP(2, 90), TAP(3, 120),
    N("dly_fb1", "Delay Feedback 1", 0, 100, 0),
    N("dly_fb2", "Delay Feedback 2", 0, 100, 0),
    N("hack", "Output Hack", 0, 14, 0),
    N("voice_vol", "Voice Volume", 0, 100, 75),
    C("e3_dest", "Env 3 Destination", NMODDST, MD_OFF, MODDST_NAME),
    S("e3_amt", "Env 3 Amount", -99, 99, 0),
    N("e3_vel", "Env 3 Velocity", 0, 100, 0),
    N("e3_delay", "Env 3 Delay", 0, 100, 0),
    N("e3_att", "Env 3 Attack", 0, 110, 0),
    N("e3_dec", "Env 3 Decay", 0, 110, 0),
    N("e3_sus", "Env 3 Sustain", 0, 100, 0),
    N("e3_rel", "Env 3 Release", 0, 110, 0),
    LFO(1, MD_OFF), LFO(2, MD_OFF), LFO(3, MD_OFF), LFO(4, MD_OFF),
    MOD(1), MOD(2), MOD(3), MOD(4),
    FIX("mw", "Mod Wheel", 0, MD_OFF),
    FIX("press", "Pressure", 0, MD_OFF),
    FIX("breath", "Breath", 0, MD_OFF),
    FIX("velo", "Velocity", 0, MD_OFF),
    FIX("foot", "Foot Ctrl", 0, MD_OFF),
    FIX("inpeak", "In Peak", 0, MD_OFF),
    FIX("inenv", "In Env Follow", 0, MD_OFF),
    C("trigger", "Trigger Select", NTRIGGER, TR_KEY, TRIGGER_NAME),
    {"keymode", "Key Mode", 0, NKEYMODE - 1, KP_LAST_R, K_KEYMODE, nullptr},
    {"xpose", "Key Off/Xpose", 0, 73, 37, K_XPOSE, nullptr},
    N("pw_range", "Pitch Wheel Range", 0, 12, 2),
    N("slop", "Osc Slop", 0, 5, 0),   /* (off: VCM gives the analog character, fixed per voice, no drift) */
    C("in_mode", "Input Mode", NINPUTMODE, IM_STEREO, INMODE_NAME),
    C("env_shape", "Env Shape", 2, 0, ENVSHAPE),
    N("in_hack", "Input Hack", 0, 14, 0),
    N("bpm", "BPM", 30, 250, 120),
    C("clk_div", "Clock Divide", NCLOCKDIV, CD_16TH, CLOCKDIV_NAME),
    C("seq1_dest", "Seq 1 Destination", NMODDST, MD_OFF, MODDST_NAME),
    C("seq2_dest", "Seq 2 Destination", NMODDST, MD_OFF, MODDST_NAME),
    C("seq3_dest", "Seq 3 Destination", NMODDST, MD_OFF, MODDST_NAME),
    C("seq4_dest", "Seq 4 Destination", NMODDST, MD_OFF, MODDST_NAME),
    ROW(1), ROW(2), ROW(3), ROW(4),
    B("demon", "HOLYMOLY Mode", 0), N("dm_unison", "HM Unison", 1, 8, 4), N("dm_detune", "HM Detune", 0, 100, 30),
    N("dm_drift", "HM Drift", 0, 100, 20), N("dm_spread", "HM Spread", 0, 100, 70), N("dm_shaper", "HM Shaper", 0, 100, 0),
    C("dm_dtype", "HM Dist Type", 3, 0, DMDIST), N("dm_drive", "HM Drive", 0, 100, 0), N("dm_mix", "HM Dist Mix", 0, 100, 100),
    DMOD(1), DMOD(2), DMOD(3), DMOD(4), DMOD(5), DMOD(6), DMOD(7), DMOD(8)};

static const char *const NOTE[12] = {"C ", "C#", "D ", "D#", "E ", "F ", "F#", "G ", "G#", "A ", "A#", "B "};

/* the value in its own units, as the engine makes it (Hz, ms, s); 0: none */
static int unitText(int p, int v, char *out, int n)
{
    auto hz = [&](float f) { return f >= 1000.0f ? std::snprintf(out, (size_t)n, "%.1fk", f / 1000.0f) : std::snprintf(out, (size_t)n, f >= 10.0f ? "%.0fHz" : "%.1fHz", f); };
    auto sec = [&](float t) { return t >= 1.0f ? std::snprintf(out, (size_t)n, "%.1fs", t) : std::snprintf(out, (size_t)n, "%.0fms", t * 1000.0f); };
    auto envS = [](float x) { float t = 0.0006f + 3.0f * std::pow(x / 99.0f, 2.8f); return x > 99.0f ? t * (1.0f + (x - 99.0f) * 0.12f) : t; };
    if (p == P_LP_FREQ)
        return hz(std::fmin(440.0f * std::exp2(((float)v - 29.0f - 69.0f) / 12.0f), 20000.0f));
    if (p == P_HP_FREQ)
        return v ? hz(20.0f * std::pow(800.0f, (float)v / 99.0f)) : 0;
    if (p == P_LP_ATT || p == P_LP_DEC || p == P_LP_REL || p == P_VCA_ATT || p == P_VCA_DEC || p == P_VCA_REL || p == P_E3_ATT
        || p == P_E3_DEC || p == P_E3_REL || p == P_E3_DELAY)
        return sec(envS((float)v));
    if (p >= P_LFO1 && p < P_LFO_END && (p - P_LFO1) % LFO_N == LFO_FREQ && v <= 150) {
        float f = v <= 90 ? (1.0f / 30.0f) * std::pow(240.0f, (float)v / 90.0f) : 8.0f * std::exp2(((float)v - 90.0f) / 12.0f);
        return f < 1.0f ? std::snprintf(out, (size_t)n, "%.2fHz", f) : hz(f);
    }
    if (p >= P_TAP1 && p < P_TAP_END && (p - P_TAP1) % TAP_N == TAP_TIME && v <= 150) {
        float f = (float)v, t = f < 22.0f ? f / 22.0f * 0.000478f
                                   : f <= 94.0f ? 1.0f / (2093.0f * std::exp2(-(f - 22.0f) / 12.0f)) : 0.0306f * std::pow(1000.0f / 30.6f, (f - 94.0f) / 56.0f);
        return t < 0.01f ? std::snprintf(out, (size_t)n, "%.1fms", t * 1000.0f) : sec(t);
    }
    return 0;
}

std::string tipName(int p)
{
    if (p < 0 || p >= NPARAM)
        return {};
    std::string n = PARAMS[p].name, sec;
    auto strip = [&](const char *pre) { size_t l = std::strlen(pre); if (n.compare(0, l, pre) == 0) n = n.substr(l); };
    if (p < P_OSC_END || p == P_SYNC) { sec = "OSCILLATORS"; if (n.compare(0, 4, "Osc ") == 0 && n.size() > 6) n = n.substr(6); }
    else if (p == P_NOISE) { sec = "NOISE"; n = "LEVEL"; }
    else if (p == P_EXTIN) { sec = "EXTERNAL IN"; n = "LEVEL"; }
    else if (p >= P_LP_4POLE && p <= P_LP_SPLIT) { sec = "LOW PASS FILTER"; strip("LP "); }
    else if (p >= P_VCA_LEVEL && p <= P_PAN) { sec = "AMPLIFIER"; if (p != P_VCA_LEVEL) strip("VCA "); }
    else if (p == P_HP_FREQ || p == P_HP_PRE) { sec = "HP FILTER"; strip("HP "); }
    else if (p == P_FB_FREQ || p == P_FB_LEVEL || p == P_FB_GRUNGE) { sec = "TUNED FEEDBACK"; strip("Feedback "); }
    else if (p == P_DIST) { sec = "DISTORTION"; n = "AMOUNT"; }
    else if (p == P_DIST_PRE) { sec = "DISTORTION"; n = "PRE/POST"; }
    else if (p >= P_TAP1 && p <= P_DFB2) { sec = "DELAY"; strip("Delay "); if (p < P_TAP_END) n = n.substr(2); }
    else if (p == P_HACK) { sec = "OUTPUT HACK"; n = "AMOUNT"; }
    else if (p == P_VOICE_VOL) { sec = "VOICE VOL"; n = "LEVEL"; }
    else if (p >= P_E3_DEST && p <= P_E3_REL) { sec = "ENVELOPE 3"; strip("Env 3 "); }
    else if (p >= P_LFO1 && p < P_LFO_END) { sec = "LFOS"; n = n.substr(6); }
    else if (p >= P_MOD1 && p < P_MOD_END) { sec = "MODULATORS"; n = n.substr(6); }
    else if (p >= P_FIX1 && p < P_FIX_END) { sec = "MODULATORS"; n = (p - P_FIX1) % FIX_N == FIX_AMT ? "AMOUNT" : "DESTINATION"; }
    else if (p >= P_DEMON) { sec = "HOLYMOLY MODE"; if (p == P_DEMON) n = "ON"; else if (p >= P_DMOD1) n = n.substr(n.find(' ', 7) + 1); else n = n.substr(3); }
    else if (p >= P_BPM) { sec = "SEQUENCER"; if (p >= P_STEP1) n = "1-16"; else if (p >= P_SEQ1_DEST) n = "DESTINATION"; }
    else { sec = "MISC PARAMETERS"; n = "VALUE"; }
    return sec + " " + n;
}

void paramText(int p, int v, char *out, int n)
{
    if (p >= 0 && p < NPARAM && n > 24) {
        char u[24];
        if (unitText(p, v, u, sizeof u) > 0) {
            std::snprintf(out, (size_t)n, "%d  %s", v, u);
            return;
        }
    }
    if (p < 0 || p >= NPARAM) {
        std::snprintf(out, (size_t)n, "%d", v);
        return;
    }
    const ParamDef &d = PARAMS[p];
    switch (d.kind) {
    case K_SIGNED: std::snprintf(out, (size_t)n, v > 0 ? "+%d" : "%d", v); break;
    case K_CHOICE:
    case K_ONOFF: std::snprintf(out, (size_t)n, "%s", d.choice[v < d.lo ? d.lo : v > d.hi ? d.hi : v]); break;
    case K_NOTE: std::snprintf(out, (size_t)n, "%s%d", NOTE[v % 12], v / 12 - 2); break;
    case K_FBFREQ: std::snprintf(out, (size_t)n, "%s%d", NOTE[v % 12], v / 12); break;
    case K_ASHAPE:
        if (v == 0) std::snprintf(out, (size_t)n, "Sawtooth");
        else if (v == 1) std::snprintf(out, (size_t)n, "Triangle");
        else if (v == 2) std::snprintf(out, (size_t)n, "Saw-Tri");
        else std::snprintf(out, (size_t)n, "Pulse %d", v - 3);
        break;
    case K_DSHAPE: std::snprintf(out, (size_t)n, "Wave %d", v + 1); break;
    case K_GLIDE:
        if (v <= 100) std::snprintf(out, (size_t)n, "%d", v);
        else if (v < 200) std::snprintf(out, (size_t)n, "Finger %d", v - 98);
        else std::snprintf(out, (size_t)n, "Keybd Off");
        break;
    case K_LFOFREQ:
        if (v <= 150) std::snprintf(out, (size_t)n, "%d", v);
        else std::snprintf(out, (size_t)n, "%s", SYNC_NAME[v - 151]);
        break;
    case K_DLYTIME:
        if (v <= 150) std::snprintf(out, (size_t)n, "%d", v);
        else std::snprintf(out, (size_t)n, "%s", SYNC_NAME[v - 151]);
        break;
    case K_XPOSE:
        if (v == 0) std::snprintf(out, (size_t)n, "Key Off");
        else std::snprintf(out, (size_t)n, v - 37 > 0 ? "+%d" : "%d", v - 37);
        break;
    case K_STEP:
        if (v == STEP_RESET) std::snprintf(out, (size_t)n, "Reset");
        else if (v == STEP_REST) std::snprintf(out, (size_t)n, "Rest");
        else std::snprintf(out, (size_t)n, "%d", v);
        break;
    case K_OFFSEQ:
        if (v == 0) std::snprintf(out, (size_t)n, "Off");
        else std::snprintf(out, (size_t)n, "Seq %d", v);
        break;
    case K_KEYMODE: {
        static const char *const G[] = {"Poly", "Mono", "Unison 1", "Unison 2"};
        static const char *const K[] = {"LowNote", "LowRetrig", "HighNote", "HighRetrg", "LastNote", "LastRetrg"};
        if (v / NKEYPRIO == KG_POLY) std::snprintf(out, (size_t)n, "Poly");
        else std::snprintf(out, (size_t)n, "%s %s", G[v / NKEYPRIO], K[v % NKEYPRIO]);
        break;
    }
    default: std::snprintf(out, (size_t)n, "%d", v); break;
    }
}

void programInit(Program &p)
{
    std::memset(&p, 0, sizeof p);
    std::snprintf(p.name, NAME_LEN, "Init Patch");
    for (int i = 0; i < NPARAM; i++)
        p.p[i] = (int16_t)PARAMS[i].def;
}
} // namespace hm
