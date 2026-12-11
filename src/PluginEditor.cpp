/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (HOLYMOLY) */
#include "PluginEditor.h"
#include <cstdlib>
#include "StudioView.h"
#include "SwtdPresets.h"
#include "PanelDialog.h"
#include "PatchFolderIO.h"
#include "WindowSize.h"
#include "ui/Render.h"

using namespace rvui;
using namespace hm;
using Panel = HolyMolyPanel;

namespace
{
constexpr float KD = 62.0f;                      /* a knob's square (the knob 76 % of it, its scale round it) */
constexpr float KSTEP = 56.0f;                   /* a sequencer step's */
constexpr float BW = 30.0f, BH = 16.0f;          /* a key's (the Evolver's grey pill) */
constexpr float BM = 14.0f;   /* round a key, inside its own component: room for its glow on the panel and its shadow */
constexpr float WOOD = 26.0f;
constexpr float LG = 1.3f;   /* the legends' print: readable on a laptop's screen */

/* the three rows: their frames' tops and bottoms, the knobs' two lines in each */
constexpr float B1T = 18, B1B = 262, B2T = 274, B2B = 518, B3T = 530, B3B = 774;
constexpr float A1 = 84, C1 = 186, A2 = 340, C2 = 442, A3 = 596, C3 = 698;

static bool hostMenu(juce::Component &c, const juce::MouseEvent &e, juce::RangedAudioParameter *p)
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

/* ------------------------------------------------------------------------------- a knob --- */
/* a parameter's knob (target: which one now - the oscillator, LFO, slot chosen), or, with no parameter, a selector
 * (steps: turned a detent at a time; pos: where its line points) */
class Knob : public juce::Component, public Panel::Live
{
public:
    using Target = std::function<juce::RangedAudioParameter *()>;
    Knob(Target t, std::function<void(juce::RangedAudioParameter *)> touched) : target(std::move(t)), onTouch(std::move(touched)) {}
    std::function<void(int)> steps;
    std::function<float()> pos;

    void paint(juce::Graphics &g) override
    {
        /* the knob turns as a whole: its own wear (the thumb's shine, smudges, grime in the knurling, dust, a scuff) turns
           with its line - the lamp's light on it stays where the lamp is (in the panel's picture under it). The wear is
           drawn once into a picture at the screen's resolution and only turned after that */
        auto cap = capOf(getLocalBounds().toFloat());
        const float pos = juce::jlimit(0.0f, 1.0f, shownPos), ang = -2.4f + pos * 4.8f;
        const float ps = juce::jlimit(1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        if (!wearImg.isValid() || std::abs(ps - wearScale) > 0.05f) {
            wearScale = ps;
            wearImg = juce::Image(juce::Image::ARGB, juce::jmax(1, (int)std::ceil(cap.getWidth() * ps)), juce::jmax(1, (int)std::ceil(cap.getHeight() * ps)), true);
            juce::Graphics wg(wearImg);
            wg.addTransform(juce::AffineTransform::scale(ps));
            drawKnobWear(wg, cap.withPosition(0.0f, 0.0f), 1 + getX() * 13 + getY() * 7);
        }
        g.drawImageTransformed(wearImg, juce::AffineTransform::scale(1.0f / ps).translated(cap.getX(), cap.getY()).rotated(ang, cap.getCentreX(), cap.getCentreY()));
        rvart::knobPointer(g, cap, pos, 2.4f / juce::MathConstants<float>::pi, rvart::BLACK, 1 + getX() * 7 + getY() * 131);
    }
    bool isBipolar() const { return bipolar; }
    static juce::Rectangle<float> capOf(juce::Rectangle<float> r)
    {
        float d = juce::jmin(r.getWidth(), r.getHeight()) * 0.76f;
        return r.withSizeKeepingCentre(d, d);
    }
    void poll() override
    {
        auto *p = target ? target() : nullptr;
        float ps = p ? p->getValue() : pos ? pos() : 0.0f;
        bool bip = false;
        if (auto *ip = dynamic_cast<juce::AudioParameterInt *>(p))
            bip = ip->getRange().getStart() < 0;
        if (ps != shownPos) {
            shownPos = ps;
            repaint();
        }
        if (bip != bipolar && p != nullptr) {
            bipolar = bip;
            if (auto *pn = dynamic_cast<Panel *>(getParentComponent()))
                pn->redrawPanel();
        }
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        rightClick = e.mods.isPopupMenu();
        if (hostMenu(*this, e, target ? target() : nullptr))
            return;
        startY = e.position.y;
        acc = 0.0f;
        if (auto *p = target ? target() : nullptr) {
            if (auto *ip = dynamic_cast<juce::AudioParameterInt *>(p))
                startV = ip->get();
            else
                startV = (int)std::lround(p->getValue() * 1000.0f);
            p->beginChangeGesture();
            if (onTouch)
                onTouch(p);
        }
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (rightClick || e.mods.isPopupMenu())
            return;
        float dy = startY - e.position.y;
        bool fine = e.mods.isShiftDown();
        auto *p = target ? target() : nullptr;
        if (!p) {
            if (steps) {
                float st = fine ? 22.0f : 11.0f;
                int n = (int)((dy - acc) / st);
                if (n != 0) {
                    acc += (float)n * st;
                    steps(n);
                }
            }
            return;
        }
        if (onTouch)
            onTouch(p);
        if (auto *ip = dynamic_cast<juce::AudioParameterInt *>(p)) {
            int lo = ip->getRange().getStart(), hi = ip->getRange().getEnd(), range = hi - lo;
            float px = juce::jlimit(1.0f, 22.0f, 230.0f / (float)juce::jmax(1, range)) * (fine ? 4.0f : 1.0f);
            p->setValueNotifyingHost(p->convertTo0to1((float)juce::jlimit(lo, hi, startV + (int)std::lround(dy / px))));
        } else {
            float v = juce::jlimit(0.0f, 1.0f, (float)startV / 1000.0f + dy / (fine ? 900.0f : 220.0f));
            p->setValueNotifyingHost(v);
        }
    }
    void mouseUp(const juce::MouseEvent &) override
    {
        if (rightClick) {
            rightClick = false;
            return;
        }
        if (auto *p = target ? target() : nullptr)
            p->endChangeGesture();
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override
    {
        int d = w.deltaY > 0 ? 1 : w.deltaY < 0 ? -1 : 0;
        auto *p = target ? target() : nullptr;
        if (d == 0)
            return;
        if (!p) {
            if (steps)
                steps(d);
            return;
        }
        if (onTouch)
            onTouch(p);
        p->beginChangeGesture();
        if (auto *ip = dynamic_cast<juce::AudioParameterInt *>(p)) {
            int range = ip->getRange().getLength();
            int step = range > 200 ? 2 : 1;
            p->setValueNotifyingHost(p->convertTo0to1((float)juce::jlimit(ip->getRange().getStart(), ip->getRange().getEnd(), ip->get() + d * step)));
        } else
            p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, p->getValue() + 0.01f * (float)d));
        p->endChangeGesture();
    }
    void mouseDoubleClick(const juce::MouseEvent &e) override
    {
        if (e.mods.isPopupMenu())
            return;
        if (auto *p = target ? target() : nullptr) {
            p->beginChangeGesture();
            p->setValueNotifyingHost(p->getDefaultValue());
            p->endChangeGesture();
        }
    }

private:
    Target target;
    std::function<void(juce::RangedAudioParameter *)> onTouch;
    bool bipolar = false, rightClick = false;
    float shownPos = -1.0f, startY = 0.0f, acc = 0.0f;
    juce::Image wearImg;                        /* (its wear, drawn once; turned with it) */
    float wearScale = 0.0f;
    int startV = 0;
public:
    swtd::Found tip() { swtd::Found f; f.param = target ? target() : nullptr; f.label = label; return f; }
    juce::String label;
};

/* ------------------------------------------------------------------------------ a key --- */
class Btn : public juce::Component, public Panel::Live
{
public:
    Btn(std::function<void()> press, std::function<bool()> on) : onPress(std::move(press)), isOn(std::move(on))
    {
        setRepaintsOnMouseActivity(true);
    }
    std::function<juce::RangedAudioParameter *()> param;   /* its parameter (a right click: the host's menu) */
    std::function<void(juce::Rectangle<int>)> onRight;
    void setPress(std::function<void()> f) { onPress = std::move(f); }
    void paint(juce::Graphics &g) override
    {
        if (red) {   /* (HOLYMOLY mode's key: its own light, red) */
            const auto a = col::accent, b = col::accentDeep, c = col::accentOff;
            col::accent = juce::Colour(0xffff3020), col::accentDeep = juce::Colour(0xffa0120a), col::accentOff = juce::Colour(0xff2a0a08);
            drawButtonLight(g, capOf(getLocalBounds().toFloat()), lit, down, isMouseOver());
            col::accent = a, col::accentDeep = b, col::accentOff = c;
            return;
        }
        drawButtonLight(g, capOf(getLocalBounds().toFloat()), lit, down, isMouseOver());
    }
    bool red = false;
    static juce::Rectangle<float> capOf(juce::Rectangle<float> r) { return r.reduced(BM + 1.0f); }
    bool hitTest(int x, int y) override { return capOf(getLocalBounds().toFloat()).expanded(4.0f).contains((float)x, (float)y); }
    bool isLit() const { return lit; }
    void poll() override
    {
        bool l = isOn ? isOn() : false;
        if (l != lit) {
            lit = l;
            repaint();
        }
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (e.mods.isPopupMenu()) {
            if (param && param())
                hostMenu(*this, e, param());
            else if (onRight)
                onRight(getScreenBounds());
            return;
        }
        down = true;
        repaint();
        if (onPress)
            onPress();
        poll();
    }
    void mouseUp(const juce::MouseEvent &) override
    {
        down = false;
        repaint();
    }

private:
    std::function<void()> onPress;
    std::function<bool()> isOn;
    bool lit = false, down = false;
public:
    swtd::Found tip() { swtd::Found f; f.param = param ? param() : nullptr; f.label = label; return f; }
    juce::String label;
};

/* ----------------------------------------------------------------------------- LEDs --- */
class Leds : public juce::Component, public Panel::Live
{
public:
    Leds(int n, std::function<float(int)> level, std::function<void(int)> pick = {}, bool horizontal = false)
        : n(n), level(std::move(level)), pick(std::move(pick)), horizontal(horizontal), shown((size_t)n, -1.0f)
    {
    }
    void paint(juce::Graphics &g) override
    {
        for (int i = 0; i < n; i++)
            drawLed(g, centre(i), 4.6f, shown[(size_t)i]);
    }
    void poll() override
    {
        bool ch = false;
        for (int i = 0; i < n; i++) {
            float v = std::round(juce::jlimit(0.0f, 1.0f, level(i)) * 16.0f) / 16.0f;
            if (v != shown[(size_t)i]) {
                shown[(size_t)i] = v;
                ch = true;
            }
        }
        if (ch)
            repaint();
    }
    std::function<juce::RangedAudioParameter *()> param;
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (hostMenu(*this, e, param ? param() : nullptr) || !pick)
            return;
        float best = 1e9f;
        int bi = 0;
        for (int i = 0; i < n; i++) {
            float d = centre(i).getDistanceFrom(e.position);
            if (d < best) {
                best = d;
                bi = i;
            }
        }
        pick(bi);
    }
    void each(const std::function<void(juce::Point<float>, float)> &f) const
    {
        for (int i = 0; i < n; i++)
            f(centre(i) + getPosition().toFloat(), juce::jmax(0.0f, shown[(size_t)i]));
    }

private:
    static constexpr int LM = 9;   /* (room for their glow inside the component: no box) */
    bool grown = false, growing = false;
    void resized() override
    {
        if (grown || growing)
            return;
        grown = growing = true;
        setBounds(getBounds().expanded(LM));
        growing = false;
    }
    bool hitTest(int x, int y) override { return getLocalBounds().reduced(LM - 2).contains(x, y); }
    juce::Point<float> centre(int i) const
    {
        const float w = (float)getWidth() - 2.0f * LM, h = (float)getHeight() - 2.0f * LM;
        if (horizontal)
            return {LM + ((float)i + 0.5f) * w / (float)n, LM + h * 0.5f};
        return {LM + w * 0.5f, LM + ((float)i + 0.5f) * h / (float)n};
    }
    int n;
    std::function<float(int)> level;
    std::function<void(int)> pick;
    bool horizontal;
    std::vector<float> shown;
public:
    swtd::Found tip() { swtd::Found f; f.param = param ? param() : nullptr; return f; }
};

/* ------------------------------------------------------------------- the red display --- */
class Seg : public juce::Component, public Panel::Live
{
public:
    Seg(int n, std::function<juce::String()> text) : n(n), text(std::move(text)) {}
    std::function<void(const juce::MouseEvent &)> onClick;
    std::function<void(int)> onWheel;
    void paint(juce::Graphics &g) override
    {
        drawSeg7(g, getLocalBounds().toFloat(), shown, n, 1.0f);
        drawGlass(g, getLocalBounds().toFloat().reduced(1.0f), 2.0f);
    }
    void poll() override
    {
        auto t = text();
        if (t != shown) {
            shown = t;
            repaint();
        }
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (onClick && !e.mods.isPopupMenu())
            onClick(e);
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override
    {
        int d = w.deltaY > 0 ? 1 : w.deltaY < 0 ? -1 : 0;
        if (d && onWheel)
            onWheel(d);
    }

private:
    int n;
    std::function<juce::String()> text;
    juce::String shown = "~";
};

/* ------------------------------------------- the blue LCD: two lines of sixteen characters --- */
/* as the Evolver's: a backlit blue glass, its pale characters in a 5 x 8 dot cell (the unlit dots faintly there), the
 * glass over it */
class Lcd : public juce::Component, public Panel::Live
{
public:
    explicit Lcd(Panel &p) : panel(p) {}
    std::function<void(const juce::MouseEvent &)> onClick;
    std::function<void(int)> onWheel;
    void poll() override
    {
        auto a = panel.lcdLine(0), b = panel.lcdLine(1);
        if (a != l0 || b != l1) {
            l0 = a;
            l1 = b;
            repaint();
        }
    }
    void paint(juce::Graphics &g) override
    {
        using namespace juce;
        auto r = getLocalBounds().toFloat();
        g.setColour(Colour(0xff05070d));
        g.fillRoundedRectangle(r, 3.0f);
        auto in = r.reduced(5.0f, 4.0f);
        ColourGradient bl(Colour(0xff2a55d8), in.getCentreX(), in.getCentreY(), Colour(0xff1a3496), in.getRight(), in.getBottom(), true);
        g.setGradientFill(bl);
        g.fillRoundedRectangle(in, 2.0f);
        /* the characters: monospaced, pale blue-white, a faint grid of the cells behind */
        const int cols = 16;
        auto tx = in.reduced(6.0f, 4.0f);
        float cw = tx.getWidth() / (float)cols, ch = tx.getHeight() * 0.5f;
        for (int line = 0; line < 2; line++)
            for (int c = 0; c < cols; c++) {
                auto cell = Rectangle<float>(tx.getX() + cw * (float)c, tx.getY() + ch * (float)line, cw, ch).reduced(cw * 0.08f, ch * 0.1f);
                g.setColour(Colour(0xff3a66e6).withAlpha(0.35f));
                g.fillRect(cell);
            }
        g.setFont(font(Face::mono, ch * 0.92f));
        for (int line = 0; line < 2; line++) {
            auto s = (line ? l1 : l0).paddedRight(' ', cols).substring(0, cols);
            for (int c = 0; c < cols; c++) {
                auto cell = Rectangle<float>(tx.getX() + cw * (float)c, tx.getY() + ch * (float)line, cw, ch);
                g.setColour(Colour(0xffd8e6ff).withAlpha(0.18f));      /* (the light bleeding round each character) */
                g.drawText(String::charToString(s[c]), cell.translated(0.4f, 0.4f), Justification::centred, false);
                g.setColour(Colour(0xffe4eeff));
                g.drawText(String::charToString(s[c]), cell, Justification::centred, false);
            }
        }
        drawGlass(g, r.reduced(1.0f), 3.0f);
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (onClick && !e.mods.isPopupMenu())
            onClick(e);
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override
    {
        int d = w.deltaY > 0 ? 1 : w.deltaY < 0 ? -1 : 0;
        if (d && onWheel)
            onWheel(d);
    }

private:
    Panel &panel;
    juce::String l0, l1;
};
} // namespace

/* ================================================================================= the panel === */
template <class T, class... A> T *Panel::add(A &&...a)
{
    auto c = std::make_unique<T>(std::forward<A>(a)...);
    T *raw = c.get();
    addAndMakeVisible(raw);
    if (auto *l = dynamic_cast<Live *>(raw))
        live.push_back(l);
    parts.push_back(std::move(c));
    return raw;
}

Panel::HolyMolyPanel(HolyMolyProcessor &p) : proc(p)
{
    setOpaque(true);
    rvart::setBlackLine(true);   /* (the Poly Evolver's knobs: a white line, not a dot) */
    rvart::setHQ(winsize::setting("HOLYMOLY", "hq", 1.0) > 0.5);
    int t = (int)winsize::setting("HOLYMOLY", "look", 6.0);
    if (auto *e = std::getenv("HOLYMOLY_LOOK"))   /* (the snapshot tool: either look) */
        t = std::atoi(e);
    rvui::setTheme(t == 6 ? 6 : 5);
    rvart::releaseRendered();
    setLookAndFeel(&look);
    build();
    startTimerHz(30);
}
Panel::~HolyMolyPanel()
{
    stopTimer();
    if (dialog)
        dialog->exitModalState(0);
    delete dialog.getComponent();
    setLookAndFeel(nullptr);
}

void Panel::setLookTheme(int t)
{
    rvui::setTheme(t == 6 ? 6 : 5);
    winsize::remember("HOLYMOLY", {{"look", (double)col::theme}});
    rvart::releaseRendered();
    for (auto *c : getChildren())
        c->repaint();
    redrawPanel();
}

void Panel::touch(int p)
{
    shownParam = p;
    shownGlobal = nullptr;
    shownAt = juce::Time::getMillisecondCounterHiRes();
}
void Panel::touchGlobal(juce::RangedAudioParameter *q)
{
    shownGlobal = q;
    shownParam = -1;
    shownAt = juce::Time::getMillisecondCounterHiRes();
}
void Panel::say(const juce::String &m)
{
    message = m;
    messageAt = juce::Time::getMillisecondCounterHiRes();
}
bool Panel::showingValue() const
{
    return (shownParam >= 0 || shownGlobal) && juce::Time::getMillisecondCounterHiRes() - shownAt < 2500.0;
}

int Panel::miscParam(int i)
{
    static const int M[8] = {P_TRIGGER, P_KEYMODE, P_XPOSE, P_PWRANGE, P_SLOP, P_INMODE, P_ENVSHAPE, P_INHACK};
    return M[juce::jlimit(0, 7, i)];
}

/* the LCD's two lines: the program (its number, its name); a knob in hand: its name and value; news */
juce::String Panel::lcdLine(int line) const
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (message.isNotEmpty() && now - messageAt < 2500.0)
        return line ? message.substring(16) : message.substring(0, 16);
    if (showingValue()) {
        if (shownGlobal)
            return line ? shownGlobal->getCurrentValueAsText() : shownGlobal->getName(16);
        char t[40];
        paramText(shownParam, proc.value(shownParam), t, sizeof t);
        return line ? juce::String(t) : juce::String(PARAMS[shownParam].name);
    }
    int pr = proc.getCurrentProgram();
    if (line == 0) {
        juce::String s = pr < NFACTORY ? "Program: " + juce::String(pr + 1) : "Program: U" + juce::String(pr - NFACTORY + 1);
        return s.paddedRight(' ', 13) + (proc.edited() ? "ED" : "");
    }
    return proc.programName();
}

/* ------------------------------------------------------------------------------- programs --- */
void Panel::stepProgram(int d)
{
    const int n = proc.programCount();
    if (n <= 0)
        return;
    proc.setCurrentProgram((juce::jlimit(0, n - 1, proc.getCurrentProgram()) + d + n) % n);
    shownParam = -1;
    shownGlobal = nullptr;
}

void Panel::programMenu(juce::Rectangle<int> screen)
{
    juce::PopupMenu m;
    m.addSectionHeader("HOLYMOLY");
    for (int i = 0; i < NFACTORY; i++)
        m.addItem(i + 1, juce::String(i + 1).paddedLeft('0', 3) + "   " + proc.getProgramName(i), true, i == proc.getCurrentProgram());
    m.addSectionHeader("YOUR PROGRAMS");
    swtd::presets::addGrouped(m, proc.userCategories, proc.getCurrentProgram() - NFACTORY, [this](juce::PopupMenu &t, int u) {
        int i = NFACTORY + u;
        t.addItem(i + 1, "U" + juce::String(u + 1).paddedLeft('0', 2) + "   " + proc.getProgramName(i), true, i == proc.getCurrentProgram());
    });
    if (proc.userPrograms.empty())
        m.addItem(-1, "(WRITE keeps the sound as a program of your own)", false, false);
    juce::Component::SafePointer<Panel> self(this);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(screen).withMinimumWidth(280), [self](int r) {
        if (self && r > 0) {
            self->proc.setCurrentProgram(r - 1);
            self->shownParam = -1;
            self->shownGlobal = nullptr;
        }
    });
}

void Panel::globalsMenu(juce::Rectangle<int> screen)
{
    juce::PopupMenu m;
    auto glob = [this](const char *id) { return proc.apvts.getParameter(id); };
    m.addItem(1, "STUDIO view (everything on one screen)");
    m.addSeparator();
    m.addSectionHeader("GLOBAL");
    m.addItem(5, "Clock follows the host (HOST SYNC)", true, glob("host_sync")->getValue() > 0.5f);
    m.addItem(6, "MPE (each note its own bend, pressure, slide)", true, proc.mpeOn.load());
    m.addItem(7, "FINISH (the console at the end: EQ, exciter)", true, glob("finish")->getValue() > 0.5f);
    {
        juce::PopupMenu v;
        float cur = glob("vcm")->convertFrom0to1(glob("vcm")->getValue());
        for (int k = 0; k <= 5; k++)
            v.addItem(30 + k, k ? juce::String(k * 20) + " %" : juce::String("Off"), true, std::abs(cur - (float)(k * 20)) < 0.5f);
        m.addSubMenu("VCM (each voice its own character)", v);
    }
    m.addSeparator();
    m.addItem(10, "Load Evolver programs or waves (.syx) ...");
    m.addItem(11, "Save this sound as an Evolver edit buffer (.syx) ...");
    m.addItem(12, "Show the HOLYMOLY folder");
    m.addSeparator();
    m.addItem(20, "Look A: cobalt and amber", true, col::theme == 5);
    m.addItem(21, "Look B: indigo and red", true, col::theme == 6);
    m.addItem(22, "Graphics HQ (sharper knobs, more CPU when drawn)", true, rvart::isHQ());
    m.addSeparator();
    m.addItem(13, "Panic (all sound off)");
    juce::Component::SafePointer<Panel> self(this);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(screen).withMinimumWidth(260), [self, glob](int r) {
        if (!self || r <= 0)
            return;
        auto &pr = self->proc;
        if (r == 1) {
            if (self->onStudio)
                self->onStudio();
        } else if (r == 5) {
            auto *q = glob("host_sync");
            q->beginChangeGesture();
            q->setValueNotifyingHost(q->getValue() > 0.5f ? 0.0f : 1.0f);
            q->endChangeGesture();
            self->touchGlobal(q);
        } else if (r == 7 || (r >= 30 && r <= 35)) {
            auto *q = glob(r == 7 ? "finish" : "vcm");
            q->beginChangeGesture();
            q->setValueNotifyingHost(r == 7 ? (q->getValue() > 0.5f ? 0.0f : 1.0f) : q->convertTo0to1((float)((r - 30) * 20)));
            q->endChangeGesture();
            self->touchGlobal(q);
        } else if (r == 6)
            pr.mpeOn = !pr.mpeOn.load();
        else if (r == 10)
            self->loadSyx();
        else if (r == 11)
            self->saveSyx();
        else if (r == 12) {
            auto f = HolyMolyProcessor::programFolder().getParentDirectory();
            f.createDirectory();
            f.startAsProcess();
        } else if (r == 13)
            pr.command(HolyMolyProcessor::C_PANIC);
        else if (r == 20 || r == 21)
            self->setLookTheme(r == 20 ? 5 : 6);
        else if (r == 22) {
            rvart::setHQ(!rvart::isHQ());
            winsize::remember("HOLYMOLY", {{"hq", rvart::isHQ() ? 1.0 : 0.0}});
            rvart::releaseRendered();
            self->redrawPanel();
        }
    });
}

void Panel::writeDialog()
{
    auto *w = new juce::AlertWindow("WRITE", "Keep the sound as a program of your own:", juce::MessageBoxIconType::NoIcon, this);
    w->setLookAndFeel(&look);
    w->addTextEditor("name", proc.programName(), "Name");
    w->addButton("Write", 1, juce::KeyPress(juce::KeyPress::returnKey));
    w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    pfio::addButtons(*w);   /* Folder, Import... */
    juce::Component::SafePointer<Panel> self(this);
    dialog = w;
    pdlg::showInside(*this, w);
    w->enterModalState(true, juce::ModalCallbackFunction::create([self, w](int r) {
                           if (self && pfio::handle(r, *self, HolyMolyProcessor::programFolder(), ".holymoly", "program", [self] { if (self) { self->proc.rescanUser(); self->repaint(); } }))
                               return;
                           if (self && r == 1) {
                               if (pdlg::checked(self->proc.writeProgram(w->getTextEditorContents("name")), *self) >= 0)
                                   self->say("Written");
                           }
                       }),
                       true);
}

void Panel::loadSyx()
{
    auto start = lastSyxFolder.isDirectory() ? lastSyxFolder : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    chooser = std::make_unique<juce::FileChooser>("Poly Evolver / Evolver programs (.syx)", start, "*.syx;*.SYX", true, false, this);
    juce::Component::SafePointer<Panel> self(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [self](const juce::FileChooser &fc) {
        if (!self)
            return;
        auto f = fc.getResult();
        if (f.existsAsFile()) {
            self->lastSyxFolder = f.getParentDirectory();
            int n = self->proc.importSyx(f);
            if (n > 0 && self->proc.importedFirst >= 0)
                self->proc.setCurrentProgram(self->proc.importedFirst);
            int w = self->proc.importedWaves;
            self->say(n > 0 ? "Loaded " + juce::String(n) + (n == 1 ? " program" : " programs")
                      : w > 0 ? "Loaded " + juce::String(w) + (w == 1 ? " wave" : " waves") : juce::String("Nothing to load"));
        }
    });
}

void Panel::saveSyx()
{
    auto name = juce::File::createLegalFileName(proc.programName().trim());
    auto start = (lastSyxFolder.isDirectory() ? lastSyxFolder : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory))
                     .getChildFile((name.isEmpty() ? juce::String("HOLYMOLY") : name) + ".syx");
    chooser = std::make_unique<juce::FileChooser>("Save the sound for an Evolver (an edit buffer dump)", start, "*.syx;*.SYX", true, false, this);
    juce::Component::SafePointer<Panel> self(this);
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                         [self](const juce::FileChooser &fc) {
                             if (!self)
                                 return;
                             auto f = fc.getResult();
                             if (f == juce::File())
                                 return;
                             if (!f.hasFileExtension(".syx"))
                                 f = f.withFileExtension(".syx");
                             self->say(self->proc.exportSyx(f) ? "Saved as .syx" : "Could not save it");
                         });
}

bool Panel::isInterestedInFileDrag(const juce::StringArray &files)
{
    for (auto &f : files)
        if (f.endsWithIgnoreCase(".syx"))
            return true;
    return false;
}
void Panel::filesDropped(const juce::StringArray &files, int, int)
{
    int total = 0;
    for (auto &f : files)
        if (f.endsWithIgnoreCase(".syx"))
        {
            total += juce::jmax(0, proc.importSyx(juce::File(f)));
            total += proc.importedWaves;
        }
    if (total > 0 && proc.importedFirst >= 0)
        proc.setCurrentProgram(proc.importedFirst);
    say(total > 0 ? "Loaded " + juce::String(total) + " programs/waves" : juce::String("Nothing to load"));
}

/* ------------------------------------------------------------------------------- the build --- */
void Panel::build()
{
    using juce::Rectangle;
    auto P = [this](int p) { return [this, p]() -> juce::RangedAudioParameter * { return proc.param(p); }; };
    auto touchP = [this](int p) { return [this, p](juce::RangedAudioParameter *) { touch(p); }; };
    auto place = [](juce::Component *c, float x, float y, float w, float h) { c->setBounds(Rectangle<float>(w, h).withCentre({x, y}).toNearestInt()); };
    auto knob = [&](float x, float y, int p, float size = KD) {
        auto *k = add<Knob>(P(p), touchP(p));
        place(k, x, y, size, size);
        return k;
    };
    /* a knob on what the small keys chose (f: the parameter now; -1 none) */
    auto sknob = [&](float x, float y, std::function<int()> f, float size = KD) {
        auto *k = add<Knob>([this, f]() -> juce::RangedAudioParameter * { int p = f(); return p >= 0 ? proc.param(p) : nullptr; },
                            [this, f](juce::RangedAudioParameter *) { int p = f(); if (p >= 0) touch(p); });
        place(k, x, y, size, size);
        return k;
    };
    auto button = [&](float x, float y, std::function<void()> press, std::function<bool()> on, const juce::String &label = {}) {
        auto *b = add<Btn>(std::move(press), std::move(on));
        place(b, x, y, BW + 2.0f * BM, BH + 2.0f * BM);
        b->label = label;
        return b;
    };
    auto toggle = [this](int p) {
        return [this, p] {
            proc.setValue(p, proc.value(p) ? 0 : 1);
            touch(p);
        };
    };
    auto isOn = [this](int p) { return [this, p] { return proc.value(p) != 0; }; };
    auto leds = [&](Rectangle<float> r, int n, std::function<float(int)> lv, std::function<void(int)> pick = {}, bool horiz = false) {
        auto *l = add<Leds>(n, std::move(lv), std::move(pick), horiz);
        l->setBounds(r.toNearestInt());
        return l;
    };
    auto glob = [this](const char *id) { return proc.apvts.getParameter(id); };

    /* ---- the name and TRANSPOSE (its five lights, DOWN, UP) */
    {
        auto *tr = glob("transpose");
        leds({87, 186, 120, 12}, 5, [tr](int i) { return (int)std::lround(tr->convertFrom0to1(tr->getValue())) == i - 2 ? 1.0f : 0.0f; }, {}, true);
        auto stepT = [this, tr](int d) {
            int v = juce::jlimit(-2, 2, (int)std::lround(tr->convertFrom0to1(tr->getValue())) + d);
            tr->beginChangeGesture();
            tr->setValueNotifyingHost(tr->convertTo0to1((float)v));
            tr->endChangeGesture();
            touchGlobal(tr);
        };
        button(113, 222, [stepT] { stepT(-1); }, [] { return false; }, "DOWN")->param = [tr] { return tr; };
        button(181, 222, [stepT] { stepT(1); }, [] { return false; }, "UP")->param = [tr] { return tr; };
    }
    /* ---- ENVELOPE 3 */
    {
        const float X[4] = {306, 384, 462, 540};
        const int top[4] = {P_E3_DEST, P_E3_AMT, P_E3_VEL, P_E3_DELAY}, bot[4] = {P_E3_ATT, P_E3_DEC, P_E3_SUS, P_E3_REL};
        for (int i = 0; i < 4; i++) {
            knob(X[i], A1, top[i]);
            knob(X[i], C1, bot[i]);
        }
    }
    /* ---- LFOs: 1-4 (their lights: the LFO's swing), FREQUENCY, AMOUNT, SHAPE, DESTINATION, KEY SYNC */
    {
        for (int i = 0; i < NLFO; i++)
            button(652, 84.0f + 34.0f * (float)i, [this, i] { lfoSel = i; touch(lfoP(i, LFO_FREQ)); }, [this, i] { return lfoSel == i; },
                   "LFO " + juce::String(i + 1));
        leds({680, 67, 14, 136}, NLFO, [this](int i) { return 0.5f + 0.5f * proc.lfoNow[i].load(); });
        sknob(744, A1, [this] { return lfoP(lfoSel, LFO_FREQ); });
        sknob(828, A1, [this] { return lfoP(lfoSel, LFO_AMT); });
        sknob(744, C1, [this] { return lfoP(lfoSel, LFO_SHAPE); });
        sknob(828, C1, [this] { return lfoP(lfoSel, LFO_DEST); });
        auto *ks = button(898, (A1 + C1) * 0.5f, [this] { int p = lfoP(lfoSel, LFO_KEYSYNC); proc.setValue(p, proc.value(p) ? 0 : 1); touch(p); },
                          [this] { return proc.value(lfoP(lfoSel, LFO_KEYSYNC)) != 0; }, "KEY SYNC");
        ks->param = [this] { return proc.param(lfoP(lfoSel, LFO_KEYSYNC)); };
    }
    /* ---- MODULATORS: 1-4 and FIXED, SOURCE, DESTINATION, AMOUNT */
    {
        for (int i = 0; i < NMODSLOT; i++)
            button(1000, 72.0f + 32.0f * (float)i, [this, i] { modSel = i; fixedOn = false; touch(modP(i, MOD_SRC)); },
                   [this, i] { return !fixedOn && modSel == i; }, "MOD " + juce::String(i + 1));
        button(1000, 208, [this] { fixedOn = true; touch(fixP(fixedSel, FIX_DST)); }, [this] { return fixedOn; }, "FIXED");
        auto *src = sknob(1068, A1, [this] { return fixedOn ? -1 : modP(modSel, MOD_SRC); });
        src->steps = [this](int d) {
            fixedSel = juce::jlimit(0, NFIXED - 1, fixedSel + d);
            say(juce::String("Fixed: ") + FIXED_NAME[fixedSel]);
        };
        src->pos = [this] { return (float)fixedSel / (float)(NFIXED - 1); };
        sknob(1146, A1, [this] { return fixedOn ? fixP(fixedSel, FIX_DST) : modP(modSel, MOD_DST); });
        sknob(1224, A1, [this] { return fixedOn ? fixP(fixedSel, FIX_AMT) : modP(modSel, MOD_AMT); });
        /* (FIXED: the controller chosen, lit in the list) */
        leds({1040, 146, 12, 92}, 4, [this](int i) { return fixedOn && fixedSel == i ? 1.0f : 0.0f; },
             [this](int i) { fixedOn = true; fixedSel = i; touch(fixP(i, FIX_DST)); });
        leds({1148, 146, 12, 69}, 3, [this](int i) { return fixedOn && fixedSel == 4 + i ? 1.0f : 0.0f; },
             [this](int i) { fixedOn = true; fixedSel = 4 + i; touch(fixP(4 + i, FIX_DST)); });
    }
    /* ---- the displays and the program keys */
    {
        auto *seg = add<Seg>(3, [this] {
            int pr = proc.getCurrentProgram();
            return pr < NFACTORY ? juce::String(pr + 1).paddedLeft('0', 3) : "U" + juce::String(pr - NFACTORY + 1).paddedLeft('0', 2);
        });
        seg->setBounds(1298, 40, 84, 50);
        seg->onClick = [this, seg](const juce::MouseEvent &) { programMenu(seg->getScreenBounds()); };
        seg->onWheel = [this](int d) { stepProgram(-d); };
        auto *lcd = add<Lcd>(*this);
        lcd->setBounds(1392, 36, 196, 58);
        lcd->onClick = [this, lcd](const juce::MouseEvent &) { programMenu(lcd->getScreenBounds()); };
        lcd->onWheel = [this](int d) { stepProgram(-d); };
        button(1320, 132, [this] { stepProgram(-1); }, [] { return false; }, "- / NO");
        button(1382, 132, [this] { stepProgram(1); }, [] { return false; }, "+ / YES");
        button(1444, 132, [this] { proc.setCompare(!proc.compare); }, [this] { return proc.compare; }, "COMPARE");
        button(1506, 132, [this] { writeDialog(); }, [] { return false; }, "WRITE");
        auto *gl = button(1568, 132, {}, [] { return false; }, "GLOBAL");
        gl->setPress([this, gl] { globalsMenu(gl->getScreenBounds()); });
        /* KEY MODE: POLY, MONO, UNISON 1, UNISON 2 (as the Poly Evolver's combo part keys do in program mode) */
        const char *km[4] = {"POLY", "MONO", "UNI 1", "UNI 2"};
        for (int i = 0; i < 4; i++)
            button(1351.0f + 62.0f * (float)i, 206, [this, i] { int v = proc.value(P_KEYMODE); proc.setValue(P_KEYMODE, i * NKEYPRIO + v % NKEYPRIO); touch(P_KEYMODE); },
                   [this, i] { return proc.value(P_KEYMODE) / NKEYPRIO == i; }, km[i])->param = P(P_KEYMODE);
    }
    /* ---- MISC PARAMETERS: SELECT (a line of the list, lit), VALUE */
    {
        auto *sel = add<Knob>(Knob::Target{}, nullptr);
        place(sel, 1680, A1, KD, KD);
        sel->steps = [this](int d) { miscSel = juce::jlimit(0, 7, miscSel + d); touch(miscParam(miscSel)); };
        sel->pos = [this] { return (float)miscSel / 7.0f; };
        sel->label = "SELECT";
        sknob(1774, A1, [this] { return miscParam(miscSel); });
        leds({1628, 148, 12, 92}, 4, [this](int i) { return miscSel == i ? 1.0f : 0.0f; }, [this](int i) { miscSel = i; touch(miscParam(i)); });
        leds({1744, 148, 12, 92}, 4, [this](int i) { return miscSel == 4 + i ? 1.0f : 0.0f; }, [this](int i) { miscSel = 4 + i; touch(miscParam(4 + i)); });
    }
    /* ---- OSCILLATORS: 1-4, SYNC 2>1; FREQUENCY, FINE, SHAPE/PW, LEVEL; FM, RING MOD, SHAPE SEQ (3, 4), GLIDE */
    {
        const float Y[4] = {328, 360, 420, 452};
        for (int i = 0; i < NOSC; i++)
            button(86, Y[i], [this, i] { oscSel = i; touch(oscP(i, OSC_FREQ)); }, [this, i] { return oscSel == i; }, "OSC " + juce::String(i + 1));
        button(156, 344, toggle(P_SYNC), isOn(P_SYNC), "SYNC 2>1")->param = P(P_SYNC);
        const float X[4] = {218, 296, 374, 452};
        const int top[4] = {OSC_FREQ, OSC_FINE, OSC_SHAPE, OSC_LEVEL}, bot[4] = {OSC_FM, OSC_RING, OSC_SHSEQ, OSC_GLIDE};
        for (int i = 0; i < 4; i++) {
            int t = top[i], b = bot[i];
            sknob(X[i], A2, [this, t] { return oscP(oscSel, t); });
            sknob(X[i], C2, [this, b] { return b != OSC_GLIDE && oscSel < 2 ? -1 : oscP(oscSel, b); });
        }
    }
    knob(572, 334, P_NOISE);
    knob(572, 460, P_EXTIN);
    /* ---- LOW PASS FILTER */
    {
        const float X[6] = {674, 750, 826, 902, 978, 1054};
        button(X[0], A2 - 4, toggle(P_LP_4POLE), isOn(P_LP_4POLE), "4/2 POLE")->param = P(P_LP_4POLE);
        const int top[5] = {P_LP_FREQ, P_LP_RES, P_LP_ENV, P_LP_VEL, P_LP_KEY}, bot[6] = {P_LP_ATT, P_LP_DEC, P_LP_SUS, P_LP_REL, P_LP_AUDIO, P_LP_SPLIT};
        for (int i = 0; i < 5; i++)
            knob(X[i + 1], A2, top[i]);
        for (int i = 0; i < 6; i++)
            knob(X[i], C2, bot[i]);
    }
    /* ---- AMPLIFIER, the clip light */
    {
        const float X[4] = {1146, 1224, 1302, 1380};
        const int top[4] = {P_VCA_LEVEL, P_VCA_ENV, P_VCA_VEL, P_PAN}, bot[4] = {P_VCA_ATT, P_VCA_DEC, P_VCA_SUS, P_VCA_REL};
        for (int i = 0; i < 4; i++) {
            knob(X[i], A2, top[i]);
            knob(X[i], C2, bot[i]);
        }
        leds({1430, 386, 12, 12}, 1, [this](int) { return proc.clipNow.load() ? 1.0f : 0.0f; });
    }
    /* ---- HP FILTER, TUNED FEEDBACK, DISTORTION */
    knob(1502, A2, P_HP_FREQ);
    button(1502, C2, toggle(P_HP_PRE), isOn(P_HP_PRE), "PRE/POST")->param = P(P_HP_PRE);
    knob(1612, A2, P_FB_FREQ);
    knob(1612, C2, P_FB_LEVEL);
    button(1680, (A2 + C2) * 0.5f + 14.0f, toggle(P_FB_GRUNGE), isOn(P_FB_GRUNGE), "GRUNGE")->param = P(P_FB_GRUNGE);
    knob(1786, A2, P_DIST);
    button(1786, C2, toggle(P_DIST_PRE), isOn(P_DIST_PRE), "PRE/POST")->param = P(P_DIST_PRE);
    /* ---- SEQUENCER: CLOCK DIVIDE, DESTINATION, BPM, TAP TEMPO, START/STOP, RESET; 1-4; the sixteen steps */
    {
        knob(90, A3, P_CLKDIV);
        sknob(172, A3, [this] { return P_SEQ1_DEST + seqSel; });
        knob(90, C3, P_BPM);
        button(172, C3 - 16, [this] { proc.command(HolyMolyProcessor::C_TAP); }, [this] { return proc.beatLed.load(); }, "TAP TEMPO");
        auto *run = glob("seq_run");
        button(146, C3 + 40, [run] { run->beginChangeGesture(); run->setValueNotifyingHost(run->getValue() > 0.5f ? 0.0f : 1.0f); run->endChangeGesture(); },
               [run] { return run->getValue() > 0.5f; }, "START/STOP")->param = [run] { return run; };
        button(212, C3 + 40, [this] { proc.command(HolyMolyProcessor::C_SEQ_RESET); }, [] { return false; }, "RESET");
        for (int i = 0; i < NSEQ; i++)
            button(270, 592.0f + 34.0f * (float)i, [this, i] { seqSel = i; touch(P_SEQ1_DEST + i); }, [this, i] { return seqSel == i; },
                   "SEQ " + juce::String(i + 1));
        for (int st = 0; st < NSTEP; st++) {
            float x = 346.0f + 74.0f * (float)(st % 8), y = st < 8 ? A3 - 4.0f : C3 - 4.0f;
            sknob(x, y, [this, st] { return stepP(seqSel, st); }, KSTEP);
            leds({x + 12.0f, y + 33.0f, 12, 12}, 1, [this, st](int) { return proc.seqStepNow[seqSel].load() == st ? 1.0f : 0.0f; });
        }
    }
    /* ---- DELAY: 1-3, TIME, FEEDBACK 1, AMOUNT, FEEDBACK 2 */
    {
        for (int i = 0; i < NTAP; i++)
            button(984, 611.0f + 36.0f * (float)i, [this, i] { delaySel = i; touch(tapP(i, TAP_TIME)); }, [this, i] { return delaySel == i; },
                   "DELAY " + juce::String(i + 1));
        sknob(1056, A3, [this] { return tapP(delaySel, TAP_TIME); });
        sknob(1056, C3, [this] { return tapP(delaySel, TAP_AMT); });
        knob(1138, A3, P_DFB1);
        knob(1138, C3, P_DFB2);
    }
    knob(1260, (A3 + C3) * 0.5f, P_HACK);
    knob(1372, (A3 + C3) * 0.5f, P_VOICE_VOL);
    /* ---- the voices (their lights), VOICES (4, 8, 16), MASTER VOLUME */
    {
        leds({1446, 572, 352, 14}, MAXV, [this](int v) { return juce::jmin(1.0f, proc.voiceLevel[v].load() * 3.0f); }, {}, true);
        auto *vc = glob("voices");
        button(1474, 652, [this, vc] { int v = ((int)std::lround(vc->getValue() * 2.0f) + 1) % 3; vc->beginChangeGesture(); vc->setValueNotifyingHost((float)v / 2.0f); vc->endChangeGesture(); touchGlobal(vc); },
               [] { return false; }, "VOICES")->param = [vc] { return vc; };
        leds({1500, 627, 12, 50}, 3, [vc](int i) { return (int)std::lround(vc->getValue() * 2.0f) == i ? 1.0f : 0.0f; },
             [this, vc](int i) { vc->beginChangeGesture(); vc->setValueNotifyingHost((float)i / 2.0f); vc->endChangeGesture(); touchGlobal(vc); });
        auto *hs = glob("host_sync");
        button(1566, 652, [this, hs] { hs->beginChangeGesture(); hs->setValueNotifyingHost(hs->getValue() > 0.5f ? 0.0f : 1.0f); hs->endChangeGesture(); touchGlobal(hs); },
               [hs] { return hs->getValue() > 0.5f; }, "HOST SYNC")->param = [hs] { return hs; };
        /* PHONE: the phone remote's QR code (lit while the remote is on); the ? beside it */
        /* HOLYMOLY mode: on / off (red when on), and its page */
        {
            auto *dm = button(1642, 652, toggle(P_DEMON), [this] { return proc.value(P_DEMON) != 0; }, "HOLYMOLY MODE");
            dm->red = true;
            dm->param = [this] { return proc.param(P_DEMON); };
            button(1706, 652, [this] { if (onDemon) onDemon(); }, [] { return false; }, "HOLYMOLY MODE EDIT");
        }
        button(1650, 748, [this] { if (onStudio) onStudio(); }, [] { return false; }, "STUDIO");
        auto *ph = button(1722, 748, {}, [this] { return proc.remote.isEnabled(); }, "PHONE");
        ph->setPress([this, ph] { proc.remote.showPanel(*this, ph->getBounds()); });
        auto *k = add<Knob>([glob] { return glob("volume"); }, [this](juce::RangedAudioParameter *q) { touchGlobal(q); });
        place(k, 1772, 648, 84, 84);
        k->label = "MASTER VOLUME";
    }
}

/* ------------------------------------------------------------------------- the picture --- */
void Panel::paintBackground(juce::Graphics &g, float sc)
{
    using namespace juce;
    auto face = Rectangle<float>(WOOD, 0.0f, (float)W - 2.0f * WOOD, (float)H);
    drawWood(g, {0.0f, 0.0f, WOOD, (float)H}, 11);
    drawWood(g, {(float)W - WOOD, 0.0f, WOOD, (float)H}, 29);
    drawPanelFace(g, face, sc);
    auto C = [](float x, float y, float w, float h) { return Rectangle<float>(w, h).withCentre({x, y}); };
    auto legend = [&](float x, float y, const String &t, float size = 10.5f, float w = 110.0f) {
        drawLegend(g, t, C(x, y, w, size * LG + 4.0f), size * LG);
    };
    auto under = [&](float x, float y, const String &t, float dy = 37.0f) { legend(x, y + dy, t); };
    auto small = [&](Rectangle<float> r, const String &t, Justification j = Justification::centredLeft, float size = 9.0f) {
        g.setColour(col::legend);
        g.setFont(font(Face::title, size * LG));
        g.drawFittedText(t, r.toNearestInt(), j, 1, 0.75f);
    };
    std::vector<Rectangle<float>> plates;   /* (the black plates: the lamp's light on the metal stays off them) */
    auto sec = [&](float x0, float y0, float x1, float y1, const char *t) { drawSection(g, {x0, y0, x1 - x0, y1 - y0}, t); plates.push_back({x0, y0, x1 - x0, y1 - y0}); };

    /* the signal's way, in the second colour (as printed under the sections): dots at the outputs, arrows into the
       inputs */
    {
        const Colour oc = col::amber;
        auto line = [&](std::vector<Point<float>> pts, bool arrow = true) {
            Path p;
            p.startNewSubPath(pts[0]);
            for (size_t i = 1; i < pts.size(); i++)
                p.lineTo(pts[i]);
            g.setColour(oc.withAlpha(0.9f));
            g.strokePath(p, PathStrokeType(1.3f));
            if (arrow) {
                auto a = pts[pts.size() - 2], b = pts.back();
                Path h;
                h.addArrow({a, b}, 0.0f, 9.0f, 9.0f);
                g.fillPath(h);
            }
        };
        const float M = 396;
        line({{512, M}, {633, M}});
        line({{624, 334}, {633, 334}});
        line({{624, 460}, {633, 460}});
        line({{1094, M}, {1105, M}});
        line({{1420, M}, {1451, M}});
        line({{1552, M}, {1563, M}});
        line({{1714, M}, {1725, M}});
        line({{1846, M}, {1849, 396}, {1849, 524}, {920, 524}, {920, 645}, {929, 645}});
        line({{1196, 645}, {1203, 645}});
        line({{1312, 645}, {1323, 645}});
        line({{1420, 645}, {1436, 645}}, false);
        /* the tuned feedback, back into the filter; the delay's second feedback, too */
        line({{1640, B2T}, {1640, 268}, {642, 268}, {642, B2T - 1}});
        for (auto pt : {Point<float>(512, M), Point<float>(624, 334), Point<float>(624, 460), Point<float>(1094, M), Point<float>(1420, M),
                        Point<float>(1552, M), Point<float>(1714, M), Point<float>(1846, M), Point<float>(1196, 645), Point<float>(1312, 645),
                        Point<float>(1420, 645), Point<float>(1640, B2T)}) {
            g.setColour(oc);
            g.fillEllipse(Rectangle<float>(6.0f, 6.0f).withCentre(pt));
        }
    }

    /* ---- the name, TRANSPOSE */
    {
        g.setColour(col::legend);
        g.setFont(font(Face::logo, 44.0f).withExtraKerningFactor(0.02f));
        g.drawText("HOLYMOLY", Rectangle<float>(44.0f, 52.0f, 206.0f, 50.0f), Justification::centred, false);
        /* the maker's logo over the name, where the Evolver prints "POLY" - in its colour */
        drawTag(g, Rectangle<float>(47.0f, 31.0f, 200.0f, 22.0f), col::amber, RectanglePlacement::centred);   /* (centred over the name) */
        small({44, 106, 206, 16}, "ANALOG / DIGITAL  POLY SYNTH", Justification::centred, 8.0f);
        const char *tp[5] = {"-2", "-1", "0", "+1", "+2"};
        for (int i = 0; i < 5; i++)
            small(C(99.0f + 24.0f * (float)i, 168, 24, 12), tp[i], Justification::centred, 8.5f);
        legend(147, 150, "TRANSPOSE", 10.0f);
        under(113, 222, "DOWN", 20.0f);
        under(181, 222, "UP", 20.0f);
    }
    /* ---- ENVELOPE 3 */
    sec(262, B1T, 590, B1B, "ENVELOPE 3");
    {
        const float X[4] = {306, 384, 462, 540};
        const char *top[4] = {"DESTINATION", "AMOUNT", "VELOCITY", "DELAY"}, *bot[4] = {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"};
        for (int i = 0; i < 4; i++) {
            under(X[i], A1, top[i]);
            under(X[i], C1, bot[i]);
        }
    }
    /* ---- LFOs */
    sec(602, B1T, 940, B1B, "LFOs");
    for (int i = 0; i < NLFO; i++)
        small(C(630, 84.0f + 34.0f * (float)i, 14, 14), String(i + 1), Justification::centred, 10.0f);
    under(744, A1, "FREQUENCY");
    under(828, A1, "AMOUNT");
    under(744, C1, "SHAPE");
    under(828, C1, "DESTINATION");
    under(898, (A1 + C1) * 0.5f, "KEY SYNC", 21.0f);
    /* ---- MODULATORS */
    sec(952, B1T, 1272, B1B, "MODULATORS");
    for (int i = 0; i < NMODSLOT; i++)
        small(C(978, 72.0f + 32.0f * (float)i, 14, 14), String(i + 1), Justification::centred, 10.0f);
    under(1000, 208, "FIXED", 21.0f);
    under(1068, A1, "SOURCE");
    under(1146, A1, "DESTINATION");
    under(1224, A1, "AMOUNT");
    for (int i = 0; i < 4; i++)
        small({1060.0f, 146.0f + 23.0f * (float)i, 90.0f, 23.0f}, FIXED_NAME[i], Justification::centredLeft, 8.5f);
    for (int i = 0; i < 3; i++)
        small({1168.0f, 146.0f + 23.0f * (float)i, 96.0f, 23.0f}, FIXED_NAME[4 + i], Justification::centredLeft, 8.5f);
    /* ---- the displays' frame, the program keys */
    {
        auto o = Rectangle<float>(1290, 30, 306, 70);
        g.setColour(Colour(0xff07090f));
        g.fillRoundedRectangle(o, 5.0f);
        g.setColour(Colours::black);
        g.drawRoundedRectangle(o, 5.0f, 1.2f);
        g.setColour(Colours::white.withAlpha(0.10f));
        g.drawLine(o.getX() + 5.0f, o.getBottom() + 0.7f, o.getRight() - 5.0f, o.getBottom() + 0.7f, 1.0f);
        const char *k1[5] = {"- / NO", "+ / YES", "COMPARE", "WRITE", "GLOBAL"};
        const float x1[5] = {1320, 1382, 1444, 1506, 1568};
        for (int i = 0; i < 5; i++)
            under(x1[i], 132, k1[i], 21.0f);
        const char *km[4] = {"POLY", "MONO", "UNI 1", "UNI 2"};
        for (int i = 0; i < 4; i++)
            under(1351.0f + 62.0f * (float)i, 206, km[i], 21.0f);
        legend(1444, 182, "KEY MODE", 9.5f);
        g.setColour(col::line);
        g.drawLine(1330, 182, 1404, 182, 1.0f);
        g.drawLine(1484, 182, 1558, 182, 1.0f);
    }
    /* ---- MISC PARAMETERS */
    sec(1604, B1T, 1846, B1B, "MISC PARAMETERS");
    under(1680, A1, "SELECT");
    under(1774, A1, "VALUE");
    {
        const char *l[8] = {"Trigger Select", "Key Mode", "Key Off/Xpose", "Pitch Wheel Range", "Osc Slop", "Input Mode", "Env Shape", "Input Hack"};
        for (int i = 0; i < 8; i++)
            small({(i < 4 ? 1650.0f : 1766.0f), 148.0f + 23.0f * (float)(i % 4), i < 4 ? 104.0f : 90.0f, 23.0f}, l[i], Justification::centredLeft, 8.5f);
    }
    /* ---- OSCILLATORS */
    sec(40, B2T, 510, B2B, "OSCILLATORS");
    {
        const char *on[4] = {"1  L", "2  R", "3  L", "4  R"};
        const float Y[4] = {328, 360, 420, 452};
        for (int i = 0; i < 4; i++)
            small({106.0f, Y[i] - 8.0f, 40.0f, 16.0f}, on[i], Justification::centredLeft, 9.0f);
        small({62, 376, 70, 14}, "ANALOG", Justification::centred, 8.5f);
        small({62, 468, 70, 14}, "DIGITAL", Justification::centred, 8.5f);
        under(156, 344, "SYNC 2>1", 21.0f);
        const float X[4] = {218, 296, 374, 452};
        const char *top[4] = {"FREQUENCY", "FINE", "SHAPE/PW", "LEVEL"}, *bot[4] = {"FM", "RING MOD", "SHAPE SEQ", "GLIDE"};
        for (int i = 0; i < 4; i++) {
            under(X[i], A2, top[i]);
            under(X[i], C2, bot[i]);
        }
        g.setColour(col::line);
        g.drawLine(196, C2 - 40, 254, C2 - 40, 1.0f);
        g.drawLine(338, C2 - 40, 396, C2 - 40, 1.0f);
        small(C(296, C2 - 40, 80, 14), "OSC 3 / 4", Justification::centred, 8.5f);
    }
    sec(520, B2T, 624, 390, "NOISE");
    under(572, 334, "LEVEL");
    sec(520, 402, 624, B2B, "EXTERNAL IN");
    under(572, 460, "LEVEL");
    /* ---- LOW PASS FILTER */
    sec(634, B2T, 1094, B2B, "LOW PASS FILTER");
    {
        const float X[6] = {674, 750, 826, 902, 978, 1054};
        under(X[0], A2 - 4, "4/2 POLE", 21.0f);
        const char *top[5] = {"FREQUENCY", "RESONANCE", "ENV AMOUNT", "VELOCITY", "KEY AMOUNT"},
                   *bot[6] = {"ATTACK", "DECAY", "SUSTAIN", "RELEASE", "AUDIO MOD", "L/R SPLIT"};
        for (int i = 0; i < 5; i++)
            under(X[i + 1], A2, top[i]);
        for (int i = 0; i < 6; i++)
            under(X[i], C2, bot[i]);
    }
    /* ---- AMPLIFIER */
    sec(1106, B2T, 1420, B2B, "AMPLIFIER");
    {
        const float X[4] = {1146, 1224, 1302, 1380};
        const char *top[4] = {"VCA LEVEL", "ENV AMOUNT", "VELOCITY", "OUTPUT PAN"}, *bot[4] = {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"};
        for (int i = 0; i < 4; i++) {
            under(X[i], A2, top[i]);
            under(X[i], C2, bot[i]);
        }
        small(C(1436, 414, 40, 14), "CLIP", Justification::centred, 8.0f);
    }
    sec(1452, B2T, 1552, B2B, "HP FILTER");
    under(1502, A2, "FREQUENCY");
    under(1502, C2, "PRE/POST", 21.0f);
    sec(1564, B2T, 1714, B2B, "TUNED FEEDBACK");
    under(1612, A2, "FREQUENCY");
    under(1612, C2, "LEVEL");
    under(1680, (A2 + C2) * 0.5f + 14.0f, "GRUNGE", 21.0f);
    sec(1726, B2T, 1846, B2B, "DISTORTION");
    under(1786, A2, "AMOUNT");
    under(1786, C2, "PRE/POST", 21.0f);
    /* ---- SEQUENCER */
    sec(40, B3T, 912, B3B, "SEQUENCER");
    under(90, A3, "CLOCK DIVIDE");
    under(172, A3, "DESTINATION");
    under(90, C3, "BPM");
    under(172, C3 - 16, "TAP TEMPO", 20.0f);
    under(146, C3 + 40, "START/STOP", 20.0f);
    under(212, C3 + 40, "RESET", 20.0f);
    for (int i = 0; i < NSEQ; i++)
        small(C(250, 592.0f + 34.0f * (float)i, 14, 14), String(i + 1), Justification::centred, 10.0f);
    for (int st = 0; st < NSTEP; st++) {
        float x = 346.0f + 74.0f * (float)(st % 8), y = st < 8 ? A3 - 4.0f : C3 - 4.0f;
        small(C(x - 6.0f, y + 33.0f, 24, 14), String(st + 1), Justification::centred, 10.0f);
    }
    /* ---- DELAY, OUTPUT HACK, VOICE VOL */
    sec(930, B3T, 1196, B3B, "DELAY");
    for (int i = 0; i < NTAP; i++)
        small(C(960, 611.0f + 36.0f * (float)i, 14, 14), String(i + 1), Justification::centred, 10.0f);
    under(1056, A3, "TIME");
    under(1056, C3, "AMOUNT");
    under(1138, A3, "FEEDBACK 1");
    under(1138, C3, "FEEDBACK 2");
    sec(1208, B3T, 1312, B3B, "OUTPUT HACK");
    under(1260, (A3 + C3) * 0.5f, "AMOUNT");
    sec(1324, B3T, 1420, B3B, "VOICE VOL");
    under(1372, (A3 + C3) * 0.5f, "LEVEL");
    /* ---- the voices, MASTER VOLUME, the maker */
    legend(1622, 556, "VOICE", 9.5f);
    under(1474, 652, "VOICES", 21.0f);
    {
        const char *vn[3] = {"4", "8", "16"};
        for (int i = 0; i < 3; i++)
            small({1514.0f, 627.0f + 16.7f * (float)i, 30.0f, 16.0f}, vn[i], Justification::centredLeft, 8.5f);
    }
    under(1566, 652, "HOST SYNC", 21.0f);
    under(1722, 748, "PHONE", 21.0f);
    under(1650, 748, "STUDIO", 21.0f);
    under(1642, 652, "HOLYMOLY", 21.0f);
    under(1706, 652, "EDIT", 21.0f);
    under(1772, 648, "MASTER VOLUME", 46.0f);
    /* signed long ago with a silver marker, bottom right where the maker's tag was: nearly gone */
    drawAutograph(g, {1476.0f, 696.0f, 104.0f, 88.0f}, -0.06f, sc);

    for (float x : {WOOD + 12.0f, (float)W - WOOD - 12.0f})
        for (float y : {9.0f, (float)H - 9.0f})
            drawScrew(g, {x, y}, 4.5f);
    drawPanelEdge(g, face);
    std::vector<Rectangle<float>> keepOut;
    for (auto *c : getChildren())
        if (c->isVisible())
            keepOut.push_back(c->getBounds().toFloat());
    rvart::wear(g, face, 1.0f / sc, {{820, A2}, {742, A2}, {744, A1}, {1772, 648}, {218, A2}, {1040, A3}}, keepOut);
    rvart::lampReflection(g, face, 1.0f / sc);
    {   /* the studio lamp up to the left falling on the metal: a broad, soft brightening that runs out across the sheet
         * (the coat as it is underneath, nothing on the black plates) */
        Graphics::ScopedSaveState ss(g);
        g.reduceClipRegion(face.toNearestInt());
        for (auto &p : plates)
            g.excludeClipRegion(p.expanded(1.0f).toNearestInt());
        auto c = Point<float>(face.getX() + face.getWidth() * 0.12f, face.getY() - face.getHeight() * 0.15f);
        ColourGradient lamp(Colour(0xffeef0ff).withAlpha(0.13f), c.x, c.y, Colour(0xffeef0ff).withAlpha(0.0f), c.x + face.getWidth() * 0.62f, c.y, true);
        lamp.addColour(0.3, Colour(0xffeef0ff).withAlpha(0.075f));
        lamp.addColour(0.6, Colour(0xffeef0ff).withAlpha(0.025f));
        g.addTransform(AffineTransform::scale(1.0f, 0.62f, c.x, c.y));
        g.setGradientFill(lamp);
        g.fillEllipse(Rectangle<float>(face.getWidth() * 1.3f, face.getWidth() * 1.3f).withCentre(c));
    }
    /* the knobs and the keys, rendered with their shadows on the panel (each a little different) */
    int seed = 1;
    for (auto *c : getChildren()) {
        if (!c->isVisible())
            continue;
        auto bb = c->getBounds().toFloat();
        if (auto *kn = dynamic_cast<Knob *>(c)) {
            drawKnobScale(g, bb, kn->isBipolar());
            rvart::knobBody(g, Knob::capOf(bb), seed, rvart::BLACK);
            seed++;   /* (its wear turns with it: the knob draws it) */
        } else if (dynamic_cast<Btn *>(c) != nullptr) {
            /* (keys a hair off true: none sits exactly like the next) */
            juce::Random jr(seed * 31 + 7);
            auto cb = Btn::capOf(bb).translated((jr.nextFloat() - 0.5f) * 0.9f, (jr.nextFloat() - 0.5f) * 0.7f);
            rvart::buttonBody(g, cb, 3, false, seed);
            drawButtonWear(g, cb.reduced(1.0f), seed++ * 17 + (int)bb.getY());
        }
    }
}

void Panel::paint(juce::Graphics &g)
{
    float sc = g.getInternalContext().getPhysicalPixelScaleFactor();
    float full = sharp.full(sc);
    if (sharp.remake(background, backgroundScale, full)) {
        backgroundScale = full;
        background = juce::Image(juce::Image::RGB, juce::jmax(1, (int)std::ceil(W * full)), juce::jmax(1, (int)std::ceil(H * full)), true);
        juce::Graphics bg(background);
        bg.addTransform(juce::AffineTransform::scale(full));
        paintBackground(bg, full);
    }
    g.drawImage(background, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
    sharp.draw(g, sc, backgroundScale, [this](juce::Graphics &zg, float d) { paintBackground(zg, d); });
}

void Panel::paintOverChildren(juce::Graphics &) {}

void Panel::timerCallback()
{
    for (auto *l : live)
        l->poll();
    if (int i = watch.poll(proc); i >= 0 && isShowing()) {
        auto *moved = proc.getParameters()[i];
        int found = -1;
        for (int p = 0; p < NPARAM && found < 0; p++)
            if (proc.param(p) == moved)
                found = p;
        if (found >= 0)
            touch(found);
        else if (auto *rp = dynamic_cast<juce::RangedAudioParameter *>(moved))
            touchGlobal(rp);
    }
}

/* ============================================================================== the editor === */
HolyMolyEditor::HolyMolyEditor(HolyMolyProcessor &p) : AudioProcessorEditor(&p), proc(p), panel(p)
{
    addAndMakeVisible(panel);
    panel.setBounds(0, 0, HolyMolyPanel::W, HolyMolyPanel::H);
    zoom.setSections(swtd::HelpSettings::zoom() ? panel.zoomSections() : std::vector<szoom::Section>());   /* (a click on a section's name; on / off in the ?) */
    const double W = HolyMolyPanel::W, H = HolyMolyPanel::H;
    auto area = juce::Rectangle<int>(0, 0, 1920, 1080);
    if (auto *d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        area = d->userArea;
    double fit = juce::jmin((area.getWidth() - 40) / W, (area.getHeight() - 90) / H);
    fit = juce::jlimit(0.4, 1.6, fit);
    /* the first time: at most 100 % and about 70 % of the screen (a host's own frame round it); after that as it was
       left, never larger than the screen */
    double first = juce::jmin(1.0, 0.70 * area.getWidth() / W, 0.70 * area.getHeight() / H);
    const double keptScale = (double)proc.uiScale.load();
    const bool keptSet = proc.uiScaleSet;
    setResizable(true, true);
    setResizeLimits((int)(W * 0.4), (int)(H * 0.4), (int)(W * juce::jmax(0.5, fit)), (int)(H * juce::jmax(0.5, fit)));
    getConstrainer()->setFixedAspectRatio(W / H);
    double s = keptSet ? keptScale : winsize::last("HOLYMOLY", first);
    s = juce::jlimit(0.4, fit, s);
    sized = true;
    setSize((int)std::lround(W * s), (int)std::lround(H * s));
    studio = std::make_unique<StudioView>(proc, panel);
    addChildComponent(*studio);
    studio->onPanel = [this] { showView(0); };
    panel.onStudio = [this] { showView(1); };
    demon = makeDemonView(proc, [this] { showDemon(false); });
    addChildComponent(*demon);
    panel.onDemon = [this] { showDemon(true); };
    studio->onDemon = [this] { showDemon(true); };
    help.withManual(kManual, juce::String::fromUTF8("HOLYMOLY"));
    help.withZoom();
    help.onChange = [this] { zoom.setSections(swtd::HelpSettings::zoom() ? panel.zoomSections() : std::vector<szoom::Section>()); };
    addAndMakeVisible(help);
    placeHelp();
    swtd::fitToScreen(*this);
    tips.setFinder([this](juce::Component &c, juce::Point<int> pt) -> swtd::Found {
        juce::ignoreUnused(c, pt);
        swtd::Found f;
        /* (a parameter's control: its name as the manual has it, section and label - the tooltip's line found) */
        auto named = [this](swtd::Found x) {
            for (int p = 0; x.param != nullptr && p < NPARAM; p++)
                if (proc.param(p) == x.param) { x.label = juce::String(tipName(p)); break; }
            return x;
        };
        if (studio != nullptr && studio->isParentOf(&c))
            return named(studio->tipAt(c, pt));
        if (demon != nullptr && demon->isParentOf(&c))
            return named(demonTip(*demon, c));
        if (auto *k = dynamic_cast<Knob *>(&c)) f = k->tip(); else if (auto *k = dynamic_cast<Btn *>(&c)) f = k->tip(); else if (auto *k = dynamic_cast<Leds *>(&c)) f = k->tip();
        return named(f);
    });
    showView(proc.uiView.load());
    if (std::getenv("HOLYMOLY_DEMON") != nullptr)   /* (the picture tool: the page open) */
        showDemon(true);
    if (welcome::pending("HOLYMOLY")) {
        welcome::Card::Info wi;
        wi.plugin = "HOLYMOLY";
        wi.title = "HOLYMOLY";
        wi.glow = rvui::col::accent;
        for (int i = 1; i < hm::NFACTORY && i <= 3; i++)
            { juce::String n(hm::FACTORY[i].name); wi.signature.add(n.startsWith("SIG ") ? n.substring(4) : n); }
        welcomeCard = std::make_unique<welcome::Card>(wi);
        welcomeCard->onClose = [sp = juce::Component::SafePointer<HolyMolyEditor>(this)] {
            if (sp != nullptr)
                sp->welcomeCard.reset();
        };
        addAndMakeVisible(*welcomeCard);
        welcomeCard->setBounds(getLocalBounds());
    }
}

HolyMolyEditor::~HolyMolyEditor()
{
    /* the size as it was left: kept with the project and as the next new window's (also when the host closes the
       window without a last resize) */
    if (sized && getWidth() > 0) {
        double s = (double)getWidth() / (double)HolyMolyPanel::W;
        proc.uiScale = (float)s;
        proc.uiScaleSet = true;
        winsize::remember("HOLYMOLY", s);
    }
}

void HolyMolyEditor::placeHelp()
{
    /* (the panel: by the maker's tag; STUDIO: in the header, beside MENU) */
    if (proc.uiView.load() == 1)
        help.place(0.808f, 0.051f, 0.011f);
    else
        help.place(0.952f, 0.938f, 0.011f);
}

void HolyMolyEditor::showDemon(bool on)
{
    demon->setVisible(on);
    if (on) {
        demon->toFront(true);
        demon->grabKeyboardFocus();
    }
    help.toFront(false);
}

void HolyMolyEditor::showView(int v)
{
    proc.uiView = v;
    bool st = v == 1;
    studio->setVisible(st);
    panel.setVisible(!st);
    help.toFront(false);
    resized();
}

void HolyMolyEditor::resized()
{
    if (demon != nullptr) {
        const float sc = (float)getWidth() / (float)StudioView::W;
        demon->setTransform(juce::AffineTransform::scale(sc));
        demon->setTopLeftPosition((StudioView::W - demon->getWidth()) / 2, 150);
    }
    if (studio != nullptr) {
        studio->setBounds(0, 0, StudioView::W, StudioView::H);
        studio->setTransform(juce::AffineTransform::scale((float)getWidth() / (float)StudioView::W));
    }
    if (welcomeCard != nullptr)
        welcomeCard->setBounds(getLocalBounds());
    placeHelp();
    float s = (float)getWidth() / (float)HolyMolyPanel::W;
    zoom.resized();
    if (!sized)
        return;
    proc.uiScale = s;
    proc.uiScaleSet = true;
    winsize::remember("HOLYMOLY", (double)s);
}

std::vector<szoom::Section> HolyMolyPanel::zoomSections()
{
    return szoom::collect([this](juce::Graphics &g) { paintBackground(g, 1.0f); });
}
