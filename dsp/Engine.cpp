/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (HOLYMOLY) */
#include "Engine.h"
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
inline float envSeconds(float v) { return 0.0008f * std::exp(clampf(v, 0.0f, 120.0f) * 0.0955f); }

/* ---------------------------------------------------------------------- the digital waves --- */
/* HOLYMOLY's own 128 single cycles (not the VS's): harmonic recipes - spectra falling off in different ways, formant
 * humps, odd and even series, sync-like sweeps, folded and clipped shapes, a few stepped ones - each normalised and
 * quantised to 12 bits as the VS-style oscillators were. 95 is blank, 96 its own, 97..128 the first 32 again. */
struct Waves {
    float t[NWAVES][WAVE_N + 1];
    Waves()
    {
        uint32_t seed = 0x1234567u;
        for (int w = 0; w < NWAVES; w++) {
            float *d = t[w];
            std::fill(d, d + WAVE_N + 1, 0.0f);
            int k = w >= 96 ? w - 96 : w;     /* (97..128: the first 32) */
            if (w == 94) {                     /* (wave 95: blank) */
                continue;
            }
            for (int i = 0; i < WAVE_N; i++) {
                float ph = (float)i / (float)WAVE_N, v = 0.0f;
                auto H = [&](int n, float a) { v += a * std::sin(2.0f * PI * (float)n * ph); };
                if (w == 95) {                 /* (wave 96: a sine through a bit crusher and a fold) */
                    float s = std::sin(2.0f * PI * ph) * 2.2f;
                    s = s > 1.0f ? 2.0f - s : s < -1.0f ? -2.0f - s : s;
                    v = std::round(s * 6.0f) / 6.0f;
                } else if (k < 8) {            /* spectra falling 1/n^p: from a buzz to a soft tone */
                    float p = 0.6f + 0.25f * (float)k;
                    for (int n = 1; n <= 40; n++) H(n, 1.0f / std::pow((float)n, p));
                } else if (k < 16) {           /* odd harmonics only, falling at different rates */
                    float p = 0.7f + 0.2f * (float)(k - 8);
                    for (int n = 1; n <= 39; n += 2) H(n, 1.0f / std::pow((float)n, p));
                } else if (k < 32) {           /* a formant: a hump of harmonics round a centre */
                    float c = 2.0f + 1.6f * (float)(k - 16), wd = 1.2f + 0.25f * (float)((k - 16) % 4);
                    for (int n = 1; n <= 48; n++) H(n, std::exp(-0.5f * ((float)n - c) * ((float)n - c) / (wd * wd)) + 0.25f / (float)n);
                } else if (k < 44) {           /* two formants (vowel-like) */
                    static const float F[12][2] = {{3, 9}, {4, 11}, {2, 13}, {5, 8}, {3, 15}, {6, 10}, {2, 7}, {4, 17}, {7, 12}, {3, 20}, {5, 14}, {8, 18}};
                    auto &f = F[k - 32];
                    for (int n = 1; n <= 48; n++)
                        H(n, std::exp(-0.5f * ((float)n - f[0]) * ((float)n - f[0]) / 1.4f) + 0.7f * std::exp(-0.5f * ((float)n - f[1]) * ((float)n - f[1]) / 3.0f));
                } else if (k < 56) {           /* sync sweeps: a saw restarted at a higher ratio */
                    float r = 1.5f + 0.5f * (float)(k - 44);
                    v = 2.0f * wrap01(ph * r) - 1.0f;
                    v *= 1.0f - ph * 0.6f;
                } else if (k < 64) {           /* even-weighted: an organ's drawbars */
                    static const int D[8][6] = {{1, 2, 3, 4, 6, 8}, {1, 3, 5, 0, 0, 0}, {1, 2, 4, 8, 0, 0}, {2, 3, 4, 0, 0, 0},
                                                {1, 4, 6, 8, 10, 0}, {1, 2, 0, 0, 0, 0}, {1, 3, 4, 6, 0, 0}, {1, 5, 6, 7, 8, 0}};
                    for (int j = 0; j < 6; j++)
                        if (D[k - 56][j]) H(D[k - 56][j], 1.0f / (1.0f + 0.4f * (float)j));
                } else if (k < 76) {           /* folded sines, ever more folds */
                    float g = 1.0f + 0.6f * (float)(k - 64);
                    v = std::sin(g * std::sin(2.0f * PI * ph));
                } else if (k < 84) {           /* clipped and stepped */
                    float s = std::sin(2.0f * PI * ph) * (1.5f + (float)(k - 76));
                    int steps = 2 + (k - 76);
                    v = std::round(clampf(s, -1.0f, 1.0f) * (float)steps) / (float)steps;
                } else {                       /* harmonic clusters with a fixed random spread (the same every time) */
                    for (int n = 1; n <= 32; n++) {
                        seed = seed * 1664525u + 1013904223u;
                        float a = (float)((seed >> 9) & 1023) / 1023.0f;
                        H(n, a * a / (float)(1 + n / (2 + (k - 84) % 6)));
                    }
                }
                d[i] = v;
            }
            float m = 0.0f, dc = 0.0f;
            for (int i = 0; i < WAVE_N; i++) dc += d[i];
            dc /= (float)WAVE_N;
            for (int i = 0; i < WAVE_N; i++) { d[i] -= dc; m = maxf(m, std::fabs(d[i])); }
            for (int i = 0; i < WAVE_N; i++) d[i] = m > 0.0f ? std::round(d[i] / m * 2047.0f) / 2047.0f : 0.0f;
            d[WAVE_N] = d[0];
        }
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
    float s[4] = {}, y = 0.0f;
    inline float run(float x, float g, float k, bool four, float comp)
    {
        float fb = four ? s[3] : s[1];
        float u = ftanh((x * comp - k * fb) * 0.9f);
        for (int i = 0; i < (four ? 4 : 2); i++) {
            float v = g * (u - s[i]);
            float o = v + s[i];
            s[i] = o + v;
            u = o;
            if (i == 0) u = ftanh(u * 1.05f) * 0.952f;   /* (the first stage a little driven: the analog's warmth) */
        }
        y = u;
        return u;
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
    Env e[3];
    float lfoPh[NLFO] = {}, lfoOut[NLFO] = {}, lfoRnd[NLFO] = {};
    Ladder lp[2];
    Svf2 hp[2][2];
    float cutSm[2] = {-1000.0f, -1000.0f};
    std::vector<float> fbBuf[2];
    int fbW = 0;
    float fbOut[2] = {};
    HalfBand down[2];
    std::vector<float> dly;
    int dW = 0;
    float dTime[NTAP] = {-1, -1, -1}, dfb2 = 0.0f, dOut = 0.0f;
    float gateEnv = 0.0f, gateG = 1.0f;
    float slop[NOSC] = {}, slopT[NOSC] = {};
    float uni = 0.0f;                                 /* its unison detune (semitones) */
    float dst[NMODDST] = {};
    float level = 0.0f, silent = 0.0f;
    uint32_t rnd = 1;
};

struct Engine::Impl {
    Voice v[MAXV];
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
    double tapLast = -1.0;
    std::vector<double> taps;
    float tapBpm = 0.0f;
    int tapFrom = -1;
    bool hostPlaying = false, hostSync = true, hostWasPlaying = false;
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
    programInit(prog);
    d = new Impl();
    waves();
}
Engine::~Engine() { delete d; }

void Engine::prepare(double s)
{
    sr = (float)s;
    d->srOS = sr * (float)OS;
    const int fbN = (int)(d->srOS / 25.0f) + 4, dlN = (int)(sr * 1.02f) + 8;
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
    for (int i = 0; i < MAXV; i++)
        for (int k = 0; k < 2; k++)
            d->v[i].cutSm[k] = -1000.0f;
}
void Engine::setParam(int p, int v)
{
    if (p >= 0 && p < NPARAM)
        prog.p[p] = (int16_t)v;
}
void Engine::setVoices(int n)
{
    n = n <= 4 ? 4 : n <= 8 ? 8 : 16;
    if (n < nVoices)
        for (int i = n; i < MAXV; i++)
            d->v[i].on = d->v[i].gate = false;
    nVoices = n;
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
    const int16_t *P = prog.p;
    const int km = P[P_KEYMODE], group = km / NKEYPRIO;
    d->heldVel[note & 127] = vel;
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
        v.mslide = 0.0f;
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
    const int16_t *P = prog.p;
    const int km = P[P_KEYMODE], group = km / NKEYPRIO;
    d->held.erase(std::remove(d->held.begin(), d->held.end(), note), d->held.end());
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
            d->v[i].mslide = v - 0.5f;               /* (around the knob: the knob itself stays free) */
}
void Engine::allOff()
{
    d->held.clear();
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
static void takeStep(Engine::Impl &d, const int16_t *P)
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
    const int16_t *P = prog.p;
    const Waves &W = waves();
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
    const bool seqOn = running || gatedRun;
    if (followHost && running && !D.hostWasPlaying)
        seqReset();
    D.hostWasPlaying = followHost;

    /* the input: its peak, its envelope (the control signal: the left one) */
    const int inMode = P[P_INMODE];

    /* ---- the voices' fixed values for this block (the knobs) */
    const float keyAmt = (float)P[P_LP_KEY] / 72.0f;
    const bool four = P[P_LP_4POLE] != 0;
    const float noiseLv = (float)P[P_NOISE] * 0.01f, extLv = (float)P[P_EXTIN] * 0.01f;
    const bool expo = P[P_ENVSHAPE] == 0;
    const int hackBits = P[P_HACK], inHackBits = P[P_INHACK];
    const float voiceVol = (float)P[P_VOICE_VOL] * 0.01f;
    const float pwRange = (float)P[P_PWRANGE];
    const float slopAmt = (float)P[P_SLOP] * 2.5f;  /* cents */
    const int xp = P[P_XPOSE];

    for (int at = 0; at < n; at += CH) {
        const int m = std::min(CH, n - at);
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
            const bool usesSeq = seqOn && (autoT || group != KG_POLY ? true : (vi == 0));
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
                switch (P[lfoP(l, LFO_SHAPE)]) {
                case LS_TRI: w = ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph; break;
                case LS_REVSAW: w = 1.0f - 2.0f * ph; break;
                case LS_SAW: w = 2.0f * ph - 1.0f; break;
                case LS_SQUARE: w = ph < 0.5f ? 1.0f : -1.0f; break;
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
            if (usesSeq)
                for (int s = 0; s < NSEQ; s++)
                    if (P[P_SEQ1_DEST + s] != MD_SEQCLOCK)
                        add(P[P_SEQ1_DEST + s], D.seqVal[s]);
            const float press = clampf(D.press + v.mpress, 0.0f, 1.0f);
            auto src = [&](int s) -> float {
                switch (s) {
                case MS_SEQ1: case MS_SEQ2: case MS_SEQ3: case MS_SEQ4: return usesSeq ? D.seqVal[s - MS_SEQ1] * 0.01f : 0.0f;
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
            const float fixedSrc[NFIXED] = {D.mw, press, D.breath, velN, D.foot, D.inPeak, D.inEnv};
            for (int f = 0; f < NFIXED; f++)
                if (P[fixP(f, FIX_AMT)] != 0)
                    add(P[fixP(f, FIX_DST)], fixedSrc[f] * (float)P[fixP(f, FIX_AMT)]);
            const float *M = v.dst;

            /* ---- the pitches (glide each), the levels, the shapes */
            const float bendSemi = D.bendV * pwRange + v.mbend * 48.0f;
            float hz[NOSC], lev[NOSC];
            for (int o = 0; o < NOSC; o++) {
                int gl = P[oscP(o, OSC_GLIDE)];
                float keyN = (xp == 0 || gl >= 200 || v.seqVoice || v.key == -2) ? 60.0f : v.keyNote + (float)(xp - 37);
                float base = (float)P[oscP(o, OSC_FREQ)] + (keyN - 60.0f) + (float)P[oscP(o, OSC_FINE)] * 0.01f;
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
                if (slopAmt > 0.0f) {                 /* OSC SLOP: a slow wander, cents */
                    if (rndF(v.rnd) > 0.96f)
                        v.slopT[o] = rndF(v.rnd) * slopAmt;
                    v.slop[o] += (v.slopT[o] - v.slop[o]) * 0.01f;
                }
                float semi = v.pitch[o] + bendSemi + v.slop[o] * 0.01f + v.uni * (o & 1 ? -1.0f : 1.0f) + tuneSemis
                             + 0.5f * (M[MD_O1_FREQ + o] + M[MD_OALL_FREQ]);
                hz[o] = clampf(hzOf(semi), 1.0f, srOS * 0.45f);
                lev[o] = clampf((float)P[oscP(o, OSC_LEVEL)] + M[MD_O1_LEV + o] + M[MD_OALL_LEV], 0.0f, 100.0f) * 0.01f;
            }
            /* the keyboard's note for the filter (osc 1's glide) */
            const float filtKey = v.pitch[0] - (float)P[oscP(0, OSC_FREQ)];
            int sh1 = P[oscP(0, OSC_SHAPE)], sh2 = P[oscP(1, OSC_SHAPE)];
            float pw1 = sh1 >= 3 ? clampf((float)(sh1 - 3) + M[MD_O1_PW] + M[MD_OALL_PW], 0.0f, 99.0f) / 99.0f : 0.5f;
            float pw2 = sh2 >= 3 ? clampf((float)(sh2 - 3) + M[MD_O2_PW] + M[MD_OALL_PW], 0.0f, 99.0f) / 99.0f : 0.5f;
            int w3 = P[oscP(2, OSC_SHAPE)], w4 = P[oscP(3, OSC_SHAPE)];
            if (P[oscP(2, OSC_SHSEQ)] > 0 && usesSeq) w3 = clampi((int)D.seqVal[P[oscP(2, OSC_SHSEQ)] - 1], 0, 127);
            if (P[oscP(3, OSC_SHSEQ)] > 0 && usesSeq) w4 = clampi((int)D.seqVal[P[oscP(3, OSC_SHSEQ)] - 1], 0, 127);
            const float *t3 = W.t[clampi(w3, 0, 127)], *t4 = W.t[clampi(w4, 0, 127)];
            const float fm3 = clampf((float)P[oscP(2, OSC_FM)] + M[MD_FM43], 0.0f, 100.0f) * 0.03f;
            const float fm4 = clampf((float)P[oscP(3, OSC_FM)] + M[MD_FM34], 0.0f, 100.0f) * 0.03f;
            const float rm3 = clampf((float)P[oscP(2, OSC_RING)] + M[MD_RM43], 0.0f, 100.0f) * 0.01f;
            const float rm4 = clampf((float)P[oscP(3, OSC_RING)] + M[MD_RM34], 0.0f, 100.0f) * 0.01f;
            const float nLv = clampf((float)P[P_NOISE] + M[MD_NOISE], 0.0f, 100.0f) * 0.01f;
            const float eLv = clampf((float)P[P_EXTIN] + M[MD_EXTIN], 0.0f, 100.0f) * 0.01f;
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
                float ta = envSeconds(es[k].a), td = envSeconds(es[k].dcy), tr = envSeconds(es[k].r);
                if (expo) {
                    ec[k][0] = 1.0f - std::exp(-1.0f / (ta * 0.45f * srOS));
                    ec[k][1] = 1.0f - std::exp(-1.0f / (td * 0.25f * srOS));
                    ec[k][2] = 1.0f - std::exp(-1.0f / (tr * 0.25f * srOS));
                } else {
                    ec[k][0] = 1.0f / (ta * srOS);
                    ec[k][1] = 1.0f / (td * srOS);
                    ec[k][2] = 1.0f / (tr * srOS);
                }
            }

            /* ---- the filters' cutoff (semitones), smoothed (the knob's steps not heard) */
            const float envAmt = clampf((float)P[P_LP_ENV] + M[MD_E1_AMT] + M[MD_EALL_AMT], -99.0f, 99.0f);
            const float split = clampf((float)P[P_LP_SPLIT] + M[MD_LPSPLIT], 0.0f, 100.0f) * 0.24f;
            float cutBase = (float)P[P_LP_FREQ] + M[MD_LP] + filtKey * keyAmt + v.mslide * 80.0f - 29.0f;
            float cutT[2] = {cutBase + split + M[MD_LEFT_LP], cutBase - split + M[MD_RIGHT_LP]};
            for (int c = 0; c < 2; c++) {
                if (v.cutSm[c] < -900.0f)
                    v.cutSm[c] = cutT[c];
                v.cutSm[c] += (cutT[c] - v.cutSm[c]) * 0.35f;
            }
            const float res = clampf((float)P[P_LP_RES] + M[MD_RES], 0.0f, 100.0f) * 0.01f;
            float kRes[2] = {clampf(res + M[MD_LEFT_RES] * 0.01f, 0.0f, 1.0f), clampf(res + M[MD_RIGHT_RES] * 0.01f, 0.0f, 1.0f)};
            for (float &k : kRes)
                k = four ? k * 4.15f : k * 1.9f;
            const float audioMod = (float)P[P_LP_AUDIO] * 0.01f * 36.0f;
            const float vcaLv = clampf((float)P[P_VCA_LEVEL] + M[MD_VCA], 0.0f, 100.0f) * 0.01f;
            const float vcaEnv = clampf((float)P[P_VCA_ENV] + M[MD_E2_AMT] + M[MD_EALL_AMT], 0.0f, 100.0f) * 0.01f;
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
            const float hpV = clampf((float)P[P_HP_FREQ] + M[MD_HP], 0.0f, 99.0f);
            const bool hpPre = P[P_HP_PRE] != 0, hpOn = hpV > 0.5f;
            const float hpG = hpOn ? std::tan(PI * minf(20.0f * std::pow(800.0f, hpV / 99.0f), srOS * 0.45f) / srOS) : 0.0f;
            const float fbSemi = 24.0f + (float)P[P_FB_FREQ] + 0.5f * M[MD_FB_FREQ];
            const float fbLen = clampf(srOS / hzOf(fbSemi), 2.0f, (float)v.fbBuf[0].size() - 3.0f);
            const float fbG = clampf((float)P[P_FB_LEVEL] + M[MD_FB_AMT], 0.0f, 100.0f) * 0.0105f;
            const bool grunge = P[P_FB_GRUNGE] != 0;
            const float dist = clampf((float)P[P_DIST] + (P[P_DIST] > 1 ? M[MD_DIST] : 0.0f), 0.0f, 99.0f);
            const bool distPre = P[P_DIST_PRE] != 0;
            const float dfb1 = clampf((float)P[P_DFB1] + M[MD_DFB1], 0.0f, 100.0f) * 0.0095f;
            const float dfb2 = clampf((float)P[P_DFB2] + M[MD_DFB2], 0.0f, 100.0f) * 0.0095f;
            float tapLen[NTAP], tapAmt[NTAP];
            for (int t = 0; t < NTAP; t++) {
                int tv = P[tapP(t, TAP_TIME)];
                float secsT;
                if (tv > 150) {
                    secsT = D.stepSeconds * SYNC_STEPS[clampi(tv - 151, 0, 15)];
                    while (secsT > 1.0f)
                        secsT *= 0.5f;
                } else {
                    float f = clampf((float)tv + M[MD_D1_TIME + t] + M[MD_DALL_TIME], 0.0f, 150.0f);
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
                tapAmt[t] = clampf((float)P[tapP(t, TAP_AMT)] + M[MD_D1_AMT + t] + M[MD_DALL_AMT], 0.0f, 100.0f) * 0.01f;
            }

            /* ---- the voice, sample by sample */
            const float inc1 = hz[0] / srOS, inc2 = hz[1] / srOS, inc3 = hz[2] / srOS, inc4 = hz[3] / srOS;
            const bool sync = P[P_SYNC] != 0;
            const bool sawish1 = sh1 == 0 || sh1 == 2;
            float peak = 0.0f, gCut[2] = {0.1f, 0.1f};
            const int fbN = (int)v.fbBuf[0].size(), dlN = (int)v.dly.size();
            for (int i = 0; i < m; i++) {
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
                        int q = 1 << inHackBits;
                        extL = std::floor(extL * 32767.0f / (float)q) * (float)q / 32767.0f;
                        extR = std::floor(extR * 32767.0f / (float)q) * (float)q / 32767.0f;
                    }
                }
                float os[2][OS];
                for (int k = 0; k < OS; k++) {
                    /* the envelopes */
                    for (int e = 0; e < 3; e++) {
                        Env &E = v.e[e];
                        switch (E.st) {
                        case 1:
                            E.t += 1.0f / srOS;
                            if (E.t >= es[e].dl) E.st = 2;
                            break;
                        case 2:
                            if (expo) { E.v += (1.25f - E.v) * ec[e][0]; } else E.v += ec[e][0];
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
                    /* the oscillators: 2 resets 1 (sync) */
                    float p2 = v.ph[1] + inc2;
                    bool wrap2 = p2 >= 1.0f;
                    if (wrap2) p2 -= 1.0f;
                    float o2 = 0.0f;
                    switch (sh2) {
                    case 0: o2 = 2.0f * p2 - 1.0f - polyBlep(p2, inc2); break;
                    case 1: o2 = p2 < 0.5f ? 4.0f * p2 - 1.0f : 3.0f - 4.0f * p2; break;
                    case 2: o2 = 0.5f * (2.0f * p2 - 1.0f - polyBlep(p2, inc2)) + 0.5f * (p2 < 0.5f ? 4.0f * p2 - 1.0f : 3.0f - 4.0f * p2); break;
                    default:
                        o2 = (p2 < pw2 ? 1.0f : -1.0f) + polyBlep(p2, inc2) - polyBlep(wrap01(p2 - pw2 + 1.0f), inc2);
                        o2 -= 2.0f * pw2 - 1.0f;
                        if (pw2 <= 0.0f || pw2 >= 1.0f) o2 = 0.0f;
                        break;
                    }
                    v.ph[1] = p2;
                    float p1 = v.ph[0] + inc1;
                    if (p1 >= 1.0f) p1 -= 1.0f;
                    float jump = 0.0f;
                    if (sync && wrap2) {
                        float frac = p2 / inc2;            /* (how long ago osc 2 came round) */
                        float before = p1;
                        p1 = wrap01(frac * inc1);
                        if (sawish1) jump = (2.0f * before - 1.0f) - (2.0f * p1 - 1.0f);
                    }
                    float o1 = 0.0f;
                    switch (sh1) {
                    case 0: o1 = 2.0f * p1 - 1.0f - (sync ? 0.0f : polyBlep(p1, inc1)); break;
                    case 1: o1 = p1 < 0.5f ? 4.0f * p1 - 1.0f : 3.0f - 4.0f * p1; break;
                    case 2: o1 = 0.5f * (2.0f * p1 - 1.0f - (sync ? 0.0f : polyBlep(p1, inc1))) + 0.5f * (p1 < 0.5f ? 4.0f * p1 - 1.0f : 3.0f - 4.0f * p1); break;
                    default:
                        o1 = (p1 < pw1 ? 1.0f : -1.0f) + polyBlep(p1, inc1) - polyBlep(wrap01(p1 - pw1 + 1.0f), inc1);
                        o1 -= 2.0f * pw1 - 1.0f;
                        if (pw1 <= 0.0f || pw1 >= 1.0f) o1 = 0.0f;
                        break;
                    }
                    (void)jump;
                    v.ph[0] = p1;
                    /* the digital pair: FM each way, read without smoothing (the VS's grit up high) */
                    float p3 = v.ph[2] + inc3 * (1.0f + fm3 * v.out4), p4 = v.ph[3] + inc4 * (1.0f + fm4 * v.out3);
                    p3 = wrap01(p3);
                    p4 = wrap01(p4);
                    v.ph[2] = p3;
                    v.ph[3] = p4;
                    auto rd = [](const float *t, float p) {
                        float x = p * (float)WAVE_N;
                        int i0 = (int)x;
                        float f = x - (float)i0;
                        return t[i0] + f * (t[i0 + 1] - t[i0]);
                    };
                    float o3 = rd(t3, p3), o4 = rd(t4, p4);
                    float r3 = o3 * o4;
                    v.out3 = o3;
                    v.out4 = o4;
                    v.lastO1 = o1;
                    v.lastO2 = o2;
                    float nz = rndF(D.noise) * 0.7f;
                    /* the mix into the two filters: left 1 and 3, right 2 and 4; noise both; the input; feedback */
                    float xL = o1 * lev[0] + o3 * lev[2] + r3 * rm3 + nz * nLv + v.fbOut[0] + v.dfb2;
                    float xR = o2 * lev[1] + o4 * lev[3] + r3 * rm4 + nz * nLv + v.fbOut[1] + v.dfb2;
                    float eL = extL * eLv, eR = extR * eLv;
                    if (hpPre && hpOn) {
                        eL = v.hp[0][1].hp(v.hp[0][0].hp(eL, hpG, 1.84f), hpG, 0.765f);
                        eR = v.hp[1][1].hp(v.hp[1][0].hp(eR, hpG, 1.84f), hpG, 0.765f);
                    }
                    if (distPre && dist > 0.5f) {
                        float dr = 1.0f + dist * dist * 0.004f;
                        eL = ftanh(eL * dr);
                        eR = ftanh(eR * dr);
                    }
                    xL += eL;
                    xR += eR;
                    peak = maxf(peak, maxf(std::fabs(xL), std::fabs(xR)));
                    /* the filters */
                    float env1 = v.e[0].v * velF;
                    float y[2];
                    /* (the cutoff's coefficient: every sample with AUDIO MOD, else every fourth - the envelope moves
                       smoothly at this rate) */
                    const bool fresh = audioMod > 0.0f || ((i * OS + k) & 3) == 0;
                    for (int c = 0; c < 2; c++) {
                        if (fresh) {
                            float semi = v.cutSm[c] + env1 * envAmt * 1.3f + (c ? o2 : o1) * audioMod;
                            float fc = clampf(fastHz(semi), 8.0f, srOS * 0.42f);
                            float x = PI * fc / srOS, x2 = x * x;
                            float wc = x * (15.0f - x2) / (15.0f - 6.0f * x2);   /* (tan, Pade: close enough below 0.42 of the rate) */
                            gCut[c] = wc / (1.0f + wc);
                        }
                        float comp = 1.0f + kRes[c] * (four ? 0.35f : 0.2f);
                        y[c] = v.lp[c].run(c ? xR : xL, gCut[c], kRes[c], four, comp);
                    }
                    /* the amplifier, OUTPUT PAN */
                    float amp = clampf(vcaLv + v.e[1].v * vcaEnv * velA, 0.0f, 1.0f);
                    float aL = y[0] * amp, aR = y[1] * amp;
                    float sL = aL * lL + aR * rL, sR = aL * lR + aR * rR;
                    /* the high pass (post) */
                    if (!hpPre && hpOn) {
                        sL = v.hp[0][1].hp(v.hp[0][0].hp(sL, hpG, 1.84f), hpG, 0.765f);
                        sR = v.hp[1][1].hp(v.hp[1][0].hp(sR, hpG, 1.84f), hpG, 0.765f);
                    }
                    /* the tuned feedback: a delay a side, tuned, back into the filter */
                    {
                        v.fbBuf[0][(size_t)v.fbW] = sL;
                        v.fbBuf[1][(size_t)v.fbW] = sR;
                        float rp = (float)v.fbW - fbLen;
                        if (rp < 0.0f) rp += (float)fbN;
                        int r0 = (int)rp;
                        float fr = rp - (float)r0;
                        int r1 = r0 + 1 >= fbN ? 0 : r0 + 1;
                        for (int c = 0; c < 2; c++) {
                            float s = v.fbBuf[c][(size_t)r0] + fr * (v.fbBuf[c][(size_t)r1] - v.fbBuf[c][(size_t)r0]);
                            v.fbOut[c] = grunge ? clampf(s * fbG * 1.35f, -1.6f, 1.6f) : ftanh(s * fbG);
                        }
                        v.fbW = v.fbW + 1 >= fbN ? 0 : v.fbW + 1;
                    }
                    os[0][k] = sL;
                    os[1][k] = sR;
                }
                /* down to the host's rate */
                float bL = v.down[0].down(os[0][0], os[0][1]), bR = v.down[1].down(os[1][0], os[1][1]);
                /* the distortion (post), its noise gate */
                if (!distPre && dist > 0.5f) {
                    float lvl = std::fabs(bL);
                    v.gateEnv = lvl > v.gateEnv ? lvl : v.gateEnv * 0.9995f;
                    float gt = v.gateEnv > 0.0015f ? 1.0f : 0.0f;
                    v.gateG += (gt - v.gateG) * (gt > v.gateG ? 0.5f : 0.004f);
                    if (dist > 1.5f) {
                        float dr = 1.0f + dist * dist * 0.004f, cmp = 1.0f / (1.0f + dist * 0.012f);
                        bL = (ftanh(bL * dr + 0.08f) - ftanh(0.08f)) * cmp;
                        bR = (ftanh(bR * dr + 0.08f) - ftanh(0.08f)) * cmp;
                    }
                    bL *= v.gateG;
                    bR *= v.gateG;
                }
                /* the delay: the two sides mixed in, three taps, feedback 1 into itself, 2 into the filter */
                {
                    float dIn = 0.5f * (bL + bR) + v.dOut * dfb1;
                    v.dly[(size_t)v.dW] = ftanh(dIn);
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
                /* OUTPUT HACK: the low bits cut away */
                if (hackBits > 0) {
                    int q = 1 << hackBits;
                    bL = std::floor(clampf(bL, -1.0f, 1.0f) * 32767.0f / (float)q) * (float)q / 32767.0f;
                    bR = std::floor(clampf(bR, -1.0f, 1.0f) * 32767.0f / (float)q) * (float)q / 32767.0f;
                }
                outL[i] += bL * voiceVol;
                outR[i] += bR * voiceVol;
            }
            if (peak > 1.0f)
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

        /* ---- the output: the voices' sum, the guard (no NaN, no DC, a limit at -3 dBFS, the shrill highs tamed) */
        for (int i = 0; i < m; i++) {
            float l = outL[i] * 0.32f, r = outR[i] * 0.32f;   /* (four voices of a full patch reach about -6 dBFS) */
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
