/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (HOLYMOLY) */
/* HOLYMOLY as a plugin (VST3, AU on the Mac) and a standalone app: the engine (dsp/Engine.h), its parameters for the host
 * (automation, saved with the project), the factory programs and the user's own as the host's programs, MIDI in
 * (notes, velocity, pressure, pitch bend, mod wheel, breath, foot, expression, sustain), the audio input (EXTERNAL IN), the host's tempo and position
 * for the clock. The panel's buttons that act on the engine (RESET, TAP TEMPO, PANIC) come through a small queue. */
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include "../common/SwtdGlide.h"
#include "Engine.h"
#include "SwtdMidiLearn.h"
#include "Presets.h"
#include "SyxImport.h"
#include "SwtdRemote.h"
#include "ui/Look.h"

class HolyMolyProcessor : public juce::AudioProcessor, public swtd::MidiLearnHost
{
public:
    swtd::MidiLearn midiLearn;                   /* the plugin's own MIDI learn (saved with the project) */
    swtd::MidiLearn &getMidiLearn() override { return midiLearn; }
    HolyMolyProcessor();
    ~HolyMolyProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "HOLYMOLY"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }

    /* A VST3 host (Cubase, FL Studio) sizes its program parameter when the plugin opens: a patch saved later lay
     * past that size, so the host answered the save with another patch. The VST3 host is told a fixed number
     * of slots instead; the slots past the real patches are empty. */
    static constexpr int HOST_PROGRAMS = 1024;
    int getNumPrograms() override { return wrapperType == wrapperType_VST3 ? juce::jmax(HOST_PROGRAMS, programCount()) : programCount(); }
    int programCount() const { return hm::NFACTORY + (int)userPrograms.size(); }
    int getCurrentProgram() override { return program; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String &) override {}
    void getStateInformation(juce::MemoryBlock &destData) override;
    void setStateInformation(const void *data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    juce::RangedAudioParameter *param(int p) const { return params[p]; }
    int value(int p) const;                      /* a parameter now (its integer) */
    void setValue(int p, int v);                 /* (from the editor: a gesture, the host told) */

    /* the panel's commands to the engine (any thread; done at the next block) */
    enum Cmd { C_SEQ_RESET, C_TAP, C_PANIC };
    void command(Cmd c, int v = 0);

    /* what the engine shows (the editor's LEDs and display) */
    std::atomic<float> voiceLevel[hm::MAXV] = {};
    std::atomic<int> seqStepNow[hm::NSEQ] = {};
    std::atomic<bool> beatLed{false}, seqRunningNow{false}, clipNow{false};
    std::atomic<float> bpmNow{120.0f}, lfoNow[hm::NLFO] = {}, meter{0.0f};
    std::atomic<int> keysHeld{0};
    /* the output's scope for the OLED: the last SCOPE_N samples, from a rising zero crossing (a steady picture) */
    static constexpr int SCOPE_N = 512;
    std::atomic<float> scope[SCOPE_N] = {};
    std::atomic<int> scopeSeq{0};
    float scopeRing[2048] = {};
    int scopeW = 0;
    std::atomic<float> scopeLevel{0.0f};
    juce::MidiKeyboardState keyboardState;
    juce::MidiMessageCollector uiMidi;          /* (the standalone's computer keys: the editor's MIDI) */
    std::atomic<float> uiScale{0.9f};
    std::atomic<int> uiView{0};                  /* 0: the panel, 1: STUDIO (saved with the project) */
    std::atomic<int> mpeSlide{1};                /* MPE slide on the cutoff: 0 around the knob, 1 up only, 2 off (new: up only) */
    std::atomic<float> mpeSlideAmt{1.0f};        /* its depth 0..1 (both saved with the project) */
    std::atomic<bool> mpeOn{false};              /* MPE: each note its own bend, pressure and slide (saved with the project) */
    int mpeHeld[17] = {}, mpeRpn[17][2] = {};   /* (MPE detection) */
    std::atomic<bool> uiScaleSet{false};         /* (a size chosen: else the window opens as large as the screen allows) */

    /* the program's name, its sequence and chord memory (the engine's live copy) */
    juce::String programName() const;
    void setProgramName(const juce::String &);

    /* the user's programs (WRITE): files in Documents/HOLYMOLY/Programs, after the factory ones */
    std::vector<hm::Program> userPrograms;
    std::vector<juce::String> userCategories;   /* the subfolder each one is in ("" = none) */
    static juce::File programFolder();
    void loadUserPrograms();
    /* the folder read again (after an import): the sound playing keeps its number */
    void rescanUser()
    {
        auto cur = getProgramName(program);
        loadUserPrograms();
        if (getProgramName(program) != cur)
            for (int i = programCount(); --i >= 0;)
                if (getProgramName(i) == cur) {
                    program = i;
                    break;
                }
        updateHostDisplay(ChangeDetails().withProgramChanged(true));
    }
    int writeProgram(const juce::String &name);
    /* an owner's Evolver waves (its waveshape dumps), kept in Documents/HOLYMOLY/Waves.syx and played in place of
       HOLYMOLY's own */
    std::vector<hm::WaveDump> userWaves;
    void loadWaves();
    void saveWaves();                      /* (the first of them, as a program number) */
    std::vector<juce::File> userFiles;
    hm::Program currentProgram() const;          /* the sound as it is now, whole */
    bool compare = false;                        /* COMPARE: the stored program heard, the edit kept aside */
    void setCompare(bool on);
    bool edited() const;                         /* the sound no longer the stored program's */

    /* the drawn panel (knobs, keys, the whole picture) kept while the plugin is loaded, not only while a window is
       open: closing and opening the editor draws nothing again (freed with the last instance, on the message thread) */
    juce::SharedResourcePointer<rvui::UiResources> keptUi;
private:
    hm::Engine engine;
    juce::RangedAudioParameter *params[hm::NPARAM] = {};
    int16_t sent[hm::NPARAM] = {};
    swtd::Glide glide;                       /* knobs on their way: no steps, no clicks */
    int sentVoices = -1;
    int program = 0;
    float lastGain = -1.0f;
    int transpose = 0;
    bool lastRun = false;
    std::vector<float> inBuf;
    bool held[128] = {};                         /* (the keys down: the panel's UNISON stores them as a chord) */
    int nHeld = 0;

    mutable juce::SpinLock progLock;
    hm::Program pending, live;                   /* (live: the engine's sequence and chord, for the editor and saves) */
    std::atomic<bool> pendingSet{false}, wavesPending{false};
    hm::Program editKept;                        /* COMPARE's: the edit, while the stored one plays */

    struct Command {
        int c, v;
    };
    juce::AbstractFifo fifo{256};
    std::array<Command, 256> cmds;

    void handleMidi(const juce::MidiMessage &m);
    void clearHeld();
    void applyProgram(const hm::Program &p, bool toHost);
    const hm::Program &storedProgram() const;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static void programToXml(const hm::Program &p, juce::XmlElement &x);
    static bool programFromXml(const juce::XmlElement &x, hm::Program &p);

public:
    /* the phone remote (swtd-remote/): the main controls from a phone on the Wi-Fi */
    swtd::remote::Remote remote{"HOLYMOLY", juce::Colour(0xffe8382f), this};

    void loadSound(const hm::Program &p);         /* a sound into the plugin, as an edit (its name with it) */

private:
    void setupRemote();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HolyMolyProcessor)
};
