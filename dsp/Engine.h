/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (HOLYMOLY) */
/* HOLYMOLY's engine: a Poly Evolver voice as the manual draws it (its signal flow), 4, 8 or 16 of them.
 *
 *   oscillators  1 and 2 analog-style (sawtooth, triangle, saw-tri, pulse that vanishes at both ends; band-limited),
 *                1 left, 2 right, hard SYNC 2>1; 3 and 4 digital single-cycle waves (128 of HOLYMOLY's own, not the
 *                VS's), 3 left, 4 right, FM and ring mod each way, SHAPE SEQ; glide each (normal, fingered, keybd off)
 *   noise, ext in  white noise into both filters; the plugin's audio input (the input mode, the input hack)
 *   low pass     two filters, left and right, in tandem: 2 or 4 pole, self-oscillating at 4, AUDIO MOD (osc 1 the
 *                left cutoff, osc 2 the right), L/R SPLIT, key amount (72: a semitone a key)
 *   amplifier    VCA level, envelope, velocity, OUTPUT PAN (seven ways)
 *   after it     the 4-pole high pass (pre: the input only), the TUNED FEEDBACK (a tuned delay a side back into the
 *                filter, GRUNGE), DISTORTION with its noise gate (pre: the input only), the three-tap DELAY (one second,
 *                feedback 1 into itself, feedback 2 into the filter), OUTPUT HACK, VOICE VOL
 *   envelopes    filter, VCA, envelope 3 (with its delay, its destination); exponential or linear
 *   LFOs         four a voice, synced to the sequencer's steps above 150, key sync each
 *   modulation   four slots of the 25 sources and the 70 destinations; the fixed ones (mod wheel, pressure, breath,
 *                velocity, foot)
 *   sequencer    4 x 16 steps, its clock (BPM and divide, swing, the host's tempo), rests and resets, the 14 trigger
 *                modes; in the plain modes voice 1 plays it and the keys the rest, the gated modes all the voices
 *   play         Poly, Mono, Unison 1, Unison 2 (six priorities), KEY OFF/XPOSE, OSC SLOP, MPE
 *
 * The engine renders in chunks of 16 samples (the modulation's rate). All calls from the audio thread. */
#pragma once
#include "Dsp.h"
#include "Params.h"

namespace hm
{
constexpr int MAXV = 16, CH = 16;

/* the program as it sounds: a knob on its way (swtd::Glide) is between two steps. (Program's own p: whole numbers) */
struct Live : Program {
    float p[NPARAM];
    Live &operator=(const Program &o)
    {
        static_cast<Program &>(*this) = o;
        for (int i = 0; i < NPARAM; i++)
            p[i] = o.p[i];
        return *this;
    }
    void set(int i, float v)
    {
        p[i] = v;
        Program::p[i] = (int16_t)(v < 0.0f ? v - 0.5f : v + 0.5f);
    }
};

class Engine
{
public:
    Engine();
    ~Engine();
    void prepare(double sampleRate);
    void setProgram(const Program &p);
    const Program &program() const { return prog; }
    void setParam(int p, float v);
    void setVoices(int n);                       /* 4, 8 or 16 */
    int voiceCount() const { return nVoices; }
    /* a wave from an owner's Evolver (its waveshape dump) in place of HOLYMOLY's own: n 0..127, 128 points -1..1;
       data null: HOLYMOLY's own again */
    void setWave(int n, const float *data);
    /* VCM: every voice its own small, fixed character (0..1) */
    void setVcm(float amount);
    /* FINISH: the console at the end (EQ, an exciter that listens to what is played) */
    void setFinish(bool on);
    void setTune(int coarse, int fineCents) { tuneSemis = (float)coarse + (float)fineCents * 0.01f; }
    void noteOn(int note, float vel);            /* vel 0..1 */
    void noteOff(int note);
    /* MPE: channels 2..16 the notes' own (bend 48 semitones, pressure, slide on CC 74 on the cutoff) */
    void setMpe(bool on) { mpe = on; }
    /* how the slide moves the cutoff: SLIDE_AROUND = around the knob (64 = the knob, the old way), SLIDE_UP = up from the
       knob only (0 = the knob: a controller whose slide rests at 0, like the Osmose, no longer shuts the filter),
       SLIDE_OFF; amt 0..1 the depth (1 = 40 semitones at the end) */
    enum { SLIDE_AROUND, SLIDE_UP, SLIDE_OFF };
    void setSlide(int mode, float amt) { slideMode = mode; slideAmt = amt < 0 ? 0 : amt > 1 ? 1 : amt; }
    float slideSemis(float raw) const   /* (raw 0..1, as CC 74 came) */
    {
        return slideMode == SLIDE_AROUND ? (raw - 0.5f) * 80.0f * slideAmt : slideMode == SLIDE_UP ? raw * 40.0f * slideAmt : 0.0f;
    }
    void noteChannel(int ch) { noteCh = ch >= 0 && ch <= 16 ? ch : 0; }
    void mpeBend(int ch, float v);
    void mpePressure(int ch, float v);
    void mpeSlide(int ch, float v);
    void sustain(bool on);
    void bend(float v);                          /* -1..1 */
    void modWheel(float v);                      /* 0..1 */
    void pressure(float v);
    void breath(float v);
    void foot(float v);
    void expression(float v);
    void allOff();
    void panic();
    /* the host's transport: playing, its position (quarters), its tempo; sync: follow it (else the program's BPM) */
    void host(bool playing, double ppq, double bpm, bool sync);
    /* in: the plugin's audio input (may be null: silence) */
    void render(const float *inL, const float *inR, float *L, float *R, int n);
    /* the sequencer's buttons */
    void seqRun(bool on);
    void seqReset();
    bool seqRunning() const { return running; }
    void tapTempo(double nowSeconds);
    /* for the editor */
    int seqStep(int s) const { return s >= 0 && s < NSEQ ? stepNow[s] : -1; }
    bool clockBeat() const { return beatLit; }
    float bpmNow() const { return bpmCur; }
    float voiceLevel(int v) const;
    float lfoValue(int l) const { return l >= 0 && l < NLFO ? lfoShow[l] : 0.0f; }
    float meter() const { return meterLvl; }
    bool clip() const { return clipLit; }
    struct Impl;
private:
    Live prog;
    int nVoices = 4;
    float sr = 44100.0f, tuneSemis = 0.0f;
    bool mpe = false;
    int slideMode = SLIDE_AROUND;
    float slideAmt = 1.0f;
    int noteCh = 0;
    bool running = false, beatLit = false, clipLit = false;
    int stepNow[NSEQ] = {-1, -1, -1, -1};
    float bpmCur = 120.0f, lfoShow[NLFO] = {}, meterLvl = 0.0f;
    Impl *d = nullptr;
};
} // namespace hm
