/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (HOLYMOLY) */
/* STUDIO (see StudioView.h): drawn as vectors at the screen's own resolution. Behind smoked glass a deep indigo,
 * a faint grid, the grain of film; on it the cards with their HUD corners, each part of the voice its own colour of
 * light; the curves on phosphor screens. */
#include "StudioView.h"
#include <cmath>

using juce::Colour;
using namespace hm;

namespace {
constexpr float kPi = 3.14159265f;
const Colour TXT(0xffe8ebf4), DIM(0xff8088a6), GLASS(0xcc0d0d1c), GLASS2(0xd8121226), EDGE(0xff2a2a48), WHITE(0xffffffff);
const Colour C_OSC(0xffdfe6ff), C_FLT(0xffff5a3c), C_ENV(0xffffb347), C_VCA(0xff8fb2ff), C_E3(0xfff07ad8), C_LFO(0xffb48cff),
    C_MOD(0xffff4f8a), C_FX(0xff4fc8ff), C_SEQ(0xff48f0b8), C_HEAD(0xffff3b2e);

juce::Font label(float h) { return rvui::font(rvui::Face::label, h); }
juce::Font title(float h) { return rvui::font(rvui::Face::title, h); }
juce::Font mono(float h) { return rvui::font(rvui::Face::mono, h); }

void glowStroke(juce::Graphics &g, const juce::Path &p, Colour c, float core, float spread = 1.0f)
{
    auto st = [&](float w) { return juce::PathStrokeType(w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded); };
    g.setColour(c.withAlpha(0.06f)); g.strokePath(p, st(core * 6.0f * spread));
    g.setColour(c.withAlpha(0.13f)); g.strokePath(p, st(core * 3.2f * spread));
    g.setColour(c.withAlpha(0.95f)); g.strokePath(p, st(core));
    g.setColour(WHITE.withAlpha(0.35f)); g.strokePath(p, st(core * 0.35f));
}
void glowText(juce::Graphics &g, const juce::String &s, juce::Rectangle<float> r, juce::Justification j, Colour c, float glow = 1.0f)
{
    for (int k = 0; k < 3; k++) {
        float o = 1.0f + (float)k * 1.3f;
        g.setColour(c.withAlpha(0.05f * glow));
        g.drawText(s, r.translated(o, 0), j); g.drawText(s, r.translated(-o, 0), j);
        g.drawText(s, r.translated(0, o), j); g.drawText(s, r.translated(0, -o), j);
    }
    g.setColour(c); g.drawText(s, r, j);
}
/* a phosphor screen, and the glass over it */
void screen(juce::Graphics &g, juce::Rectangle<float> r, Colour tint)
{
    juce::ColourGradient bg(Colour(0xff0a0a1a).interpolatedWith(tint, 0.05f), r.getCentreX(), r.getCentreY(), Colour(0xff030308), r.getX(), r.getY(), true);
    g.setGradientFill(bg); g.fillRoundedRectangle(r, 5.0f);
    juce::Graphics::ScopedSaveState ss(g);
    g.reduceClipRegion(r.toNearestInt());
    for (float y = r.getY() + 1.5f; y < r.getBottom(); y += 3.0f) { g.setColour(Colour(0x09ffffff)); g.fillRect(r.getX(), y, r.getWidth(), 0.6f); }
    for (int k = 1; k < 8; k++) { float x = r.getX() + r.getWidth() * (float)k / 8.0f; g.setColour(tint.withAlpha(0.06f)); g.drawLine(x, r.getY(), x, r.getBottom(), 0.6f); }
    for (int k = 1; k < 4; k++) { float y = r.getY() + r.getHeight() * (float)k / 4.0f; g.setColour(tint.withAlpha(0.06f)); g.drawLine(r.getX(), y, r.getRight(), y, 0.6f); }
}
void screenGlass(juce::Graphics &g, juce::Rectangle<float> r)
{
    juce::ColourGradient sh(Colour(0x14ffffff), r.getX(), r.getY(), Colour(0x00ffffff), r.getX() + r.getWidth() * 0.35f, r.getY() + r.getHeight() * 0.7f, false);
    g.setGradientFill(sh); g.fillRoundedRectangle(r, 5.0f);
    g.setColour(Colour(0xff2c2c4c)); g.drawRoundedRectangle(r, 5.0f, 1.0f);
}
void corners(juce::Graphics &g, juce::Rectangle<float> r, Colour c, float len, float th)
{
    g.setColour(c);
    auto L = [&](float x, float y, float dx, float dy) { g.drawLine(x, y, x + dx * len, y, th); g.drawLine(x, y, x, y + dy * len, th); };
    L(r.getX(), r.getY(), 1, 1); L(r.getRight(), r.getY(), -1, 1); L(r.getX(), r.getBottom(), 1, -1); L(r.getRight(), r.getBottom(), -1, -1);
}
bool hostMenu(juce::Component &c, const juce::MouseEvent &e, juce::RangedAudioParameter *p)
{
    if (!e.mods.isPopupMenu())
        return false;
    if (p != nullptr)
        if (auto *ed = c.findParentComponentOfClass<juce::AudioProcessorEditor>())
            if (auto *ctx = ed->getHostContext())
                if (auto menu = ctx->getContextMenuForParameter(p))
                    menu->showNativeMenu(ed->getMouseXYRelative());
    return true;
}
/* a parameter set by the panel's way (int steps), with its gesture */
struct Edit {
    juce::RangedAudioParameter *p;
    explicit Edit(juce::RangedAudioParameter *q) : p(q) { if (p) p->beginChangeGesture(); }
    ~Edit() { if (p) p->endChangeGesture(); }
};
int lo(juce::RangedAudioParameter *p) { return (int)p->getNormalisableRange().start; }
int hi(juce::RangedAudioParameter *p) { return (int)p->getNormalisableRange().end; }
int ival(juce::RangedAudioParameter *p) { return (int)std::lround(p->convertFrom0to1(p->getValue())); }
void setI(juce::RangedAudioParameter *p, int v) { p->setValueNotifyingHost(p->convertTo0to1((float)juce::jlimit(lo(p), hi(p), v))); }
juce::String textOf(juce::RangedAudioParameter *p, int v) { return p->getText(p->convertTo0to1((float)v), 40); }
} // namespace

using Part = StudioView::Part;

/* ------------------------------------------------------------------------------- a knob --- */
/* machined ring, dark glass centre, a light running round its scale; the value under its name */
class SKnob : public Part
{
public:
    SKnob(std::function<juce::RangedAudioParameter *()> t, juce::String l, Colour c, float d = 38.0f) : target(std::move(t)), name(std::move(l)), colour(c), diam(d) {}
    void paint(juce::Graphics &g) override
    {
        auto *p = target();
        if (!p) return;
        float cx = (float)getWidth() * 0.5f, R = diam * 0.5f, cy = R + 6.0f;
        const float a0 = -0.75f * kPi, a1 = 0.75f * kPi;
        bool bip = lo(p) < 0;
        float f = p->getValue(), av = a0 + (a1 - a0) * f, from = bip ? 0.0f : a0;
        juce::Path tr; tr.addCentredArc(cx, cy, R, R, 0, a0, a1, true);
        g.setColour(Colour(0xff17172a)); g.strokePath(tr, juce::PathStrokeType(3.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (std::abs(av - from) > 0.01f) {
            juce::Path va; va.addCentredArc(cx, cy, R, R, 0, std::min(from, av), std::max(from, av), true);
            glowStroke(g, va, colour, 2.3f, 0.8f);
        }
        float br = R - 7.0f;
        g.setColour(Colour(0x90000000)); g.fillEllipse(cx - br - 1.5f, cy - br + 2.5f, br * 2 + 3, br * 2 + 3);
        juce::ColourGradient ring(Colour(0xff5c5e72), cx, cy - br, Colour(0xff141420), cx, cy + br, false);
        g.setGradientFill(ring); g.fillEllipse(cx - br, cy - br, br * 2, br * 2);
        for (int k = 0; k < 48; k++) {
            float a = (float)k / 48.0f * 2 * kPi, lit = 0.5f + 0.5f * std::cos(a);
            g.setColour(k % 2 ? Colour(0x30000000) : Colour::greyLevel(0.5f + 0.4f * lit).withAlpha(0.1f + 0.12f * lit));
            g.drawLine(cx + std::sin(a) * br * 0.84f, cy - std::cos(a) * br * 0.84f, cx + std::sin(a) * br * 0.99f, cy - std::cos(a) * br * 0.99f, 0.6f);
        }
        float cr = br * 0.78f;
        juce::ColourGradient cap(Colour(0xff25253a), cx, cy - cr, Colour(0xff08080e), cx, cy + cr, false);
        g.setGradientFill(cap); g.fillEllipse(cx - cr, cy - cr, cr * 2, cr * 2);
        juce::ColourGradient spec(Colour(0x22ffffff), cx, cy - cr, Colour(0x00ffffff), cx, cy, false);
        g.setGradientFill(spec); g.fillEllipse(cx - cr * 0.75f, cy - cr * 0.95f, cr * 1.5f, cr * 0.9f);
        float px = cx + std::sin(av) * cr * 0.8f, py = cy - std::cos(av) * cr * 0.8f;
        g.setColour(TXT.withAlpha(0.9f));
        g.drawLine(cx + std::sin(av) * cr * 0.25f, cy - std::cos(av) * cr * 0.25f, px, py, 1.7f);
        g.setColour(colour.withAlpha(0.35f)); g.fillEllipse(px - 3.5f, py - 3.5f, 7, 7);
        g.setColour(colour); g.fillEllipse(px - 1.6f, py - 1.6f, 3.2f, 3.2f);
        float ty = cy + R + 4.0f;
        g.setFont(label(13.5f));
        g.setColour(TXT.withAlpha(0.92f));
        g.drawFittedText(name, juce::Rectangle<int>(0, (int)ty, getWidth(), 16), juce::Justification::centred, 1, 0.8f);
        g.setFont(mono(12.5f));
        g.setColour(colour.withAlpha(0.85f).interpolatedWith(DIM, 0.3f));
        g.drawFittedText(textOf(p, ival(p)), juce::Rectangle<int>(0, (int)ty + 16, getWidth(), 15), juce::Justification::centred, 1, 0.75f);
    }
    void poll() override { if (auto *p = target()) if (p != last || p->getValue() != shown) { last = p; shown = p->getValue(); repaint(); } }
    swtd::Found tip() override { swtd::Found f; f.param = target(); f.label = name; return f; }
    void mouseDown(const juce::MouseEvent &e) override
    {
        menu = hostMenu(*this, e, target());
        if (menu) return;
        if (auto *p = target()) { startV = ival(p); edit = std::make_unique<Edit>(p); }
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        auto *p = target();
        if (menu || !p || !edit) return;
        float d = (float)(e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY());
        int range = hi(p) - lo(p);
        float px = juce::jlimit(1.0f, 22.0f, 230.0f / (float)juce::jmax(1, range)) * (e.mods.isShiftDown() ? 4.0f : 1.0f);
        setI(p, startV + (int)std::lround(d / px));
    }
    void mouseUp(const juce::MouseEvent &) override { edit.reset(); menu = false; }
    void mouseDoubleClick(const juce::MouseEvent &e) override
    {
        if (auto *p = target(); p && !e.mods.isPopupMenu()) { Edit ed(p); p->setValueNotifyingHost(p->getDefaultValue()); }
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override
    {
        auto *p = target();
        int d = w.deltaY > 0 ? 1 : w.deltaY < 0 ? -1 : 0;
        if (!p || !d) return;
        Edit ed(p);
        setI(p, ival(p) + d * (hi(p) - lo(p) > 200 ? 2 : 1));
    }
    std::function<juce::RangedAudioParameter *()> target;
    juce::String name;

private:
    Colour colour;
    float diam, shown = -1.0f, startV = 0;
    juce::RangedAudioParameter *last = nullptr;
    std::unique_ptr<Edit> edit;
    bool menu = false;
};

/* ------------------------------------------------------------------- a list (a choice) --- */
/* a glass box with the choice's name: click - all of them in a menu; the wheel steps through them */
class SList : public Part
{
public:
    float labelW = 0.0f;   /* (a fixed width for the name, so a column of them lines up) */
public:
    SList(std::function<juce::RangedAudioParameter *()> t, juce::String l, Colour c) : target(std::move(t)), name(std::move(l)), colour(c) {}
    void paint(juce::Graphics &g) override
    {
        auto *p = target();
        if (!p) return;
        auto r = getLocalBounds().toFloat().reduced(1.0f);
        float lw = name.isEmpty() ? 0.0f : labelW > 0.0f ? labelW : juce::jmin(r.getWidth() * 0.4f, rvui::textWidth(label(13.0f), name) + 12.0f);
        if (lw > 0) {
            g.setFont(label(13.0f)); g.setColour(DIM.brighter(0.3f));
            g.drawFittedText(name, r.removeFromLeft(lw).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
        }
        g.setColour(hover ? GLASS2.brighter(0.1f) : GLASS2); g.fillRoundedRectangle(r, 4.0f);
        g.setColour(hover ? colour.withAlpha(0.6f) : EDGE.brighter(0.25f)); g.drawRoundedRectangle(r, 4.0f, 1.0f);
        juce::Path ar; float ax = r.getRight() - 11, ay = r.getCentreY();
        ar.addTriangle(ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
        g.setColour(colour.withAlpha(0.7f)); g.fillPath(ar);
        g.setFont(mono(13.0f));
        glowText(g, textOf(p, ival(p)).trim(), r.reduced(8, 0).withTrimmedRight(12), juce::Justification::centredLeft, TXT, 0.5f);
    }
    void poll() override { if (auto *p = target()) if (p != last || ival(p) != shown) { last = p; shown = ival(p); repaint(); } }
    swtd::Found tip() override { swtd::Found f; f.param = target(); f.label = name; return f; }
    void mouseEnter(const juce::MouseEvent &) override { hover = true; repaint(); }
    void mouseExit(const juce::MouseEvent &) override { hover = false; repaint(); }
    void mouseDown(const juce::MouseEvent &e) override
    {
        auto *p = target();
        if (hostMenu(*this, e, p) || !p) return;
        juce::PopupMenu m;
        int n = hi(p) - lo(p) + 1, cur = ival(p);
        for (int v = lo(p); v <= hi(p); v++)
            m.addItem(v - lo(p) + 1, textOf(p, v).trim(), true, v == cur);
        auto opt = juce::PopupMenu::Options().withTargetComponent(this).withMinimumWidth(getWidth())
                       .withMaximumNumColumns(n > 120 ? 8 : n > 60 ? 5 : n > 24 ? 3 : 1);
        juce::Component::SafePointer<SList> sp(this);
        m.showMenuAsync(opt, [sp, p](int r) { if (r > 0 && sp != nullptr) { Edit ed(p); setI(p, lo(p) + r - 1); } });
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override
    {
        auto *p = target();
        int d = w.deltaY > 0 ? -1 : w.deltaY < 0 ? 1 : 0;
        if (!p || !d) return;
        Edit ed(p);
        setI(p, ival(p) + d);
    }
    std::function<juce::RangedAudioParameter *()> target;
    juce::String name;

private:
    Colour colour;
    int shown = -99999;
    juce::RangedAudioParameter *last = nullptr;
    bool hover = false;
};

/* ------------------------------------------------------- segments (a few choices, all seen) --- */
class SSeg : public Part
{
public:
    /* a parameter's values lo..hi, or (get/set) a local choice */
    SSeg(juce::StringArray n, Colour c, std::function<juce::RangedAudioParameter *()> t) : names(std::move(n)), colour(c), target(std::move(t)) {}
    SSeg(juce::StringArray n, Colour c, std::function<int()> g, std::function<void(int)> s) : names(std::move(n)), colour(c), get(std::move(g)), set(std::move(s)) {}
    int cur() { if (target) { auto *p = target(); return p ? ival(p) - lo(p) : 0; } return get ? get() : 0; }
    void paint(juce::Graphics &g) override
    {
        auto r = getLocalBounds().toFloat().reduced(1.0f);
        g.setColour(GLASS2); g.fillRoundedRectangle(r, 4.0f);
        g.setColour(EDGE.brighter(0.25f)); g.drawRoundedRectangle(r, 4.0f, 1.0f);
        int n = names.size(), c = cur();
        bool toggle = n == 1;
        for (int k = 0; k < n; k++) {
            auto cell = r.withWidth(r.getWidth() / (float)n).withX(r.getX() + r.getWidth() * (float)k / (float)n);
            if (k > 0) { g.setColour(EDGE); g.drawLine(cell.getX(), cell.getY() + 5, cell.getX(), cell.getBottom() - 5, 1.0f); }
            bool on = toggle ? c > 0 : k == c;
            auto in = cell.reduced(2.5f);
            if (on) {
                juce::ColourGradient lit(colour.withAlpha(0.05f), 0, in.getY(), colour.withAlpha(0.26f), 0, in.getBottom(), false);
                g.setGradientFill(lit); g.fillRoundedRectangle(in, 3.0f);
                juce::Path bar; bar.startNewSubPath(in.getX() + 5, in.getBottom() - 1.2f); bar.lineTo(in.getRight() - 5, in.getBottom() - 1.2f);
                glowStroke(g, bar, colour, 1.5f, 0.6f);
            }
            g.setFont(label(n > 5 ? 12.5f : 13.5f));
            if (on) glowText(g, names[k], in.translated(0, -1), juce::Justification::centred, TXT, 0.6f);
            else { g.setColour(DIM.brighter(0.2f)); g.drawFittedText(names[k], in.translated(0, -1).toNearestInt(), juce::Justification::centred, 1, 0.75f); }
        }
    }
    void poll() override { int c = cur(); if (c != shown) { shown = c; repaint(); } }
    swtd::Found tip() override { swtd::Found f; f.param = target ? target() : nullptr; f.label = names.joinIntoString(" / "); return f; }
    void mouseDown(const juce::MouseEvent &e) override
    {
        auto *p = target ? target() : nullptr;
        if (hostMenu(*this, e, p)) return;
        int n = names.size();
        int k = n == 1 ? (cur() > 0 ? 0 : 1) : juce::jlimit(0, n - 1, (int)(e.position.x / (float)getWidth() * (float)n));
        if (p) { Edit ed(p); setI(p, lo(p) + k); }
        else if (set) set(k);
        repaint();
    }

private:
    juce::StringArray names;
    Colour colour;
    std::function<juce::RangedAudioParameter *()> target;
    std::function<int()> get;
    std::function<void(int)> set;
    int shown = -1;
};

/* a local choice (which fixed controller): its name in a glass box, a menu of all */
class LocalList : public Part
{
public:
    LocalList(juce::StringArray n, Colour c, std::function<int()> g, std::function<void(int)> st) : names(std::move(n)), colour(c), get(std::move(g)), set(std::move(st)) {}
    void paint(juce::Graphics &g) override
    {
        auto r = getLocalBounds().toFloat().reduced(1.0f);
        g.setColour(GLASS2); g.fillRoundedRectangle(r, 4.0f);
        g.setColour(colour.withAlpha(0.55f)); g.drawRoundedRectangle(r, 4.0f, 1.0f);
        juce::Path ar; float ax = r.getRight() - 11, ay = r.getCentreY();
        ar.addTriangle(ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
        g.setColour(colour.withAlpha(0.7f)); g.fillPath(ar);
        g.setFont(label(13.5f));
        glowText(g, names[juce::jlimit(0, names.size() - 1, get())], r.reduced(8, 0).withTrimmedRight(12), juce::Justification::centredLeft, TXT, 0.6f);
    }
    void poll() override { if (get() != shown) { shown = get(); repaint(); } }
    swtd::Found tip() override { swtd::Found f; f.label = "Fixed controller"; return f; }
    void mouseDown(const juce::MouseEvent &) override
    {
        juce::PopupMenu m;
        for (int i = 0; i < names.size(); i++) m.addItem(i + 1, names[i], true, i == get());
        juce::Component::SafePointer<LocalList> sp(this);
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this), [sp](int r) { if (r > 0 && sp != nullptr) { sp->set(r - 1); sp->repaint(); } });
    }

private:
    juce::StringArray names;
    Colour colour;
    std::function<int()> get;
    std::function<void(int)> set;
    int shown = -1;
};

/* --------------------------------------------------------------------- a bar (amounts) --- */
/* a thin bar of light, dragged sideways (bipolar ones light from the middle) */
class SBar : public Part
{
public:
    SBar(std::function<juce::RangedAudioParameter *()> t, Colour c) : target(std::move(t)), colour(c) {}
    void paint(juce::Graphics &g) override
    {
        auto *p = target();
        if (!p) return;
        auto r = getLocalBounds().toFloat().reduced(1.0f);
        auto tx = r.removeFromRight(48.0f);
        auto tr = r.withSizeKeepingCentre(r.getWidth() - 6, 4.0f);
        g.setColour(Colour(0xff17172a)); g.fillRoundedRectangle(tr, 2.0f);
        bool bip = lo(p) < 0;
        float f = p->getValue(), x0 = bip ? tr.getCentreX() : tr.getX(), x1 = tr.getX() + tr.getWidth() * f;
        if (std::abs(x1 - x0) > 0.5f) {
            juce::Path b; b.startNewSubPath(x0, tr.getCentreY()); b.lineTo(x1, tr.getCentreY());
            glowStroke(g, b, colour, 2.4f, 0.6f);
        }
        g.setColour(TXT); g.fillEllipse(x1 - 3.0f, tr.getCentreY() - 3.0f, 6.0f, 6.0f);
        g.setFont(mono(12.5f)); g.setColour(colour.interpolatedWith(TXT, 0.4f));
        g.drawText(textOf(p, ival(p)).trim(), tx, juce::Justification::centredRight);
    }
    void poll() override { if (auto *p = target()) if (p != last || p->getValue() != shown) { last = p; shown = p->getValue(); repaint(); } }
    swtd::Found tip() override { swtd::Found f; f.param = target(); return f; }
    void mouseDown(const juce::MouseEvent &e) override { if (hostMenu(*this, e, target())) return; edit = std::make_unique<Edit>(target()); mouseDrag(e); }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        auto *p = target();
        if (!p || !edit) return;
        float w = (float)getWidth() - 56.0f;
        p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, (e.position.x - 4.0f) / w));
    }
    void mouseUp(const juce::MouseEvent &) override { edit.reset(); }
    void mouseDoubleClick(const juce::MouseEvent &) override { if (auto *p = target()) { Edit ed(p); p->setValueNotifyingHost(p->getDefaultValue()); } }

private:
    std::function<juce::RangedAudioParameter *()> target;
    Colour colour;
    float shown = -1.0f;
    juce::RangedAudioParameter *last = nullptr;
    std::unique_ptr<Edit> edit;
};

/* ---------------------------------------------------------------------- the envelopes --- */
/* (delay,) attack, decay, sustain, release as a shape: the corners dragged (attack, decay sideways; sustain up and
 * down; release sideways) */
class EnvGraph : public Part
{
public:
    EnvGraph(HolyMolyProcessor &p, int a, int d, int s, int r, int dl, Colour c) : proc(p), pa(a), pd(d), ps(s), pr(r), pdl(dl), colour(c) {}
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced(1.0f); }
    std::array<juce::Point<float>, 5> pts() const
    {
        auto r = area().reduced(10.0f, 12.0f);
        float seg = r.getWidth() / 4.4f;
        auto t = [&](int p) { return (float)proc.value(p) / 110.0f * seg; };
        float x = r.getX() + (pdl >= 0 ? t(pdl) * 0.6f : 0.0f);
        float sus = r.getBottom() - r.getHeight() * (float)proc.value(ps) / 100.0f;
        juce::Point<float> p0(x, r.getBottom()), p1(x + t(pa) + 2, r.getY()), p2(p1.x + t(pd) + 2, sus), p3(p2.x + seg * 0.7f, sus),
            p4(p3.x + t(pr) + 2, r.getBottom());
        return {p0, p1, p2, p3, p4};
    }
    void paint(juce::Graphics &g) override
    {
        auto r = area();
        screen(g, r, colour);
        auto P = pts();
        juce::Path fill, line;
        line.startNewSubPath(area().getX() + 10, P[0].y);
        line.lineTo(P[0]);
        auto curve = [&](juce::Path &pt, juce::Point<float> a, juce::Point<float> b, bool up) {
            for (int i = 1; i <= 16; i++) {
                float t = (float)i / 16.0f, k = up ? t : 1.0f - std::pow(1.0f - t, 2.6f);
                pt.lineTo(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * k);
            }
        };
        curve(line, P[0], P[1], true);
        curve(line, P[1], P[2], false);
        line.lineTo(P[3]);
        curve(line, P[3], P[4], false);
        fill = line;
        fill.lineTo(P[4].x, r.getBottom() - 12); fill.lineTo(P[0].x, r.getBottom() - 12); fill.closeSubPath();
        g.setGradientFill(juce::ColourGradient(colour.withAlpha(0.22f), 0, r.getY(), colour.withAlpha(0.02f), 0, r.getBottom(), false));
        g.fillPath(fill);
        glowStroke(g, line, colour, 1.8f, 0.7f);
        for (int i = 1; i < 5; i++) {
            if (i == 3) continue;
            bool h = i == hot;
            g.setColour(colour.withAlpha(h ? 0.45f : 0.2f)); g.fillEllipse(P[i].x - 6, P[i].y - 6, 12, 12);
            g.setColour(h ? WHITE : colour); g.fillEllipse(P[i].x - 2.5f, P[i].y - 2.5f, 5, 5);
        }
        screenGlass(g, r);
    }
    void poll() override
    {
        int s = proc.value(pa) * 7 + proc.value(pd) * 131 + proc.value(ps) * 1777 + proc.value(pr) * 31337 + (pdl >= 0 ? proc.value(pdl) * 7919 : 0);
        if (s != sum) { sum = s; repaint(); }
    }
    swtd::Found tip() override { swtd::Found f; int p = hot == 1 ? pa : hot == 2 ? pd : hot == 4 ? pr : -1; f.param = p >= 0 ? proc.param(p) : nullptr; f.label = "Envelope"; return f; }
    void mouseMove(const juce::MouseEvent &e) override
    {
        auto P = pts();
        int h = -1;
        for (int i : {1, 2, 4}) if (P[i].getDistanceFrom(e.position) < 12) h = i;
        if (h < 0 && std::abs(e.position.y - P[2].y) < 8 && e.position.x > P[2].x && e.position.x < P[3].x) h = 3;
        if (h != hot) { hot = h; repaint(); }
    }
    void mouseExit(const juce::MouseEvent &) override { hot = -1; repaint(); }
    void mouseDown(const juce::MouseEvent &e) override
    {
        mouseMove(e);
        int p = hot == 1 ? pa : hot == 2 ? pd : hot == 3 ? ps : hot == 4 ? pr : -1;
        if (hostMenu(*this, e, p >= 0 ? proc.param(p) : nullptr) || hot < 0) return;
        grab = hot;
        startT = proc.value(hot == 2 ? pd : hot == 4 ? pr : pa);
        startS = proc.value(ps);
        edits.clear();
        edits.push_back(std::make_unique<Edit>(proc.param(grab == 2 ? pd : grab == 4 ? pr : grab == 1 ? pa : ps)));
        if (grab == 2) edits.push_back(std::make_unique<Edit>(proc.param(ps)));
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (grab < 0) return;
        float seg = (area().getWidth() - 20.0f) / 4.4f;
        int dt = (int)std::lround((float)e.getDistanceFromDragStartX() / seg * 110.0f);
        int ds = (int)std::lround(-(float)e.getDistanceFromDragStartY() / (area().getHeight() - 24.0f) * 100.0f);
        if (grab == 1) setI(proc.param(pa), startT + dt);
        if (grab == 2) { setI(proc.param(pd), startT + dt); setI(proc.param(ps), startS + ds); }
        if (grab == 3) setI(proc.param(ps), startS + ds);
        if (grab == 4) setI(proc.param(pr), startT + dt);
    }
    void mouseUp(const juce::MouseEvent &) override { grab = -1; edits.clear(); }

private:
    HolyMolyProcessor &proc;
    int pa, pd, ps, pr, pdl;
    Colour colour;
    int sum = -1, hot = -1, grab = -1, startT = 0, startS = 0;
    std::vector<std::unique_ptr<Edit>> edits;
};

/* -------------------------------------------------------------------------- the filter --- */
/* the low pass as its curve (2 or 4 poles, the resonance's peak), the high pass shaded: drag the point - sideways the
 * cutoff, up and down the resonance */
class FilterGraph : public Part
{
public:
    explicit FilterGraph(HolyMolyProcessor &p) : proc(p) {}
    static float hzOf(int v) { return std::fmin(440.0f * std::exp2(((float)v - 29.0f - 69.0f) / 12.0f), 20000.0f); }
    float xOf(float hz, juce::Rectangle<float> r) const { return r.getX() + r.getWidth() * std::log(hz / 20.0f) / std::log(1000.0f); }
    float dbY(float db, juce::Rectangle<float> r) const { return r.getY() + r.getHeight() * (0.28f - db / 60.0f); }
    void paint(juce::Graphics &g) override
    {
        auto r = getLocalBounds().toFloat().reduced(1.0f);
        screen(g, r, C_FLT);
        auto in = r.reduced(6.0f, 8.0f);
        float fc = juce::jmax(hzOf(proc.value(P_LP_FREQ)), 25.0f), q = (float)proc.value(P_LP_RES) / 100.0f;
        bool four = proc.value(P_LP_4POLE) > 0;
        float hp = proc.value(P_HP_FREQ) ? 20.0f * std::pow(800.0f, (float)proc.value(P_HP_FREQ) / 99.0f) : 0.0f;
        juce::Path line, fill;
        for (int i = 0; i <= 160; i++) {
            float x = in.getX() + in.getWidth() * (float)i / 160.0f, hz = 20.0f * std::pow(1000.0f, (float)i / 160.0f);
            float w = hz / fc, poles = four ? 4.0f : 2.0f;
            float mag = 1.0f / std::sqrt(std::pow(1.0f + std::pow(w, 2.0f * poles / 2.0f), 2.0f) - (four ? 3.6f : 1.6f) * q * std::exp(-std::pow(std::log(w) * 3.0f, 2.0f)) * 0.95f + 1e-4f);
            float db = juce::jlimit(-58.0f, 18.0f, 20.0f * std::log10(mag + 1e-6f) + 3.0f);
            if (hp > 0) db -= juce::jmax(0.0f, -12.0f * std::log2(hz / hp));
            float y = juce::jmin(dbY(db, in), in.getBottom());
            if (!i) line.startNewSubPath(x, y); else line.lineTo(x, y);
        }
        fill = line;
        fill.lineTo(in.getRight(), in.getBottom()); fill.lineTo(in.getX(), in.getBottom()); fill.closeSubPath();
        g.setGradientFill(juce::ColourGradient(C_FLT.withAlpha(0.2f), 0, in.getY(), C_FLT.withAlpha(0.02f), 0, in.getBottom(), false));
        g.fillPath(fill);
        glowStroke(g, line, C_FLT, 1.8f, 0.7f);
        auto pt = handle(in);
        g.setColour(C_FLT.withAlpha(hot ? 0.45f : 0.22f)); g.fillEllipse(pt.x - 7, pt.y - 7, 14, 14);
        g.setColour(hot ? WHITE : C_FLT); g.fillEllipse(pt.x - 2.6f, pt.y - 2.6f, 5.2f, 5.2f);
        g.setFont(mono(12.5f)); g.setColour(DIM);
        for (float hz : {100.0f, 1000.0f, 10000.0f})
            g.drawText(hz < 1000 ? "100" : hz < 10000 ? "1k" : "10k", juce::Rectangle<float>(xOf(hz, in) - 20, in.getBottom() - 15, 40, 14), juce::Justification::centred);
        g.drawText(four ? "4 POLE" : "2 POLE", in.removeFromTop(16).removeFromRight(60), juce::Justification::centredRight);
        screenGlass(g, r);
    }
    juce::Point<float> handle(juce::Rectangle<float> in) const
    {
        float fc = juce::jmax(hzOf(proc.value(P_LP_FREQ)), 25.0f);
        return {juce::jlimit(in.getX(), in.getRight(), xOf(fc, in)), in.getY() + in.getHeight() * (0.62f - 0.5f * (float)proc.value(P_LP_RES) / 100.0f)};
    }
    void poll() override
    {
        int s = proc.value(P_LP_FREQ) + proc.value(P_LP_RES) * 1000 + proc.value(P_LP_4POLE) * 999999 + proc.value(P_HP_FREQ) * 7777;
        if (s != sum) { sum = s; repaint(); }
    }
    swtd::Found tip() override { swtd::Found f; f.param = proc.param(P_LP_FREQ); f.label = "Low Pass"; return f; }
    void mouseMove(const juce::MouseEvent &e) override
    {
        bool h = handle(getLocalBounds().toFloat().reduced(7.0f, 9.0f)).getDistanceFrom(e.position) < 14;
        if (h != hot) { hot = h; repaint(); }
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (hostMenu(*this, e, proc.param(P_LP_FREQ))) return;
        sf = proc.value(P_LP_FREQ); sr = proc.value(P_LP_RES);
        e1 = std::make_unique<Edit>(proc.param(P_LP_FREQ)); e2 = std::make_unique<Edit>(proc.param(P_LP_RES));
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (!e1) return;
        float w = (float)getWidth() - 14.0f;
        /* sideways: semitones along the log scale (1000:1 is ~120 semitones), up: resonance */
        setI(proc.param(P_LP_FREQ), sf + (int)std::lround((float)e.getDistanceFromDragStartX() / w * 119.6f));
        setI(proc.param(P_LP_RES), sr + (int)std::lround(-(float)e.getDistanceFromDragStartY() / ((float)getHeight() * 0.5f) * 100.0f));
    }
    void mouseUp(const juce::MouseEvent &) override { e1.reset(); e2.reset(); }
    void mouseExit(const juce::MouseEvent &) override { hot = false; repaint(); }

private:
    HolyMolyProcessor &proc;
    int sum = -1, sf = 0, sr = 0;
    bool hot = false;
    std::unique_ptr<Edit> e1, e2;
};

/* ------------------------------------------------------------------------ the sequencer --- */
/* the four sequences as rows of bars: drag up and down over the steps to draw them; the step playing lit. Alt-click a
 * step of the first row: RESET, again: REST, again: a value */
class SeqGrid : public Part
{
public:
    explicit SeqGrid(HolyMolyProcessor &p) : proc(p) {}
    juce::Rectangle<float> cell(int s, int k) const
    {
        float w = (float)getWidth() / (float)NSTEP, h = (float)getHeight() / (float)NSEQ;
        return {w * (float)k, h * (float)s, w, h};
    }
    void paint(juce::Graphics &g) override
    {
        auto r = getLocalBounds().toFloat();
        screen(g, r, C_SEQ);
        bool run = proc.seqRunningNow.load();
        for (int s = 0; s < NSEQ; s++)
            for (int k = 0; k < NSTEP; k++) {
                auto c = cell(s, k).reduced(2.0f, 3.0f);
                int v = proc.value(P_STEP1 + s * NSTEP + k);
                bool now = run && proc.seqStepNow[s].load() == k;
                if (k % 4 == 0) { g.setColour(C_SEQ.withAlpha(0.10f)); g.fillRect(c.getX() - 2.0f, c.getY(), 1.0f, c.getHeight()); }
                if (v > 100) {
                    g.setFont(mono(11.5f)); g.setColour(C_HEAD.withAlpha(0.9f));
                    g.drawText(v == STEP_RESET ? "RST" : "--", c, juce::Justification::centred);
                    continue;
                }
                float f = (float)v / 100.0f;
                auto b = c.withTop(c.getBottom() - juce::jmax(1.5f, c.getHeight() * f));
                g.setColour(C_SEQ.withAlpha(now ? 0.95f : 0.42f)); g.fillRect(b);
                g.setColour(WHITE.withAlpha(now ? 0.8f : 0.25f)); g.fillRect(b.withHeight(1.2f));
            }
        screenGlass(g, r);
    }
    void poll() override
    {
        int s = 0;
        for (int i = P_STEP1; i < P_STEP_END; i++) s = s * 31 + proc.value(i);
        for (int q = 0; q < NSEQ; q++) s = s * 17 + proc.seqStepNow[q].load();
        s += proc.seqRunningNow.load() ? 3 : 0;
        if (s != sum) { sum = s; repaint(); }
    }
    swtd::Found tip() override { swtd::Found f; f.label = "Sequencer"; return f; }
    void hit(juce::Point<float> p, bool first)
    {
        int s = juce::jlimit(0, NSEQ - 1, (int)(p.y / ((float)getHeight() / NSEQ)));
        int k = juce::jlimit(0, NSTEP - 1, (int)(p.x / ((float)getWidth() / NSTEP)));
        if (first) row = s;
        s = row;
        auto c = cell(s, k).reduced(2.0f, 3.0f);
        int v = juce::jlimit(0, 100, (int)std::lround((c.getBottom() - p.y) / c.getHeight() * 100.0f));
        auto *prm = proc.param(P_STEP1 + s * NSTEP + k);
        if (edits.find(prm) == edits.end()) edits[prm] = std::make_unique<Edit>(prm);
        setI(prm, v);
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        int s = juce::jlimit(0, NSEQ - 1, (int)(e.position.y / ((float)getHeight() / NSEQ)));
        int k = juce::jlimit(0, NSTEP - 1, (int)(e.position.x / ((float)getWidth() / NSTEP)));
        auto *prm = proc.param(P_STEP1 + s * NSTEP + k);
        if (hostMenu(*this, e, prm)) return;
        if (e.mods.isAltDown()) {
            if (s == 0) { Edit ed(prm); int v = ival(prm); setI(prm, v == STEP_RESET ? STEP_REST : v == STEP_REST ? 50 : STEP_RESET); }
            return;
        }
        drawing = true;
        hit(e.position, true);
    }
    void mouseDrag(const juce::MouseEvent &e) override { if (drawing) hit(e.position, false); }
    void mouseUp(const juce::MouseEvent &) override { drawing = false; edits.clear(); }

private:
    HolyMolyProcessor &proc;
    int sum = -1, row = 0;
    bool drawing = false;
    std::map<juce::RangedAudioParameter *, std::unique_ptr<Edit>> edits;
};

/* --------------------------------------------------------------------- header parts --- */
class GlassButton : public Part
{
public:
    GlassButton(juce::String t, std::function<void(juce::Component &)> f, Colour c) : text(std::move(t)), onClick(std::move(f)), colour(c) {}
    void paint(juce::Graphics &g) override
    {
        auto r = getLocalBounds().toFloat().reduced(1.5f);
        g.setColour(GLASS2); g.fillRoundedRectangle(r, 4.0f);
        if (hover) { g.setColour(colour.withAlpha(0.1f)); g.fillRoundedRectangle(r, 4.0f); }
        g.setColour(hover ? colour.withAlpha(0.7f) : EDGE.brighter(0.3f)); g.drawRoundedRectangle(r, 4.0f, 1.1f);
        corners(g, r.reduced(3.0f), colour.withAlpha(hover ? 0.9f : 0.45f), 5.0f, 1.1f);
        g.setFont(title(15.5f));
        if (hover) glowText(g, text, r, juce::Justification::centred, TXT, 0.8f);
        else { g.setColour(TXT.withAlpha(0.88f)); g.drawText(text, r, juce::Justification::centred); }
    }
    swtd::Found tip() override { swtd::Found f; f.label = text; return f; }
    void mouseEnter(const juce::MouseEvent &) override { hover = true; repaint(); }
    void mouseExit(const juce::MouseEvent &) override { hover = false; repaint(); }
    void mouseUp(const juce::MouseEvent &e) override { if (!e.mods.isPopupMenu() && contains(e.getPosition()) && onClick) onClick(*this); }
    juce::String text;

private:
    std::function<void(juce::Component &)> onClick;
    Colour colour;
    bool hover = false;
};

/* the program: number and name on a screen (click: the program menu), the output's scope beside */
class ProgDisplay : public Part
{
public:
    ProgDisplay(HolyMolyProcessor &p, HolyMolyPanel &pn) : proc(p), panel(pn) {}
    void paint(juce::Graphics &g) override
    {
        /* the screen, the number and the name drawn once (again when they change); only the scope's line each frame */
        auto r = getLocalBounds().toFloat().reduced(1.0f);
        const float ps = juce::jlimit(1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        int n = proc.getCurrentProgram();
        juce::String key = juce::String(n) + (proc.edited() ? "*" : "") + proc.programName() + juce::String(ps);
        if (key != cacheKey || !cache.isValid()) {
            cacheKey = key;
            cache = juce::Image(juce::Image::ARGB, (int)std::ceil((float)getWidth() * ps), (int)std::ceil((float)getHeight() * ps), true);
            juce::Graphics c(cache);
            c.addTransform(juce::AffineTransform::scale(ps));
            screen(c, r, C_HEAD);
            auto in = r.reduced(12.0f, 4.0f);
            in.removeFromRight(150.0f);
            c.setFont(mono(13.0f)); c.setColour(C_HEAD.withAlpha(0.85f));
            c.drawText(juce::String(n + 1).paddedLeft('0', 3) + (proc.edited() ? " *" : ""), in.removeFromTop(16), juce::Justification::centredLeft);
            c.setFont(title(22.0f));
            glowText(c, proc.programName(), in, juce::Justification::centredLeft, TXT, 0.8f);
        }
        g.drawImage(cache, getLocalBounds().toFloat());
        auto sc = r.reduced(12.0f, 4.0f).removeFromRight(150.0f).reduced(0, 6);
        juce::Path s;
        for (int i = 0; i < 150; i++) {
            float v = proc.scope[(size_t)(i * 3)].load();
            float x = sc.getX() + (float)i, y = sc.getCentreY() - juce::jlimit(-1.0f, 1.0f, v * 2.5f) * sc.getHeight() * 0.45f;
            if (!i) s.startNewSubPath(x, y); else s.lineTo(x, y);
        }
        glowStroke(g, s, C_FX, 1.2f, 0.5f);
        screenGlass(g, r);
    }
    void poll() override
    {
        int s = proc.scopeSeq.load();
        if (s != seq && ++tick % 2 == 0) { seq = s; repaint(); }   /* (the scope at 15 frames a second: enough to see) */
    }
    void mouseDown(const juce::MouseEvent &) override { panel.programMenu(getScreenBounds()); }
    swtd::Found tip() override { swtd::Found f; f.label = "Program"; return f; }

private:
    HolyMolyProcessor &proc;
    HolyMolyPanel &panel;
    int seq = -1, tick = 0;
    juce::Image cache;
    juce::String cacheKey;
};

/* ---------------------------------------------------------------------------- the view --- */
template <class T, class... A> T *StudioView::add(A &&...a)
{
    auto p = std::make_unique<T>(std::forward<A>(a)...);
    auto *raw = p.get();
    addAndMakeVisible(*raw);
    parts.push_back(std::move(p));
    return raw;
}

StudioView::StudioView(HolyMolyProcessor &p, HolyMolyPanel &pn) : proc(p), panel(pn)
{
    setSize(W, H);
    build();
    startTimerHz(30);
}
StudioView::~StudioView() { stopTimer(); }
void StudioView::timerCallback()
{
    if (!isShowing()) return;
    for (auto &pt : parts) pt->poll();
}
void StudioView::resized() {}

swtd::Found StudioView::tipAt(juce::Component &c, juce::Point<int>)
{
    if (auto *pt = dynamic_cast<Part *>(&c)) return pt->tip();
    return {};
}

void StudioView::build()
{
    auto P = [this](int i) { return [this, i]() -> juce::RangedAudioParameter * { return proc.param(i); }; };
    auto G = [this](const char *id) { return [this, id]() -> juce::RangedAudioParameter * { return proc.apvts.getParameter(id); }; };
    constexpr float KW = 70.0f, KH = 80.0f;
    auto knob = [&](float x, float y, std::function<juce::RangedAudioParameter *()> t, const char *l, Colour c, float d = 38.0f) {
        add<SKnob>(std::move(t), l, c, d)->setBounds((int)x, (int)y, (int)KW, (int)KH);
    };
    auto card = [&](float x, float y, float w, float h, const char *code, const char *t, Colour c) { cards.push_back({{x, y, w, h}, code, t, c}); };

    /* ---- header: the name, the program (< >), KEY MODE, VOICES, MENU, WRITE, PANEL */
    {
        add<GlassButton>("<", [this](juce::Component &) { panel.stepProgram(-1); }, C_HEAD)->setBounds(260, 16, 36, 50);
        add<ProgDisplay>(proc, panel)->setBounds(300, 14, 560, 54);
        add<GlassButton>(">", [this](juce::Component &) { panel.stepProgram(1); }, C_HEAD)->setBounds(864, 16, 36, 50);
        add<SList>(P(P_KEYMODE), "KEY MODE", C_HEAD)->setBounds(924, 18, 290, 26);
        add<SSeg>(juce::StringArray{"4", "8", "16"}, C_HEAD, G("voices"))->setBounds(1004, 46, 120, 22);
        add<SSeg>(juce::StringArray{"HOST SYNC"}, C_SEQ, G("host_sync"))->setBounds(1132, 46, 112, 22);
        knob(1236, 6, G("volume"), "VOLUME", C_HEAD, 32);
        add<GlassButton>("HOLYMOLY", [this](juce::Component &) { if (onDemon) onDemon(); }, Colour(0xffff4030))->setBounds(1312, 20, 88, 42);
        add<GlassButton>("PHONE", [this](juce::Component &c) { proc.remote.showPanel(*this, c.getBounds().expanded(0, 4)); }, C_FX)->setBounds(1408, 20, 92, 42);
        add<GlassButton>("MENU", [this](juce::Component &c) { panel.globalsMenu(c.getScreenBounds()); }, C_HEAD)->setBounds(1546, 20, 96, 42);
        add<GlassButton>("WRITE", [this](juce::Component &) { panel.writeDialog(); }, C_HEAD)->setBounds(1650, 20, 96, 42);
        add<GlassButton>("PANEL", [this](juce::Component &) { if (onPanel) onPanel(); }, C_HEAD)->setBounds(1754, 20, 104, 42);
    }

    /* ---- row 1: the four oscillators, the low pass */
    const float Y1 = 86, H1 = 262;
    for (int o = 0; o < NOSC; o++) {
        float x = 18 + (float)o * 302;
        static const char *const T[] = {"OSC 1  ANALOG", "OSC 2  ANALOG", "OSC 3  DIGITAL", "OSC 4  DIGITAL"};
        static const char *const C[] = {"01", "02", "03", "04"};
        card(x, Y1, 292, H1, C[o], T[o], C_OSC);
        add<SList>(P(oscP(o, OSC_SHAPE)), "SHAPE", C_OSC)->setBounds((int)x + 12, (int)Y1 + 34, 268, 26);
        knob(x + 6, Y1 + 66, P(oscP(o, OSC_FREQ)), "FREQ", C_OSC);
        knob(x + 76, Y1 + 66, P(oscP(o, OSC_FINE)), "FINE", C_OSC);
        knob(x + 146, Y1 + 66, P(oscP(o, OSC_LEVEL)), "LEVEL", C_OSC);
        knob(x + 216, Y1 + 66, P(oscP(o, OSC_GLIDE)), "GLIDE", C_OSC);
        float y2 = Y1 + 160;
        if (o >= 2) {
            knob(x + 6, y2, P(oscP(o, OSC_FM)), o == 2 ? "FM 4>3" : "FM 3>4", C_OSC);
            knob(x + 76, y2, P(oscP(o, OSC_RING)), o == 2 ? "RING 4>3" : "RING 3>4", C_OSC);
            add<SList>(P(oscP(o, OSC_SHSEQ)), "SHAPE SEQ", C_OSC)->setBounds((int)x + 150, (int)y2 + 26, 130, 26);
        } else if (o == 0) {
            knob(x + 6, y2, P(P_NOISE), "NOISE", C_OSC);
            knob(x + 76, y2, P(P_EXTIN), "EXT IN", C_OSC);
            knob(x + 146, y2, P(P_SLOP), "SLOP", C_OSC);
        } else {
            add<SSeg>(juce::StringArray{"SYNC 2>1"}, C_OSC, P(P_SYNC))->setBounds((int)x + 12, (int)y2 + 26, 120, 26);
            knob(x + 146, y2, P(P_PWRANGE), "BEND", C_OSC);
            knob(x + 216, y2, P(P_XPOSE), "TRANSP", C_OSC);
        }
    }
    {
        float x = 1226;
        card(x, Y1, 636, H1, "05", "LOW PASS FILTER", C_FLT);
        add<FilterGraph>(proc)->setBounds((int)x + 12, (int)Y1 + 34, 320, 180);
        add<SSeg>(juce::StringArray{"2 POLE", "4 POLE"}, C_FLT, P(P_LP_4POLE))->setBounds((int)x + 12, (int)Y1 + 222, 200, 26);
        knob(x + 346, Y1 + 34, P(P_LP_FREQ), "CUTOFF", C_FLT);
        knob(x + 416, Y1 + 34, P(P_LP_RES), "RESO", C_FLT);
        knob(x + 486, Y1 + 34, P(P_LP_ENV), "ENV AMT", C_FLT);
        knob(x + 556, Y1 + 34, P(P_LP_VEL), "VELO", C_FLT);
        knob(x + 346, Y1 + 128, P(P_LP_KEY), "KEY AMT", C_FLT);
        knob(x + 416, Y1 + 128, P(P_LP_AUDIO), "AUDIO MOD", C_FLT);
        knob(x + 486, Y1 + 128, P(P_LP_SPLIT), "L/R SPLIT", C_FLT);
        knob(x + 556, Y1 + 128, P(P_HP_FREQ), "HIGH PASS", C_FX);
        add<SSeg>(juce::StringArray{"HP POST", "HP PRE"}, C_FX, P(P_HP_PRE))->setBounds((int)x + 410, (int)Y1 + 222, 214, 26);
    }

    /* ---- row 2: the three envelopes, the four LFOs */
    const float Y2 = 360, H2 = 246;
    auto env = [&](float x, const char *code, const char *t, Colour c, int a, int d, int s, int r, int dl) {
        card(x, Y2, 362, H2, code, t, c);
        add<EnvGraph>(proc, a, d, s, r, dl, c)->setBounds((int)x + 12, (int)Y2 + 34, 338, 112);
    };
    env(18, "06", "FILTER ENVELOPE", C_ENV, P_LP_ATT, P_LP_DEC, P_LP_SUS, P_LP_REL, -1);
    knob(30, Y2 + 154, P(P_LP_ATT), "ATTACK", C_ENV); knob(100, Y2 + 154, P(P_LP_DEC), "DECAY", C_ENV);
    knob(170, Y2 + 154, P(P_LP_SUS), "SUSTAIN", C_ENV); knob(240, Y2 + 154, P(P_LP_REL), "RELEASE", C_ENV);
    add<SSeg>(juce::StringArray{"EXP", "LIN"}, C_ENV, P(P_ENVSHAPE))->setBounds(316, (int)Y2 + 182, 56, 26);
    env(392, "07", "AMP ENVELOPE", C_VCA, P_VCA_ATT, P_VCA_DEC, P_VCA_SUS, P_VCA_REL, -1);
    knob(398, Y2 + 154, P(P_VCA_ENV), "ENV AMT", C_VCA); knob(468, Y2 + 154, P(P_VCA_VEL), "VELO", C_VCA);
    knob(538, Y2 + 154, P(P_VCA_LEVEL), "VCA LEVEL", C_VCA);
    add<SList>(P(P_PAN), "", C_VCA)->setBounds(612, (int)Y2 + 182, 130, 26);
    env(766, "08", "ENVELOPE 3", C_E3, P_E3_ATT, P_E3_DEC, P_E3_SUS, P_E3_REL, P_E3_DELAY);
    knob(772, Y2 + 154, P(P_E3_AMT), "AMOUNT", C_E3); knob(842, Y2 + 154, P(P_E3_VEL), "VELO", C_E3);
    knob(912, Y2 + 154, P(P_E3_DELAY), "DELAY", C_E3);
    add<SList>(P(P_E3_DEST), "", C_E3)->setBounds(986, (int)Y2 + 182, 130, 26);
    {
        float x = 1140;
        card(x, Y2, 722, H2, "09", "LFO 1 - 4", C_LFO);
        for (int l = 0; l < NLFO; l++) {
            float cx = x + 12 + (float)l * 177;
            add<SList>(P(lfoP(l, LFO_SHAPE)), "", C_LFO)->setBounds((int)cx, (int)Y2 + 34, 166, 26);
            knob(cx + 8, Y2 + 64, P(lfoP(l, LFO_FREQ)), l == 0 ? "RATE 1" : l == 1 ? "RATE 2" : l == 2 ? "RATE 3" : "RATE 4", C_LFO);
            knob(cx + 88, Y2 + 64, P(lfoP(l, LFO_AMT)), "AMOUNT", C_LFO);
            add<SList>(P(lfoP(l, LFO_DEST)), "", C_LFO)->setBounds((int)cx, (int)Y2 + 150, 166, 26);
            add<SSeg>(juce::StringArray{"KEY SYNC"}, C_LFO, P(lfoP(l, LFO_KEYSYNC)))->setBounds((int)cx + 20, (int)Y2 + 184, 126, 24);
        }
    }

    /* ---- row 3: the modulators, the effects in order, the sequencer */
    const float Y3 = 618, H3 = 170;
    {
        float x = 18;
        card(x, Y3, 512, H3, "10", "MODULATORS", C_MOD);
        for (int m = 0; m < NMODSLOT; m++) {
            float y = Y3 + 34 + (float)m * 32;
            add<SList>(P(modP(m, MOD_SRC)), "", C_MOD)->setBounds((int)x + 12, (int)y, 118, 26);
            add<SBar>(P(modP(m, MOD_AMT)), C_MOD)->setBounds((int)x + 132, (int)y, 112, 26);
            add<SList>(P(modP(m, MOD_DST)), "", C_MOD)->setBounds((int)x + 246, (int)y, 118, 26);
        }
        /* the fixed controllers: which one, then its amount and where it goes */
        auto F = [this](int f) { return [this, f]() -> juce::RangedAudioParameter * { return proc.param(fixP(fixedSel, f)); }; };
        juce::StringArray fx;
        for (int i = 0; i < NFIXED; i++) fx.add(juce::String(FIXED_NAME[i]).toUpperCase());
        add<LocalList>(fx, C_MOD, [this] { return fixedSel; }, [this](int k) { fixedSel = k; })->setBounds((int)x + 380, (int)Y3 + 34, 120, 26);
        add<SBar>(F(FIX_AMT), C_MOD)->setBounds((int)x + 380, (int)Y3 + 66, 120, 26);
        add<SList>(F(FIX_DST), "", C_MOD)->setBounds((int)x + 380, (int)Y3 + 98, 120, 26);
    }
    {
        float x = 542;
        card(x, Y3, 634, H3, "11", "FEEDBACK  DISTORTION  DELAY  HACK", C_FX);
        const char *nm[9] = {"FB FREQ", "FB LEVEL", "DISTORT", "TIME", "LEVEL", "FB 1", "FB > FILT", "HACK", "VOICE VOL"};
        auto T = [this](int f) { return [this, f]() -> juce::RangedAudioParameter * { return proc.param(tapP(tapSel, f)); }; };
        std::function<juce::RangedAudioParameter *()> tg[9] = {P(P_FB_FREQ), P(P_FB_LEVEL), P(P_DIST), T(TAP_TIME), T(TAP_AMT), P(P_DFB1), P(P_DFB2), P(P_HACK), P(P_VOICE_VOL)};
        for (int k = 0; k < 9; k++)
            add<SKnob>(tg[k], nm[k], C_FX, 34.0f)->setBounds((int)(x + 8 + 68.5f * (float)k), (int)Y3 + 32, 68, (int)KH);
        add<SSeg>(juce::StringArray{"GRUNGE"}, C_FX, P(P_FB_GRUNGE))->setBounds((int)x + 16, (int)Y3 + 122, 122, 26);
        add<SSeg>(juce::StringArray{"POST", "PRE"}, C_FX, P(P_DIST_PRE))->setBounds((int)x + 148, (int)Y3 + 122, 66, 26);
        add<SSeg>(juce::StringArray{"TAP 1", "TAP 2", "TAP 3"}, C_FX, [this] { return tapSel; }, [this](int k) { tapSel = k; })
            ->setBounds((int)x + 222, (int)Y3 + 122, 196, 26);
    }
    {
        float x = 1188;
        card(x, Y3, 674, H3, "12", "SEQUENCER  4 x 16", C_SEQ);
        for (int s = 0; s < NSEQ; s++)
            add<SList>(P(P_SEQ1_DEST + s), "", C_SEQ)->setBounds((int)x + 12, (int)Y3 + 34 + s * 26, 108, 24);
        add<SeqGrid>(proc)->setBounds((int)x + 126, (int)Y3 + 32, 536, 106);
        add<SSeg>(juce::StringArray{"RUN"}, C_SEQ, G("seq_run"))->setBounds((int)x + 12, (int)Y3 + 140, 70, 24);
        add<SList>(P(P_BPM), "BPM", C_SEQ)->setBounds((int)x + 92, (int)Y3 + 140, 150, 24);
        add<SList>(P(P_CLKDIV), "", C_SEQ)->setBounds((int)x + 250, (int)Y3 + 140, 120, 24);
        add<SList>(P(P_TRIGGER), "TRIG", C_SEQ)->setBounds((int)x + 380, (int)Y3 + 140, 282, 24);
    }
}

void StudioView::paint(juce::Graphics &g)
{
    float sc = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (!backdrop.isValid() || std::abs(sc - backdropScale) > 0.01f) {
        backdropScale = sc;
        int iw = (int)std::lround(W * sc), ih = (int)std::lround(H * sc);
        backdrop = juce::Image(juce::Image::RGB, iw, ih, false);
        juce::Graphics b(backdrop);
        b.addTransform(juce::AffineTransform::scale(sc));
        b.setGradientFill(juce::ColourGradient(Colour(0xff07071a), 0, 0, Colour(0xff0c0b22), 0, (float)H, false));
        b.fillAll();
        auto haze = [&](float x, float y, float r, Colour c) {
            juce::ColourGradient h(c, x, y, c.withAlpha(0.0f), x + r, y, true);
            b.setGradientFill(h); b.fillEllipse(x - r, y - r * 0.6f, r * 2, r * 1.2f);
        };
        haze(200, 760, 900, Colour(0x2aff3b2e));
        haze(1700, 60, 1000, Colour(0x2a4a46c8));
        haze(940, 400, 1100, Colour(0x14383680));
        for (float x = 0; x < W; x += 40) { b.setColour(Colour(0x07ffffff)); b.drawLine(x, 0, x, (float)H, 0.5f); }
        for (float y = 0; y < H; y += 40) { b.setColour(Colour(0x07ffffff)); b.drawLine(0, y, (float)W, y, 0.5f); }
        for (auto &c : cards) {
            auto r = c.r;
            b.setColour(Colour(0x66000000)); b.fillRoundedRectangle(r.translated(0, 3), 7.0f);
            b.setColour(GLASS); b.fillRoundedRectangle(r, 7.0f);
            juce::ColourGradient top(Colour(0x10ffffff), 0, r.getY(), Colour(0x00ffffff), 0, r.getY() + 40, false);
            b.setGradientFill(top); b.fillRoundedRectangle(r, 7.0f);
            b.setColour(EDGE); b.drawRoundedRectangle(r, 7.0f, 1.0f);
            corners(b, r.reduced(4.0f), c.c.withAlpha(0.6f), 10.0f, 1.4f);
            b.setFont(mono(12.5f)); b.setColour(c.c.withAlpha(0.7f));
            b.drawText(c.code, juce::Rectangle<float>(r.getX() + 14, r.getY() + 8, 26, 18), juce::Justification::centredLeft);
            b.setFont(title(16.0f));
            glowText(b, c.title, juce::Rectangle<float>(r.getX() + 40, r.getY() + 7, r.getWidth() - 56, 20), juce::Justification::centredLeft, TXT, 0.6f);
        }
        /* the name */
        b.setFont(rvui::font(rvui::Face::logo, 36.0f));
        glowText(b, "HOLYMOLY", juce::Rectangle<float>(22, 14, 230, 40), juce::Justification::centredLeft, C_HEAD.interpolatedWith(WHITE, 0.15f), 1.2f);
        b.setFont(label(12.5f)); b.setColour(DIM);
        b.drawText("STUDIO", juce::Rectangle<float>(24, 52, 200, 16), juce::Justification::centredLeft);
        b.setFont(label(13.0f));
        b.drawText("VOICES", juce::Rectangle<float>(924, 48, 76, 18), juce::Justification::centredLeft);
        b.drawText("SWTDR34MZ", juce::Rectangle<float>((float)W - 220, (float)H - 12, 200, 11), juce::Justification::centredRight);
        juce::Image::BitmapData bd(backdrop, juce::Image::BitmapData::readWrite);
        juce::Random gr(77);
        for (int y = 0; y < bd.height; y++)
            for (int x = 0; x < bd.width; x++) {
                auto c = bd.getPixelColour(x, y);
                int n = gr.nextInt(9) - 4;
                bd.setPixelColour(x, y, Colour((juce::uint8)juce::jlimit(0, 255, c.getRed() + n), (juce::uint8)juce::jlimit(0, 255, c.getGreen() + n),
                                               (juce::uint8)juce::jlimit(0, 255, c.getBlue() + n)));
            }
    }
    g.drawImage(backdrop, juce::Rectangle<float>(0, 0, (float)W, (float)H));
}

/* ------------------------------------------------------------------------------ HOLYMOLY mode's page --- */
/* HOLYMOLY's own layer over the Evolver: unison, detune and drift, the spread; the shaper before the filter, the
 * second distortion after it; eight more mod slots. A sheet of dark red glass over the panel or STUDIO; X, Esc or a
 * click beside it closes it */
class DemonView : public juce::Component, private juce::Timer
{
public:
    DemonView(HolyMolyProcessor &p, std::function<void()> close) : proc(p), onClose(std::move(close))
    {
        auto P = [this](int i) { return [this, i]() -> juce::RangedAudioParameter * { return proc.param(i); }; };
        const Colour R(0xffff4030);
        auto add = [this](auto *c, int x, int y, int w, int h) { addAndMakeVisible(*c); c->setBounds(x, y, w, h); parts.emplace_back(c); };
        add(new SSeg(juce::StringArray{"OFF", "ON"}, R, P(P_DEMON)), 40, 86, 150, 30);
        const int kx = 210;
        const char *nm[] = {"UNISON", "DETUNE", "DRIFT", "SPREAD"};
        const int pp[] = {P_DM_UNISON, P_DM_DETUNE, P_DM_DRIFT, P_DM_SPREAD};
        for (int i = 0; i < 4; i++) add(new SKnob(P(pp[i]), nm[i], R, 42.0f), kx + i * 80, 66, 76, 88);
        add(new SKnob(P(P_DM_SHAPER), "SHAPER", R, 42.0f), 560, 66, 76, 88);
        add(new SSeg(juce::StringArray{"TUBE", "FOLD", "HARD"}, R, P(P_DM_DTYPE)), 660, 70, 170, 26);
        add(new SKnob(P(P_DM_DRIVE), "DRIVE", R, 36.0f), 660, 100, 76, 84);
        add(new SKnob(P(P_DM_MIX), "MIX", R, 36.0f), 750, 100, 76, 84);
        for (int m = 0; m < NDMOD; m++) {
            int x = 40 + (m / 4) * 460, y = 256 + (m % 4) * 40;
            { auto *sl = new SList(P(dmodP(m, MOD_SRC)), juce::String(m + 5), R); sl->labelW = 26.0f; add(sl, x, y, 160, 28); }
            add(new SBar(P(dmodP(m, MOD_AMT)), R), x + 166, y, 120, 28);
            add(new SList(P(dmodP(m, MOD_DST)), "", R), x + 292, y, 140, 28);
        }
        startTimerHz(20);
    }
    ~DemonView() override { stopTimer(); for (auto *c : parts) delete c; }
    static constexpr int W = 960, H = 440;
    void paint(juce::Graphics &g) override
    {
        auto r = getLocalBounds().toFloat().reduced(2.0f);
        g.setColour(Colour(0xaa000000)); g.fillRoundedRectangle(r.translated(0, 6), 12.0f);
        juce::ColourGradient bg(Colour(0xff140608), r.getX(), r.getY(), Colour(0xff0a0306), r.getX(), r.getBottom(), false);
        g.setGradientFill(bg); g.fillRoundedRectangle(r, 12.0f);
        juce::ColourGradient haze(Colour(0x40ff3020), r.getX() + 80, r.getY(), Colour(0x00ff3020), r.getX() + 80, r.getY() + 260, true);
        g.setGradientFill(haze); g.fillRoundedRectangle(r, 12.0f);
        g.setColour(Colour(0xff5a1810)); g.drawRoundedRectangle(r, 12.0f, 1.4f);
        corners(g, r.reduced(6.0f), Colour(0xccff4030), 14.0f, 1.6f);
        g.setFont(title(24.0f));
        glowText(g, "HOLYMOLY MODE", {40.0f, 16.0f, 400.0f, 34.0f}, juce::Justification::centredLeft, Colour(0xffff6a50), 1.4f);
        g.setFont(label(13.0f)); g.setColour(DIM);
        g.drawText("HOLYMOLY's own layer over the Evolver. Off: the Evolver as it is.", juce::Rectangle<float>(300, 24, 560, 20), juce::Justification::centredLeft);
        g.setFont(label(13.5f)); g.setColour(TXT.withAlpha(0.8f));
        g.drawText("MOD SLOTS 5 - 12", juce::Rectangle<float>(40, 224, 300, 20), juce::Justification::centredLeft);
        g.drawText("DISTORTION 2", juce::Rectangle<float>(660, 48, 200, 18), juce::Justification::centredLeft);
        // close
        auto x = closeBox();
        g.setColour(TXT.withAlpha(hoverX ? 0.95f : 0.6f));
        g.drawLine(x.getX() + 6, x.getY() + 6, x.getRight() - 6, x.getBottom() - 6, 1.8f);
        g.drawLine(x.getRight() - 6, x.getY() + 6, x.getX() + 6, x.getBottom() - 6, 1.8f);
    }
    juce::Rectangle<float> closeBox() const { return {(float)getWidth() - 46.0f, 14.0f, 28.0f, 28.0f}; }
    void mouseMove(const juce::MouseEvent &e) override { bool h = closeBox().contains(e.position); if (h != hoverX) { hoverX = h; repaint(); } }
    void mouseUp(const juce::MouseEvent &e) override { if (closeBox().contains(e.position) && onClose) onClose(); }
    bool keyPressed(const juce::KeyPress &k) override { if (k == juce::KeyPress::escapeKey && onClose) { onClose(); return true; } return false; }
    swtd::Found tipAt(juce::Component &c) { if (auto *pt = dynamic_cast<Part *>(&c)) return pt->tip(); return {}; }

private:
    void timerCallback() override { if (isShowing()) for (auto *c : parts) c->poll(); }
    HolyMolyProcessor &proc;
    std::function<void()> onClose;
    std::vector<Part *> parts;
    bool hoverX = false;
};

std::unique_ptr<juce::Component> makeDemonView(HolyMolyProcessor &p, std::function<void()> close)
{
    auto v = std::make_unique<DemonView>(p, std::move(close));
    v->setSize(DemonView::W, DemonView::H);
    v->setWantsKeyboardFocus(true);
    return v;
}
swtd::Found demonTip(juce::Component &view, juce::Component &c)
{
    if (auto *d = dynamic_cast<DemonView *>(&view)) return d->tipAt(c);
    return {};
}
