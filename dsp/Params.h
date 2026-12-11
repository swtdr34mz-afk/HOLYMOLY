/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (HOLYMOLY) */
/* HOLYMOLY's parameters, laid out as a Poly Evolver program (its manual: the program parameters, the modulation source
 * and destination tables). Every value is an integer in the original's own range (frequency C-2..C8 as 0..120, cutoff
 * 0..164, envelope times 0..110, ...), so the display shows what the hardware shows.
 *
 * The sequencer's 4 x 16 steps are parameters too (the panel's sixteen knobs edit the selected row), so a host can
 * automate them and a program keeps them. */
#pragma once
#include <string>
#include <cstdint>

namespace hm
{
/* ------------------------------------------------------------------ choices --- */
enum LfoShape { LS_TRI, LS_REVSAW, LS_SAW, LS_SQUARE, LS_RANDOM, NLFOSHAPE };
enum PanMode { PN_ST1, PN_ST2, PN_ST3, PN_MONO, PN_REV1, PN_REV2, PN_REV3, NPANMODE };
enum Trigger {
    TR_SEQ_KEY, TR_SEQ, TR_KEY, TR_KEY_RESET, TR_KEY_GATES, TR_KEY_GATES_RST, TR_EXT, TR_EXT_RESET, TR_EXT_GATES,
    TR_EXT_GATES_RST, TR_KEY_ONCE, TR_KEY_ONCE_R, TR_EXT_STEPS, TR_KEY_STEPS, NTRIGGER
};
/* the key modes: four groups (Poly, Mono, Unison 1, Unison 2) of six priorities each */
enum KeyGroup { KG_POLY, KG_MONO, KG_UNI1, KG_UNI2 };
enum KeyPrio { KP_LOW, KP_LOW_R, KP_HIGH, KP_HIGH_R, KP_LAST, KP_LAST_R, NKEYPRIO };
constexpr int NKEYMODE = 4 * NKEYPRIO;
enum InputMode { IM_STEREO, IM_MONO_L, IM_MONO_R, IM_LCON_RAUDIO, NINPUTMODE };
enum ClockDiv {
    CD_HALF, CD_QUARTER, CD_8TH, CD_8HALF, CD_8SWING, CD_8TRIP, CD_16TH, CD_16HALF, CD_16SWING, CD_16TRIP, CD_32ND,
    CD_32TRIP, CD_64TRIP, NCLOCKDIV
};

/* the modulation sources (the manual's table, its order) */
enum ModSrc {
    MS_OFF, MS_SEQ1, MS_SEQ2, MS_SEQ3, MS_SEQ4, MS_LFO1, MS_LFO2, MS_LFO3, MS_LFO4, MS_FILTENV, MS_VCAENV, MS_ENV3,
    MS_INPEAK, MS_INENV, MS_BEND, MS_MODWHEEL, MS_PRESSURE, MS_BREATH, MS_FOOT, MS_VELOCITY, MS_KEY, MS_EXPRESSION,
    MS_NOISE, MS_OSC3, MS_OSC4, NMODSRC
};
/* the destinations (the manual's table; Seq Clock is for the sequences, it does nothing elsewhere) */
enum ModDst {
    MD_OFF, MD_O1_FREQ, MD_O2_FREQ, MD_O3_FREQ, MD_O4_FREQ, MD_OALL_FREQ, MD_O1_LEV, MD_O2_LEV, MD_O3_LEV, MD_O4_LEV,
    MD_OALL_LEV, MD_NOISE, MD_EXTIN, MD_O1_PW, MD_O2_PW, MD_OALL_PW, MD_FM43, MD_FM34, MD_RM43, MD_RM34, MD_LP,
    MD_LPSPLIT, MD_RES, MD_HP, MD_VCA, MD_PAN, MD_FB_FREQ, MD_FB_AMT, MD_D1_TIME, MD_D2_TIME, MD_D3_TIME, MD_DALL_TIME,
    MD_D1_AMT, MD_D2_AMT, MD_D3_AMT, MD_DALL_AMT, MD_DFB1, MD_DFB2, MD_L1_FREQ, MD_L2_FREQ, MD_L3_FREQ, MD_L4_FREQ,
    MD_LALL_FREQ, MD_L1_AMT, MD_L2_AMT, MD_L3_AMT, MD_L4_AMT, MD_LALL_AMT, MD_E1_AMT, MD_E2_AMT, MD_E3_AMT,
    MD_EALL_AMT, MD_E1_ATT, MD_E2_ATT, MD_E3_ATT, MD_EALL_ATT, MD_E1_DEC, MD_E2_DEC, MD_E3_DEC, MD_EALL_DEC, MD_E1_REL,
    MD_E2_REL, MD_E3_REL, MD_EALL_REL, MD_LEFT_LP, MD_RIGHT_LP, MD_LEFT_RES, MD_RIGHT_RES, MD_DIST, MD_SEQCLOCK,
    NMODDST
};

/* ------------------------------------------------------------- the parameters --- */
constexpr int NOSC = 4, NLFO = 4, NMODSLOT = 4, NTAP = 3, NSEQ = 4, NSTEP = 16, NFIXED = 7;
/* a step: 0..100 a value, 101 Reset, 102 Rest (sequence 1 only) */
constexpr int STEP_RESET = 101, STEP_REST = 102;
/* the fixed modulations (MODULATORS, FIXED): mod wheel, pressure, breath, velocity, foot, the input's peak and envelope */
enum Fixed { FX_MODWHEEL, FX_PRESSURE, FX_BREATH, FX_VELOCITY, FX_FOOT, FX_INPEAK, FX_INENV };

enum Param {
    /* OSCILLATORS: four of OSC_N each (FM, RING and SHAPE SEQ only on 3 and 4) */
    P_OSC1, OSC_FREQ = 0, OSC_FINE, OSC_SHAPE, OSC_LEVEL, OSC_GLIDE, OSC_FM, OSC_RING, OSC_SHSEQ, OSC_N,
    P_OSC_END = P_OSC1 + NOSC * OSC_N,
    P_SYNC = P_OSC_END,
    P_NOISE, P_EXTIN,
    /* LOW PASS FILTER */
    P_LP_4POLE, P_LP_FREQ, P_LP_RES, P_LP_ENV, P_LP_VEL, P_LP_KEY, P_LP_ATT, P_LP_DEC, P_LP_SUS, P_LP_REL, P_LP_AUDIO,
    P_LP_SPLIT,
    /* AMPLIFIER */
    P_VCA_LEVEL, P_VCA_ENV, P_VCA_VEL, P_VCA_ATT, P_VCA_DEC, P_VCA_SUS, P_VCA_REL, P_PAN,
    /* HP FILTER, TUNED FEEDBACK, DISTORTION */
    P_HP_FREQ, P_HP_PRE, P_FB_FREQ, P_FB_LEVEL, P_FB_GRUNGE, P_DIST, P_DIST_PRE,
    /* DELAY: three taps of TAP_N, then the two feedbacks */
    P_TAP1, TAP_TIME = 0, TAP_AMT, TAP_N,
    P_TAP_END = P_TAP1 + NTAP * TAP_N,
    P_DFB1 = P_TAP_END, P_DFB2,
    /* OUTPUT HACK, VOICE VOL */
    P_HACK, P_VOICE_VOL,
    /* ENVELOPE 3 */
    P_E3_DEST, P_E3_AMT, P_E3_VEL, P_E3_DELAY, P_E3_ATT, P_E3_DEC, P_E3_SUS, P_E3_REL,
    /* LFOs: four of LFO_N each */
    P_LFO1, LFO_FREQ = 0, LFO_SHAPE, LFO_AMT, LFO_DEST, LFO_KEYSYNC, LFO_N,
    P_LFO_END = P_LFO1 + NLFO * LFO_N,
    /* MODULATORS: four slots of MOD_N, then the fixed ones (amount, destination each) */
    P_MOD1 = P_LFO_END, MOD_SRC = 0, MOD_AMT, MOD_DST, MOD_N,
    P_MOD_END = P_MOD1 + NMODSLOT * MOD_N,
    P_FIX1 = P_MOD_END, FIX_AMT = 0, FIX_DST, FIX_N,
    P_FIX_END = P_FIX1 + NFIXED * FIX_N,
    /* MISC PARAMETERS */
    P_TRIGGER = P_FIX_END, P_KEYMODE, P_XPOSE, P_PWRANGE, P_SLOP, P_INMODE, P_ENVSHAPE, P_INHACK,
    /* SEQUENCER: BPM, clock divide, the four destinations, the 4 x 16 steps */
    P_BPM, P_CLKDIV, P_SEQ1_DEST, P_SEQ_DEST_END = P_SEQ1_DEST + NSEQ,
    P_STEP1 = P_SEQ_DEST_END, P_STEP_END = P_STEP1 + NSEQ * NSTEP,
    /* EXTREM DEMON (HOLYMOLY's own, not the Evolver's: off, the Evolver as it is). Appended at the end, so saved
       projects and the .syx stay as they were */
    P_DEMON = P_STEP_END,
    P_DM_UNISON,      /* 1..8 copies of oscillators 1 and 2 in every voice */
    P_DM_DETUNE,      /* 0..100: how far apart the copies */
    P_DM_DRIFT,       /* 0..100: each copy wandering slowly */
    P_DM_SPREAD,      /* 0..100: the copies across left and right */
    P_DM_SHAPER,      /* 0..100: a wavefolder before the filter */
    P_DM_DTYPE,       /* the second distortion, after the filter: tube, fold, hard clip */
    P_DM_DRIVE,       /* 0..100 */
    P_DM_MIX,         /* 0..100 */
    P_DMOD1,          /* eight more mod slots (src, amount, dst) */
    P_DMOD_END = P_DMOD1 + 8 * MOD_N,
    NPARAM = P_DMOD_END
};
inline int oscP(int o, int f) { return P_OSC1 + o * OSC_N + f; }
inline int lfoP(int l, int f) { return P_LFO1 + l * LFO_N + f; }
inline int modP(int m, int f) { return P_MOD1 + m * MOD_N + f; }
inline int fixP(int m, int f) { return P_FIX1 + m * FIX_N + f; }
inline int tapP(int t, int f) { return P_TAP1 + t * TAP_N + f; }
inline int stepP(int s, int st) { return P_STEP1 + s * NSTEP + st; }
inline int dmodP(int m, int f) { return P_DMOD1 + m * MOD_N + f; }
constexpr int NDMOD = 8;

enum Kind : uint8_t {
    K_NUM,      /* a number as it is */
    K_SIGNED,   /* with its sign */
    K_CHOICE,   /* a name from the list */
    K_ONOFF,
    K_NOTE,     /* C-2..C8 (oscillator frequency) */
    K_ASHAPE,   /* the analog shape: Saw, Tri, Saw-Tri, Pulse 0..99 */
    K_DSHAPE,   /* the digital wave: 1..128 */
    K_GLIDE,    /* 0..100, Finger 2..100, Keybd Off */
    K_LFOFREQ,  /* 0..150, then the synced ones */
    K_DLYTIME,  /* 0..150, then the synced ones */
    K_FBFREQ,   /* C0..C4 */
    K_XPOSE,    /* Off, -36..+36 */
    K_STEP,     /* 0..100, Reset, Rest */
    K_OFFSEQ,   /* Off, Seq 1..4 */
    K_KEYMODE   /* Poly / Mono / Uni 1 / Uni 2 with their priority */
};

struct ParamDef {
    const char *id;           /* the host's id (stable: saved projects) */
    const char *name;         /* the host's and the display's name */
    int lo, hi, def;
    Kind kind;
    const char *const *choice;
};

extern const ParamDef PARAMS[NPARAM];
extern const char *const MODSRC_NAME[NMODSRC];
extern const char *const MODDST_NAME[NMODDST];
extern const char *const LFOSHAPE_NAME[NLFOSHAPE];
extern const char *const PAN_NAME[NPANMODE];
extern const char *const TRIGGER_NAME[NTRIGGER];
extern const char *const INMODE_NAME[NINPUTMODE];
extern const char *const CLOCKDIV_NAME[NCLOCKDIV];
extern const char *const SYNC_NAME[16];         /* the synced LFO / delay times past 150 */
extern const char *const FIXED_NAME[NFIXED];
constexpr int LFO_SYNC_N = 10, DLY_SYNC_N = 16;

/* the value as the display shows it */
/* a control's name as the manual has it ("LOW PASS FILTER FREQUENCY"): its section, then its label (the tooltips) */
std::string tipName(int p);
void paramText(int p, int v, char *out, int n);

/* a whole program: its name and its parameters */
constexpr int NAME_LEN = 20;
struct Program {
    char name[NAME_LEN];
    int16_t p[NPARAM];
};
void programInit(Program &p);                        /* the basic program */

} // namespace hm
