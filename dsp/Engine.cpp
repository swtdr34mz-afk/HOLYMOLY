/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (HOLYMOLY) */
#include "Engine.h"
#include "swtd_vcm.h"
#include "Finish.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace hm
{
namespace
{
constexpr int OS = 2;                                 /* the voices' oscillators, filters and feedback: at twice the rate */
constexpr int WAVE_N = 128, NWAVES = 128;             /* the digital oscillators' single cycles (as the VS's: 128 points) */

inline int clampi(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }
inline float ftanh(float x)
{
    x = clampf(x, -3.0f, 3.0f);
    float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}
inline float polyBlep(float t, float dt)
{
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}
inline float wrap01(float p) { return p - std::floor(p); }
inline float fastHz(float semi) { return 440.0f * std::exp2((semi - 69.0f) * (1.0f / 12.0f)); }

/* the envelope times: 0..110 from a millisecond to about thirty seconds (expf: exact at the short end) */
constexpr float ATT_AIM = 1.0894f;   /* (1 + e^-2.5 / (1 - e^-2.5): from 0 the attack reaches 1 at its time) */
inline float envSeconds(float v)
{
    v = clampf(v, 0.0f, 120.0f);
    float t = 0.0006f + 3.0f * std::pow(v / 99.0f, 2.8f);
    return v > 99.0f ? t * (1.0f + (v - 99.0f) * 0.12f) : t;
}

/* ---------------------------------------------------------------------- the digital waves --- */
/* HOLYMOLY's own 128 single cycles, drawn by the names the Evolver's waves are known by (1 Sine, 2 Sawtooth, 3 Square,
 * 4 WmBell ... - the Prophet VS's set, 32..126, in the same places), so programs and wave sequences land on the same
 * kind of sound. None of the VS's data is in here: each one is made from harmonics, formants or a shape. 128 points,
 * 12 bits, read without smoothing (as the hardware: the grit up high). 95 is blank, 96 HOLYMOLY's own, 97..128 the
 * first 32 again. */
struct Waves {
    float t[NWAVES][WAVE_N + 1];
    static void harm(float *d, std::initializer_list<std::pair<float, float>> hs, float phase = 0.0f)
    {
        for (int i = 0; i < WAVE_N; i++) {
            float ph = (float)i / (float)WAVE_N, v = 0.0f;
            int k = 0;
            for (auto &h : hs)
                v += h.second * std::sin(2.0f * PI * h.first * ph + phase * (float)(k++));
            d[i] += v;
        }
    }
    /* a spectrum: amp(n) for n = 1..N */
    template <class F> static void spec(float *d, int N, F amp, float phase = 0.0f)
    {
        for (int i = 0; i < WAVE_N; i++) {
            float ph = (float)i / (float)WAVE_N, v = 0.0f;
            for (int n = 1; n <= N; n++)
                v += amp(n) * std::sin(2.0f * PI * (float)n * ph + phase * (float)(n * n % 7));
            d[i] += v;
        }
    }
    /* vowel formants (Hz, with C3 as the note), their widths in harmonics */
    static void formants(float *d, std::initializer_list<std::pair<float, float>> fs, float tilt = 1.0f)
    {
        spec(d, 48, [&](int n) {
            float f = 261.6f * (float)n, a = 0.0f;
            for (auto &fm : fs)
                a += fm.second * std::exp(-0.5f * std::pow((f - fm.first) / (fm.first * 0.16f + 60.0f), 2.0f));
            return a + 0.18f / std::pow((float)n, tilt + 0.6f);
        });
    }
    static float saw(float p) { return 2.0f * (p - std::floor(p)) - 1.0f; }
    static float sq(float p) { return (p - std::floor(p)) < 0.5f ? 1.0f : -1.0f; }
    Waves()
    {
        std::memset(t, 0, sizeof t);
        for (int w = 0; w < 96; w++) {
            float *d = t[w];
            auto fn = [&](auto f) { for (int i = 0; i < WAVE_N; i++) d[i] = f((float)i / (float)WAVE_N); };
            const int no = w + 1;   /* (the Evolver's number) */
            switch (no) {
            case 1: harm(d, {{1, 1}}); break;                                                     /* Sine */
            case 2: spec(d, 63, [](int n) { return 1.0f / (float)n; }); break;                    /* Sawtooth */
            case 3: spec(d, 63, [](int n) { return n & 1 ? 1.0f / (float)n : 0.0f; }); break;    /* Square */
            case 4: harm(d, {{1, 1}, {3, 0.55f}, {4, 0.35f}, {6, 0.22f}, {9, 0.12f}}); break;    /* WmBell */
            case 5: harm(d, {{1, 1}, {2, 0.45f}, {5, 0.5f}, {8, 0.18f}}); break;                  /* RdBell */
            case 6: harm(d, {{1, 0.8f}, {2, 0.6f}, {5, 0.6f}, {7, 0.35f}, {11, 0.2f}}); break;    /* R2Bell */
            case 7: harm(d, {{1, 1}, {4, 0.6f}, {6, 0.4f}, {10, 0.25f}, {13, 0.15f}}); break;     /* W2Bell */
            case 8: formants(d, {{2100, 1.0f}, {3400, 0.6f}}); harm(d, {{1, 0.6f}, {5, 0.3f}}); break;  /* FmtBell */
            case 9: fn([](float p) { float s = 0; for (int n = 1; n < 30; n += 2) s += std::sin(2 * PI * n * p) / std::pow((float)n, 0.7f); return std::tanh(1.8f * s); }); break;  /* FzReed */
            case 10: formants(d, {{500, 1.0f}, {850, 0.7f}}); break;                              /* FmtAOh */
            case 11: formants(d, {{750, 1.0f}, {1200, 0.75f}, {2600, 0.2f}}); break;             /* FmtAhh */
            case 12: fn([](float p) { return (p < 0.5f ? 4 * p - 1 : 3 - 4 * p) + 0.3f * std::sin(4 * PI * p) + 0.15f * std::sin(6 * PI * p); }); break;  /* TriPlus */
            case 13: harm(d, {{1, 1}, {7, 0.5f}, {11, 0.4f}, {13, 0.35f}, {17, 0.2f}}); break;   /* DisBel */
            case 14: fn([](float p) { return p < 0.12f ? 1.0f : -0.136f; }); break;               /* Pulse 1 */
            case 15: fn([](float p) { return p < 0.05f ? 1.0f : -0.053f; }); break;               /* Pulse 2 */
            case 16: spec(d, 39, [](int n) { return n & 1 ? 1.0f / std::sqrt((float)n) * (n > 5 && n < 15 ? 1.6f : 1.0f) : 0.0f; }); break;  /* Square Reed */
            case 17: formants(d, {{320, 1.0f}, {800, 0.5f}}, 1.6f); break;                        /* Oohh */
            case 18: formants(d, {{280, 1.0f}, {2300, 0.6f}, {3000, 0.3f}}); break;               /* Eehh */
            case 19: harm(d, {{1, 0.5f}, {4, 1.0f}, {5, 0.9f}, {6, 0.8f}, {7, 0.4f}}); break;    /* FeedBack */
            case 20: spec(d, 24, [](int n) { return (n <= 4 ? 1.0f : 0.6f) / std::pow((float)n, 1.6f) * (n % 8 == 0 ? 0.1f : 1.0f); }); break;  /* Piano1 */
            case 21: harm(d, {{1, 1}, {2, 0.25f}, {7, 0.3f}, {14, 0.08f}}); break;                /* Electric Piano */
            case 22: spec(d, 16, [](int n) { return n >= 5 && n <= 10 ? 0.8f : 0.15f / (float)n; }); break;  /* M.Harm */
            case 23: spec(d, 24, [](int n) { return n >= 12 ? 0.5f : n == 1 ? 0.6f : 0.05f; }); break;      /* HiTop */
            case 24: spec(d, 31, [](int n) { return n & 1 ? 1.0f / std::pow((float)n, 1.5f) : 0.15f / (float)n; }); break;  /* WmReed */
            case 25: harm(d, {{3, 1.0f}, {5, 0.8f}}); break;                                      /* 3rd and 5th, no fundamental */
            case 26: spec(d, 21, [](int n) { return n & 1 ? 1.0f / ((float)n * (float)n) * (n == 1 ? 0.6f : 1.4f) : 0.0f; }); break;  /* Hollow */
            case 27: harm(d, {{1, 0.7f}, {2, 0.3f}, {7, 1.0f}, {14, 0.3f}}); break;               /* Heavy 7th */
            case 28: harm(d, {{1, 1}, {2, 0.7f}, {4, 0.5f}, {5, 0.35f}, {8, 0.3f}}); break;       /* BelOrg */
            case 29: harm(d, {{1, 1}, {14, 0.6f}, {28, 0.35f}}); break;                           /* BassBell */
            case 30: harm(d, {{1, 1}, {6, 0.35f}, {7, 0.25f}}); break;                            /* Tine1 */
            case 31: spec(d, 31, [](int n) { return n & 1 ? 1.0f / (float)n : 0.0f; }, 1.3f); break;  /* PhSQR */
            case 32: harm(d, {{1, 0.8f}, {3, 0.6f}, {8, 0.45f}, {11, 0.35f}}); break;             /* Orient */
            case 33: harm(d, {{1, 0.4f}, {4, 1.0f}, {8, 0.5f}}); break;                           /* HiPipe */
            case 34: spec(d, 24, [](int n) { return 0.6f + 0.4f * std::sin((float)n * 1.7f); }, 0.9f); break;  /* Mass */
            case 35: harm(d, {{1, 1}, {2, 0.6f}, {3, 0.5f}, {5, 0.35f}, {7, 0.3f}, {9, 0.25f}}); break;  /* ReedOrg */
            case 36: formants(d, {{700, 0.8f}, {1150, 0.5f}}); harm(d, {{1, 0.5f}, {2, 0.4f}, {4, 0.3f}}); break;  /* OrgAhh */
            case 37: harm(d, {{1, 1}, {2, 0.5f}, {3, 0.3f}}); break;                              /* MelOrg */
            case 38: formants(d, {{1000, 0.7f}, {2400, 0.4f}}); harm(d, {{1, 0.6f}, {2, 0.5f}, {3, 0.4f}, {4, 0.3f}}); break;  /* FmtOrg */
            case 39: harm(d, {{1, 1}, {3, 0.75f}, {5, 0.45f}, {7, 0.3f}, {9, 0.18f}, {11, 0.1f}}); break;  /* Clarinet */
            case 40: formants(d, {{850, 1.0f}, {1250, 0.6f}, {2900, 0.35f}}); break;              /* AhhFem */
            case 41: formants(d, {{650, 1.0f}, {1100, 0.65f}, {2500, 0.25f}}); break;             /* AhhHom */
            case 42: formants(d, {{450, 1.0f}, {850, 0.6f}, {2300, 0.2f}}, 0.6f); break;         /* AhhBass */
            case 43: formants(d, {{600, 1.0f}, {1050, 0.55f}, {2400, 0.3f}, {3200, 0.15f}}); break;  /* RegVox */
            case 44: formants(d, {{550, 1.0f}, {900, 0.7f}, {2500, 0.3f}}); harm(d, {{2, 0.2f}}, 0.4f); break;  /* VOCAL 1 */
            case 45: formants(d, {{400, 1.0f}, {1700, 0.5f}, {2600, 0.4f}}); harm(d, {{3, 0.2f}}, 1.1f); break;  /* VOCAL 2 */
            case 46: formants(d, {{1000, 0.9f}, {1500, 0.7f}, {3300, 0.4f}}, 1.4f); break;        /* HiAhh */
            case 47: spec(d, 24, [](int n) { return (n <= 3 ? 1.2f : 0.7f) / (float)n; }); break;    /* Bass */
            case 48: spec(d, 40, [](int n) { return std::fabs(std::sin((float)n * PI * 0.21f)) / (float)n; }); break;  /* Guitar */
            case 49: harm(d, {{1, 1}, {2, 0.4f}, {3, 0.25f}, {5, 0.15f}, {8, 0.08f}}); break;     /* Nice */
            case 50: harm(d, {{1, 1}, {2, 0.15f}, {3, 0.35f}, {5, 0.1f}}); break;                 /* WoodWind */
            case 51: spec(d, 24, [](int n) { return n >= 2 && n <= 5 ? 1.0f : 0.3f / (float)n; }); break;  /* Oboe */
            case 52: spec(d, 30, [](int n) { return std::fabs(std::sin((float)n * PI / 7.0f)) / ((float)n * (float)n) * 3.0f; }); break;  /* Harp */
            case 53: harm(d, {{1, 1}, {2, 0.12f}, {4, 0.06f}}); break;                            /* Pipe */
            case 54: fn([](float p) { return std::round(std::sin(2 * PI * p) * 3.0f) / 3.0f; }); break;  /* Hack1 */
            case 55: fn([](float p) { float s = saw(p) + 0.5f * sq(p * 3.0f); return std::round(s * 2.0f) / 2.0f; }); break;  /* Hack2 */
            case 56: fn([](float p) { int k = (int)(p * 16.0f); return ((k * 7) % 5 - 2) * 0.5f; }); break;  /* Hack3 */
            case 57: fn([](float p) { float s = std::sin(2 * PI * p); return s * s * s * s * s; }); break;  /* Pinch */
            case 58: harm(d, {{1, 1}, {3, 0.4f}, {6, 0.45f}, {9, 0.3f}, {12, 0.15f}}); break;     /* BellHrm */
            case 59: formants(d, {{700, 0.8f}, {1200, 0.5f}}); harm(d, {{1, 0.4f}, {7, 0.35f}, {11, 0.25f}}); break;  /* BellVox */
            case 60: spec(d, 32, [](int n) { return n >= 8 && n <= 16 ? 0.6f : (n == 1 ? 0.7f : 0.04f); }); break;  /* Hi Harm */
            case 61: spec(d, 39, [](int n) { return n & 1 ? (n > 7 ? 0.5f : 0.25f) / std::sqrt((float)n) : 0.0f; }); break;  /* Hi Reed */
            case 62: harm(d, {{1, 1}, {3, 0.5f}, {5, 0.4f}, {6, 0.35f}, {9, 0.3f}, {13, 0.2f}}); break;  /* BellReed */
            case 63: harm(d, {{1, 1}, {2, 0.08f}, {3, 0.05f}}); break;                            /* WmWhstl */
            case 64: harm(d, {{1, 1}, {4, 0.45f}, {10, 0.2f}}); break;                            /* Wood */
            case 65: harm(d, {{1, 1}, {2, 0.03f}}); break;                                        /* Pure */
            case 66: harm(d, {{1, 1}, {2, 0.15f}, {3, 0.08f}}); break;                            /* Med Pure */
            case 67: spec(d, 40, [](int n) { return n >= 10 ? 0.35f : (n == 1 ? 0.8f : 0.05f); }); break;  /* HiHarm */
            case 68: harm(d, {{1, 1}, {2, 0.5f}, {3, 0.45f}, {5, 0.4f}, {8, 0.35f}, {12, 0.25f}, {17, 0.15f}}); break;  /* FullBell */
            case 69: harm(d, {{1, 1}, {5, 0.5f}, {9, 0.3f}}); break;                              /* Bell */
            case 70: fn([](float p) { float s = std::sin(2 * PI * p); return std::copysign(std::pow(std::fabs(s), 3.0f), s); }); break;  /* Pinch */
            case 71: spec(d, 20, [](int n) { return n >= 6 && n <= 9 ? 1.0f : 0.1f; }, 0.7f); break;  /* Clustr */
            case 72: fn([](float p) { float s = std::sin(2 * PI * p) + 0.4f * std::sin(4 * PI * p); return std::copysign(std::pow(std::fabs(s) / 1.3f, 3.0f), s); }); break;  /* M.Pinch */
            case 73: formants(d, {{600, 1.0f}, {1000, 0.5f}}); fn([&](float p) { int i = (int)(p * WAVE_N); return d[i] * (0.4f + 0.6f * std::pow(std::fabs(std::sin(PI * p)), 4.0f)); }); break;  /* VoxPnch */
            case 74: harm(d, {{1, 1}, {2, 0.6f}, {4, 0.4f}}); fn([&](float p) { int i = (int)(p * WAVE_N); return std::copysign(std::pow(std::fabs(d[i]) / 2.0f, 2.0f), d[i]); }); break;  /* OrgPnch */
            case 75: formants(d, {{750, 1.0f}, {1200, 0.7f}}); fn([&](float p) { int i = (int)(p * WAVE_N); return std::copysign(std::pow(std::fabs(d[i]), 1.8f), d[i]); }); break;  /* AhhPnch */
            case 76: harm(d, {{1, 1}, {2, 0.55f}, {3, 0.4f}, {4, 0.25f}, {6, 0.15f}, {8, 0.1f}}); break;  /* PnoOrg */
            case 77: spec(d, 32, [](int n) { return 1.0f / (float)n * (n >= 3 && n <= 7 ? 1.8f : 1.0f); }); break;  /* BrReed */
            case 78: spec(d, 32, [](int n) { return n == 1 ? 0.0f : 1.0f / (float)n; }); break;  /* NoFund */
            case 79: spec(d, 31, [](int n) { return n & 1 ? 1.0f / (float)n : 0.35f / (float)n; }); break;  /* ReedHrm */
            case 80: spec(d, 32, [](int n) { return n == 1 ? 0.15f : 1.0f / std::pow((float)n, 0.9f); }); break;  /* LiteFund */
            case 81: harm(d, {{1, 1}, {2, 0.6f}, {3, 0.2f}, {4, 0.15f}}); break;                 /* MelOrg */
            case 82: harm(d, {{1, 0.6f}, {5, 0.5f}, {8, 0.6f}, {11, 0.45f}, {15, 0.3f}}); break;  /* Bell Partials 1 */
            case 83: harm(d, {{1, 1}, {3, 0.3f}, {7, 0.45f}, {10, 0.25f}}); break;                /* Bell */
            case 84: harm(d, {{1, 0.5f}, {6, 0.6f}, {9, 0.5f}, {13, 0.4f}, {19, 0.25f}}); break;  /* Bell Partials 2 */
            case 85: spec(d, 32, [](int n) { return 1.0f / (float)n * (n == 3 || n == 5 ? 3.0f : 1.0f); }); break;  /* Saw, 3rd and 5th */
            case 86: harm(d, {{1, 1}, {3, 0.8f}}); break;                                         /* Sine 5ths (an octave and a fifth) */
            case 87: harm(d, {{1, 1}, {4, 0.8f}}); break;                                         /* Sine 2 octaves */
            case 88: harm(d, {{1, 1}, {16, 0.6f}}); break;                                        /* Sine 4 octaves */
            case 89: fn([](float p) { return saw(p) + 0.7f * saw(p * 3.0f); }); break;            /* Saw 5ths */
            case 90: fn([](float p) { return saw(p) + 0.7f * saw(p * 4.0f); }); break;            /* Saw 2 octaves */
            case 91: fn([](float p) { return sq(p * 2.0f) + 0.8f * sq(p * 3.0f); }); break;       /* Square 5ths */
            case 92: fn([](float p) { return sq(p) + 0.7f * sq(p * 3.0f); }); break;              /* Square octave + 5th */
            case 93: fn([](float p) { return sq(p) + 0.7f * sq(p * 4.0f); }); break;              /* Square 2 octaves */
            case 94: spec(d, 12, [](int n) { return 1.0f / ((float)n * (float)n) * (n <= 2 ? 1.3f : 1.0f); }); break;  /* WarmLo */
            case 95: break;                                                                       /* blank */
            default:                                                                              /* 96: HOLYMOLY's own - a folded FM cycle */
                fn([](float p) { float s = std::sin(2 * PI * p + 2.2f * std::sin(6 * PI * p)); s *= 2.0f; return s > 1 ? 2 - s : s < -1 ? -2 - s : s; });
                break;
            }
            /* no DC, its peak to full scale, 12 bits */
            float m = 0.0f, dc = 0.0f;
            for (int i = 0; i < WAVE_N; i++) dc += d[i];
            dc /= (float)WAVE_N;
            for (int i = 0; i < WAVE_N; i++) { d[i] -= dc; m = maxf(m, std::fabs(d[i])); }
            for (int i = 0; i < WAVE_N; i++) d[i] = m > 0.0f ? std::round(d[i] / m * 2047.0f) / 2047.0f : 0.0f;
            d[WAVE_N] = d[0];
        }
        for (int w = 96; w < NWAVES; w++)                /* (97..128: the first 32 again, until a player's own come) */
            std::memcpy(t[w], t[w - 96], sizeof t[w]);
    }
};
const Waves &waves()
{
    static const Waves w;
    return w;
}

/* the clock divide: steps a quarter, and the swing (the first of a pair this long, of two steps) */
const float DIV_STEPS[NCLOCKDIV] = {0.5f, 1.0f, 2.0f, 2.0f, 2.0f, 3.0f, 4.0f, 4.0f, 4.0f, 6.0f, 8.0f, 12.0f, 24.0f};
const float DIV_SWING[NCLOCKDIV] = {0.5f, 0.5f, 0.5f, 0.5833f, 0.6667f, 0.5f, 0.5f, 0.5833f, 0.6667f, 0.5f, 0.5f, 0.5f, 0.5f};
/* the synced LFO and delay times, in steps */
const float SYNC_STEPS[16] = {32, 16, 8, 4, 2, 1, 0.5f, 0.25f, 0.125f, 0.0625f, 6, 3, 1.5f, 2.0f / 3.0f, 1.0f / 3.0f, 1.0f / 6.0f};

inline bool autoTrigger(int t) { return t == TR_KEY_GATES || t == TR_KEY_GATES_RST || t == TR_EXT_GATES || t == TR_EXT_GATES_RST || t == TR_KEY_ONCE || t == TR_KEY_ONCE_R || t == TR_EXT_STEPS || t == TR_KEY_STEPS; }
inline bool extTrigger(int t) { return t == TR_EXT || t == TR_EXT_RESET || t == TR_EXT_GATES || t == TR_EXT_GATES_RST || t == TR_EXT_STEPS; }
} // namespace

/* =============================================================================== a voice === */
struct Env {
    float v = 0.0f, t = 0.0f;
    int st = 0;                                       /* 0 idle, 1 delay, 2 attack, 3 decay/sustain, 4 release */
};
struct Ladder {
    /* four saturating one-pole stages and the resonance round them (the OTA cascade of the Curtis chips); taken at
       the second stage: the 2-pole filter. No bass made up when the resonance rises: the Curtis loses it */
    float s[4] = {}, y = 0.0f;
    inline float run(float x, float g, float k, bool four, float)
    {
        float fb = four ? s[3] : s[1];
        float u = ftanh(x * 0.8f - k * fb);
        const int n = four ? 4 : 2;
        for (int i = 0; i < n; i++) {
            float in = i == 0 ? u : ftanh(s[i - 1]);
            float v = g * (in - ftanh(s[i]));
            float o = v + s[i];
            s[i] = o + v;
            s[i] = flushDn(s[i]);
        }
        y = (four ? s[3] : s[1]) * 1.25f;
        return y;
    }
    void clear() { std::memset(s, 0, sizeof s); y = 0.0f; }
};
struct Svf2 {                                         /* a 2-pole state-variable high pass (two of them: four poles) */
    float ic1 = 0, ic2 = 0;
    inline float hp(float x, float g, float k)
    {
        float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return x - k * v1 - v2;
    }
};

struct Voice {
    int note = -1, key = -1, ch = 0;
    bool gate = false, sus = false, on = false, seqVoice = false;
    float vel = 0.8f, keyNote = 60.0f;
    uint32_t age = 0;
    float mbend = 0, mpress = 0, mslide = 0;
    float pitch[NOSC] = {60, 60, 60, 60}, target[NOSC] = {60, 60, 60, 60};
    bool legato = false;
    float ph[NOSC] = {}, out3 = 0, out4 = 0, lastO1 = 0, lastO2 = 0;
    /* HOLYMOLY mode: the copies of oscillators 1 and 2 (their phases, their slow drift in cents and where it heads) */
    float uph[2][8] = {}, udr[2][8] = {}, udrT[2][8] = {}, udrV[2][8] = {};
    uint32_t urng = 0x9e3779b9u;
    Env e[3];
    float lfoPh[NLFO] = {}, lfoOut[NLFO] = {}, lfoRnd[NLFO] = {};
    Ladder lp[2];
    Svf2 hp[2][2];
    float cutSm[2] = {-1000.0f, -1000.0f};
    std::vector<float> fbBuf[2];
    int fbW = 0;
    float fbOut[2] = {};
    HalfBand down[2], up[2];   /* (the A/D and the D/A: the DSP at the host rate, the analog part at twice it) */
    std::vector<float> dly;
    int dW = 0;
    float dTime[NTAP] = {-1, -1, -1}, dfb2 = 0.0f, dOut = 0.0f;
    float gateEnv = 0.0f, gateG = 1.0f;
    float slop[NOSC] = {}, slopT[NOSC] = {}, slopV[NOSC] = {};
    float uni = 0.0f;                                 /* its unison detune (semitones) */
    float dst[NMODDST] = {};
    float level = 0.0f, silent = 0.0f;
    uint32_t rnd = 1;
};

struct Engine::Impl {
    Voice v[MAXV];
    float waves[NWAVES][WAVE_N + 1];
    swtd_vcm_card_t vcm[MAXV];                        /* (VCM: each voice its card) */
    float vcmAmt = -1.0f;
    Finish finish;                                    /* (FINISH: the console at the end) */
    bool finishOn = true;
    /* the knobs eased (about 15 ms): a controller, the phone or a host's automation moves them in steps, and a filter,
       a level or a distortion jumping at once crackles. A program change sets them at once */
    float kn[NPARAM] = {};
    bool knSnap = true;
    float quiet = 0.0f;                               /* (asleep: how long nothing has been on) */
    bool asleep = false;
    /* how often each key is down (a DAW may start a note again before it ends the old one) */
    unsigned char keyCount[128] = {};
    uint32_t keyAgain[128] = {}, keyClock = 0;                  /* (its own copy: an owner's waves can take their places) */
    float srOS = 88200.0f;
    uint32_t ageN = 0, noise = 0x2545F491u;
    /* the controllers */
    float bendV = 0, mw = 0, press = 0, breath = 0, foot = 0, expr = 0;
    bool sustain = false;
    float chBend[17] = {}, chPress[17] = {}, chSlide[17] = {};
    /* the keys held (for mono and unison: their order) */
    std::vector<int> held;
    float heldVel[128] = {};
    /* the sequencer */
    double stepPos = 0.0;                             /* steps since it started (its own clock) */
    int stepCount = -1;                               /* the step last taken */
    int pos[NSEQ] = {};                               /* each sequence's step */
    float seqVal[NSEQ] = {};
    bool seqGate = false, seqTrig = false, onceRunning = false;
    double gateOffAt = 0.0;
    float stepSeconds = 0.125f;
    float clockMod = 0.0f;                     /* (LFOs and mod slots on Seq Clock, from the newest voice: used next block) */
    uint32_t clockModAge = 0;
    double tapLast = -1.0;
    std::vector<double> taps;
    float tapBpm = 0.0f;
    int tapFrom = -1;
    bool hostPlaying = false, hostSync = false, hostWasPlaying = false;
    double hostPpq = 0.0, hostBpm = 120.0;
    /* the input */
    float inPeak = 0.0f, inEnv = 0.0f;
    bool extGate = false;
    /* the output's guard */
    float dcX[2] = {}, dcY[2] = {}, lim = 1.0f, hfLp[2] = {}, hfEnv = 0.0f;
    float meter = 0.0f;
    bool clip = false;
    int clipHold = 0;
};

Engine::Engine()
{
    { Program p; programInit(p); prog = p; };
    d = new Impl();
    setVcm(0.0f);
    std::memcpy(d->waves, waves().t, sizeof d->waves);
}
Engine::~Engine() { delete d; }

void Engine::prepare(double s)
{
    sr = (float)s;
    d->finish.prepare(s);
    d->srOS = sr * (float)OS;
    const int fbN = (int)(sr / 25.0f) + 8, dlN = (int)(sr * 1.02f) + 8;
    for (int i = 0; i < MAXV; i++) {
        Voice &v = d->v[i];
        v.fbBuf[0].assign((size_t)fbN, 0.0f);
        v.fbBuf[1].assign((size_t)fbN, 0.0f);
        v.dly.assign((size_t)dlN, 0.0f);
        v.rnd = 0x9E3779B9u * (uint32_t)(i + 1);
    }
    panic();
}

void Engine::setProgram(const Program &p)
{
    prog = p;
    d->knSnap = true;
    for (int i = 0; i < MAXV; i++)
        for (int k = 0; k < 2; k++)
            d->v[i].cutSm[k] = -1000.0f;
}
void Engine::setParam(int p, float v)
{
    if (p >= 0 && p < NPARAM)
        prog.set(p, v);
}
void Engine::setVoices(int n)
{
    n = n <= 4 ? 4 : n <= 8 ? 8 : 16;
    if (n < nVoices)
        for (int i = n; i < MAXV; i++)
            d->v[i].on = d->v[i].gate = false;
    nVoices = n;
}

void Engine::setFinish(bool on)
{
    if (on && !d->finishOn)
        d->finish.clear();
    d->finishOn = on;
}

void Engine::setVcm(float amount)
{
    amount = clampf(amount, 0.0f, 1.0f);
    if (amount == d->vcmAmt)
        return;
    d->vcmAmt = amount;
    swtd_vcm_make(d->vcm, MAXV, 1, swtd_vcm_seed("holymoly"), amount);
}

void Engine::setWave(int n, const float *data)
{
    if (n < 0 || n >= NWAVES)
        return;
    if (data == nullptr) {
        std::memcpy(d->waves[n], waves().t[n], sizeof d->waves[n]);
        return;
    }
    for (int i = 0; i < WAVE_N; i++)
        d->waves[n][i] = clampf(data[i], -1.0f, 1.0f);
    d->waves[n][WAVE_N] = d->waves[n][0];
}

float Engine::voiceLevel(int v) const { return v >= 0 && v < MAXV ? d->v[v].level : 0.0f; }

/* ------------------------------------------------------------------------------ the keys --- */
namespace
{
void startEnv(Env &e, bool hasDelay)
{
    e.st = hasDelay ? 1 : 2;
    e.t = 0.0f;
}
void releaseEnv(Env &e)
{
    if (e.st != 0)
        e.st = 4;
}
} // namespace

static void trigger(Voice &v, bool env3Delay, bool keySync[NLFO])
{
    for (int k = 0; k < 3; k++)
        startEnv(v.e[k], k == 2 && env3Delay);
    for (int l = 0; l < NLFO; l++)
        if (keySync[l])
            v.lfoPh[l] = 0.0f;
    v.gate = true;
    v.on = true;
}

void Engine::noteOn(int note, float vel)
{
    const float *P = prog.p;
    const int km = P[P_KEYMODE], group = km / NKEYPRIO;
    note &= 127;
    if (d->keyCount[note] > 0)
        d->keyAgain[note] = d->keyClock;
    if (d->keyCount[note] < 255)
        d->keyCount[note]++;
    d->heldVel[note] = vel;
    d->held.erase(std::remove(d->held.begin(), d->held.end(), note), d->held.end());
    d->held.push_back(note);
    bool ks[NLFO];
    for (int l = 0; l < NLFO; l++)
        ks[l] = P[lfoP(l, LFO_KEYSYNC)] != 0;
    const int trig = P[P_TRIGGER];
    /* the sequencer's own answers to a key */
    if (trig == TR_KEY_RESET || trig == TR_KEY_GATES_RST || trig == TR_KEY_ONCE_R)
        seqReset();
    if (trig == TR_KEY_ONCE || trig == TR_KEY_ONCE_R)
        if (!d->onceRunning || trig == TR_KEY_ONCE_R) {
            seqReset();
            d->onceRunning = true;
        }
    if (trig == TR_KEY_STEPS)
        d->seqTrig = true;                            /* (a step taken at the next chunk) */
    const bool envFromKey = trig != TR_SEQ && trig != TR_EXT && trig != TR_EXT_RESET && !(autoTrigger(trig) && trig != TR_KEY_STEPS);
    const bool reserve = running && (trig == TR_SEQ_KEY || trig == TR_SEQ) && group == KG_POLY;

    auto setPitch = [&](Voice &v, int n, bool glide) {
        v.keyNote = (float)n;
        v.note = n;
        v.vel = vel;
        v.ch = noteCh;
        v.mbend = noteCh >= 2 && mpe ? d->chBend[noteCh] : 0.0f;
        v.mpress = 0.0f;
        v.mslide = slideMode == SLIDE_AROUND ? 0.5f : 0.0f;   /* (raw CC 74: where it rests - the knob itself) */
        v.legato = glide;
    };
    if (group == KG_POLY) {
        int best = -1;
        uint32_t oldest = 0xffffffffu;
        const int first = reserve ? 1 : 0;
        for (int i = first; i < nVoices; i++)          /* a free voice, the one silent longest */
            if (!d->v[i].gate && !d->v[i].sus && (best < 0 || d->v[i].age < oldest)) {
                best = i;
                oldest = d->v[i].age;
            }
        if (best < 0)
            for (int i = first; i < nVoices; i++)      /* else the oldest held */
                if (best < 0 || d->v[i].age < oldest) {
                    best = i;
                    oldest = d->v[i].age;
                }
        if (best < 0)
            return;
        Voice &v = d->v[best];
        v.age = ++d->ageN;
        v.key = note;
        v.uni = 0.0f;
        setPitch(v, note, false);
        if (envFromKey || !running)
            trigger(v, P[P_E3_DELAY] > 0, ks);
        else {
            v.gate = true;
            v.on = true;
        }
        return;
    }
    /* mono and unison: one note (by its priority) on one voice or on all of them */
    const int prio = km % NKEYPRIO;
    int n = note;
    if (prio == KP_LOW || prio == KP_LOW_R)
        n = *std::min_element(d->held.begin(), d->held.end());
    else if (prio == KP_HIGH || prio == KP_HIGH_R)
        n = *std::max_element(d->held.begin(), d->held.end());
    const bool retrig = (prio & 1) || d->held.size() == 1;
    const int nv = group == KG_MONO ? 1 : std::min(nVoices, 8);
    for (int i = 0; i < nv; i++) {
        Voice &v = d->v[i];
        bool wasGate = v.gate;
        v.key = n;
        v.uni = group == KG_MONO ? 0.0f : (nv > 1 ? ((float)i / (float)(nv - 1) - 0.5f) * (group == KG_UNI1 ? 0.12f : 0.40f) : 0.0f);
        setPitch(v, n, wasGate && d->held.size() > 1);
        v.age = ++d->ageN;
        if (retrig || !wasGate) {
            if (envFromKey || !running)
                trigger(v, P[P_E3_DELAY] > 0, ks);
            else
                v.gate = v.on = true;
        }
    }
}

void Engine::noteOff(int note)
{
    const float *P = prog.p;
    const int km = P[P_KEYMODE], group = km / NKEYPRIO;
    note &= 127;
    /* the same note again before its end (a DAW's next chord sharing a note: its note-on before the old note-off):
       the old note-off does not cut the new note */
    if (d->keyCount[note] > 1 && d->keyClock - d->keyAgain[note] < 1024) {
        d->keyCount[note]--;
        return;
    }
    d->keyCount[note] = 0;
    d->held.erase(std::remove(d->held.begin(), d->held.end(), note), d->held.end());
    /* every voice this key plays lets go - whatever the key mode is now (a program changed while the key was down) */
    for (int i = 0; i < MAXV; i++) {
        Voice &v = d->v[i];
        if (v.gate && v.key == note && !v.seqVoice && (group == KG_POLY || i >= (group == KG_MONO ? 1 : std::min(nVoices, 8)))) {
            if (d->sustain)
                v.sus = true;
            else
                for (auto &e : v.e)
                    releaseEnv(e);
            v.gate = false;
        }
    }
    if (group == KG_POLY) {
        for (int i = 0; i < nVoices; i++) {
            Voice &v = d->v[i];
            if (v.gate && v.key == note && !v.seqVoice) {
                if (d->sustain)
                    v.sus = true;
                else
                    for (auto &e : v.e)
                        releaseEnv(e);
                v.gate = false;
            }
        }
        return;
    }
    const int nv = group == KG_MONO ? 1 : std::min(nVoices, 8);
    if (!d->held.empty()) {                           /* another key still down: back to it */
        int prio = km % NKEYPRIO, n = d->held.back();
        if (prio == KP_LOW || prio == KP_LOW_R)
            n = *std::min_element(d->held.begin(), d->held.end());
        else if (prio == KP_HIGH || prio == KP_HIGH_R)
            n = *std::max_element(d->held.begin(), d->held.end());
        for (int i = 0; i < nv; i++) {
            d->v[i].key = n;
            d->v[i].keyNote = (float)n;
            d->v[i].note = n;
            d->v[i].legato = true;
        }
        return;
    }
    for (int i = 0; i < nv; i++) {
        Voice &v = d->v[i];
        if (d->sustain)
            v.sus = true;
        else
            for (auto &e : v.e)
                releaseEnv(e);
        v.gate = false;
    }
}

void Engine::sustain(bool on)
{
    d->sustain = on;
    if (!on)
        for (int i = 0; i < MAXV; i++)
            if (d->v[i].sus) {
                d->v[i].sus = false;
                if (!d->v[i].gate)
                    for (auto &e : d->v[i].e)
                        releaseEnv(e);
            }
}
void Engine::bend(float v) { d->bendV = clampf(v, -1.0f, 1.0f); }
void Engine::modWheel(float v) { d->mw = clampf(v, 0.0f, 1.0f); }
void Engine::pressure(float v) { d->press = clampf(v, 0.0f, 1.0f); }
void Engine::breath(float v) { d->breath = clampf(v, 0.0f, 1.0f); }
void Engine::foot(float v) { d->foot = clampf(v, 0.0f, 1.0f); }
void Engine::expression(float v) { d->expr = clampf(v, 0.0f, 1.0f); }
void Engine::mpeBend(int ch, float v)
{
    if (!mpe || ch < 2) {
        bend(v);
        return;
    }
    d->chBend[ch & 15] = v;
    for (int i = 0; i < MAXV; i++)
        if (d->v[i].ch == ch && d->v[i].gate)
            d->v[i].mbend = v;
}
void Engine::mpePressure(int ch, float v)
{
    if (!mpe || ch < 2) {
        pressure(v);
        return;
    }
    for (int i = 0; i < MAXV; i++)
        if (d->v[i].ch == ch && d->v[i].gate)
            d->v[i].mpress = v;
}
void Engine::mpeSlide(int ch, float v)
{
    for (int i = 0; i < MAXV; i++)
        if (d->v[i].ch == ch && d->v[i].gate)
            d->v[i].mslide = v;                      /* (raw: setSlide says what it does to the cutoff) */
}
void Engine::allOff()
{
    d->held.clear();
    std::memset(d->keyCount, 0, sizeof d->keyCount);
    for (int i = 0; i < MAXV; i++) {
        Voice &v = d->v[i];
        v.gate = v.sus = false;
        for (auto &e : v.e)
            releaseEnv(e);
    }
}
void Engine::panic()
{
    d->held.clear();
    std::memset(d->keyCount, 0, sizeof d->keyCount);
    for (int i = 0; i < MAXV; i++) {
        Voice &v = d->v[i];
        v.gate = v.sus = v.on = v.seqVoice = false;
        for (auto &e : v.e)
            e = Env();
        v.lp[0].clear();
        v.lp[1].clear();
        for (auto &b : v.fbBuf)
            std::fill(b.begin(), b.end(), 0.0f);
        std::fill(v.dly.begin(), v.dly.end(), 0.0f);
        v.fbOut[0] = v.fbOut[1] = v.dfb2 = v.dOut = 0.0f;
        v.down[0] = HalfBand();
        v.down[1] = HalfBand();
        std::memset(v.hp, 0, sizeof v.hp);
        v.level = 0.0f;
    }
    d->dcX[0] = d->dcX[1] = d->dcY[0] = d->dcY[1] = 0.0f;
    d->lim = 1.0f;
}

void Engine::host(bool playing, double ppq, double bpm, bool sync)
{
    d->hostPlaying = playing;
    d->hostPpq = ppq;
    d->hostBpm = bpm > 1.0 ? bpm : 120.0;
    d->hostSync = sync;
}

/* ------------------------------------------------------------------------ the sequencer --- */
void Engine::seqRun(bool on)
{
    if (on && !running)
        seqReset();
    running = on;
    if (!on) {
        for (int k = 0; k < NSEQ; k++)
            stepNow[k] = -1;
        d->onceRunning = false;
        for (int i = 0; i < MAXV; i++)
            if (d->v[i].seqVoice) {
                d->v[i].seqVoice = false;
                d->v[i].gate = false;
                for (auto &e : d->v[i].e)
                    releaseEnv(e);
            }
    }
}
void Engine::seqReset()
{
    d->stepPos = 0.0;
    d->stepCount = -1;
    for (int s = 0; s < NSEQ; s++)
        d->pos[s] = 0;
}
void Engine::tapTempo(double now)
{
    if (d->tapLast > 0.0 && now - d->tapLast < 2.5) {
        d->taps.push_back(now - d->tapLast);
        if (d->taps.size() > 4)
            d->taps.erase(d->taps.begin());
        double s = 0.0;
        for (double t : d->taps)
            s += t;
        d->tapBpm = (float)clampf((float)(60.0 / (s / (double)d->taps.size())), 30.0f, 250.0f);
        d->tapFrom = prog.p[P_BPM];
        if (d->taps.size() >= 4 && !running)
            seqRun(true);
    } else
        d->taps.clear();
    d->tapLast = now;
}

/* one step: each sequence moves on (a Reset sends it back to its first step); sequence 1's Rest: no trigger */
static void takeStep(Engine::Impl &d, const float *P)
{
    for (int s = 0; s < NSEQ; s++) {
        int p = d.stepCount < 0 ? 0 : d.pos[s] + 1;
        if (p >= NSTEP || P[stepP(s, p)] == STEP_RESET)
            p = 0;
        if (P[stepP(s, p)] == STEP_RESET)             /* (a sequence that is only a reset: stays at 0) */
            p = 0;
        d.pos[s] = p;
        int val = P[stepP(s, p)];
        if (val <= 100)
            d.seqVal[s] = (float)val;
    }
    d.stepCount++;
    d.seqGate = P[stepP(0, d.pos[0])] != STEP_REST;
}

/* =============================================================================== render === */
void Engine::render(const float *inL, const float *inR, float *L, float *R, int n)
{
    Impl &D = *d;
    const float *P = prog.p;
    const float srOS = D.srOS;
    std::memset(L, 0, sizeof(float) * (size_t)n);
    std::memset(R, 0, sizeof(float) * (size_t)n);

    /* the clock: the host's when it plays and HOST SYNC is on, else the program's BPM (or the tapped one) */
    if (D.tapBpm > 0.0f && P[P_BPM] != D.tapFrom)
        D.tapBpm = 0.0f;
    const int div = clampi(P[P_CLKDIV], 0, NCLOCKDIV - 1);
    float bpm = D.tapBpm > 0.0f ? D.tapBpm : (float)P[P_BPM];
    const bool followHost = D.hostSync && D.hostPlaying;
    if (followHost)
        bpm = (float)D.hostBpm;
    float clockMul = 1.0f;
    for (int s = 0; s < NSEQ; s++)
        if (P[P_SEQ1_DEST + s] == MD_SEQCLOCK)
            clockMul = clampf(D.seqVal[s] > 0.0f ? D.seqVal[s] / 40.0f : 0.25f, 0.125f, 8.0f);
    /* LFOs, the mod slots, the envelope 3 or a controller on Seq Clock (as on the original): +100 twice as fast,
       -100 half as fast; taken from the newest voice that sounds */
    if (D.clockMod != 0.0f)
        clockMul = clampf(clockMul * std::exp2(-clampf(D.clockMod, -300.0f, 300.0f) / 100.0f), 0.125f, 8.0f);
    D.clockMod = 0.0f;
    D.clockModAge = 0;
    const float stepsPerSec = clampf(bpm / clockMul, 30.0f, 250.0f) / 60.0f * DIV_STEPS[div];
    D.stepSeconds = 1.0f / stepsPerSec;
    bpmCur = bpm;
    const int trig = P[P_TRIGGER];
    const int group = P[P_KEYMODE] / NKEYPRIO;
    const bool autoT = autoTrigger(trig);
    /* an auto trigger mode runs the sequencer while a key (or the input) holds it */
    bool gatedRun = false;
    if (autoT) {
        if (trig == TR_KEY_ONCE || trig == TR_KEY_ONCE_R)
            gatedRun = D.onceRunning;
        else if (trig == TR_KEY_STEPS || trig == TR_EXT_STEPS)
            gatedRun = false;
        else
            gatedRun = extTrigger(trig) ? D.extGate : !D.held.empty();
    }
    /* HOST SYNC with the host stopped: a running sequencer waits (armed) and starts with the host's play */
    const bool hostHold = D.hostSync && !D.hostPlaying && running;
    const bool seqOn = (running && !hostHold) || gatedRun;
    if (followHost && running && !D.hostWasPlaying)
        seqReset();
    D.hostWasPlaying = followHost;

    /* the input: its peak, its envelope (the control signal: the left one) */
    const int inMode = P[P_INMODE];

    /* ---- the voices' fixed values for this block (the knobs) */
    float keyAmt = 0.0f;
    const bool four = P[P_LP_4POLE] != 0;
    const float noiseLv = (float)P[P_NOISE] * 0.01f, extLv = (float)P[P_EXTIN] * 0.01f;
    const bool expo = P[P_ENVSHAPE] == 0;
    const int hackBits = P[P_HACK], inHackBits = P[P_INHACK];
    float voiceVol = 0.0f;
    const float pwRange = (float)P[P_PWRANGE];
    const float slopAmt = (float)P[P_SLOP] * 2.5f;  /* cents */
    const int xp = P[P_XPOSE];

    D.keyClock += (uint32_t)n;

    /* ---- asleep: no voice on, no sequence running, nothing at the input - the block stays silent and nothing is
       computed (the tails of the effects and the console out first: half a second of quiet) */
    {
        bool anyOn = false;
        for (int i = 0; i < MAXV && !anyOn; i++)
            anyOn = D.v[i].on;
        bool inQuiet = true;
        for (int i = 0; i < n && inQuiet; i++)
            inQuiet = (inL == nullptr || std::fabs(inL[i]) < 1e-5f) && (inR == nullptr || std::fabs(inR[i]) < 1e-5f);
        if (!anyOn && !seqOn && inQuiet) {
            if (D.quiet >= sr * 0.5f) {
                if (!D.asleep) {
                    D.finish.clear();
                    D.asleep = true;
                }
                return;
            }
            D.quiet += (float)n;
        } else {
            D.quiet = 0.0f;
            D.asleep = false;
        }
    }
    for (int at = 0; at < n; at += CH) {
        const int m = std::min(CH, n - at);
        {
            static const int SMOOTH[] = {P_NOISE, P_EXTIN, P_LP_FREQ, P_LP_RES, P_LP_ENV, P_LP_KEY, P_LP_AUDIO, P_LP_SPLIT, P_VCA_LEVEL,
                                         P_VCA_ENV, P_HP_FREQ, P_FB_FREQ, P_FB_LEVEL, P_DIST, P_DFB1, P_DFB2, P_VOICE_VOL,
                                         P_DM_DETUNE, P_DM_DRIFT, P_DM_SPREAD, P_DM_SHAPER, P_DM_DRIVE, P_DM_MIX};
            const float a = D.knSnap ? 1.0f : 1.0f - std::exp(-(float)m / (0.015f * sr));
            auto ease = [&](int p) { D.kn[p] += ((float)P[p] - D.kn[p]) * a; };
            for (int p : SMOOTH)
                ease(p);
            for (int o = 0; o < NOSC; o++)
                for (int f : {OSC_FINE, OSC_LEVEL, OSC_FM, OSC_RING})
                    ease(oscP(o, f));
            for (int t = 0; t < NTAP; t++) {
                ease(tapP(t, TAP_AMT));
                if (P[tapP(t, TAP_TIME)] <= 150 && D.kn[tapP(t, TAP_TIME)] <= 150.5f)
                    ease(tapP(t, TAP_TIME));
                else
                    D.kn[tapP(t, TAP_TIME)] = (float)P[tapP(t, TAP_TIME)];
            }
            D.knSnap = false;
            keyAmt = D.kn[P_LP_KEY] / 72.0f;
            voiceVol = D.kn[P_VOICE_VOL] * 0.01f;
        }
        const double secs = (double)m / (double)sr;

        /* ---- the input, this chunk */
        float iPk = 0.0f;
        for (int i = 0; i < m; i++) {
            float c = inL ? inL[at + i] : 0.0f;
            if (inMode == IM_MONO_R && inR)
                c = inR[at + i];
            iPk = maxf(iPk, std::fabs(c));
        }
        D.inPeak = maxf(iPk, D.inPeak * 0.9f);
        D.inEnv += (iPk - D.inEnv) * (iPk > D.inEnv ? 0.3f : 0.02f);
        bool extOn = D.extGate ? D.inEnv > 0.03f : D.inEnv > 0.1f;
        bool extEdge = extOn && !D.extGate;
        D.extGate = extOn;

        /* ---- the sequencer, this chunk */
        D.seqTrig = D.seqTrig && trig == TR_KEY_STEPS;
        bool stepNowTaken = false;
        if (trig == TR_KEY_STEPS && D.seqTrig) {
            takeStep(D, P);
            stepNowTaken = true;
            D.seqTrig = false;
        } else if (trig == TR_EXT_STEPS && extEdge) {
            takeStep(D, P);
            stepNowTaken = true;
        } else if (seqOn) {
            double before = D.stepPos;
            if (followHost && running) {
                D.stepPos = D.hostPpq * (double)DIV_STEPS[div] + (double)(at + m) / (double)sr * (double)stepsPerSec;
            } else
                D.stepPos += secs * (double)stepsPerSec;
            /* swing: the first of each pair longer */
            auto stepOf = [&](double p) {
                double pair = std::floor(p * 0.5), f = p * 0.5 - pair, sw = (double)DIV_SWING[div];
                return (long)(pair * 2.0 + (f < sw ? 0.0 : 1.0));
            };
            long a0 = stepOf(before), a1 = stepOf(D.stepPos);
            if (D.stepCount < 0 || a1 != a0) {
                takeStep(D, P);
                stepNowTaken = true;
                if ((trig == TR_KEY_ONCE || trig == TR_KEY_ONCE_R) && D.stepCount > 0 && D.pos[0] == 0) {
                    D.onceRunning = false;            /* (once round: stop) */
                    stepNowTaken = false;
                }
            }
        }
        for (int s = 0; s < NSEQ; s++)
            stepNow[s] = seqOn || trig == TR_KEY_STEPS || trig == TR_EXT_STEPS ? D.pos[s] : -1;
        beatLit = seqOn && std::fmod(D.stepPos / (double)DIV_STEPS[div], 1.0) < 0.5;
        const bool stepTrig = stepNowTaken && D.seqGate;
        if (stepNowTaken)
            D.gateOffAt = (double)D.stepSeconds * 0.5;
        else
            D.gateOffAt -= secs;
        const bool stepGateEnds = D.gateOffAt <= 0.0 && D.gateOffAt + secs > 0.0;

        /* ---- the sequencer's own voice (plain modes, poly: voice 1 plays the sequence) */
        const bool seqVoiceMode = running && group == KG_POLY && !autoT && (trig == TR_SEQ_KEY || trig == TR_SEQ);
        {
            Voice &v0 = D.v[0];
            if (seqVoiceMode && !v0.seqVoice) {
                v0.seqVoice = true;
                v0.key = -1;
                v0.note = -1;
                v0.keyNote = 60.0f;
                v0.vel = 0.8f;
                v0.uni = 0.0f;
            } else if (!seqVoiceMode && v0.seqVoice) {
                v0.seqVoice = false;
                v0.gate = false;
                for (auto &e : v0.e)
                    releaseEnv(e);
            }
        }
        /* ---- the external input's gate as the trigger */
        if (trig == TR_EXT || trig == TR_EXT_RESET) {
            if (extEdge) {
                if (trig == TR_EXT_RESET)
                    seqReset();
                bool ks[NLFO];
                for (int l = 0; l < NLFO; l++)
                    ks[l] = P[lfoP(l, LFO_KEYSYNC)] != 0;
                trigger(D.v[0], P[P_E3_DELAY] > 0, ks);
                D.v[0].keyNote = 60.0f;
                D.v[0].key = -2;
            } else if (!extOn && D.v[0].key == -2 && D.v[0].gate) {
                D.v[0].gate = false;
                for (auto &e : D.v[0].e)
                    releaseEnv(e);
            }
        }

        float outL[CH] = {}, outR[CH] = {};
        bool anyClip = false;
        const float noiseChunk = rndF(D.noise);

        for (int vi = 0; vi < nVoices; vi++) {
            Voice &v = D.v[vi];
            /* the sequencer's triggers: its own voice (poly) or every voice (mono, unison, gated modes); its
               modulation reaches every voice that sounds, as on the original - not only voice 1 */
            const bool usesSeq = seqOn && (autoT || group != KG_POLY ? true : (vi == 0));
            const bool seqMod = seqOn;
            /* the sequencer's triggers: its own voice, or (gated modes) every voice whose key is down */
            if (usesSeq && (stepTrig || stepGateEnds)) {
                bool seqEnvs = trig == TR_SEQ_KEY || trig == TR_SEQ || autoT;
                bool mine = v.seqVoice || (v.gate && (autoT || group != KG_POLY));
                if (seqEnvs && mine) {
                    if (stepTrig) {
                        bool ks[NLFO];
                        for (int l = 0; l < NLFO; l++)
                            ks[l] = P[lfoP(l, LFO_KEYSYNC)] != 0;
                        bool g = v.gate;
                        trigger(v, P[P_E3_DELAY] > 0, ks);
                        v.gate = v.seqVoice ? true : g;
                    } else if (v.seqVoice) {
                        for (auto &e : v.e)
                            releaseEnv(e);
                    } else if (autoT)
                        for (auto &e : v.e)
                            if (e.st == 2 || e.st == 3)
                                e.st = 4;
                }
            }
            if (!v.on)
                continue;

            /* ---- the LFOs and the modulation, at the chunk's rate (the LFOs' own rate and amount: the last chunk's) */
            float prevLfoAmt[NLFO], prevLfoFreq[NLFO], prevLfoAll = v.dst[MD_LALL_FREQ], prevAmtAll = v.dst[MD_LALL_AMT];
            for (int l = 0; l < NLFO; l++) {
                prevLfoAmt[l] = v.dst[MD_L1_AMT + l] + prevAmtAll;
                prevLfoFreq[l] = v.dst[MD_L1_FREQ + l] + prevLfoAll;
            }
            std::memset(v.dst, 0, sizeof v.dst);
            auto add = [&](int dest, float u) {
                if (dest > 0 && dest < NMODDST)
                    v.dst[dest] += u;
            };
            float lfoW[NLFO];
            for (int l = 0; l < NLFO; l++) {
                int fv = P[lfoP(l, LFO_FREQ)];
                float hz;
                if (fv > 150) {
                    hz = stepsPerSec / SYNC_STEPS[clampi(fv - 151, 0, 9)];
                } else {
                    float f = clampf((float)fv + prevLfoFreq[l], 0.0f, 150.0f);
                    hz = f <= 90.0f ? (1.0f / 30.0f) * std::pow(240.0f, f / 90.0f) : 8.0f * std::exp2((f - 90.0f) / 12.0f);
                }
                float p0 = v.lfoPh[l];
                v.lfoPh[l] = wrap01(p0 + hz * (float)secs);
                if (v.lfoPh[l] < p0)
                    v.lfoRnd[l] = rndF(v.rnd);
                float ph = v.lfoPh[l], w = 0.0f;
                switch ((int)P[lfoP(l, LFO_SHAPE)]) {
                case LS_TRI: w = ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph; break;
                case LS_REVSAW: w = 1.0f - ph; break;        /* (saw, reverse saw, square: 0 .. +1, as DSI's) */
                case LS_SAW: w = ph; break;
                case LS_SQUARE: w = ph < 0.5f ? 1.0f : 0.0f; break;
                default: w = v.lfoRnd[l]; break;
                }
                lfoW[l] = w;
                v.lfoOut[l] = w;
            }
            if (vi == 0)
                for (int l = 0; l < NLFO; l++)
                    lfoShow[l] = lfoW[l];
            for (int l = 0; l < NLFO; l++) {
                float amt = clampf((float)P[lfoP(l, LFO_AMT)] + prevLfoAmt[l], 0.0f, 100.0f);
                add(P[lfoP(l, LFO_DEST)], lfoW[l] * amt);
            }
            const float velN = v.vel;
            const float e1 = v.e[0].v, e2 = v.e[1].v, e3 = v.e[2].v;
            add(P[P_E3_DEST], e3 * (float)P[P_E3_AMT] * (1.0f - (float)P[P_E3_VEL] * 0.01f * (1.0f - velN)));
            if (seqMod)
                for (int s = 0; s < NSEQ; s++)
                    if (P[P_SEQ1_DEST + s] != MD_SEQCLOCK)
                        add(P[P_SEQ1_DEST + s], D.seqVal[s]);
            const float press = clampf(D.press + v.mpress, 0.0f, 1.0f);
            auto src = [&](int s) -> float {
                switch (s) {
                case MS_SEQ1: case MS_SEQ2: case MS_SEQ3: case MS_SEQ4: return seqMod ? D.seqVal[s - MS_SEQ1] * 0.01f : 0.0f;
                case MS_LFO1: case MS_LFO2: case MS_LFO3: case MS_LFO4: return lfoW[s - MS_LFO1];
                case MS_FILTENV: return e1;
                case MS_VCAENV: return e2;
                case MS_ENV3: return e3;
                case MS_INPEAK: return D.inPeak;
                case MS_INENV: return D.inEnv;
                case MS_BEND: return D.bendV;
                case MS_MODWHEEL: return D.mw;
                case MS_PRESSURE: return press;
                case MS_BREATH: return D.breath;
                case MS_FOOT: return D.foot;
                case MS_VELOCITY: return velN;
                case MS_KEY: return v.keyNote / 127.0f;
                case MS_EXPRESSION: return D.expr;
                case MS_NOISE: return noiseChunk;
                case MS_OSC3: return v.out3;
                case MS_OSC4: return v.out4;
                default: return 0.0f;
                }
            };
            for (int s = 0; s < NMODSLOT; s++)
                if (P[modP(s, MOD_SRC)] != MS_OFF)
                    add(P[modP(s, MOD_DST)], src(P[modP(s, MOD_SRC)]) * (float)P[modP(s, MOD_AMT)]);
            if (P[P_DEMON])   /* (HOLYMOLY mode: eight more slots) */
                for (int s = 0; s < NDMOD; s++)
                    if (P[dmodP(s, MOD_SRC)] != MS_OFF)
                        add(P[dmodP(s, MOD_DST)], src(P[dmodP(s, MOD_SRC)]) * (float)P[dmodP(s, MOD_AMT)]);
            const float fixedSrc[NFIXED] = {D.mw, press, D.breath, velN, D.foot, D.inPeak, D.inEnv};
            for (int f = 0; f < NFIXED; f++)
                if (P[fixP(f, FIX_AMT)] != 0)
                    add(P[fixP(f, FIX_DST)], fixedSrc[f] * (float)P[fixP(f, FIX_AMT)]);
            const float *M = v.dst;
            if (v.age >= D.clockModAge) {
                D.clockModAge = v.age;
                D.clockMod = M[MD_SEQCLOCK];
            }

            /* ---- the pitches (glide each), the levels, the shapes */
            const float bendSemi = D.bendV * pwRange + v.mbend * 48.0f;
            float hz[NOSC], lev[NOSC];
            for (int o = 0; o < NOSC; o++) {
                int gl = P[oscP(o, OSC_GLIDE)];
                float keyN = (xp == 0 || gl >= 200 || v.seqVoice || v.key == -2) ? 60.0f : v.keyNote + (float)(xp - 37);
                float base = (float)P[oscP(o, OSC_FREQ)] + (keyN - 60.0f) + D.kn[oscP(o, OSC_FINE)] * 0.01f;
                v.target[o] = base;
                bool fingered = gl > 100 && gl < 200;
                float g = gl > 100 && gl < 200 ? (float)(gl - 98) : (float)gl;
                bool glide = gl > 0 && gl < 200 && (!fingered || v.legato);
                if (!glide || std::fabs(v.pitch[o] - v.target[o]) > 96.0f)
                    v.pitch[o] = v.target[o];
                else {
                    float tsec = 0.0015f * std::exp(g * 0.065f);
                    v.pitch[o] += (v.target[o] - v.pitch[o]) * (1.0f - std::exp(-(float)secs / tsec));
                }
                if (slopAmt > 0.0f) {                 /* OSC SLOP: a slow, smooth wander, cents - like an analogue oscillator's
                                                         drift: a new resting point every second or two, reached gently over
                                                         about a second (it was a fast random jitter: audible as a wobbling
                                                         beat between two oscillators) */
                    if (rndF(v.rnd) < (float)secs * 0.6f)
                        v.slopT[o] = (rndF(v.rnd) - 0.5f) * slopAmt;
                    const float k = 1.0f - std::exp(-(float)secs / 0.9f);
                    v.slopV[o] += (v.slopT[o] - v.slopV[o]) * k;   /* (two gentle stages: no corner when a new point comes) */
                    v.slop[o] += (v.slopV[o] - v.slop[o]) * k;
                } else {
                    v.slop[o] = v.slopV[o] = v.slopT[o] = 0.0f;
                }
                float semi = v.pitch[o] + bendSemi + v.slop[o] * 0.01f + swtd_vcm_cents(&D.vcm[vi], v.pitch[o]) * 0.01f + v.uni * (o & 1 ? -1.0f : 1.0f) + tuneSemis
                             + 0.5f * (M[MD_O1_FREQ + o] + M[MD_OALL_FREQ]);
                hz[o] = clampf(hzOf(semi), 1.0f, srOS * 0.45f);
                lev[o] = clampf(D.kn[oscP(o, OSC_LEVEL)] + M[MD_O1_LEV + o] + M[MD_OALL_LEV], 0.0f, 100.0f) * 0.01f;
            }
            /* the keyboard's note for the filter (osc 1's glide) */
            const float filtKey = v.pitch[0] - (float)P[oscP(0, OSC_FREQ)];
            int sh1 = P[oscP(0, OSC_SHAPE)], sh2 = P[oscP(1, OSC_SHAPE)];
            float pw1 = sh1 >= 3 ? clampf((float)(sh1 - 3) + M[MD_O1_PW] + M[MD_OALL_PW], 0.0f, 99.0f) / 99.0f : 0.5f;
            float pw2 = sh2 >= 3 ? clampf((float)(sh2 - 3) + M[MD_O2_PW] + M[MD_OALL_PW], 0.0f, 99.0f) / 99.0f : 0.5f;
            int w3 = P[oscP(2, OSC_SHAPE)], w4 = P[oscP(3, OSC_SHAPE)];
            if (P[oscP(2, OSC_SHSEQ)] > 0 && seqMod) w3 = clampi((int)D.seqVal[(int)P[oscP(2, OSC_SHSEQ)] - 1], 0, 127);
            if (P[oscP(3, OSC_SHSEQ)] > 0 && seqMod) w4 = clampi((int)D.seqVal[(int)P[oscP(3, OSC_SHSEQ)] - 1], 0, 127);
            const float *t3 = D.waves[clampi(w3, 0, 127)], *t4 = D.waves[clampi(w4, 0, 127)];
            const float fm3 = clampf(D.kn[oscP(2, OSC_FM)] + M[MD_FM43], 0.0f, 100.0f) * 0.03f;
            const float fm4 = clampf(D.kn[oscP(3, OSC_FM)] + M[MD_FM34], 0.0f, 100.0f) * 0.03f;
            const float rm3 = clampf(D.kn[oscP(2, OSC_RING)] + M[MD_RM43], 0.0f, 100.0f) * 0.01f;
            const float rm4 = clampf(D.kn[oscP(3, OSC_RING)] + M[MD_RM34], 0.0f, 100.0f) * 0.01f;
            const float nLv = clampf(D.kn[P_NOISE] + M[MD_NOISE], 0.0f, 100.0f) * 0.01f;
            const float eLv = clampf(D.kn[P_EXTIN] + M[MD_EXTIN], 0.0f, 100.0f) * 0.04f;   /* (a gain stage: it can overdrive) */
            (void)noiseLv;
            (void)extLv;

            /* ---- the envelopes' stages (times with their modulation) */
            const float velF = 1.0f - (float)P[P_LP_VEL] * 0.01f * (1.0f - velN);
            const float velA = 1.0f - (float)P[P_VCA_VEL] * 0.01f * (1.0f - velN);
            struct ES { float a, dcy, s, r, dl; } es[3] = {
                {(float)P[P_LP_ATT] + M[MD_E1_ATT] + M[MD_EALL_ATT], (float)P[P_LP_DEC] + M[MD_E1_DEC] + M[MD_EALL_DEC], (float)P[P_LP_SUS] * 0.01f,
                 (float)P[P_LP_REL] + M[MD_E1_REL] + M[MD_EALL_REL], 0.0f},
                {(float)P[P_VCA_ATT] + M[MD_E2_ATT] + M[MD_EALL_ATT], (float)P[P_VCA_DEC] + M[MD_E2_DEC] + M[MD_EALL_DEC], (float)P[P_VCA_SUS] * 0.01f,
                 (float)P[P_VCA_REL] + M[MD_E2_REL] + M[MD_EALL_REL], 0.0f},
                {(float)P[P_E3_ATT] + M[MD_E3_ATT] + M[MD_EALL_ATT], (float)P[P_E3_DEC] + M[MD_E3_DEC] + M[MD_EALL_DEC], (float)P[P_E3_SUS] * 0.01f,
                 (float)P[P_E3_REL] + M[MD_E3_REL] + M[MD_EALL_REL], envSeconds((float)P[P_E3_DELAY]) * ((float)P[P_E3_DELAY] > 0 ? 1.0f : 0.0f)}};
            float ec[3][3];                            /* per stage: the per-sample coefficient (exp) or step (linear) */
            for (int k = 0; k < 3; k++) {
                const float ve = D.vcm[vi].env;
                float ta = envSeconds(es[k].a) * ve, td = envSeconds(es[k].dcy) * ve, tr = envSeconds(es[k].r) * ve;
                if (expo) {
                    /* the attack a capacitor's curve aimed past its end (c 2.5: rounded, as DSI's envelopes are) so it
                       lands on full exactly at its time; decay and release exponential falls, -40 dB exactly at their
                       time - the times precise, the short ones a snap (release never under 3 ms: no click) */
                    ec[k][0] = 1.0f - std::exp(-2.5f / (ta * sr));
                    ec[k][1] = 1.0f - std::exp(-4.6f / (std::max(td, 0.0015f) * sr));
                    ec[k][2] = 1.0f - std::exp(-4.6f / (std::max(tr, 0.003f) * sr));
                } else {
                    ec[k][0] = 1.0f / (ta * sr);
                    ec[k][1] = 1.0f / (td * sr);
                    ec[k][2] = 1.0f / (std::max(tr, 0.003f) * sr);
                }
            }

            /* ---- the filters' cutoff (semitones), smoothed (the knob's steps not heard) */
            const float envAmt = clampf(D.kn[P_LP_ENV] + M[MD_E1_AMT] + M[MD_EALL_AMT], -99.0f, 99.0f) * (164.0f / 99.0f) / 1.3f;   /* (99: the whole range) */
            const float split = clampf(D.kn[P_LP_SPLIT] + M[MD_LPSPLIT], 0.0f, 100.0f) * 0.24f;
            float cutBase = D.kn[P_LP_FREQ] + M[MD_LP] + filtKey * keyAmt + slideSemis(v.mslide) - 29.0f;
            float cutT[2] = {cutBase + split + M[MD_LEFT_LP] + D.vcm[vi].cutoff * 12.0f, cutBase - split + M[MD_RIGHT_LP] + D.vcm[vi].cutoff2 * 12.0f};
            for (int c = 0; c < 2; c++) {
                if (v.cutSm[c] < -900.0f)
                    v.cutSm[c] = cutT[c];
                v.cutSm[c] += (cutT[c] - v.cutSm[c]) * 0.35f;
            }
            const float res = clampf(D.kn[P_LP_RES] + M[MD_RES], 0.0f, 100.0f) * 0.01f;
            float kRes[2] = {clampf(res + M[MD_LEFT_RES] * 0.01f + D.vcm[vi].reso, 0.0f, 1.0f), clampf(res + M[MD_RIGHT_RES] * 0.01f + D.vcm[vi].reso, 0.0f, 1.0f)};   /* (VCM: each voice's resonance a touch apart) */
            for (float &k : kRes)
                /* (4-pole: gentle over the lower half, then steeply up; it sings on its own only in the last few steps, as
                    DSI's analog filters do. 2-pole: peaks, never oscillates) */
                k = four ? 4.35f * (0.35f * k + 0.65f * std::pow(k, 2.2f)) : k * 1.75f;
            const float audioMod = D.kn[P_LP_AUDIO] * 0.01f * 36.0f;
            const float vcaLv = clampf(D.kn[P_VCA_LEVEL] + M[MD_VCA], 0.0f, 100.0f) * 0.01f;
            const float vcaEnv = clampf(D.kn[P_VCA_ENV] + M[MD_E2_AMT] + M[MD_EALL_AMT], 0.0f, 100.0f) * 0.01f;
            /* OUTPUT PAN: where the left and the right signal sit */
            static const float PANS[NPANMODE] = {1.0f, 0.66f, 0.33f, 0.0f, -0.33f, -0.66f, -1.0f};
            float spread = PANS[clampi(P[P_PAN], 0, NPANMODE - 1)];
            float shift = clampf(M[MD_PAN] * 0.01f, -1.0f, 1.0f);
            auto gains = [](float pos, float &gl, float &gr) {
                float a = (clampf(pos, -1.0f, 1.0f) + 1.0f) * 0.25f * PI;
                gl = std::cos(a) * 1.4142f;
                gr = std::sin(a) * 1.4142f;
            };
            float lL, lR, rL, rR;
            gains(-spread + shift, lL, lR);
            gains(spread + shift, rL, rR);
            /* the high pass (0: off), the tuned feedback, the distortion, the delay */
            const float hpV = clampf(D.kn[P_HP_FREQ] + M[MD_HP], 0.0f, 99.0f);
            const bool hpPre = P[P_HP_PRE] != 0, hpOn = hpV > 0.5f;
            const float hpG = hpOn ? std::tan(PI * minf(20.0f * std::pow(800.0f, hpV / 99.0f), sr * 0.45f) / sr) : 0.0f;
            const float fbSemi = 24.0f + D.kn[P_FB_FREQ] + 0.5f * M[MD_FB_FREQ];
            const float fbLen = clampf(sr / hzOf(fbSemi) - 3.0f, 1.0f, (float)v.fbBuf[0].size() - 3.0f);   /* (less the converters' few samples) */
            const float fbL = clampf(D.kn[P_FB_LEVEL] + M[MD_FB_AMT], 0.0f, 100.0f) * 0.01f;
            const float fbG = fbL * (1.25f + 0.6f * fbL);   /* (60: a plucked string rings; 100: it howls) */
            const bool grunge = P[P_FB_GRUNGE] != 0;
            const float dist = clampf(D.kn[P_DIST] + (P[P_DIST] > 1 ? M[MD_DIST] : 0.0f), 0.0f, 99.0f);
            const bool distPre = P[P_DIST_PRE] != 0;
            const float dfb1 = clampf(D.kn[P_DFB1] + M[MD_DFB1], 0.0f, 100.0f) * 0.0099f;
            const float dfb2 = clampf(D.kn[P_DFB2] + M[MD_DFB2], 0.0f, 100.0f) * 0.0095f;
            float tapLen[NTAP], tapAmt[NTAP];
            for (int t = 0; t < NTAP; t++) {
                int tv = P[tapP(t, TAP_TIME)];
                float secsT;
                if (tv > 150) {
                    secsT = D.stepSeconds * SYNC_STEPS[clampi(tv - 151, 0, 15)];
                    while (secsT > 1.0f)
                        secsT *= 0.5f;
                } else {
                    float f = clampf(D.kn[tapP(t, TAP_TIME)] + M[MD_D1_TIME + t] + M[MD_DALL_TIME], 0.0f, 150.0f);
                    if (f < 22.0f)
                        secsT = f / 22.0f * 0.000478f;
                    else if (f <= 94.0f)
                        secsT = 1.0f / (2093.0f * std::exp2(-(f - 22.0f) / 12.0f));
                    else
                        secsT = 0.0306f * std::pow(1000.0f / 30.6f, (f - 94.0f) / 56.0f);
                }
                tapLen[t] = clampf(secsT * sr, 1.0f, (float)v.dly.size() - 3.0f);
                if (v.dTime[t] < 0.0f)
                    v.dTime[t] = tapLen[t];
                tapAmt[t] = clampf(D.kn[tapP(t, TAP_AMT)] + M[MD_D1_AMT + t] + M[MD_DALL_AMT], 0.0f, 100.0f) * 0.01f;
            }

            /* ---- the voice, sample by sample, as the manual's signal path draws it:
                 DSP (host rate):  digital osc 3 / 4 (+ ring), noise, the input, the tuned feedback, delay feedback 2
                 D/A -> analog (twice the rate): + analog osc 1 / 2 -> the Curtis low pass -> the VCA
                 A/D (its ceiling: CLIP) -> PAN (the two sides crossed) -> HIGH PASS -> DISTORTION (+ gate)
                   -> the tuned feedback taken here -> the DELAY (both sides in; feedback 1 into itself, 2 into the
                   filters) -> the taps added -> HACK -> VOICE VOL */
            const float inc1 = hz[0] / srOS, inc2 = hz[1] / srOS, inc3 = hz[2] / sr, inc4 = hz[3] / sr;
            const bool sync = P[P_SYNC] != 0;
            float peak = 0.0f, gCut[2] = {0.1f, 0.1f};
            /* ---- HOLYMOLY mode (off: nothing of it runs). The copies of oscillators 1 and 2 spread in cents, left
                 and right mirrored (wide), each with its own slow drift; the shaper folds before the filter; the second
                 distortion after the VCA, at the analog side's rate (the A/D's filter takes its edges) */
            const bool demon = P[P_DEMON] != 0;
            const int uni = demon ? std::clamp((int)P[P_DM_UNISON], 1, 8) : 1;
            float uInc[2][8] = {}, uW = 1.0f;
            float shaper = 0.0f, dDrive = 0.0f, dMix = 0.0f;
            int dType = 0;
            if (demon) {
                const float det = D.kn[P_DM_DETUNE] * 0.01f, drift = D.kn[P_DM_DRIFT] * 0.01f, spread = D.kn[P_DM_SPREAD] * 0.01f;
                for (int c = 0; c < 2; c++)
                    for (int j = 1; j < uni; j++) {
                        /* (the drift: a new aim every second or two, approached gently in two stages - slow like an
                         *  analogue oscillator, never a jitter) */
                        v.urng = v.urng * 1664525u + 1013904223u;
                        if ((float)(v.urng >> 8 & 0xffff) / 65536.0f < (float)secs * 0.7f) {
                            v.urng = v.urng * 1664525u + 1013904223u;
                            v.udrT[c][j] = ((float)(v.urng >> 8 & 0xffff) / 32768.0f - 1.0f) * 14.0f * drift;
                        }
                        const float kd = 1.0f - std::exp(-(float)secs / 0.7f);
                        v.udrV[c][j] += (v.udrT[c][j] - v.udrV[c][j]) * kd;
                        v.udr[c][j] += (v.udrV[c][j] - v.udr[c][j]) * kd;
                        float pos = (float)j / (float)(uni - 1) * 2.0f - 1.0f;   /* -1..1 across the copies */
                        float side = c ? -1.0f : 1.0f;
                        float cents = det * 38.0f * pos * (1.0f - 0.5f * spread + spread * side * (j & 1 ? 1.0f : 0.6f)) + v.udr[c][j];
                        uInc[c][j] = (c ? inc2 : inc1) * std::exp2(cents / 1200.0f);
                    }
                uW = 1.0f / std::sqrt((float)uni) * 1.25f;
                shaper = D.kn[P_DM_SHAPER] * 0.01f;
                dDrive = D.kn[P_DM_DRIVE] * 0.01f;
                dMix = D.kn[P_DM_MIX] * 0.01f;
                dType = std::clamp((int)P[P_DM_DTYPE], 0, 2);
            }
            const int fbN = (int)v.fbBuf[0].size(), dlN = (int)v.dly.size();
            const float ADC = 1.25f;                    /* the A/D's full scale (levels summing past ~125: CLIP) */
            const float distDrive = dist > 1.5f ? 1.0f + dist * dist * 0.0045f : 1.0f;   /* (80: nearly a square) */
            for (int i = 0; i < m; i++) {
                /* -- the envelopes (computed by the DSP, at its rate) */
                for (int e = 0; e < 3; e++) {
                    Env &E = v.e[e];
                    switch (E.st) {
                    case 1:
                        E.t += 1.0f / sr;
                        if (E.t >= es[e].dl) E.st = 2;
                        break;
                    case 2:
                        if (expo) E.v += (ATT_AIM - E.v) * ec[e][0]; else E.v += ec[e][0];
                        if (E.v >= 1.0f) { E.v = 1.0f; E.st = 3; }
                        break;
                    case 3:
                        if (expo) E.v += (es[e].s - E.v) * ec[e][1];
                        else E.v = E.v > es[e].s ? maxf(es[e].s, E.v - ec[e][1]) : es[e].s;
                        break;
                    case 4:
                        if (expo) E.v -= E.v * ec[e][2]; else E.v = maxf(0.0f, E.v - ec[e][2]);
                        if (E.v < 0.0002f) { E.v = 0.0f; E.st = 0; }
                        break;
                    default: break;
                    }
                }
                /* -- the DSP's side: the digital oscillators read straight from their 128 points (no smoothing:
                      the VS's grit, the "swirly" aliasing up high and on bends), FM each way, ring mod */
                float p3 = wrap01(v.ph[2] + inc3 * (1.0f + fm3 * v.out4)), p4 = wrap01(v.ph[3] + inc4 * (1.0f + fm4 * v.out3));
                v.ph[2] = p3;
                v.ph[3] = p4;
                float o3 = t3[(int)(p3 * (float)WAVE_N) & (WAVE_N - 1)], o4 = t4[(int)(p4 * (float)WAVE_N) & (WAVE_N - 1)];
                float r3 = o3 * o4;
                v.out3 = o3;
                v.out4 = o4;
                float nz = rndF(D.noise) * 0.6f;
                float extL = 0.0f, extR = 0.0f;
                if (inL || inR) {
                    float a = inL ? inL[at + i] : 0.0f, b = inR ? inR[at + i] : a;
                    switch (inMode) {
                    case IM_MONO_L: extL = extR = a; break;
                    case IM_MONO_R: extL = extR = b; break;
                    case IM_LCON_RAUDIO: extL = extR = b; break;
                    default: extL = a; extR = b; break;
                    }
                    if (inHackBits > 0) {
                        float q = (float)(1 << inHackBits);
                        extL = std::floor(extL * 32767.0f / q) * q / 32767.0f;
                        extR = std::floor(extR * 32767.0f / q) * q / 32767.0f;
                    }
                    extL *= eLv;
                    extR *= eLv;
                    if (hpPre && hpOn) {
                        extL = v.hp[0][1].hp(v.hp[0][0].hp(extL, hpG, 1.84f), hpG, 0.765f);
                        extR = v.hp[1][1].hp(v.hp[1][0].hp(extR, hpG, 1.84f), hpG, 0.765f);
                    }
                    if (distPre && dist > 1.5f) {
                        extL = clampf(extL * distDrive, -1.0f, 1.0f);
                        extR = clampf(extR * distDrive, -1.0f, 1.0f);
                    }
                }
                /* the tuned feedback (the line's own delay, then its level) */
                float fbIn[2];
                {
                    float rp = (float)v.fbW - fbLen;
                    if (rp < 0.0f) rp += (float)fbN;
                    int r0 = (int)rp;
                    float fr = rp - (float)r0;
                    int r1 = r0 + 1 >= fbN ? 0 : r0 + 1;
                    for (int c = 0; c < 2; c++) {
                        float x = (v.fbBuf[c][(size_t)r0] + fr * (v.fbBuf[c][(size_t)r1] - v.fbBuf[c][(size_t)r0])) * fbG;
                        /* GRUNGE off: the loop's level held back softly; on: nothing holds it - hard digital clipping */
                        fbIn[c] = grunge ? clampf(x * 1.6f, -1.0f, 1.0f) : ftanh(x);
                    }
                }
                float dL = o3 * lev[2] + r3 * rm3 + nz * nLv + extL + fbIn[0] + v.dfb2;
                float dR = o4 * lev[3] + r3 * rm4 + nz * nLv + extR + fbIn[1] + v.dfb2;
                /* -- the D/A: up to the analog side's rate */
                float uL[OS], uR[OS];
                v.up[0].up(dL, uL[0], uL[1]);
                v.up[1].up(dR, uR[0], uR[1]);
                float os[2][OS];
                const float env1 = v.e[0].v * velF;
                const float amp = clampf(vcaLv + v.e[1].v * vcaEnv * velA, 0.0f, 1.0f);
                for (int k = 0; k < OS; k++) {
                    /* the analog oscillators: 2 resets 1 (hard sync) */
                    float p2 = v.ph[1] + inc2;
                    bool wrap2 = p2 >= 1.0f;
                    if (wrap2) p2 -= 1.0f;
                    auto shape = [](int sh, float p, float inc, float pw, bool blep) {
                        float saw = 2.0f * p - 1.0f - (blep ? polyBlep(p, inc) : 0.0f);
                        float tri = p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;
                        switch (sh) {
                        case 0: return saw;
                        case 1: return tri;
                        case 2: return 0.5f * saw + 0.5f * tri;
                        default: {
                            if (pw <= 0.0f || pw >= 1.0f) return 0.0f;   /* (the pulse vanishes at both ends) */
                            float o = (p < pw ? 1.0f : -1.0f) + polyBlep(p, inc) - polyBlep(wrap01(p - pw + 1.0f), inc);
                            return o - (2.0f * pw - 1.0f);
                        }
                        }
                    };
                    float o2 = shape(sh2, p2, inc2, pw2, true);
                    v.ph[1] = p2;
                    float p1 = v.ph[0] + inc1;
                    if (p1 >= 1.0f) p1 -= 1.0f;
                    if (sync && wrap2)
                        p1 = wrap01(p2 / inc2 * inc1);
                    float o1 = shape(sh1, p1, inc1, pw1, !sync);
                    v.ph[0] = p1;
                    v.lastO1 = o1;
                    v.lastO2 = o2;
                    if (uni > 1) {   /* (HOLYMOLY mode: the copies - each copy of 1 synced to its own copy of 2, as the
                                        original pair is) */
                        float s1 = o1, s2 = o2;
                        for (int j = 1; j < uni; j++) {
                            float q2 = v.uph[1][j] + uInc[1][j];
                            bool w2 = q2 >= 1.0f;
                            if (w2) q2 -= 1.0f;
                            v.uph[1][j] = q2;
                            s2 += shape(sh2, q2, uInc[1][j], pw2, true);
                            float q1 = v.uph[0][j] + uInc[0][j];
                            if (q1 >= 1.0f) q1 -= 1.0f;
                            if (sync && w2)
                                q1 = wrap01(q2 / uInc[1][j] * uInc[0][j]);
                            v.uph[0][j] = q1;
                            s1 += shape(sh1, q1, uInc[0][j], pw1, !sync);
                        }
                        o1 = s1 * uW;
                        o2 = s2 * uW;
                    }
                    float xL = o1 * lev[0] + uL[k], xR = o2 * lev[1] + uR[k];
                    if (shaper > 0.001f) {   /* (HOLYMOLY mode: the wavefolder) */
                        const float g = 1.0f + shaper * 5.0f;
                        xL += (std::sin(xL * g * 1.2f) * 0.85f - xL) * std::min(1.0f, shaper * 1.6f);
                        xR += (std::sin(xR * g * 1.2f) * 0.85f - xR) * std::min(1.0f, shaper * 1.6f);
                    }
                    peak = maxf(peak, maxf(std::fabs(xL), std::fabs(xR)));
                    /* the Curtis low pass, each side (the coefficient every fourth sample, every one with AUDIO MOD) */
                    const bool fresh = audioMod > 0.0f || ((i * OS + k) & 3) == 0;
                    float y[2];
                    for (int c = 0; c < 2; c++) {
                        if (fresh) {
                            float semi = v.cutSm[c] + env1 * envAmt * 1.3f + (c ? o2 : o1) * audioMod;
                            float fc = clampf(fastHz(semi), 8.0f, srOS * 0.42f);
                            float x = PI * fc / srOS, x2 = x * x;
                            float wc = x * (15.0f - x2) / (15.0f - 6.0f * x2);
                            gCut[c] = wc / (1.0f + wc);
                        }
                        y[c] = v.lp[c].run(c ? xR : xL, gCut[c], kRes[c], four, 1.0f);
                    }
                    /* the analog VCA */
                    os[0][k] = y[0] * amp;
                    os[1][k] = y[1] * amp;
                    if (dDrive > 0.001f && dMix > 0.001f) {   /* (HOLYMOLY mode: the second distortion) */
                        const float pre = 1.0f + dDrive * 18.0f, back = 1.0f / (1.0f + dDrive * 3.0f);
                        for (int c = 0; c < 2; c++) {
                            float x = os[c][k], d;
                            float xx = x * pre;
                            if (dType == 0)
                                d = (ftanh(xx + 0.25f) - 0.2449f) * 1.1f;     /* tube: soft, a little lopsided (even) */
                            else if (dType == 1)
                                d = std::sin(xx * 1.3f) * 0.9f;               /* fold */
                            else
                                d = clampf(xx, -0.85f, 0.85f);                /* hard clip */
                            os[c][k] = x + (d * back * 1.4f - x) * dMix;
                        }
                    }
                }
                /* -- the A/D: back to the DSP's rate; past its full scale it clips (the CLIP light) */
                float aL = v.down[0].down(os[0][0], os[0][1]), aR = v.down[1].down(os[1][0], os[1][1]);
                if (std::fabs(aL) > ADC || std::fabs(aR) > ADC)
                    peak = 2.0f;
                aL = clampf(aL, -ADC, ADC) / ADC;
                aR = clampf(aR, -ADC, ADC) / ADC;
                /* -- PAN: each side to its place, the two crossed */
                float sL = aL * lL + aR * rL, sR = aL * lR + aR * rR;
                /* -- the high pass (post) */
                if (!hpPre && hpOn) {
                    sL = v.hp[0][1].hp(v.hp[0][0].hp(sL, hpG, 1.84f), hpG, 0.765f);
                    sR = v.hp[1][1].hp(v.hp[1][0].hp(sR, hpG, 1.84f), hpG, 0.765f);
                }
                /* -- DISTORTION (digital: it squares the waves, raises the level) and its noise gate (the left side
                      decides for both) */
                if (!distPre && dist > 0.5f) {
                    float lvl = std::fabs(sL);
                    v.gateEnv = lvl > v.gateEnv ? lvl : v.gateEnv * 0.9993f;
                    float gt = v.gateEnv > 0.0012f ? 1.0f : 0.0f;
                    v.gateG += (gt - v.gateG) * (gt > v.gateG ? 0.6f : 0.006f);
                    if (dist > 1.5f) {
                        auto clip = [](float x) { return x > 1.0f ? 1.0f : x < -1.0f ? -1.0f : x - x * x * x * 0.08f; };
                        sL = clip(sL * distDrive);
                        sR = clip(sR * distDrive);
                    }
                    sL *= v.gateG;
                    sR *= v.gateG;
                }
                /* -- the tuned feedback's lines take the signal here */
                v.fbBuf[0][(size_t)v.fbW] = sL;
                v.fbBuf[1][(size_t)v.fbW] = sR;
                v.fbW = v.fbW + 1 >= fbN ? 0 : v.fbW + 1;
                /* -- the DELAY: one line (16 bits), both sides into it, three taps */
                float bL = sL, bR = sR;
                {
                    float dIn = 0.5f * (sL + sR) + v.dOut * dfb1;
                    dIn = clampf(dIn, -1.0f, 1.0f);
                    v.dly[(size_t)v.dW] = std::round(dIn * 32767.0f) * (1.0f / 32767.0f);
                    float sum = 0.0f;
                    for (int t = 0; t < NTAP; t++) {
                        v.dTime[t] += (tapLen[t] - v.dTime[t]) * 0.0015f;
                        if (tapAmt[t] <= 0.0f)
                            continue;
                        float rp = (float)v.dW - v.dTime[t];
                        if (rp < 0.0f) rp += (float)dlN;
                        int r0 = (int)rp;
                        float fr = rp - (float)r0;
                        int r1 = r0 + 1 >= dlN ? 0 : r0 + 1;
                        sum += (v.dly[(size_t)r0] + fr * (v.dly[(size_t)r1] - v.dly[(size_t)r0])) * tapAmt[t];
                    }
                    v.dW = v.dW + 1 >= dlN ? 0 : v.dW + 1;
                    v.dOut = sum;
                    v.dfb2 = sum * dfb2;
                    bL += sum;
                    bR += sum;
                }
                /* -- OUTPUT HACK: the low bits cut away (14: two bits left) */
                if (hackBits > 0) {
                    float q = (float)(1 << hackBits);
                    bL = std::floor(clampf(bL, -1.0f, 1.0f) * 32767.0f / q) * q / 32767.0f;
                    bR = std::floor(clampf(bR, -1.0f, 1.0f) * 32767.0f / q) * q / 32767.0f;
                }
                outL[i] += bL * voiceVol * D.vcm[vi].level;
                outR[i] += bR * voiceVol * D.vcm[vi].level;
            }
            if (peak > 1.5f)
                anyClip = true;
            /* the voice's level (its light); a voice gone quiet is free */
            v.level = v.e[1].st != 0 || vcaLv > 0.0f ? maxf(v.e[1].v, vcaLv) : v.level * 0.7f;
            bool envsDone = v.e[0].st == 0 && v.e[1].st == 0 && v.e[2].st == 0;
            if (envsDone && !v.gate && vcaLv <= 0.0f && fbG <= 0.0f) {
                v.silent += (float)secs;
                if (v.silent > 1.2f) {                 /* (the delay's tail out first) */
                    v.on = false;
                    v.level = 0.0f;
                }
            } else
                v.silent = 0.0f;
            /* a held voice with VCA LEVEL up (a drone) stays on */
        }

        /* ---- FINISH (Finish.h): the console, listening to what is played */
        for (int i = 0; i < m; i++) {
            outL[i] *= 0.32f;   /* (four voices of a full patch reach about -6 dBFS) */
            outR[i] *= 0.32f;
        }
        if (D.finishOn) {
            int lowest = 128;
            for (int k : D.held)
                lowest = std::min(lowest, k);
            D.finish.setContext((int)D.held.size(), lowest);
            D.finish.process(outL, outR, m);
        }
        /* ---- the output: the voices' sum, the guard (no NaN, no DC, a limit at -3 dBFS, the shrill highs tamed) */
        for (int i = 0; i < m; i++) {
            float l = outL[i], r = outR[i];
            if (!std::isfinite(l) || !std::isfinite(r)) {
                panic();
                l = r = 0.0f;
            }
            float x[2] = {l, r};
            for (int c = 0; c < 2; c++) {
                float y = x[c] - D.dcX[c] + 0.9995f * D.dcY[c];
                D.dcX[c] = x[c];
                D.dcY[c] = flushDn(y);
                x[c] = y;
            }
            /* the highs over about 5 kHz: turned down when they get loud */
            const float a5 = 1.0f - std::exp(-2.0f * PI * 5000.0f / sr);
            float hiPk = 0.0f, lo[2], hi[2];
            for (int c = 0; c < 2; c++) {
                D.hfLp[c] += (x[c] - D.hfLp[c]) * a5;
                lo[c] = D.hfLp[c];
                hi[c] = x[c] - lo[c];
                hiPk = maxf(hiPk, std::fabs(hi[c]));
            }
            D.hfEnv = hiPk > D.hfEnv ? D.hfEnv + (hiPk - D.hfEnv) * 0.05f : D.hfEnv * 0.9997f;
            float hiG = D.hfEnv > 0.35f ? 0.35f / D.hfEnv : 1.0f;
            for (int c = 0; c < 2; c++)
                x[c] = lo[c] + hi[c] * hiG;
            const float ceil = 0.7079f;              /* -3 dBFS */
            float pk = maxf(std::fabs(x[0]), std::fabs(x[1]));
            float want = pk * D.lim > ceil ? ceil / pk : 1.0f;
            D.lim = want < D.lim ? want : D.lim + (1.0f - D.lim) * 0.0004f;
            L[at + i] = clampf(x[0] * D.lim, -ceil, ceil);
            R[at + i] = clampf(x[1] * D.lim, -ceil, ceil);
            D.meter = maxf(D.meter * 0.9995f, pk);
        }
        if (anyClip)
            D.clipHold = (int)(sr * 0.15f);
        else
            D.clipHold = std::max(0, D.clipHold - m);
        clipLit = D.clipHold > 0;
        meterLvl = D.meter;
    }
    (void)noiseLv;
}
} // namespace hm
