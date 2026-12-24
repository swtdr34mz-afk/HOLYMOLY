/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (HOLYMOLY) */
#include "PluginProcessor.h"
#include "SwtdGesture.h"
#include "SwtdPresets.h"
#include <algorithm>
#include <cmath>
#include "PanelDialog.h"
#include "SwtdWelcome.h"
#include "WindowSize.h"
#include "PluginEditor.h"
#include "SyxImport.h"
#include "BinaryData.h"
#include "SwtdFolder.h"

using namespace hm;

/* ------------------------------------------------------------------------------- parameters --- */
juce::AudioProcessorValueTreeState::ParameterLayout HolyMolyProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int p = 0; p < NPARAM; p++) {
        const ParamDef &d = PARAMS[p];
        layout.add(std::make_unique<juce::AudioParameterInt>(
            juce::ParameterID{d.id, 1}, d.name, d.lo, d.hi, d.def,
            juce::AudioParameterIntAttributes().withStringFromValueFunction([p](int v, int) {
                char t[32];
                paramText(p, v, t, sizeof t);
                return juce::String(t);
            })));
    }
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"voices", 1}, "Voices",
                                                            juce::StringArray{"4 Voices", "8 Voices", "16 Voices"}, 1));
    /* START/STOP: the sequencer running (a host can automate it; not part of a program) */
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"seq_run", 1}, "Seq Start/Stop", false));
    /* FINISH: the console at the end (on unless switched off) */
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"finish", 1}, "Finish", true));
    /* VCM: every voice its own small, fixed character (0: all alike) */
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"vcm", 1}, "VCM", juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 40.0f,
                                                           juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return v < 0.5f ? juce::String("OFF") : juce::String((int)v) + " %"; })));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"host_sync", 1}, "Host Sync", true));
    layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"transpose", 1}, "Transpose", -2, 2, 0));
    layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"master_coarse", 1}, "Master Coarse", -12, 12, 0));
    layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"master_fine", 1}, "Master Fine", -50, 50, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"volume", 1}, "Volume", juce::NormalisableRange<float>(0.0f, 1.0f), 0.7f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            return v <= 0.0001f ? juce::String("-inf") : juce::String(20.0f * std::log10(v * v * 2.0f), 1) + " dB";
        })));
    return layout;
}

HolyMolyProcessor::HolyMolyProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), false).withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "HOLYMOLY", createLayout())
{
    for (int p = 0; p < NPARAM; p++)
        params[p] = apvts.getParameter(PARAMS[p].id);
    /* a new player: the welcome card at the first start (one who has used it before: none) */
    welcome::firstRun("HOLYMOLY", winsize::file("HOLYMOLY").existsAsFile());
    loadUserPrograms();
    loadWaves();
    live = FACTORY[0];
    applyProgram(FACTORY[0], true);
    setupRemote();
}


void HolyMolyProcessor::loadSound(const Program &p)
{
    compare = false;
    applyProgram(p, true);
    setProgramName(juce::String(p.name));
    updateHostDisplay(ChangeDetails().withProgramChanged(true));
}

/* the phone remote: filter, envelopes, effects, arp / seq / unison / glide, HOLD, PANIC and the programs (< >) */
void HolyMolyProcessor::setupRemote()
{
    using K = swtd::remote::Kind;
    for (auto [id, label] : {std::pair{"lp_freq", "Cutoff"}, {"lp_res", "Resonance"}, {"lp_env", "Env Amount"},
                             {"lp_audio", "Audio Mod"}, {"lp_split", "L/R Split"}, {"hp_freq", "High Pass"}})
        remote.addParam(id, label, "FILTER");
    for (auto [id, label] : {std::pair{"lp_att", "F Attack"}, {"lp_dec", "F Decay"}, {"lp_sus", "F Sustain"}, {"lp_rel", "F Release"},
                             {"vca_att", "A Attack"}, {"vca_dec", "A Decay"}, {"vca_sus", "A Sustain"}, {"vca_rel", "A Release"}})
        remote.addParam(id, label, "ENVELOPES");
    for (auto [id, label] : {std::pair{"fb_level", "Feedback"}, {"dist", "Distortion"}, {"d1_amt", "Delay"},
                             {"dly_fb1", "Delay FB"}, {"hack", "Hack"}, {"voice_vol", "Volume"}})
        remote.addParam(id, label, "FX");
    remote.addParam("seq_run", "Seq", "PERFORM", K::toggle);
    remote.addParam("bpm", "BPM", "PERFORM");
    remote.addAction("panic", "Panic", "PERFORM", [this] { command(C_PANIC); }, K::pad);
    remote.setPresetHooks([this](int d) {
                              const int n = programCount();
                              if (n > 0)
                                  setCurrentProgram((juce::jlimit(0, n - 1, getCurrentProgram()) + d + n) % n);
                          },
                          [this] { return programName(); });
    remote.start();
}


int HolyMolyProcessor::value(int p) const { return (int)std::lround(params[p]->convertFrom0to1(params[p]->getValue())); }
void HolyMolyProcessor::setValue(int p, int v)
{
    auto *q = params[p];
    v = juce::jlimit(PARAMS[p].lo, PARAMS[p].hi, v);
    swtd::gestureBegin(q);
    q->setValueNotifyingHost(q->convertTo0to1((float)v));
    swtd::gestureEnd(q);
}

void HolyMolyProcessor::command(Cmd c, int v)
{
    int s1, n1, s2, n2;
    fifo.prepareToWrite(1, s1, n1, s2, n2);
    if (n1 > 0)
        cmds[(size_t)s1] = {(int)c, v};
    else if (n2 > 0)
        cmds[(size_t)s2] = {(int)c, v};
    fifo.finishedWrite(n1 + n2);
}

/* ------------------------------------------------------------------------------- programs --- */
void HolyMolyProcessor::applyProgram(const Program &p0, bool toHost)
{
    Program p = p0;
    {
        juce::SpinLock::ScopedLockType lock(progLock);
        pending = p;
        live = p;
    }
    if (toHost)
        for (int i = 0; i < NPARAM; i++)
            params[i]->setValueNotifyingHost(params[i]->convertTo0to1((float)p.p[i]));
    /* (the parameters first, the flag last: no block takes the new program with the old values) */
    pendingSet.store(true);
}

const Program &HolyMolyProcessor::storedProgram() const
{
    return program < NFACTORY ? FACTORY[program] : userPrograms[(size_t)(program - NFACTORY)];
}

void HolyMolyProcessor::setCurrentProgram(int index)
{
    if (index < 0 || index >= programCount())
        return;
    program = index;
    compare = false;
    applyProgram(storedProgram(), true);
    updateHostDisplay(ChangeDetails().withProgramChanged(true));
}

const juce::String HolyMolyProcessor::getProgramName(int index)
{
    if (index >= 0 && index < NFACTORY)
        return juce::String(FACTORY[index].name);
    if (index >= NFACTORY && index < programCount())
        return juce::String(userPrograms[(size_t)(index - NFACTORY)].name);
    return {};
}

juce::String HolyMolyProcessor::programName() const
{
    juce::SpinLock::ScopedLockType lock(progLock);
    return juce::String(live.name);
}
void HolyMolyProcessor::setProgramName(const juce::String &n)
{
    juce::SpinLock::ScopedLockType lock(progLock);
    std::snprintf(live.name, NAME_LEN, "%s", n.substring(0, NAME_LEN - 1).toRawUTF8());
}

Program HolyMolyProcessor::currentProgram() const
{
    Program p;
    {
        juce::SpinLock::ScopedLockType lock(progLock);
        p = live;
    }
    for (int i = 0; i < NPARAM; i++)
        p.p[i] = (int16_t)value(i);
    return p;
}

bool HolyMolyProcessor::edited() const
{
    if (program < 0 || program >= hm::NFACTORY + (int)userPrograms.size())
        return false;
    const Program &s = storedProgram();
    for (int i = 0; i < NPARAM; i++)
        if (value(i) != s.p[i])
            return true;
    return false;
}

void HolyMolyProcessor::setCompare(bool on)
{
    if (on == compare)
        return;
    if (on) {
        editKept = currentProgram();
        compare = true;
        applyProgram(storedProgram(), true);
    } else {
        compare = false;
        applyProgram(editKept, true);
    }
}

juce::File HolyMolyProcessor::programFolder()
{
    return swtd::folder::of("HOLYMOLY").getChildFile("Programs");
}

void HolyMolyProcessor::programToXml(const Program &p, juce::XmlElement &x)
{
    x.setAttribute("name", juce::String(p.name));
    x.setAttribute("version", 1);
    for (int i = 0; i < NPARAM; i++)
        x.setAttribute(PARAMS[i].id, (int)p.p[i]);
}

bool HolyMolyProcessor::programFromXml(const juce::XmlElement &x, Program &p)
{
    programInit(p);
    std::snprintf(p.name, NAME_LEN, "%s", x.getStringAttribute("name", "Program").substring(0, NAME_LEN - 1).toRawUTF8());
    for (int i = 0; i < NPARAM; i++)
        p.p[i] = (int16_t)juce::jlimit(PARAMS[i].lo, PARAMS[i].hi, x.getIntAttribute(PARAMS[i].id, PARAMS[i].def));
    return true;
}


void HolyMolyProcessor::loadUserPrograms()
{
    userPrograms.clear();
    userFiles.clear();
    userCategories.clear();
    /* every subfolder is a category (Bass, Pads ...); loose files first, the old bank (Legacy) last */
    for (auto &e : swtd::presets::scan(programFolder(), "*.holymoly"))
        if (auto &f = e.file; auto xml = juce::XmlDocument::parse(f))
            if (xml->hasTagName("HOLYMOLYPROGRAM")) {
                Program p;
                if (programFromXml(*xml, p)) {
                    userPrograms.push_back(p);
                    userFiles.push_back(f);
                    userCategories.push_back(e.category);
                }
            }
}

int HolyMolyProcessor::writeProgram(const juce::String &name)
{
    auto clean = name.trim().substring(0, NAME_LEN - 1);
    if (clean.isEmpty())
        return -1;
    Program p = currentProgram();
    std::snprintf(p.name, NAME_LEN, "%s", clean.toRawUTF8());
    juce::XmlElement xml("HOLYMOLYPROGRAM");
    programToXml(p, xml);
    auto folder = programFolder();
    folder.createDirectory();
    if (!xml.writeTo(folder.getChildFile(juce::File::createLegalFileName(clean) + ".holymoly")))
        return -1;
    setProgramName(clean);
    loadUserPrograms();
    for (size_t i = 0; i < userPrograms.size(); i++)
        if (juce::String(userPrograms[i].name) == clean) {
            program = NFACTORY + (int)i;
            updateHostDisplay(ChangeDetails().withProgramChanged(true));
            return program;
        }
    return -1;
}

void HolyMolyProcessor::loadWaves()
{
    juce::MemoryBlock mb;
    auto f = programFolder().getParentDirectory().getChildFile("Waves.syx");
    if (f.existsAsFile() && f.loadFileAsData(mb)) {
        juce::SpinLock::ScopedLockType lock(progLock);
        userWaves = importEvolverWaves((const uint8_t *)mb.getData(), mb.getSize());
    }
    wavesPending.store(true);
}

void HolyMolyProcessor::saveWaves()
{
    std::vector<uint8_t> out;
    {
        juce::SpinLock::ScopedLockType lock(progLock);
        for (auto &w : userWaves) {
            uint8_t raw[256];
            for (int k = 0; k < 128; k++) {
                int16_t v = (int16_t)juce::jlimit(-32768, 32767, (int)std::lround(w.data[k] * 32768.0f));
                raw[2 * k] = (uint8_t)(v & 0xff);
                raw[2 * k + 1] = (uint8_t)((v >> 8) & 0xff);
            }
            out.insert(out.end(), {0xF0, 0x01, 0x20, 0x01, 0x0A, (uint8_t)(w.number & 0x7f)});
            for (int i = 0; i < 256; i += 7) {
                uint8_t ms = 0;
                int n = juce::jmin(7, 256 - i);
                for (int k = 0; k < n; k++)
                    ms |= (uint8_t)(((raw[i + k] >> 7) & 1) << k);
                out.push_back(ms);
                for (int k = 0; k < n; k++)
                    out.push_back((uint8_t)(raw[i + k] & 0x7f));
            }
            out.push_back(0xF7);
        }
    }
    auto f = programFolder().getParentDirectory().getChildFile("Waves.syx");
    f.getParentDirectory().createDirectory();
    f.replaceWithData(out.data(), out.size());
}

/* ------------------------------------------------------------------------------- the block --- */
bool HolyMolyProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
    auto in = layouts.getMainInputChannelSet();
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
           && (in.isDisabled() || in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono());
}

void HolyMolyProcessor::prepareToPlay(double sampleRate, int)
{
    glide.prepare(sampleRate, params);
    uiMidi.reset(sampleRate);
    engine.prepare(sampleRate);
    Program cur = currentProgram();             /* (it takes the lock itself: not inside it) */
    {
        juce::SpinLock::ScopedLockType lock(progLock);
        pending = cur;
    }
    pendingSet.store(true);
    sentVoices = -1;
    lastGain = -1.0f;
    std::fill(std::begin(mpeHeld), std::end(mpeHeld), 0);   /* (a lost note-off must not switch MPE on later) */
}

void HolyMolyProcessor::clearHeld()
{
    for (bool &h : held)
        h = false;
    nHeld = 0;
}

void HolyMolyProcessor::handleMidi(const juce::MidiMessage &m)
{
    /* a learned CC comes first (the fixed CCs below skip it); an MPE note's own CCs stay the note's */
    if (midiLearn.handle(m, *this, mpeOn && m.getChannel() >= 2))
        return;
    const int ch = m.getChannel();
    /* MPE switches itself on: the controller's MPE message (RPN 6 on channel 1), or notes held on two member
       channels (2..16) at once */
    if (ch >= 1 && ch <= 16) {
        if (m.isController()) {
            const int c = m.getControllerNumber(), v = m.getControllerValue();
            if (c == 101) mpeRpn[ch][0] = v;
            else if (c == 100) mpeRpn[ch][1] = v;
            else if (c == 6 && ch == 1 && mpeRpn[1][0] == 0 && mpeRpn[1][1] == 6) mpeOn = v > 0;
        } else if (ch >= 2 && m.isNoteOn()) {
            for (int c = 2; c <= 16; c++) if (c != ch && mpeHeld[c] > 0) mpeOn = true;
            mpeHeld[ch]++;
        } else if (ch >= 2 && m.isNoteOff() && mpeHeld[ch] > 0) mpeHeld[ch]--;
    }
    engine.setMpe(mpeOn.load());
    engine.setSlide(mpeSlide.load(), mpeSlideAmt.load());
    if (m.isNoteOn()) {
        int n = juce::jlimit(0, 127, m.getNoteNumber() + 12 * transpose);
        if (!held[n]) {
            held[n] = true;
            nHeld++;
        }
        engine.noteChannel(ch);
        engine.noteOn(n, m.getFloatVelocity());
        engine.noteChannel(0);
    } else if (m.isNoteOff()) {
        int n = juce::jlimit(0, 127, m.getNoteNumber() + 12 * transpose);
        if (held[n]) {
            held[n] = false;
            nHeld--;
        }
        engine.noteOff(n);
    } else if (m.isPitchWheel())
        engine.mpeBend(ch, (float)(m.getPitchWheelValue() - 8192) / 8192.0f);
    else if (m.isChannelPressure())
        engine.mpePressure(ch, (float)m.getChannelPressureValue() / 127.0f);
    else if (m.isAftertouch())
        engine.pressure((float)m.getAfterTouchValue() / 127.0f);
    else if (m.isSustainPedalOn() || m.isSustainPedalOff())
        engine.sustain(m.isSustainPedalOn());
    else if (m.isController()) {
        int cc = m.getControllerNumber();
        float v = (float)m.getControllerValue() / 127.0f;
        if (cc == 74 && mpeOn.load() && ch >= 2) { engine.mpeSlide(ch, v); return; }   /* (MPE slide: that note's) */
        switch (cc) {
        case 1: engine.modWheel(v); break;
        case 2: engine.breath(v); break;
        case 4: engine.foot(v); break;
        case 11: engine.expression(v); break;
        case 120: engine.panic(); clearHeld(); break;
        case 123: engine.allOff(); clearHeld(); break;
        case 121:
            engine.bend(0.0f);
            engine.modWheel(0.0f);
            engine.pressure(0.0f);
            engine.sustain(false);
            break;
        default: break;
        }
    } else if (m.isAllNotesOff() || m.isAllSoundOff()) {
        engine.allOff();
        std::fill(std::begin(mpeHeld), std::end(mpeHeld), 0);   /* (a lost note-off must not switch MPE on later) */
        clearHeld();
    }
}

void HolyMolyProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    /* the input (EXTERNAL IN): copied before the output overwrites the same channels */
    const int nIn = getTotalNumInputChannels();
    if ((int)inBuf.size() < 2 * n)
        inBuf.resize((size_t)(2 * n));
    float *iL = inBuf.data(), *iR = inBuf.data() + n;
    if (nIn > 0) {
        std::memcpy(iL, buffer.getReadPointer(0), sizeof(float) * (size_t)n);
        std::memcpy(iR, buffer.getReadPointer(nIn > 1 ? 1 : 0), sizeof(float) * (size_t)n);
    } else {
        std::fill(iL, iL + 2 * n, 0.0f);
    }
    buffer.clear();
    float *L = buffer.getWritePointer(0), *R = buffer.getWritePointer(buffer.getNumChannels() > 1 ? 1 : 0);

    /* a whole program (a program change, a project): its sequence and chord, then the parameters below */
    if (pendingSet.exchange(false)) {
        Program p;
        bool got = false;
        {
            juce::SpinLock::ScopedTryLockType lock(progLock);   /* (never wait for the message thread here) */
            if (lock.isLocked()) {
                p = pending;
                got = true;
            }
        }
        if (!got)
            pendingSet.store(true);                              /* busy: the next block */
        else {
            engine.setProgram(p);
            for (int i = 0; i < NPARAM; i++) {
                sent[i] = p.p[i];
                glide.to(i, (float)p.p[i], true);      /* (a whole program: no gliding) */
            }
        }
    }
    /* an owner's waves, when they came */
    if (wavesPending.exchange(false)) {
        juce::SpinLock::ScopedTryLockType lock(progLock);   /* (never wait for the message thread here) */
        if (lock.isLocked()) {
            for (int n = 0; n < 128; n++)
                engine.setWave(n, nullptr);
            for (auto &w : userWaves)
                engine.setWave(w.number, w.data);
        } else
            wavesPending.store(true);                         /* busy: the next block */
    }
    /* the parameters, when they change */
    for (int i = 0; i < NPARAM; i++) {
        int v = (int)std::lround(params[i]->convertFrom0to1(params[i]->getValue()));
        if (v != sent[i]) {
            if (!glide.to(i, (float)v))
                engine.setParam(i, (float)v);
            sent[i] = (int16_t)v;
        }
    }
    glide.settle([&](int i, float v) { engine.setParam(i, v); });
    int vi = (int)std::lround(apvts.getRawParameterValue("voices")->load());
    int voices = vi <= 0 ? 4 : vi == 1 ? 8 : 16;
    bool run = apvts.getRawParameterValue("seq_run")->load() > 0.5f;
    if (run != engine.seqRunning() && run != lastRun)
        engine.seqRun(run);
    lastRun = run;
    if (voices != sentVoices) {
        engine.setVoices(voices);
        sentVoices = voices;
    }
    transpose = (int)std::lround(apvts.getRawParameterValue("transpose")->load());
    engine.setVcm(apvts.getRawParameterValue("vcm")->load() / 100.0f);
    engine.setFinish(apvts.getRawParameterValue("finish")->load() > 0.5f);
    engine.setTune((int)std::lround(apvts.getRawParameterValue("master_coarse")->load()),
                   (int)std::lround(apvts.getRawParameterValue("master_fine")->load()));

    /* the panel's commands */
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead(fifo.getNumReady(), s1, n1, s2, n2);
        auto run = [&](const Command &c) {
            switch (c.c) {
            case C_SEQ_RESET: engine.seqReset(); break;
            case C_TAP: engine.tapTempo(juce::Time::getMillisecondCounterHiRes() * 0.001); break;
            case C_PANIC: engine.panic(); clearHeld(); break;
            default: break;
            }
        };
        for (int i = 0; i < n1; i++)
            run(cmds[(size_t)(s1 + i)]);
        for (int i = 0; i < n2; i++)
            run(cmds[(size_t)(s2 + i)]);
        fifo.finishedRead(n1 + n2);
    }

    /* the host's tempo and position */
    bool sync = apvts.getRawParameterValue("host_sync")->load() > 0.5f;
    double bpm = 120.0, ppq = 0.0;
    bool playing = false, transport = false;   /* transport: a host with play/stop (not the standalone) */
    if (auto *ph = getPlayHead())
        if (auto pos = ph->getPosition()) {
            transport = wrapperType != wrapperType_Standalone;
            if (auto b = pos->getBpm())
                bpm = *b;
            playing = pos->getIsPlaying();
            if (auto q = pos->getPpqPosition())
                ppq = *q;
        }
    engine.host(playing, ppq, bpm, sync && transport);

    uiMidi.removeNextBlockOfMessages(midi, n);

    int done = 0;
    auto render = [&](int from, int len) {
        glide.render(len, [&](int i, float v) { engine.setParam(i, v); },
                     [&](int at, int k) { engine.render(iL + from + at, iR + from + at, L + from + at, R + from + at, k); });
    };
    for (const auto meta : midi) {
        int at = juce::jlimit(0, n, meta.samplePosition);
        if (at > done) {
            render(done, at - done);
            done = at;
        }
        handleMidi(meta.getMessage());
    }
    if (n > done)
        render(done, n - done);

    /* for the editor: the scope (mono), from the newest rising zero crossing that leaves SCOPE_N samples after it */
    {
        float peak = 0.0f;
        for (int i = 0; i < n; i++) {
            float s = 0.5f * (L[i] + R[i]);
            scopeRing[scopeW] = s;
            scopeW = (scopeW + 1) & 2047;
            peak = std::max(peak, std::fabs(s));
        }
        int start = (scopeW - SCOPE_N - 1) & 2047;
        for (int back = 0; back < 2048 - SCOPE_N - 2; back++) {
            int i = (scopeW - SCOPE_N - 1 - back) & 2047;
            if (scopeRing[i] <= 0.0f && scopeRing[(i + 1) & 2047] > 0.0f) { start = (i + 1) & 2047; break; }
        }
        for (int i = 0; i < SCOPE_N; i++)
            scope[i].store(scopeRing[(start + i) & 2047], std::memory_order_relaxed);
        scopeLevel.store(peak, std::memory_order_relaxed);
        scopeSeq.fetch_add(1, std::memory_order_relaxed);
    }
    for (int v = 0; v < MAXV; v++)
        voiceLevel[v].store(engine.voiceLevel(v), std::memory_order_relaxed);
    for (int s = 0; s < NSEQ; s++)
        seqStepNow[s].store(engine.seqStep(s), std::memory_order_relaxed);
    seqRunningNow.store(engine.seqRunning(), std::memory_order_relaxed);
    clipNow.store(engine.clip(), std::memory_order_relaxed);
    beatLed.store(engine.clockBeat(), std::memory_order_relaxed);
    for (int l = 0; l < NLFO; l++)
        lfoNow[l].store(engine.lfoValue(l), std::memory_order_relaxed);
    bpmNow.store(engine.bpmNow(), std::memory_order_relaxed);
    keysHeld.store(nHeld, std::memory_order_relaxed);

    float vol = apvts.getRawParameterValue("volume")->load();
    float gain = vol * vol * 2.0f;
    if (lastGain < 0.0f)
        lastGain = gain;
    buffer.applyGainRamp(0, 0, n, lastGain, gain);
    if (buffer.getNumChannels() > 1)
        buffer.applyGainRamp(1, 0, n, lastGain, gain);
    lastGain = gain;
    meter.store(juce::jmax(buffer.getMagnitude(0, 0, n), meter.load() * 0.8f), std::memory_order_relaxed);
    for (int c = 2; c < buffer.getNumChannels(); c++)
        buffer.clear(c, 0, n);
}

/* ------------------------------------------------------------------------------ state --- */
void HolyMolyProcessor::getStateInformation(juce::MemoryBlock &destData)
{
    auto state = apvts.copyState();
    state.setProperty("program", program, nullptr);
    state.setProperty("programName", getProgramName(program), nullptr);   /* (found by name if the list changed) */
    state.setProperty("uiScale", (double)uiScale.load(), nullptr);
    state.setProperty("uiScaleSet", uiScaleSet.load(), nullptr);
    state.setProperty("mpe", mpeOn.load(), nullptr);
    state.setProperty("mpeSlide", mpeSlide.load(), nullptr);
    state.setProperty("mpeSlideAmt", (double)mpeSlideAmt.load(), nullptr);
    state.setProperty("uiView", uiView.load(), nullptr);
    midiLearn.save(state, *this);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    auto *pg = xml->createNewChildElement("HOLYMOLYPROGRAM");
    programToXml(currentProgram(), *pg);
    copyXmlToBinary(*xml, destData);
}

void HolyMolyProcessor::setStateInformation(const void *data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (!xml || !xml->hasTagName(apvts.state.getType()))
        return;
    Program p;
    bool hasProg = false;
    if (auto *pg = xml->getChildByName("HOLYMOLYPROGRAM")) {
        hasProg = programFromXml(*pg, p);
        xml->removeChildElement(pg, true);
    }
    auto state = juce::ValueTree::fromXml(*xml);
    program = juce::jlimit(0, juce::jmax(0, programCount() - 1), (int)state.getProperty("program", 0));
    if (state.hasProperty("programName")) {   /* (a preset added or removed keeps the right one) */
        const auto want = state.getProperty("programName").toString();
        if (getProgramName(program) != want)
            for (int i = 0; i < programCount(); i++)
                if (getProgramName(i) == want) {
                    program = i;
                    break;
                }
    }
    state.removeProperty("programName", nullptr);
    program = juce::jlimit(0, juce::jmax(0, programCount() - 1), program);   /* (never past the list: COMPARE reads it) */
    uiScale = (float)(double)state.getProperty("uiScale", 0.9);
    uiScaleSet = (bool)state.getProperty("uiScaleSet", false);
    mpeOn = (bool)state.getProperty("mpe", false);
    mpeSlide = juce::jlimit(0, 2, (int)state.getProperty("mpeSlide", 0));          /* (a project from before: around the knob, as it was) */
    mpeSlideAmt = (float)juce::jlimit(0.0, 1.0, (double)state.getProperty("mpeSlideAmt", 1.0));
    state.removeProperty("mpeSlide", nullptr);
    state.removeProperty("mpeSlideAmt", nullptr);
    uiView = (int)state.getProperty("uiView", 0);
    midiLearn.load(state, *this);
    apvts.replaceState(state);
    if (hasProg) {
        /* the parameters came with the state; the name with the program */
        for (int i = 0; i < NPARAM; i++)
            p.p[i] = (int16_t)value(i);
        applyProgram(p, false);
    }
}

juce::AudioProcessorEditor *HolyMolyProcessor::createEditor() { return new HolyMolyEditor(*this); }

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new HolyMolyProcessor(); }
