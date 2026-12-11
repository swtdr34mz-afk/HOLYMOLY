/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (HOLYMOLY) */
/* STUDIO: the same synth, laid out for a mouse - every page of the hardware's menus on one screen, no select keys.
 * The oscillators side by side, the filter as a curve to drag, the three envelopes as shapes to drag, the four LFOs,
 * the mod slots and the fixed controllers, the effects in the order the sound goes through them, the 4 x 16
 * sequencer as bars to draw. PANEL goes back to the hardware's face; the choice is kept with the project. */
#pragma once
#include "PluginEditor.h"

class StudioView : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = HolyMolyPanel::W, H = HolyMolyPanel::H;
    StudioView(HolyMolyProcessor &, HolyMolyPanel &);
    ~StudioView() override;
    void paint(juce::Graphics &) override;
    void resized() override;
    std::function<void()> onPanel;
    std::function<void()> onDemon;               /* HOLYMOLY mode's page */               /* PANEL: back to the hardware's face */
    swtd::Found tipAt(juce::Component &, juce::Point<int>);

    HolyMolyProcessor &proc;
    HolyMolyPanel &panel;
    int fixedSel = 0, tapSel = 0;                /* (which fixed controller, which delay tap is shown) */
    struct Part : juce::Component {
        virtual void poll() {}
        virtual swtd::Found tip() { return {}; }
    };

private:
    void timerCallback() override;
    void build();
    template <class T, class... A> T *add(A &&...a);
    std::vector<std::unique_ptr<Part>> parts;
    struct Card { juce::Rectangle<float> r; juce::String code, title; juce::Colour c; };
    std::vector<Card> cards;
    juce::Image backdrop;
    float backdropScale = 0.0f;
};

/* HOLYMOLY mode's page (a sheet over the panel or STUDIO) */
std::unique_ptr<juce::Component> makeDemonView(HolyMolyProcessor &, std::function<void()> close);
swtd::Found demonTip(juce::Component &view, juce::Component &c);
