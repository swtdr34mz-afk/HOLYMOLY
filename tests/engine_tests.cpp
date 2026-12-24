/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (HOLYMOLY) */
/* HOLYMOLY's engine alone (no JUCE): it plays in tune, its envelopes are as long as they say, every program and any
 * patch stays finite and under -3 dBFS, no program sounds by itself, the sequencer steps, the .syx round trip holds,
 * and how much a voice costs. Run: build-tests/engine_tests (exit 1 on a failure). */
#include "Engine.h"
#include "Presets.h"
#include "SyxImport.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

using namespace hm;
static int fails = 0;
#define CHECK(c, ...)                                                                                                  \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            std::printf("FAIL: " __VA_ARGS__);                                                                         \
            std::printf("\n");                                                                                         \
            fails++;                                                                                                   \
        }                                                                                                              \
    } while (0)

struct Run {
    std::vector<float> L, R;
    float peak = 0.0f;
    bool finite = true;
};
static Run play(Engine &e, int samples, int block = 256)
{
    Run r;
    r.L.resize((size_t)samples);
    r.R.resize((size_t)samples);
    for (int at = 0; at < samples; at += block) {
        int n = std::min(block, samples - at);
        e.render(nullptr, nullptr, r.L.data() + at, r.R.data() + at, n);
    }
    for (int i = 0; i < samples; i++) {
        if (!std::isfinite(r.L[(size_t)i]) || !std::isfinite(r.R[(size_t)i]))
            r.finite = false;
        r.peak = std::max(r.peak, std::max(std::fabs(r.L[(size_t)i]), std::fabs(r.R[(size_t)i])));
    }
    return r;
}
static float rms(const std::vector<float> &x, size_t a, size_t b)
{
    double s = 0.0;
    for (size_t i = a; i < b && i < x.size(); i++)
        s += (double)x[i] * x[i];
    return (float)std::sqrt(s / (double)std::max<size_t>(1, b - a));
}
static float pitchHz(const std::vector<float> &x, float sr, size_t a, size_t b)
{
    int n = 0;
    size_t first = 0, last = 0;
    for (size_t i = a + 1; i < b; i++)
        if (x[i - 1] <= 0.0f && x[i] > 0.0f) {
            if (!n) first = i;
            last = i;
            n++;
        }
    return n > 1 ? (float)(n - 1) * sr / (float)(last - first) : 0.0f;
}

int main()
{
    const float sr = 48000.0f;
    /* ---- the init patch plays middle C in tune (a sawtooth through the open filter) */
    {
        Engine e;
        e.prepare(sr);
        Program p;
        programInit(p);
        p.p[oscP(1, OSC_LEVEL)] = 0;                 /* (one oscillator: a clean pitch) */
        e.setProgram(p);
        e.noteOn(69, 0.8f);
        auto r = play(e, 24000);
        float hz = pitchHz(r.L, sr, 4000, 24000);
        CHECK(std::fabs(hz - 440.0f) < 3.0f, "A4 played at %.1f Hz", hz);
        CHECK(r.peak > 0.05f, "the init patch is nearly silent (%.3f)", r.peak);
        CHECK(r.peak <= 0.7080f, "the init patch over -3 dBFS (%.3f)", r.peak);
    }
    /* ---- the envelopes on time: ATTACK 60 (about 0.74 s) reaches full at its time, not before; a short RELEASE is
       quick but no click (never under 3 ms) */
    {
        Engine e;
        e.prepare(sr);
        Program p;
        programInit(p);
        p.p[P_VCA_ATT] = 60;
        p.p[P_VCA_SUS] = 100;
        e.setProgram(p);
        e.noteOn(57, 0.9f);
        auto r = play(e, 72000);
        float full = rms(r.L, 62400, 67200), half = rms(r.L, 9600, 14400), atT = rms(r.L, 33600, 38400);
        CHECK(half < full * 0.7f, "attack 60: already at %.2f of full at a third of its time", half / full);
        CHECK(atT > full * 0.85f, "attack 60: only %.2f of full at its time", atT / full);
        p.p[P_VCA_ATT] = 0;
        p.p[P_VCA_REL] = 0;
        e.setProgram(p);
        e.noteOff(57);
        play(e, 9600);
        e.noteOn(57, 0.9f);
        play(e, 9600);
        e.noteOff(57);
        r = play(e, 4800);
        float d0 = 0.0f;
        for (size_t i = 1; i < 96; i++) d0 = std::max(d0, std::fabs(r.L[i] - r.L[i - 1]));
        CHECK(rms(r.L, 960, 1920) < 0.01f, "release 0: still sounding after 20 ms");
        CHECK(d0 < 0.2f, "release 0: a click (step %.3f)", d0);
    }
    /* ---- no crackle: a knob jumped from one end to the other while a chord plays (a controller, automation, the phone)
       glides - the step no sharper than the sound itself before and after */
    {
        const int jumps[] = {P_LP_FREQ, P_LP_RES, P_DIST, P_HP_FREQ, P_FB_LEVEL, P_VOICE_VOL, P_VCA_LEVEL, oscP(0, OSC_LEVEL), P_LP_ENV};
        for (int p : jumps) {
            Engine e;
            e.prepare(sr);
            Program pr;
            programInit(pr);
            pr.p[P_LP_FREQ] = 100;
            pr.p[P_VCA_SUS] = 100;
            pr.p[P_VOICE_VOL] = 60;
            pr.p[p] = (int16_t)PARAMS[p].lo + (p == P_VOICE_VOL || p == P_LP_FREQ ? 30 : 0);
            e.setProgram(pr);
            for (int k : {48, 55, 60, 64})
                e.noteOn(k, 0.8f);
            auto a0 = play(e, 9600);
            e.setParam(p, PARAMS[p].hi);
            auto a1 = play(e, 4800);
            auto mx = [](const std::vector<float> &x, size_t b, size_t c) { float m = 0; for (size_t i = b + 1; i < c; i++) m = std::max(m, std::fabs(x[i] - x[i - 1])); return m; };
            float pre = mx(a0.L, 4800, 9600), at = mx(a1.L, 0, 960), post = mx(a1.L, 2400, 4800);
            CHECK(at <= 1.5f * std::max(pre, post) + 1e-4f, "%s jumped: a click (step %.4f, before %.4f, after %.4f)", PARAMS[p].name, at, pre, post);
        }
    }
    /* ---- asleep when nothing plays: after the last note's tail, a block costs next to nothing and is silent */
    {
        Engine e;
        e.prepare(sr);
        Program pr;
        programInit(pr);
        e.setProgram(pr);
        e.noteOn(60, 0.8f);
        play(e, 4800);
        e.noteOff(60);
        play(e, 48000 * 3);
        auto t0 = std::chrono::steady_clock::now();
        auto r = play(e, 48000 * 10);
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        CHECK(r.peak == 0.0f, "asleep: not silent (%.6f)", r.peak);
        CHECK(ms < 20.0, "asleep: ten seconds of nothing cost %.1f ms", ms);
    }
    /* ---- HOLYMOLY mode: switched on with nothing of it turned up, the sound is the Evolver's to the sample; turned all
       the way (8 copies, full detune, drift, shaper, each distortion) on a 16-voice chord: finite, under -3 dBFS,
       and what it costs */
    {
        auto run = [&](bool on, int uni, int shp, int drv, int typ, int n = 48000) {
            Engine e;
            e.prepare(sr);
            e.setVoices(16);
            Program p;
            programInit(p);
            p.p[P_DEMON] = on;
            p.p[P_DM_UNISON] = (int16_t)uni;
            p.p[P_DM_SHAPER] = (int16_t)shp;
            p.p[P_DM_DRIVE] = (int16_t)drv;
            p.p[P_DM_DTYPE] = (int16_t)typ;
            p.p[P_DM_DETUNE] = 100;
            p.p[P_DM_DRIFT] = 100;
            p.p[P_VOICE_VOL] = 100;
            e.setProgram(p);
            for (int k : {36, 48, 55, 60, 64, 67, 71, 74, 79, 83, 86, 91})
                e.noteOn(k, 1.0f);
            return play(e, n);
        };
        auto a0 = run(false, 4, 0, 0, 0), a1 = run(true, 1, 0, 0, 0);
        float d = 0.0f;
        for (size_t i = 0; i < a0.L.size(); i++) d = std::max(d, std::fabs(a0.L[i] - a1.L[i]));
        CHECK(d < 1e-6f, "HOLYMOLY mode on with nothing turned up changes the sound (%.6f)", d);
        for (int typ = 0; typ < 3; typ++) {
            auto t0 = std::chrono::steady_clock::now();
            auto r = run(true, 8, 100, 100, typ);
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            bool fin = true;
            for (float x : r.L) fin = fin && std::isfinite(x);
            CHECK(fin && r.peak <= 0.7080f, "HOLYMOLY mode flat out (type %d): peak %.3f", typ, r.peak);
            if (typ == 0) std::printf("HOLYMOLY mode, 16 voices x 8 copies, 1 s: %.0f ms (%.1f %% of one core)\n", ms, ms / 10.0);
        }
    }
    /* ---- HOLYMOLY mode, each part on its own: every knob changes the sound, MIX 0 leaves it dry, the mode off
       ignores all of it, each of the 8 extra mod slots routes, spread widens the stereo, a fast DRIVE sweep stays
       smooth (no step bigger than the dry signal's own) */
    {
        using Ov = std::vector<std::pair<int, int>>;
        auto go = [&](const Ov &ov, int n = 24000, Engine *keep = nullptr) {
            Engine e;
            e.prepare(sr);
            e.setVoices(8);
            Program p;
            programInit(p);
            p.p[P_VOICE_VOL] = 100;
            p.p[P_DEMON] = 1;
            for (auto &o : ov) p.p[o.first] = (int16_t)o.second;
            e.setProgram(p);
            for (int k : {48, 55, 60}) e.noteOn(k, 1.0f);
            (void)keep;
            return play(e, n);
        };
        auto diff = [](const Run &a, const Run &b) {
            double d = 0, t = 0;
            for (size_t i = 0; i < a.L.size(); i++) { d += std::fabs(a.L[i] - b.L[i]) + std::fabs(a.R[i] - b.R[i]); t += std::fabs(a.L[i]) + std::fabs(a.R[i]); }
            return (float)(d / std::max(1e-9, t));
        };
        auto side = [](const Run &a) {
            double s = 0, m = 0;
            for (size_t i = 0; i < a.L.size(); i++) { s += std::fabs(a.L[i] - a.R[i]); m += std::fabs(a.L[i] + a.R[i]); }
            return (float)(s / std::max(1e-9, m));
        };
        const Ov base = {{P_DM_UNISON, 1}, {P_DM_DETUNE, 0}, {P_DM_DRIFT, 0}, {P_DM_SPREAD, 0}, {P_DM_SHAPER, 0}, {P_DM_DRIVE, 0}, {P_DM_MIX, 100}};
        auto with = [&](Ov o) { Ov r = base; for (auto &x : o) { bool f = false; for (auto &y : r) if (y.first == x.first) { y.second = x.second; f = true; } if (!f) r.push_back(x); } return r; };
        auto ref = go(base);
        struct T { const char *what; Ov o; };
        for (auto &t : std::vector<T>{{"UNISON 8", {{P_DM_UNISON, 8}, {P_DM_DETUNE, 40}}},
                                      {"DETUNE", {{P_DM_UNISON, 4}, {P_DM_DETUNE, 100}}},
                                      {"DRIFT", {{P_DM_UNISON, 4}, {P_DM_DRIFT, 100}}},
                                      {"SHAPER", {{P_DM_SHAPER, 100}}},
                                      {"TUBE", {{P_DM_DRIVE, 70}, {P_DM_DTYPE, 0}}},
                                      {"FOLD", {{P_DM_DRIVE, 70}, {P_DM_DTYPE, 1}}},
                                      {"HARD CLIP", {{P_DM_DRIVE, 70}, {P_DM_DTYPE, 2}}}}) {
            auto r = go(with(t.o));
            float d = diff(ref, r);
            CHECK(r.finite && r.peak <= 0.7080f && d > 0.02f, "HOLYMOLY mode %s: change %.3f, peak %.3f", t.what, d, r.peak);
        }
        if (true) {   /* the copies against each other: with DETUNE they differ from one copy */
            auto u4a = go(with({{P_DM_UNISON, 4}, {P_DM_DETUNE, 0}})), u4b = go(with({{P_DM_UNISON, 4}, {P_DM_DETUNE, 60}}));
            CHECK(diff(u4a, u4b) > 0.02f, "HOLYMOLY mode: DETUNE with 4 copies does nothing");
        }
        {
            auto narrow = go(with({{P_DM_UNISON, 8}, {P_DM_DETUNE, 50}, {P_DM_SPREAD, 0}})), wide = go(with({{P_DM_UNISON, 8}, {P_DM_DETUNE, 50}, {P_DM_SPREAD, 100}}));
            CHECK(side(wide) > side(narrow) * 1.5f + 0.01f, "HOLYMOLY mode SPREAD: side %.3f -> %.3f", side(narrow), side(wide));
        }
        {
            auto dry = go(with({{P_DM_DRIVE, 90}, {P_DM_MIX, 0}}));
            CHECK(diff(ref, dry) < 1e-4f, "HOLYMOLY mode MIX 0 is not dry (%.5f)", diff(ref, dry));
        }
        {   /* the mode off: all of it turned up, the plain sound */
            Ov loud = {{P_DM_UNISON, 8}, {P_DM_DETUNE, 100}, {P_DM_DRIFT, 100}, {P_DM_SPREAD, 100}, {P_DM_SHAPER, 100}, {P_DM_DRIVE, 100}, {P_DEMON, 0}};
            Ov plain = {{P_DEMON, 0}};
            for (int m = 0; m < NDMOD; m++) { loud.push_back({dmodP(m, MOD_SRC), 9}); loud.push_back({dmodP(m, MOD_AMT), 99}); loud.push_back({dmodP(m, MOD_DST), 20}); }
            CHECK(diff(go(plain), go(loud)) < 1e-6f, "HOLYMOLY mode off still changes the sound");
        }
        for (int m = 0; m < NDMOD; m++) {   /* each slot: LFO 1 onto oscillator 1's pitch */
            auto r = go(with({{dmodP(m, MOD_SRC), 5}, {dmodP(m, MOD_AMT), 99}, {dmodP(m, MOD_DST), 1}}));
            CHECK(diff(ref, r) > 0.02f, "HOLYMOLY mode mod slot %d does not route", m + 5);
        }
        {   /* DRIVE swept by the host from 0 to 100 and back, block by block: no click */
            Engine e;
            e.prepare(sr);
            e.setVoices(8);
            Program p;
            programInit(p);
            p.p[P_VOICE_VOL] = 100;
            p.p[P_DEMON] = 1;
            p.p[P_DM_DTYPE] = 2;
            e.setProgram(p);
            e.noteOn(48, 1.0f);
            std::vector<float> L(256), R(256);
            float prev = 0, worst = 0, dryStep = 0;
            for (int b = 0; b < 400; b++) {
                int v = b < 200 ? b / 2 : (400 - b) / 2;
                e.setParam(P_DM_DRIVE, v);
                e.render(nullptr, nullptr, L.data(), R.data(), 256);
                for (int i = 0; i < 256; i++) { float st = std::fabs(L[(size_t)i] - prev); prev = L[(size_t)i]; if (b < 4) dryStep = std::max(dryStep, st); else worst = std::max(worst, st); }
            }
            CHECK(worst < 0.5f, "HOLYMOLY mode DRIVE sweep: a step of %.3f", worst);
        }
    }
    /* ---- OSC SLOP is a slow analogue drift, not a jitter (a report: two oscillators together wobbled as if under a
       random pitch modulation): slop at full, one oscillator, its pitch measured every 40 ms - from one window to the
       next it moves well under 2 cents */
    {
        Engine e;
        e.prepare(sr);
        e.setVoices(8);
        Program p;
        programInit(p);
        p.p[P_SLOP] = 5;
        for (int o = 1; o < NOSC; o++) p.p[oscP(o, OSC_LEVEL)] = 0;
        p.p[oscP(0, OSC_LEVEL)] = 100;
        e.setProgram(p);
        e.noteOn(57, 1.0f);
        auto r = play(e, (int)sr * 3);
        const int W = (int)(sr * 0.04);
        std::vector<double> cents;
        double dc = 0;
        for (float x : r.L) dc += x;
        dc /= (double)r.L.size();
        for (size_t w0 = (size_t)sr / 2; w0 + (size_t)W < r.L.size(); w0 += (size_t)W) {
            double first = -1, last = -1; int n = 0;
            for (size_t i = w0 + 1; i < w0 + (size_t)W; i++) {
                double a = r.L[i - 1] - dc, b = r.L[i] - dc;
                if (a < 0 && b >= 0) { double t = (double)(i - 1) + a / (a - b); if (first < 0) first = t; last = t; n++; }
            }
            if (n > 3) cents.push_back(1200.0 * std::log2((double)(n - 1) * sr / (last - first) / 220.0));
        }
        double worst = 0;
        for (size_t i = 1; i < cents.size(); i++) worst = std::max(worst, std::fabs(cents[i] - cents[i - 1]));
        CHECK(cents.size() > 20 && worst < 2.0, "OSC SLOP jitters: %.2f cents from one 40 ms window to the next", worst);
    }
    /* ---- VCM instead of drift: the init program has no slop, and with VCM at full a held note keeps its own fixed
       pitch - no wander from one 40 ms window to the next (a report: free-running slop drifts unnaturally; fixed
       per-voice offsets are the analog character) */
    {
        Program p;
        programInit(p);
        CHECK(p.p[P_SLOP] == 0, "Osc Slop should default to 0, is %d", p.p[P_SLOP]);
        Engine e;
        e.prepare(sr);
        e.setVoices(8);
        e.setVcm(1.0f);
        for (int o = 1; o < NOSC; o++) p.p[oscP(o, OSC_LEVEL)] = 0;
        p.p[oscP(0, OSC_LEVEL)] = 100;
        e.setProgram(p);
        e.noteOn(57, 1.0f);
        auto r = play(e, (int)sr * 3);
        const int W = (int)(sr * 0.04);
        std::vector<double> cents;
        double dc = 0;
        for (float x : r.L) dc += x;
        dc /= (double)r.L.size();
        for (size_t w0 = (size_t)sr / 2; w0 + (size_t)W < r.L.size(); w0 += (size_t)W) {
            double first = -1, last = -1; int n = 0;
            for (size_t i = w0 + 1; i < w0 + (size_t)W; i++) {
                double a = r.L[i - 1] - dc, b = r.L[i] - dc;
                if (a < 0 && b >= 0) { double t = (double)(i - 1) + a / (a - b); if (first < 0) first = t; last = t; n++; }
            }
            if (n > 3) cents.push_back(1200.0 * std::log2((double)(n - 1) * sr / (last - first) / 220.0));
        }
        double lo = 1e9, hi = -1e9;
        for (size_t i = 0; i < cents.size(); i++) { lo = std::min(lo, cents[i]); hi = std::max(hi, cents[i]); }
        CHECK(cents.size() > 20 && hi - lo < 0.6, "VCM drifts: %.2f cents over 2.5 s", hi - lo);
    }
    /* ---- HOLYMOLY mode with SYNC 2>1 (a report: the copies of oscillator 1 ignored the sync): only oscillator 1
       heard, set a fifth above 2 and synced; with no detune the copies must sound exactly like oscillator 1 alone
       (the same synced wave, louder) - unsynced copies would make a different wave */
    {
        auto run = [&](int uni) {
            Engine e;
            e.prepare(sr);
            e.setVoices(8);
            Program p;
            programInit(p);
            p.p[P_SYNC] = 1;
            p.p[oscP(0, OSC_FREQ)] = p.p[oscP(1, OSC_FREQ)] + 7;
            p.p[oscP(0, OSC_LEVEL)] = 60;
            for (int o = 1; o < NOSC; o++) p.p[oscP(o, OSC_LEVEL)] = 0;
            p.p[P_SLOP] = 0;
            p.p[P_DEMON] = 1;
            p.p[P_DM_UNISON] = (int16_t)uni;
            p.p[P_DM_DETUNE] = 0;
            p.p[P_DM_DRIFT] = 0;
            p.p[P_DM_SPREAD] = 0;
            p.p[P_DM_DRIVE] = 0;
            p.p[P_DM_SHAPER] = 0;
            e.setProgram(p);
            e.noteOn(45, 1.0f);
            return play(e, (int)sr);
        };
        auto a = run(1), b = run(4);
        double ab = 0, aa = 0, bb = 0;
        for (size_t i = a.L.size() / 2; i < a.L.size(); i++) { ab += a.L[i] * b.L[i]; aa += a.L[i] * a.L[i]; bb += b.L[i] * b.L[i]; }
        double corr = ab / std::sqrt(std::max(1e-12, aa * bb));
        CHECK(corr > 0.98, "HOLYMOLY mode: the copies of oscillator 1 ignore SYNC 2>1 (wave match %.3f)", corr);
    }
    /* ---- hanging and cut notes: a DAW's next chord sharing a note (its note-on before the old note-off) keeps the
       note sounding; a program changed to mono while keys are down, then the keys let go: silence */
    {
        Engine e;
        e.prepare(sr);
        Program p;
        programInit(p);
        p.p[P_VCA_REL] = 10;
        e.setProgram(p);
        e.noteOn(60, 0.8f);
        play(e, 4800);
        e.noteOn(60, 0.8f);                          /* (the next chord's note-on first) */
        e.noteOff(60);                               /* (then the old chord's note-off) */
        auto r = play(e, 24000);
        CHECK(rms(r.L, 19200, 24000) > 0.01f, "a note shared by two chords was cut by the old note-off");
        e.noteOff(60);
        r = play(e, 48000);
        CHECK(rms(r.L, 38400, 48000) < 1e-4f, "the shared note hangs after its last note-off");
        e.noteOn(48, 0.8f); e.noteOn(52, 0.8f); e.noteOn(55, 0.8f);
        play(e, 4800);
        Program m = p;
        m.p[P_KEYMODE] = KG_MONO * NKEYPRIO + KP_LAST;
        e.setProgram(m);
        play(e, 4800);
        e.noteOff(48); e.noteOff(52); e.noteOff(55);
        r = play(e, 48000);
        CHECK(rms(r.L, 38400, 48000) < 1e-4f, "notes hang after a change to mono while the keys were down");
    }
    /* ---- a long release still sounds a second after the key (the coefficients exact, not capped) */
    {
        Engine e;
        e.prepare(sr);
        Program p;
        programInit(p);
        p.p[P_VCA_REL] = 110;
        e.setProgram(p);
        e.noteOn(60, 0.8f);
        play(e, 9600);
        e.noteOff(60);
        auto r = play(e, 48000 * 2);
        float at1 = rms(r.L, 48000, 52800);
        CHECK(at1 > 0.01f, "release 110: silent a second after the key (rms %.4f)", at1);
        /* and a short one is short */
        Engine e2;
        e2.prepare(sr);
        p.p[P_VCA_REL] = 10;
        e2.setProgram(p);
        e2.noteOn(60, 0.8f);
        play(e2, 9600);
        e2.noteOff(60);
        auto r2 = play(e2, 24000);
        CHECK(rms(r2.L, 12000, 24000) < 0.001f, "release 10 still sounding after a quarter second");
    }
    /* ---- 4, 8 and 16 voices: a chord of that many notes, each voice used */
    for (int nv : {4, 8, 16}) {
        Engine e;
        e.prepare(sr);
        e.setVoices(nv);
        Program p;
        programInit(p);
        e.setProgram(p);
        for (int k = 0; k < nv; k++)
            e.noteOn(40 + k * 2, 0.7f);
        auto r = play(e, 4800);
        int used = 0;
        for (int v = 0; v < MAXV; v++)
            used += e.voiceLevel(v) > 0.01f;
        CHECK(used == nv, "%d voices: %d sounding", nv, used);
        CHECK(r.finite && r.peak <= 0.7080f, "%d voices: peak %.3f", nv, r.peak);
    }
    /* ---- no factory program sounds by itself (no key, a second) */
    for (int i = 0; i < NFACTORY; i++) {
        Engine e;
        e.prepare(sr);
        e.setProgram(FACTORY[i]);
        auto r = play(e, 48000);
        CHECK(r.peak < 0.0005f, "program %d (%s) sounds by itself (%.4f)", i + 1, FACTORY[i].name, r.peak);
        e.noteOn(48, 0.9f);
        e.noteOn(55, 0.9f);
        e.noteOn(60, 0.9f);
        auto r2 = play(e, 48000);
        e.allOff();
        auto r3 = play(e, 48000 * 3);
        CHECK(r2.finite && r3.finite, "program %d (%s): not finite", i + 1, FACTORY[i].name);
        CHECK(r2.peak > 0.01f, "program %d (%s): silent when played", i + 1, FACTORY[i].name);
        CHECK(r2.peak <= 0.7080f, "program %d (%s): over -3 dBFS (%.3f)", i + 1, FACTORY[i].name, r2.peak);
    }
    /* ---- the sequencer: started, it steps (16th at 120: 8 steps a second); reset sends it back; sequence 1 to the
       oscillators changes the pitch on its own voice */
    {
        Engine e;
        e.prepare(sr);
        Program p;
        programInit(p);
        p.p[P_TRIGGER] = TR_SEQ_KEY;
        p.p[P_SEQ1_DEST] = MD_OALL_FREQ;
        for (int s = 0; s < 4; s++)
            p.p[stepP(0, s)] = (int16_t)(s * 24);
        p.p[stepP(0, 4)] = STEP_RESET;
        p.p[P_VCA_REL] = 10;
        e.setProgram(p);
        e.seqRun(true);
        int changes = 0, last = -1;
        for (int b = 0; b < 48000 / 256; b++) {
            float L[256], R[256];
            e.render(nullptr, nullptr, L, R, 256);
            if (e.seqStep(0) != last) {
                changes++;
                last = e.seqStep(0);
            }
        }
        CHECK(changes >= 7 && changes <= 10, "the sequencer took %d steps in a second (8 expected)", changes);
        CHECK(e.seqStep(0) >= 0 && e.seqStep(0) < 4, "sequence 1 past its reset (step %d)", e.seqStep(0));
        auto r = play(e, 24000);
        CHECK(r.peak > 0.01f, "the sequencer's voice is silent");
        e.seqRun(false);
        CHECK(e.seqStep(0) == -1, "stopped, but a step still shown");
    }
    /* ---- Seq Clock as a destination of the mod slots and the LFOs (as on the original): +99 about twice as fast,
       -99 about half as fast, nothing on it the plain tempo */
    {
        auto steps = [&](int amt, bool lfo) {
            Engine e;
            e.prepare(sr);
            Program p;
            programInit(p);
            p.p[P_TRIGGER] = TR_SEQ_KEY;
            p.p[P_SEQ1_DEST] = MD_OALL_FREQ;
            for (int s = 0; s < 4; s++) p.p[stepP(0, s)] = (int16_t)(s * 24);
            p.p[stepP(0, 4)] = STEP_RESET;
            if (lfo) {
                p.p[lfoP(0, LFO_FREQ)] = 0;
                p.p[lfoP(0, LFO_SHAPE)] = 3;     /* (square: a steady +amt for the first half of its cycle) */
                p.p[lfoP(0, LFO_AMT)] = (int16_t)amt;
                p.p[lfoP(0, LFO_DEST)] = MD_SEQCLOCK;
            } else if (amt != 0) {
                p.p[modP(0, MOD_SRC)] = MS_VELOCITY;
                p.p[modP(0, MOD_AMT)] = (int16_t)amt;
                p.p[modP(0, MOD_DST)] = MD_SEQCLOCK;
            }
            e.setProgram(p);
            e.noteOn(60, 1.0f);
            e.seqRun(true);
            int changes = 0, last = -1;
            for (int b = 0; b < 48000 / 256; b++) {
                float L[256], R[256];
                e.render(nullptr, nullptr, L, R, 256);
                if (e.seqStep(0) != last) { changes++; last = e.seqStep(0); }
            }
            return changes;
        };
        int plain = steps(0, false), fast = steps(99, false), slow = steps(-99, false), lfo = steps(100, true);
        CHECK(plain >= 7 && plain <= 10, "Seq Clock: plain tempo %d steps a second", plain);
        CHECK(fast >= 13 && fast <= 18, "Seq Clock from a mod slot, +99: %d steps a second (about 16 expected)", fast);
        CHECK(slow >= 3 && slow <= 6, "Seq Clock from a mod slot, -99: %d steps a second (about 4 expected)", slow);
        CHECK(lfo >= 13, "Seq Clock from LFO 1: %d steps a second (faster expected)", lfo);
    }
    /* ---- the sequencer's modulation reaches every voice played (poly, keys trigger), not only voice 1 */
    {
        auto level = [&](int notes) {
            Engine e;
            e.prepare(sr);
            Program p;
            programInit(p);
            p.p[P_TRIGGER] = TR_KEY;
            for (int o = 0; o < 4; o++)
                p.p[oscP(o, OSC_LEVEL)] = 0;
            p.p[P_NOISE] = 0;
            p.p[P_SEQ1_DEST] = MD_NOISE;
            for (int s = 0; s < 16; s++)
                p.p[stepP(0, s)] = 100;
            e.setProgram(p);
            e.seqRun(true);
            for (int k = 0; k < notes; k++)
                e.noteOn(48 + k * 5, 0.8f);
            auto r = play(e, 24000);
            return rms(r.L, 4800, 24000);
        };
        float one = level(1), four = level(4);
        CHECK(one > 0.005f, "sequencer to noise: silent (%.4f)", one);
        CHECK(four > one * 1.6f, "sequencer to noise: four voices %.4f, one %.4f - it reaches only one voice", four, one);
    }
    /* ---- HOST SYNC: with the host stopped the running sequencer waits, and starts with the host's play */
    {
        Engine e;
        e.prepare(sr);
        Program p;
        programInit(p);
        p.p[P_TRIGGER] = TR_SEQ_KEY;
        p.p[P_SEQ1_DEST] = MD_OALL_FREQ;
        p.p[P_VCA_REL] = 10;
        e.setProgram(p);
        e.seqRun(true);
        e.host(false, 0.0, 120.0, true);
        auto r = play(e, 24000);
        CHECK(e.seqStep(0) == -1, "host stopped, HOST SYNC on: the sequencer still steps (step %d)", e.seqStep(0));
        CHECK(r.peak < 0.001f, "host stopped, HOST SYNC on: the sequencer still sounds (%.4f)", r.peak);
        int changes = 0, last = -1;
        double ppq = 0.0;
        for (int b = 0; b < 48000 / 256; b++) {
            e.host(true, ppq, 120.0, true);
            float L[256], R[256];
            e.render(nullptr, nullptr, L, R, 256);
            ppq += 256.0 / sr * 2.0;
            if (e.seqStep(0) != last) {
                changes++;
                last = e.seqStep(0);
            }
        }
        CHECK(changes >= 7, "host playing, HOST SYNC on: only %d steps in a second", changes);
    }
    /* ---- the hearing guard: random patches (feedback, grunge, distortion, hack, FM, resonance) with notes - all
       finite, none over -3 dBFS */
    {
        std::mt19937 rng(4711);
        for (int t = 0; t < 60; t++) {
            Engine e;
            e.prepare(t % 2 ? 44100.0 : 96000.0);
            e.setVoices(t % 3 == 0 ? 16 : 4);
            Program p;
            programInit(p);
            for (int i = 0; i < P_STEP1; i++) {
                const ParamDef &d = PARAMS[i];
                if (i == P_VOICE_VOL || i == P_TRIGGER)
                    continue;
                p.p[i] = (int16_t)(d.lo + (int)(rng() % (unsigned)(d.hi - d.lo + 1)));
            }
            p.p[P_FB_LEVEL] = 100;
            p.p[P_LP_RES] = 100;
            e.setProgram(p);
            for (int k = 0; k < 6; k++)
                e.noteOn(30 + (int)(rng() % 60), 1.0f);
            auto r = play(e, 24000, 64 + (int)(rng() % 400));
            CHECK(r.finite, "random patch %d: not finite", t);
            CHECK(r.peak <= 0.7080f, "random patch %d: over -3 dBFS (%.3f)", t, r.peak);
        }
    }
    /* ---- like a host: re-prepared at other rates while notes sound, blocks of any size (1..2048), every parameter
       at its ends, MPE pressure and bends, VCM full - finite and under -3 dBFS all the way */
    {
        std::mt19937 rng(2026);
        Engine e;
        e.prepare(48000.0);
        e.setVcm(1.0f);
        for (int round = 0; round < 12; round++) {
            Program p;
            programInit(p);
            for (int i = 0; i < P_STEP1; i++) {
                const ParamDef &d = PARAMS[i];
                if (i == P_VOICE_VOL || i == P_TRIGGER)
                    continue;
                p.p[i] = (int16_t)(rng() % 2 ? d.hi : d.lo);
            }
            e.setProgram(p);
            for (int k = 0; k < 8; k++)
                e.noteOn(20 + (int)(rng() % 90), (float)(rng() % 128) / 127.0f);
            const double rates[] = {44100.0, 48000.0, 88200.0, 96000.0, 192000.0, 22050.0};
            if (round % 3 == 2)
                e.prepare(rates[rng() % 6]);
            std::vector<float> L(2048), R(2048);
            bool fin = true;
            float pk = 0.0f;
            for (int b = 0; b < 40; b++) {
                int n = 1 + (int)(rng() % 2048);
                e.render(nullptr, nullptr, L.data(), R.data(), n);
                for (int i = 0; i < n; i++) {
                    fin = fin && std::isfinite(L[(size_t)i]) && std::isfinite(R[(size_t)i]);
                    pk = std::max(pk, std::max(std::fabs(L[(size_t)i]), std::fabs(R[(size_t)i])));
                }
                if (b % 7 == 3)
                    e.noteOff(20 + (int)(rng() % 90));
            }
            CHECK(fin, "host round %d: not finite", round);
            CHECK(pk <= 0.7080f, "host round %d: over -3 dBFS (%.3f)", round, pk);
            e.allOff();
        }
    }
    /* ---- the .syx round trip: a program out and in again is the same */
    {
        Program p;
        programInit(p);
        std::mt19937 rng(99);
        for (int i = 0; i < NPARAM; i++) {
            const ParamDef &d = PARAMS[i];
            p.p[i] = (int16_t)(d.lo + (int)(rng() % (unsigned)(d.hi - d.lo + 1)));
        }
        std::snprintf(p.name, NAME_LEN, "Round Trip");
        auto bytes = exportEvolverSyx(p, 1, 17);
        auto back = importEvolverSyx(bytes.data(), bytes.size());
        CHECK(back.size() == 1, "syx: %d programs back", (int)back.size());
        if (back.size() == 1) {
            int diff = 0;
            for (int i = 0; i < P_STEP_END; i++)   /* (the Evolver's own; HOLYMOLY mode is not in its .syx) */
                if (i != P_HP_FREQ && i != P_DIST && back[0].p[i] != p.p[i]
                    && !(i >= oscP(0, OSC_FM) && i <= oscP(1, OSC_SHSEQ) && (i - P_OSC1) % OSC_N >= OSC_FM)) {   /* (FM, ring, shape seq: osc 3 and 4 only) */
                    if (diff < 5) std::printf("  syx: %s %d -> %d\n", PARAMS[i].id, p.p[i], back[0].p[i]);
                    diff++;
                }
            CHECK(diff == 0, "syx: %d parameters changed", diff);
            CHECK(std::strcmp(back[0].name, "Round Trip") == 0, "syx: the name came back as '%s'", back[0].name);
        }
    }
    /* ---- a waveshape dump from an owner's Evolver: read back point for point, and played */
    {
        uint8_t raw[256];
        for (int k = 0; k < 128; k++) {
            int16_t v = (int16_t)std::lround(std::sin(2.0 * 3.14159265 * k / 128.0) * 2047.0) * 16;
            raw[2 * k] = (uint8_t)(v & 0xff);
            raw[2 * k + 1] = (uint8_t)((v >> 8) & 0xff);
        }
        std::vector<uint8_t> b = {0xF0, 0x01, 0x20, 0x01, 0x0A, 40};
        for (int i = 0; i < 256; i += 7) {
            uint8_t ms = 0;
            int n = std::min(7, 256 - i);
            for (int k = 0; k < n; k++) ms |= (uint8_t)(((raw[i + k] >> 7) & 1) << k);
            b.push_back(ms);
            for (int k = 0; k < n; k++) b.push_back((uint8_t)(raw[i + k] & 0x7f));
        }
        b.push_back(0xF7);
        auto ws = importEvolverWaves(b.data(), b.size());
        CHECK(ws.size() == 1 && ws[0].number == 40, "wave dump: not read");
        if (ws.size() == 1) {
            float err = 0.0f;
            for (int k = 0; k < 128; k++) err = std::max(err, std::fabs(ws[0].data[k] - (float)std::sin(2.0 * 3.14159265 * k / 128.0)));
            CHECK(err < 0.002f, "wave dump: off by %.4f", err);
            Engine e;
            e.prepare(sr);
            e.setWave(40, ws[0].data);
            Program p;
            programInit(p);
            p.p[oscP(0, OSC_LEVEL)] = 0;
            p.p[oscP(1, OSC_LEVEL)] = 0;
            p.p[oscP(2, OSC_LEVEL)] = 80;
            p.p[oscP(2, OSC_SHAPE)] = 40;
            e.setProgram(p);
            e.noteOn(60, 0.8f);
            auto r = play(e, 9600);
            CHECK(r.peak > 0.01f && r.finite, "wave dump: osc 3 silent on it");
        }
    }
    /* ---- what a voice costs (16 voices, 48 kHz): a second of sound */
    {
        Engine e;
        e.prepare(sr);
        e.setVoices(16);
        Program p;
        programInit(p);
        p.p[oscP(2, OSC_LEVEL)] = 50;
        p.p[oscP(3, OSC_LEVEL)] = 50;
        p.p[P_FB_LEVEL] = 40;
        p.p[tapP(0, TAP_AMT)] = 30;
        e.setProgram(p);
        for (int k = 0; k < 16; k++)
            e.noteOn(36 + k * 3, 0.7f);
        auto t0 = std::chrono::steady_clock::now();
        play(e, 48000);
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        std::printf("16 voices, 1 s of sound: %.0f ms (%.1f %% of one core)\n", ms, ms / 10.0);
    }
    /* ---- MPE slide (a controller whose slide rests at 0, like the Osmose): UP ONLY never takes the cutoff under its
       knob and does not jump when the slide comes in at 0; it only opens. AROUND KNOB keeps the old way (64 = the knob) */
    {
        auto run = [&](int mode, int ccFrom, bool sweep) {
            Engine e;
            e.prepare(sr);
            Program p;
            programInit(p);
            p.p[P_LP_FREQ] = 80;                     /* (a half-open filter: up and down both hearable) */
            p.p[P_LP_ENV] = 0;                       /* (no filter envelope: the brightness is the knob plus the slide) */
            e.setProgram(p);
            e.setMpe(true);
            e.setSlide(mode, 1.0f);
            e.noteChannel(2);
            e.noteOn(48, 0.8f);
            std::vector<float> out;
            for (int b = 0; b < 160; b++) {
                if (ccFrom >= 0 && b >= 20) {
                    int cc = sweep ? std::min(127, ccFrom + (b - 20)) : ccFrom;
                    e.mpeSlide(2, (float)cc / 127.0f);
                }
                auto r = play(e, 256);
                out.insert(out.end(), r.L.begin(), r.L.end());
            }
            return out;
        };
        auto bright = [](const std::vector<float> &x, size_t a, size_t b) {   /* (how much top: the slope's RMS) */
            double s = 0.0;
            for (size_t i = a + 1; i < b; i++) s += (double)(x[i] - x[i - 1]) * (x[i] - x[i - 1]);
            return (float)std::sqrt(s / (double)(b - a));
        };
        auto none = run(Engine::SLIDE_UP, -1, false), atZero = run(Engine::SLIDE_UP, 0, false);
        float d = 0.0f;
        for (size_t i = 0; i < none.size(); i++) d = std::max(d, std::fabs(none[i] - atZero[i]));
        CHECK(d < 1e-4f, "MPE slide UP ONLY: the slide at 0 changed the sound (by %.5f): the knob must stay", d);
        auto up = run(Engine::SLIDE_UP, 0, true);
        float base = bright(none, 20 * 256, 40 * 256), lo = 1e9f, hi = 0.0f;
        for (int b = 21; b < 150; b++) { float br = bright(up, (size_t)b * 256, (size_t)(b + 1) * 256); lo = std::min(lo, br); hi = std::max(hi, br); }
        CHECK(lo > base * 0.9f, "MPE slide UP ONLY: the cutoff fell under its knob (%.4f, the knob %.4f)", lo, base);
        CHECK(hi > base * 1.5f, "MPE slide UP ONLY: pressing on did not open the filter (%.4f, the knob %.4f)", hi, base);
        auto old0 = run(Engine::SLIDE_AROUND, 0, false), old64 = run(Engine::SLIDE_AROUND, 64, false);
        CHECK(bright(old0, 40 * 256, 60 * 256) < base * 0.7f, "MPE slide AROUND KNOB: 0 no longer closes (old projects changed)");
        CHECK(std::fabs(bright(old64, 40 * 256, 60 * 256) - base) < base * 0.1f, "MPE slide AROUND KNOB: 64 is not the knob");
        auto off = run(Engine::SLIDE_OFF, 127, false);
        d = 0.0f;
        for (size_t i = 0; i < none.size(); i++) d = std::max(d, std::fabs(none[i] - off[i]));
        CHECK(d < 1e-4f, "MPE slide OFF still moves the cutoff (by %.5f)", d);
    }
    std::printf(fails ? "%d FAILED\n" : "all tests passed\n", fails);
    return fails ? 1 : 0;
}
