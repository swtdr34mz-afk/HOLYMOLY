/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (HOLYMOLY) */
/* The editor: the Poly Evolver keyboard's panel without its keys and wheels, its sections in three rows (a desktop
 * module's proportions, 1880 x 800, scaled to the window: drag the corner).
 *
 *   top      the name and TRANSPOSE, ENVELOPE 3, LFOs, MODULATORS, the displays and the program keys, MISC PARAMETERS
 *   middle   OSCILLATORS, NOISE, EXTERNAL IN, LOW PASS FILTER, AMPLIFIER, HP FILTER, TUNED FEEDBACK, DISTORTION
 *   bottom   SEQUENCER (its sixteen knobs), DELAY, OUTPUT HACK, VOICE VOL, the voices, MASTER VOLUME
 *
 * As on the hardware, one set of knobs edits the oscillator, LFO, mod slot, delay tap or sequence chosen with the
 * small keys beside them; MISC's SELECT picks a line and VALUE sets it. The red display shows the program's number,
 * the blue LCD its name, or what was touched and its value. A .syx file dropped on the panel brings its programs in. */
#pragma once
#include "TipsText.h"
#include "ManualText.h"
#include "PluginProcessor.h"
#include "ui/Look.h"
#include "ui/Render.h"
#include "SectionZoom.h"
#include "SwtdWelcome.h"

class StudioView;

class HolyMolyPanel : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    static constexpr int W = 1880, H = 800;
    explicit HolyMolyPanel(HolyMolyProcessor &);
    ~HolyMolyPanel() override;
    void paint(juce::Graphics &) override;
    void paintOverChildren(juce::Graphics &) override;

    bool isInterestedInFileDrag(const juce::StringArray &files) override;
    void filesDropped(const juce::StringArray &files, int, int) override;

    HolyMolyProcessor &proc;
    szoom::Sharp sharp;                      /* (the section zoom: the shown section drawn sharp) */
    std::vector<szoom::Section> zoomSections();

    /* what is chosen with the small keys */
    int oscSel = 0, lfoSel = 0, modSel = 0, delaySel = 0, seqSel = 0, fixedSel = 0, miscSel = 0;
    bool fixedOn = false;                       /* MODULATORS: FIXED (the controllers' routings) */
    static int miscParam(int i);                /* MISC PARAMETERS' eight lines */

    /* what the displays show */
    int shownParam = -1;                        /* a parameter in hand (-1: none) */
    juce::RangedAudioParameter *shownGlobal = nullptr;
    double shownAt = 0.0;
    juce::String message;                       /* a line of news (a .syx loaded) */
    double messageAt = 0.0;
    void touch(int p);
    void touchGlobal(juce::RangedAudioParameter *);
    void say(const juce::String &m);
    bool showingValue() const;
    juce::String lcdLine(int line) const;

    void programMenu(juce::Rectangle<int> screen);
    void globalsMenu(juce::Rectangle<int> screen);
    void writeDialog();
    void loadSyx();
    void saveSyx();
    void stepProgram(int d);

    struct Live {
        virtual ~Live() = default;
        virtual void poll() = 0;
    };
    /* the panel's picture made again */
    void redrawPanel()
    {
        background = juce::Image();
        repaint();
    }
    /* the look: 5 (A, cobalt and amber) or 6 (B, indigo and red) */
    void setLookTheme(int t);
    std::function<void()> onStudio;
    std::function<void()> onDemon;              /* HOLYMOLY mode's page */             /* STUDIO: the mouse's view */

private:
    void timerCallback() override;
    void build();
    void paintBackground(juce::Graphics &, float sc);

    rvui::Look look;
    std::vector<std::unique_ptr<juce::Component>> parts;
    std::vector<Live *> live;
    juce::Image background;
    swtd::ParamWatch watch;                   /* (controller and automation moves show in the display too) */
    float backgroundScale = 0.0f;
    juce::Component::SafePointer<juce::AlertWindow> dialog;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::File lastSyxFolder;
    template <class T, class... A> T *add(A &&...a);
};

class HolyMolyEditor : public juce::AudioProcessorEditor
{
public:
    explicit HolyMolyEditor(HolyMolyProcessor &);
    ~HolyMolyEditor() override;
    void resized() override;
    void showView(int v);
    void placeHelp();                    /* 0: the panel, 1: STUDIO */
    bool sized = false;                      /* (resizes during the constructor keep nothing) */

private:
    HolyMolyProcessor &proc;
    juce::SharedResourcePointer<rvui::UiResources> resources;
    HolyMolyPanel panel;
    szoom::Driver zoom{*this, panel, (float)HolyMolyPanel::W, (float)HolyMolyPanel::H, rvui::col::legend, rvui::col::legend, &panel.sharp};
    /* tooltips (the control under the mouse: its name and the manual's line) and the ? button (SwtdHelp.h) */
    swtd::Tips tips { this, "holymoly", kTips };
    swtd::ValueEntry values { this, tips };     /* Cmd/Ctrl-click a control: type its value */
    swtd::HelpButton help { "holymoly" };
    std::unique_ptr<StudioView> studio;
    std::unique_ptr<juce::Component> demon;      /* HOLYMOLY mode's page, over either view */
    void showDemon(bool on);
    std::unique_ptr<welcome::Card> welcomeCard;   /* the first start of a new player (SwtdWelcome.h) */
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HolyMolyEditor)
};
