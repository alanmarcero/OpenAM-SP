/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (KONSEQUENT 73) */
#include "PluginEditor.h"
#include "BinaryData.h"
#include "Art.h"
#include <cmath>

using namespace ks_ui;
using juce::Colour;

namespace {
const Colour C_TEXT(0xffe0e2e6), C_DIM(0xff9a9ea6), C_WHITE(0xfff4f6f8), C_OLED(0xffa9e2ff);   /* (white print; an ice blue display) */
constexpr float PI = 3.14159265f;
}

/* ------------------------------------------------------------------------------------ fonts --- */
static Fonts *fonts = nullptr;
Fonts &Fonts::get()
{
    if (fonts == nullptr) {
        fonts = new Fonts();
        fonts->semi = juce::Typeface::createSystemTypefaceFor(BinaryData::FiraSansSemiBold_ttf, BinaryData::FiraSansSemiBold_ttfSize);
        fonts->bold = juce::Typeface::createSystemTypefaceFor(BinaryData::FiraSansBold_ttf, BinaryData::FiraSansBold_ttfSize);
        fonts->mono = juce::Typeface::createSystemTypefaceFor(BinaryData::AnonymousProBold_ttf, BinaryData::AnonymousProBold_ttfSize);
    }
    return *fonts;
}
void Fonts::release() { delete fonts; fonts = nullptr; }
UiResources::~UiResources() { Fonts::release(); ks_art::releaseCaches(); }
juce::Font Fonts::label(float h) const { return juce::Font(juce::FontOptions(semi).withHeight(h < 20.0f ? h * printScale : h)).withExtraKerningFactor(0.06f); }
juce::Font Fonts::heading(float h) const { return juce::Font(juce::FontOptions(semi).withHeight(h < 20.0f ? h * headingScale : h)).withExtraKerningFactor(0.26f); }
juce::Font Fonts::oled(float h) const { return juce::Font(juce::FontOptions(mono).withHeight(h)).withExtraKerningFactor(0.08f); }

/* ---------------------------------------------------------------------------------- control --- */
Control::Control(Panel &p, int pr, juce::String l) : label(std::move(l)), panel(p), param(pr) {}
int Control::index() const { return alt >= 0 && panel.shift ? alt : param; }
juce::String Control::shownLabel() const { return alt >= 0 && panel.shift ? altLabel : label; }
float Control::value() const { return panel.proc.value(index()); }
void Control::setValue(float v)
{
    auto *p = panel.proc.param(index());
    p->setValueNotifyingHost(p->convertTo0to1(juce::jlimit(0.0f, ks_param_max(index()), v)));
    panel.touched(index());
}
bool Control::hostMenu(const juce::MouseEvent &e)
{
    menuClick = e.mods.isPopupMenu();
    if (!menuClick) return false;
    if (auto *ed = findParentComponentOfClass<juce::AudioProcessorEditor>())
        if (auto *host = ed->getHostContext())
            if (auto menu = host->getContextMenuForParameter(panel.proc.param(index())))
                menu->showNativeMenu(ed->getMouseXYRelative());
    return true;
}
void Control::begin() { panel.proc.param(index())->beginChangeGesture(); panel.touched(index()); }
void Control::end() { panel.proc.param(index())->endChangeGesture(); }
bool Control::changed()
{
    float v = value();
    if (v == drawn && index() == drawnIndex) return false;
    drawn = v; drawnIndex = index();
    return true;
}

/* ------------------------------------------------------------------------------------- knob --- */
Knob::Knob(Panel &p, int pr, juce::String l, int s) : Control(p, pr, std::move(l)), size(s) {}

void Knob::paint(juce::Graphics &g)
{
    /* the pointer: a white line filled into a groove across the knob's top, as seen at the knob's slight angle */
    float d = diameter(), R = d * 0.5f, ring = d + 14.0f;
    float cx = (float)getWidth() * 0.5f, cy = ring * 0.5f + 1.0f - ks_art::KNOB_TOP * R * ks_art::KNOB_SIN;
    float a = -0.75f * PI + 1.5f * PI * (value() / ks_param_max(index()));
    float sx = std::sin(a), sy = -std::cos(a) * ks_art::KNOB_COS;
    float r0 = R * ks_art::KNOB_GRIP * 0.22f, r1 = R * ks_art::KNOB_GRIP * 0.80f;
    juce::uint32 v = (juce::uint32)(label.hashCode() ^ (getX() * 31 + getY())) * 2654435761u;
    float wear = (float)((v >> 8) & 255) / 255.0f, w = size == 2 ? 2.6f : 2.0f;
    g.setColour(juce::Colours::black.withAlpha(0.75f));                       /* the groove */
    g.drawLine(cx + sx * r0, cy + sy * r0, cx + sx * r1, cy + sy * r1, w + 1.4f);
    if (cap == 1) g.setColour(Colour(0xff1c1b19).withAlpha(0.9f));            /* (on a cream cap the line is black) */
    else g.setColour(Colour(0xfff4f1e6).interpolatedWith(Colour(0xffd9cfb4), wear * 0.7f).withAlpha(0.88f + 0.12f * (1.0f - wear)));
    g.drawLine(cx + sx * r0, cy + sy * r0 + 0.3f, cx + sx * r1, cy + sy * r1 + 0.3f, w);
    g.setColour(Colour(0x40ffffff));                                         /* (the paint's edge toward the lamp) */
    g.drawLine(cx + sx * r0 - 0.4f, cy + sy * r0 - 0.2f, cx + sx * r1 - 0.4f, cy + sy * r1 - 0.2f, 0.6f);
}

void Knob::mouseDown(const juce::MouseEvent &e) { if (hostMenu(e)) return; startV = value(); begin(); }
void Knob::mouseDrag(const juce::MouseEvent &e)
{
    if (menuClick || e.mods.isPopupMenu()) return;
    float range = ks_param_max(index());
    float sens = e.mods.isShiftDown() ? 900.0f : 220.0f;
    if (ks_param_info(index())->kind == PK_CHOICE) sens = 36.0f * range;
    setValue(startV - (float)e.getDistanceFromDragStartY() / sens * range);
}
void Knob::mouseUp(const juce::MouseEvent &) { if (!menuClick) end(); menuClick = false; }
void Knob::mouseDoubleClick(const juce::MouseEvent &e)
{
    if (e.mods.isPopupMenu()) return;
    auto *p = panel.proc.param(index());
    begin(); p->setValueNotifyingHost(p->getDefaultValue()); end();
}
void Knob::mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w)
{
    if (ks_param_info(index())->kind == PK_CHOICE) {
        if (w.deltaY != 0) { begin(); setValue(value() + (w.deltaY > 0 ? 1.0f : -1.0f)); end(); }
        return;
    }
    begin(); setValue(value() + w.deltaY * 0.05f); end();
}

/* ----------------------------------------------------------------------------------- button --- */
Button::Button(Panel &p, Kind k, int pr, juce::String l, int rv) : Control(p, pr, std::move(l)), kind(k), radioValue(rv) {}

bool Button::isLit() const
{
    switch (kind) {
    case SWITCH: return value() > 0.5f;
    case RADIO: return (int)std::lround(value()) == radioValue;
    case CYCLE: return false;
    default: return lit && lit();
    }
}

void Button::paint(juce::Graphics &g)
{
    bool on = isLit();
    if (blink && blink()) on = (panel.blinkPhase / 8) % 2 == 0;
    auto ac = panel.amber;
    juce::Rectangle<float> b(((float)getWidth() - 34.0f) * 0.5f, 4.0f, 34.0f, 17.0f);
    const float rad = 3.0f;
    g.setColour(Colour(0xff040405)); g.fillRoundedRectangle(b.expanded(1.8f), rad + 1.5f);
    g.setColour(Colour(0x22ffffff)); g.drawLine(b.getX() - 1, b.getBottom() + 2.1f, b.getRight() + 1, b.getBottom() + 2.1f, 0.8f);
    if (on) {
        for (int i = 4; i >= 1; i--) {
            g.setColour(ac.withAlpha(0.09f + 0.05f * (float)(4 - i)));
            g.fillRoundedRectangle(b.expanded((float)i * 0.9f + 0.6f), rad + (float)i);
        }
        juce::ColourGradient body(Colour(0xffffffff).interpolatedWith(ac, 0.4f), b.getCentreX(), b.getCentreY(), ac.darker(0.2f), b.getRight(), b.getBottom(), true);
        g.setGradientFill(body); g.fillRoundedRectangle(b, rad);
        g.setColour(Colour(0x80ffffff)); g.drawLine(b.getX() + 2, b.getY() + 1.0f, b.getRight() - 2, b.getY() + 1.0f, 0.8f);
    } else {
        /* unlit: a dark rubber cap, the blue lens just showing; each cap a little different (worn shinier, dustier) */
        juce::uint32 h = (juce::uint32)(label.hashCode() ^ (getX() * 131 + getY())) * 2654435761u;
        float var = (float)((h >> 9) & 255) / 255.0f - 0.5f;
        juce::ColourGradient body(Colour(0xff36332e).withMultipliedBrightness(1.0f + 0.12f * var), 0, b.getY(),
                                  Colour(0xff1a1918).withMultipliedBrightness(1.0f + 0.10f * var), 0, b.getBottom(), false);
        g.setGradientFill(body); g.fillRoundedRectangle(b, rad);
        g.setColour(ac.withAlpha(0.10f)); g.fillRoundedRectangle(b.reduced(5.0f, 5.0f), 1.5f);
        juce::ColourGradient sheen(Colour(0xffffffff).withAlpha(0.10f + 0.07f * var), 0, b.getY(), Colour(0x00ffffff), 0, b.getCentreY(), false);
        g.setGradientFill(sheen); g.fillRoundedRectangle(b.reduced(1.0f, 0.5f), rad);
        g.setColour(Colour(0x40ffffff)); g.drawLine(b.getX() + 2, b.getY() + 0.8f, b.getRight() - 2, b.getY() + 0.8f, 0.7f);
        if (var > 0.25f) {                     /* (a thumb's shine in the middle of a much-pressed cap) */
            juce::ColourGradient th(Colour(0x14ffffff), b.getCentreX(), b.getCentreY(), Colour(0x00ffffff), b.getCentreX() + b.getWidth() * 0.4f, b.getCentreY(), true);
            g.setGradientFill(th); g.fillRoundedRectangle(b.reduced(2.0f), rad);
        }
    }
    g.setColour(Colour(0xff020202)); g.drawRoundedRectangle(b, rad, 0.8f);
    g.setFont(Fonts::get().label(10.5f));
    if (kind == CYCLE && showValue) {
        g.setColour(C_TEXT);
        g.drawFittedText(label, 0, (int)b.getBottom() + 3, getWidth(), 15, juce::Justification::centredTop, 1, 0.7f);
        g.setFont(Fonts::get().oled(10.5f * Fonts::printScale));   /* (the value as large as the print) */
        g.setColour(panel.amber.brighter(0.2f));
        g.drawFittedText(ksValueText(index(), value()), 0, (int)b.getBottom() + 18, getWidth(), 15, juce::Justification::centredTop, 1, 0.6f);
        return;
    }
    g.setColour(on ? C_WHITE : Colour(0xffb4b6b9));
    g.drawFittedText(label, 0, (int)b.getBottom() + 3, getWidth(), 16, juce::Justification::centredTop, 1, 0.7f);
}

void Button::mouseDown(const juce::MouseEvent &e)
{
    if (kind != ACTION && hostMenu(e)) return;
    if (kind == ACTION && e.mods.isPopupMenu()) return;
    switch (kind) {
    case SWITCH: begin(); setValue(value() > 0.5f ? 0.0f : 1.0f); end(); break;
    case RADIO: begin(); setValue((float)radioValue); end(); break;
    case CYCLE: {
        int n = (int)ks_param_max(index()) + 1, v = (int)std::lround(value());
        v = e.mods.isShiftDown() ? (v + n - 1) % n : (v + 1) % n;
        begin(); setValue((float)v); end();
        break;
    }
    default: if (onPress) onPress(); break;
    }
    repaint();
}

/* ----------------------------------------------------------------------------------- LED row --- */
LedRow::LedRow(Panel &p, int pr, std::vector<juce::String> n) : Control(p, pr, {}), names(std::move(n)) {}
void LedRow::paint(juce::Graphics &g)
{
    int sel = (int)std::lround(value()), n = (int)names.size();
    float cw = (float)getWidth() / (float)n;
    for (int i = 0; i < n; i++) {
        float cx = cw * ((float)i + 0.5f);
        g.setFont(Fonts::get().label(10.5f));
        g.setColour(i == sel ? C_WHITE : C_DIM);
        g.drawFittedText(names[(size_t)i], juce::Rectangle<float>(cx - cw * 0.5f, -1, cw, 15).toNearestInt(), juce::Justification::centred, 1, 0.6f);
        juce::Rectangle<float> led(cx - 4.5f, 17.0f, 9.0f, 9.0f);
        g.setColour(Colour(0xff050505)); g.fillEllipse(led.expanded(1.5f));
        if (i == sel) {
            for (int r = 5; r >= 1; r--) { g.setColour(panel.amber.withAlpha(0.08f)); g.fillEllipse(led.expanded((float)r)); }
            juce::ColourGradient lg(panel.amber.brighter(0.8f), cx - 1, led.getY() + 2, panel.amber.darker(0.1f), cx, led.getBottom(), true);
            g.setGradientFill(lg); g.fillEllipse(led);
        } else {
            g.setColour(panel.amber.withMultipliedBrightness(0.22f)); g.fillEllipse(led);
            g.setColour(Colour(0x30ffffff)); g.fillEllipse(led.reduced(3.0f).translated(-1, -1));
        }
    }
}
void LedRow::mouseDown(const juce::MouseEvent &e)
{
    if (hostMenu(e)) return;
    int n = (int)names.size();
    int i = juce::jlimit(0, n - 1, e.x * n / std::max(1, getWidth()));
    begin(); setValue((float)i); end();
}

/* ---------------------------------------------------------------------------------- display --- */
void ks_ui::paintOled(juce::Graphics &g, juce::Rectangle<float> r) { ks_art::bezel(g, r.reduced(3.0f)); }

void Display::paint(juce::Graphics &g)
{
    auto r = getLocalBounds().toFloat();
    paintOled(g, r);
    auto &P = panel.proc;
    int prog = P.getCurrentProgram();
    const juce::String dot = juce::String::fromUTF8("  \xc2\xb7  ");
    bool duo = P.value(P_DUO) > 0.5f;
    juce::String top = juce::String(prog + 1).paddedLeft('0', 3) + " " +
                       (prog < KS_NPRESETS ? juce::String(KS_PRESETS[prog].category) : juce::String("USER")) + dot +
                       (duo ? "DUO" : "MONO") + dot + ksValueText(P_QUALITY, P.value(P_QUALITY));
    juce::String line;
    if (panel.lastTouched >= 0 && juce::Time::getMillisecondCounter() - panel.touchedAt < 2500) {
        auto *p = P.param(panel.lastTouched);
        line = p->getName(40) + "  " + ksValueText(panel.lastTouched, P.value(panel.lastTouched));
    } else line = P.getProgramName(prog);
    auto in = r.reduced(14, 8);
    g.setFont(Fonts::get().oled(10.5f));
    g.setColour(C_OLED.withAlpha(0.55f));
    {
        auto topRow = in.removeFromTop(13);
        g.drawText(top, topRow, juce::Justification::left);
        auto a = topRow.removeFromRight(10.0f).withSizeKeepingCentre(8.0f, 5.0f);   /* (the list opens on a click) */
        juce::Path tri; tri.addTriangle(a.getX(), a.getY(), a.getRight(), a.getY(), a.getCentreX(), a.getBottom());
        g.fillPath(tri);
    }
    in.removeFromTop(3);
    g.setFont(Fonts::get().oled(21.0f));
    g.setColour(C_OLED.withAlpha(0.16f));
    g.drawFittedText(line.toUpperCase(), in.translated(0, 0.7f).toNearestInt(), juce::Justification::left, 1, 0.7f);
    g.setColour(C_OLED);
    g.drawFittedText(line.toUpperCase(), in.toNearestInt(), juce::Justification::left, 1, 0.7f);
    ks_art::glass(g, r.reduced(3.0f));
}

void Display::mouseDown(const juce::MouseEvent &)
{
    auto &P = panel.proc;
    const int cur = P.getCurrentProgram();
    juce::PopupMenu menu;
    juce::StringArray cats;
    for (int i = 0; i < KS_NPRESETS; i++) cats.addIfNotAlreadyThere(KS_PRESETS[i].category);
    for (auto &c : cats) {
        juce::PopupMenu sub;
        bool here = false;
        for (int i = 0; i < KS_NPRESETS; i++)
            if (c == KS_PRESETS[i].category) {
                sub.addItem(i + 1, juce::String(i + 1).paddedLeft('0', 3) + "  " + KS_PRESETS[i].name, true, i == cur);
                here = here || i == cur;
            }
        menu.addSubMenu(c, sub, true, nullptr, here);
    }
    const int nu = P.getNumPrograms() - KS_NPRESETS;
    juce::PopupMenu user;
    for (int i = 0; i < nu; i++) user.addItem(KS_NPRESETS + i + 1, P.getProgramName(KS_NPRESETS + i), true, KS_NPRESETS + i == cur);
    if (nu == 0) user.addItem(-1, "(SAVE a sound to see it here)", false);
    menu.addSeparator();
    menu.addSubMenu("USER", user, true, nullptr, cur >= KS_NPRESETS);
    juce::Component::SafePointer<Display> self(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMinimumWidth(getWidth()),
                       [self](int r) {
                           if (r <= 0 || self == nullptr) return;
                           self->panel.proc.setCurrentProgram(r - 1);
                           self->panel.lastTouched = -1;
                           self->repaint();
                       });
}

static juce::String noteName(int n)
{
    static const char *const N[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    return juce::String(N[((n % 12) + 12) % 12]) + juce::String(n / 12 - 1);
}

void SeqScreen::paint(juce::Graphics &g)
{
    auto r = getLocalBounds().toFloat();
    paintOled(g, r);
    auto &P = panel.proc;
    auto in = r.reduced(12, 8);
    int len = P.seqLen.load(), pos = P.seqPos.load();
    int pat = (int)std::lround(P.value(P_AR_PATTERN));
    g.setFont(Fonts::get().oled(10.0f));
    g.setColour(C_OLED.withAlpha(0.55f));
    juce::String top = pat == AP_REC ? juce::String("REC: PLAY KEYS, REST / TIE") : pat == AP_SEQ ? juce::String("SEQ") : juce::String("SEQUENCE");
    g.drawText(top + "   " + juce::String(len) + "/64", in.removeFromTop(12), juce::Justification::left);
    in.removeFromTop(4);
    /* 64 cells in 2 rows of 32 */
    float cw = in.getWidth() / 32.0f, ch = (in.getHeight() - 4.0f) / 2.0f;
    for (int i = 0; i < 64; i++) {
        juce::Rectangle<float> c(in.getX() + cw * (float)(i % 32) + 1, in.getY() + (ch + 4) * (float)(i / 32), cw - 2, ch);
        if (i >= len) { g.setColour(C_OLED.withAlpha(0.07f)); g.fillRect(c); continue; }
        bool now = i == pos;
        g.setColour(now ? C_OLED : C_OLED.withAlpha(0.45f));
        g.fillRect(c.withTrimmedTop(c.getHeight() * 0.35f));
        if (i % 4 == 0) { g.setColour(C_OLED.withAlpha(0.3f)); g.fillRect(c.getX(), c.getY(), 1.0f, c.getHeight() * 0.25f); }
    }
    (void)noteName;
    ks_art::glass(g, r.reduced(3.0f));
}

void Grime::paint(juce::Graphics &g)
{
    if (!img.isValid()) img = ks_art::grime(getWidth(), getHeight(), 2.0f, 0x37u);
    g.drawImage(img, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
}

/* ------------------------------------------------------------------------------------ panel --- */
Panel::Panel(KsProcessor &p) : proc(p)
{
    setSize(W, H);
    build();
    /* PHONE: the phone remote's QR code, in the bottom strip after the formats */
    phone = proc.remote.makeButton(juce::Colour(0xffdcdcdc), juce::Colour(0xff1d1e20));
    phone->setBounds(392, 898, 104, 26);
    addAndMakeVisible(*phone);
    tag = juce::ImageCache::getFromMemory(BinaryData::swtdr34mztag_png, BinaryData::swtdr34mztag_pngSize);
    startTimerHz(30);
}

void Panel::touched(int i) { lastTouched = i; touchedAt = juce::Time::getMillisecondCounter(); display.repaint(); }

Knob *Panel::knob(int param, const char *label, int x, int y, int size)
{
    auto *k = new Knob(*this, param, label, size);
    k->cap = modules.empty() ? 0 : sectionCap(modules.back().title);
    float d = k->diameter();
    int w = std::max(66, (int)d + 28), h = (int)d + 14 + 18;
    controls.emplace_back(k); addAndMakeVisible(k); knobs.push_back(k);
    k->setBounds(x - w / 2, y, w, h);         /* (x: the knob's centre) */
    return k;
}
Button *Panel::button(Button::Kind kd, int param, const char *label, int x, int y, int radio)
{
    auto *b = new Button(*this, kd, param, label, radio);
    controls.emplace_back(b); addAndMakeVisible(b);
    int w = kd == Button::CYCLE ? 74 : 60;
    b->setBounds(x - w / 2, y, w, kd == Button::CYCLE ? 50 : 38);
    return b;
}
Button *Panel::action(const char *label, int x, int y, std::function<void()> f, std::function<bool()> lit)
{
    auto *b = button(Button::ACTION, 0, label, x, y);
    b->onPress = std::move(f);
    b->lit = std::move(lit);
    return b;
}

void Panel::build()
{
    using B = Button;
    const int Y = 112, MH = 488, EY = 640, EH = 238;
    auto add = [&](const char *title, int x, int w, bool edit = false) {
        modules.push_back(Module{ title, x, edit ? EY : Y, w, edit ? EH : MH, edit });
        return modules.back();
    };
    int x = 64;
    /* ------------------------------------------------------------ OSCILLATORS --- */
    { auto m = add("OSCILLATORS", x, 240); int l = m.x + 62, r = m.x + m.w - 62;
      auto *o1 = knob(P_O1_OCT, "OCTAVE", l, Y + 34); o1->stepLabels = { "16'", "8'", "4'", "2'" };
      knob(P_O1_WAVE, "WAVE", r, Y + 34);
      texts.push_back({ { (float)m.x + 12, (float)Y + 22 }, "#1" });
      button(B::SWITCH, P_SYNC, "HARD SYNC", l, Y + 128);
      button(B::SWITCH, P_KBRESET, "KB RESET", r, Y + 128);
      auto *o2 = knob(P_O2_OCT, "OCTAVE", l, Y + 192); o2->stepLabels = { "16'", "8'", "4'", "2'" };
      knob(P_O2_WAVE, "WAVE", r, Y + 192);
      texts.push_back({ { (float)m.x + 12, (float)Y + 182 }, "#2" });
      auto *kc = new LedRow(*this, P_KBCTRL, { "LO", "OFF", "HI" });
      controls.emplace_back(kc); addAndMakeVisible(kc);
      kc->setBounds(l - 46, Y + 290, 92, 30);
      texts.push_back({ { (float)l, (float)Y + 332 }, "KB CTRL" });
      button(B::SWITCH, P_DUO, "DUO MODE", r, Y + 290);
      { auto *q = knob(P_O2_FREQ, "FREQUENCY", l, Y + 366); q->minText = "-7"; q->maxText = "+7"; }
      { auto *q = knob(P_O2_BEAT, "BEAT FREQ", r, Y + 366); q->minText = "-3.5"; q->maxText = "+3.5"; }
      x += m.w; }
    /* ------------------------------------------------------------------ MIXER --- */
    { auto m = add("MIXER", x, 150);
      const int ps[5] = { P_MX_O1, P_MX_SUB, P_MX_O2, P_MX_NOISE, P_MX_FB };
      const int on[5] = { P_ON_O1, P_ON_SUB, P_ON_O2, P_ON_NOISE, P_ON_FB };
      const char *nm[5] = { "OSC 1", "SUB", "OSC 2", "NOISE", "FDBK" };
      for (int i = 0; i < 5; i++) {
          auto *k = knob(ps[i], nm[i], m.x + 50, Y + 28 + i * 90);
          k->minText = "0"; k->maxText = "10";
          button(B::SWITCH, on[i], "ON", m.x + 114, Y + 44 + i * 90);
      }
      x += m.w; }
    /* ----------------------------------------------------------------- FILTER --- */
    { auto m = add("FILTER", x, 210); int c = m.x + m.w / 2, l = m.x + 56, r = m.x + m.w - 56;
      { auto *q = knob(P_CUTOFF, "CUTOFF", c, Y + 30, 2); q->minText = "20Hz"; q->maxText = "20kHz"; }
      { auto *q = knob(P_RES, "RESONANCE", l, Y + 176); q->minText = "0"; q->maxText = "10"; }
      { auto *q = knob(P_DRIVE, "MULTIDRIVE", r, Y + 176); q->minText = "0"; q->maxText = "10"; }
      auto *sl = new LedRow(*this, P_SLOPE, { "6", "12", "18", "24" });
      controls.emplace_back(sl); addAndMakeVisible(sl);
      sl->setBounds(c - 70, Y + 284, 140, 30);
      texts.push_back({ { (float)c, (float)Y + 326 }, "SLOPE  dB/OCT" });
      { auto *q = knob(P_EGAMT, "EG AMT", l, Y + 366); q->minText = "-5"; q->maxText = "+5"; }
      { auto *q = knob(P_KBTRACK, "KB TRACK", r, Y + 366); q->minText = "0"; q->maxText = "2:1"; }
      x += m.w; }
    /* ------------------------------------------------------ ENVELOPE GENERATORS --- */
    { auto m = add("ENVELOPE GENERATORS", x, 300);
      const char *kn[4] = { "ATTACK", "DECAY", "SUSTAIN", "RELEASE" }, *ka[4] = { "DELAY", "HOLD", "VEL AMT", "KB TRACK" };
      const int ke[4] = { E_A, E_D, E_S, E_R }, kae[4] = { E_DELAY, E_HOLD, E_VEL, E_KB };
      const char *bn[5] = { "MULTI TRIG", "RESET", "SYNC", "LOOP", "LATCH ON" };
      const int be[5] = { E_MULTI, E_RESET, E_SYNC, E_LOOP, E_LATCH };
      for (int e = 0; e < 2; e++) {
          int base = e ? P_AEG : P_FEG, y0 = Y + 30 + e * 238;
          texts.push_back({ { (float)m.x + 14, (float)y0 - 1 }, e ? "AMP" : "FILTER" });
          for (int i = 0; i < 4; i++) {
              auto *k = knob(base + ke[i], kn[i], m.x + 54 + i * 64, y0 + 12);
              k->alt = base + kae[i]; k->altLabel = ka[i];
          }
          for (int i = 0; i < 5; i++) button(B::SWITCH, base + be[i], bn[i], m.x + 36 + i * 57, y0 + 96)->setSize(56, 38);
      }
      auto *sh = action("KNOB SHIFT", m.x + m.w / 2, Y + 194, [this] { shift = !shift; for (auto *k : knobs) k->repaint(); repaint(); },
                        [this] { return shift; });
      sh->blink = [this] { return shift; };
      x += m.w; }
    /* ------------------------------------------------------------ MOD 1, MOD 2 --- */
    for (int mi = 0; mi < 2; mi++) {
        auto m = add(mi ? "MOD 2" : "MOD 1", x, 232);
        int base = mi ? P_MOD2 : P_MOD1, l = m.x + 60, r = m.x + m.w - 60;
        { auto *q = knob(base + M_RATE, mi ? "LFO 2 RATE" : "LFO 1 RATE", l, Y + 30, 1); q->minText = ".1"; q->maxText = "100"; }
        auto *src = knob(base + M_SOURCE, mi ? "MOD 2 SOURCE" : "MOD 1 SOURCE", r, Y + 30, 1);
        src->stepLabels = { "TRI", "SQR", "SAW", "RAMP", "S+H", "EG/PGM" };
        int bx = m.x + m.w / 2;
        button(B::SWITCH, base + M_HI, "HI RANGE", bx - 68, Y + 140);
        button(B::SWITCH, base + M_SYNC, "SYNC", bx, Y + 140);
        button(B::SWITCH, base + M_KBRESET, "KB RESET", bx + 68, Y + 140);
        { auto *q = knob(base + M_PITCH, "PITCH AMT", l, Y + 204); q->minText = "-5"; q->maxText = "+5"; }
        { auto *q = knob(base + M_FILTER, "FILTER AMT", r, Y + 204); q->minText = "-5"; q->maxText = "+5"; }
        auto *ledp = new LedRow(*this, base + M_PITCH_OSC, { "1", "BOTH", "2" });
        controls.emplace_back(ledp); addAndMakeVisible(ledp);
        ledp->setBounds(l - 46, Y + 298, 92, 30);
        texts.push_back({ { (float)l, (float)Y + 340 }, "PITCH OSC" });
        { auto *q = knob(base + M_AMT, mi ? "MOD 2 AMT" : "MOD 1 AMT", r, Y + 372); q->minText = "-5"; q->maxText = "+5"; }
        button(B::CYCLE, base + M_DEST, "DEST", l, Y + 384)->setBounds(l - 50, Y + 384, 100, 50);
        x += m.w;
    }
    /* ------------------------------------------------------------------ GLIDE --- */
    { auto m = add("GLIDE", x, 108); int c = m.x + m.w / 2;
      knob(P_GL_TIME, "TIME", c, Y + 30);
      button(B::CYCLE, P_GL_OSC, "OSC", c, Y + 124);
      button(B::CYCLE, P_GL_TYPE, "TYPE", c, Y + 190);
      button(B::SWITCH, P_GL_GATED, "GATED", c, Y + 262);
      button(B::SWITCH, P_GL_LEGATO, "LEGATO", c, Y + 330);
      button(B::SWITCH, P_GL_ON, "ON", c, Y + 400);
      x += m.w; }
    /* ------------------------------------------------------------ ARPEGGIATOR --- */
    { auto m = add("ARPEGGIATOR", x, 178); int c = m.x + m.w / 2;
      { auto *q = knob(P_AR_RATE, "RATE", c - 22, Y + 30, 1); q->minText = "2"; q->maxText = "280"; }
      button(B::SWITCH, P_AR_SYNC, "SYNC", m.x + m.w - 30, Y + 44);
      button(B::CYCLE, P_AR_RANGE, "RANGE", c - 44, Y + 140);
      button(B::SWITCH, P_AR_BF, "BACK/FORTH", c + 30, Y + 140);
      button(B::SWITCH, P_AR_INVERT, "INVERT", c + 30, Y + 196);
      auto *pt = knob(P_AR_PATTERN, "PATTERN", c - 22, Y + 252, 1);
      pt->stepLabels = { "UP", "DWN", "ORDR", "RND", "REC", "SEQ" };
      button(B::SWITCH, P_AR_ON, "ON", c - 36, Y + 400);
      button(B::SWITCH, P_AR_LATCH, "LATCH", c + 36, Y + 400);
      x += m.w; }
    /* ----------------------------------------------------------------- OUTPUT --- */
    { auto m = add("OUTPUT", x, 1816 - x); int c = m.x + m.w / 2;
      knob(P_VOLUME, "VOLUME", c, Y + 30, 1);
      knob(P_FINE, "FINE TUNE", c, Y + 150);
      button(B::CYCLE, P_KB_OCT, "KB OCTAVE", c, Y + 262);
      action("ALL OFF", c, Y + 400, [this] { proc.panicRequest.store(1); }); }

    /* ---------------------------------------------------------- the EDIT band --- */
    x = 64;
    { auto m = add("EG EXTRAS", x, 240, true);
      for (int e = 0; e < 2; e++) {
          int base = e ? P_AEG : P_FEG, yy = EY + 34 + e * 98;
          texts.push_back({ { (float)m.x + 16, (float)yy + 12 }, e ? "AMP" : "FILTER" });
          button(B::SWITCH, base + E_EXP, "EXP ATTACK", m.x + 110, yy);
          button(B::CYCLE, base + E_DIV, "CLOCK DIV", m.x + 190, yy);
      }
      x += m.w; }
    { auto m = add("KEYBOARD", x, 220, true);
      button(B::CYCLE, P_PRIORITY, "PRIORITY", m.x + 60, EY + 34);
      button(B::CYCLE, P_BEND_DEST, "BEND DEST", m.x + 160, EY + 34);
      button(B::CYCLE, P_BEND_UP, "BEND UP", m.x + 60, EY + 132);
      button(B::CYCLE, P_BEND_DN, "BEND DOWN", m.x + 160, EY + 132);
      x += m.w; }
    /* the REVERB: DECAY, MODULATE, TONE, MIX; ON and the SPACE */
    { auto m = add("REVERB", x, 272, true);
      int l = m.x + 58, r = m.x + 144, c = m.x + m.w - 52;
      knob(P_RV_DECAY, "DECAY", l, EY + 28);
      knob(P_RV_MOD, "MODULATE", r, EY + 28);
      knob(P_RV_TONE, "TONE", l, EY + 126);
      knob(P_RV_MIX, "MIX", r, EY + 126);
      button(B::SWITCH, P_RV_ON, "ON", c, EY + 36);
      button(B::CYCLE, P_RV_TYPE, "SPACE", c, EY + 128)->setBounds(c - 44, EY + 128, 88, 50);   x += m.w; }
    for (int mi = 0; mi < 2; mi++) {
        auto m = add(mi ? "MOD 2 CONTROL" : "MOD 1 CONTROL", x, 300, true);
        int base = mi ? P_MOD2 : P_MOD1;
        knob(base + M_MW, "MOD WHEEL", m.x + 46, EY + 30);
        knob(base + M_VEL, "VELOCITY", m.x + 116, EY + 30);
        knob(base + M_AT, "AFTERTOUCH", m.x + 186, EY + 30);
        knob(base + M_KBTRK, "LFO KB TRK", m.x + 256, EY + 30);
        button(B::CYCLE, base + M_PGM_SRC, "PGM SOURCE", m.x + 80, EY + 142)->setBounds(m.x + 20, EY + 142, 120, 50);
        button(B::CYCLE, base + M_PGM_DEST, "PGM DEST", m.x + 220, EY + 142)->setBounds(m.x + 160, EY + 142, 120, 50);
        x += m.w;
    }
    { auto m = add("ARP / SEQUENCER", x, 1816 - x, true);
      knob(P_AR_GATE, "GATE LENGTH", m.x + 50, EY + 30);
      knob(P_AR_SWING, "SWING", m.x + 120, EY + 30);
      button(B::CYCLE, P_AR_DIV, "CLOCK DIV", m.x + 196, EY + 40);
      action("REST", m.x + 262, EY + 44, [this] { proc.restRequest.store(1); });
      action("TIE", m.x + 318, EY + 44, [this] { proc.tieRequest.store(1); });
      action("CLEAR", m.x + 374, EY + 44, [this] { proc.clearRequest.store(1); });
      addAndMakeVisible(seqScreen);
      seqScreen.setBounds(m.x + 12, EY + 128, m.w - 24, 92);
      x += m.w; }
    /* ------------------------------------------------------------ the header --- */
    addAndMakeVisible(display);
    display.setBounds(1094, 14, 420, 78);
    action("PREV", 1550, 22, [this] { int n = proc.getNumPrograms(); proc.setCurrentProgram((proc.getCurrentProgram() + n - 1) % n); lastTouched = -1; });
    action("NEXT", 1606, 22, [this] { proc.setCurrentProgram((proc.getCurrentProgram() + 1) % proc.getNumPrograms()); lastTouched = -1; });
    action("SAVE", 1662, 22, [this] {
        auto *w = new juce::AlertWindow("SAVE PRESET", "A name for this sound:", juce::MessageBoxIconType::NoIcon, this);
        w->addTextEditor("name", proc.getProgramName(proc.getCurrentProgram()));
        w->addButton("SAVE", 1, juce::KeyPress(juce::KeyPress::returnKey));
        w->addButton("CANCEL", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        w->enterModalState(true, juce::ModalCallbackFunction::create([this, w](int r) {
            if (r == 1 && proc.savePreset(w->getTextEditorContents("name")) < 0)
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "SAVE PRESET", "Could not save it.");
            lastTouched = -1;
        }), true);
    });
    button(B::CYCLE, P_QUALITY, "QUALITY", 1748, 20)->setBounds(1706, 20, 90, 50);
    grime.setBounds(0, 0, W, H);            /* (painted on the face, under the knobs and switches: never over them) */
}

/* each section its colour: the knobs' caps and the lines either side of its name */
juce::Colour ks_ui::sectionColour(const juce::String &t)
{
    if (t.startsWith("OSC")) return Colour(0xffe9e1cc);                     /* cream */
    if (t == "MIXER") return Colour(0xffe9e1cc);
    if (t == "FILTER") return Colour(0xffc8352b);                            /* red */
    if (t.startsWith("ENVELOPE") || t.startsWith("EG")) return Colour(0xff3d78c4);   /* blue */
    if (t == "REVERB") return Colour(0xff3d78c4);
    if (t.startsWith("MOD")) return Colour(0xff9aa0a8);                      /* grey */
    return Colour(0xff6d7178);                                               /* the rest: dark grey */
}
int ks_ui::sectionCap(const juce::String &t)
{
    if (t.startsWith("OSC") || t == "MIXER") return 1;
    if (t == "FILTER") return 2;
    if (t.startsWith("ENVELOPE") || t.startsWith("EG") || t == "REVERB") return 3;
    if (t.startsWith("MOD")) return 4;
    return 0;
}

/* a knob's fixed parts: its scale, its body and its label */
void Panel::paintKnob(juce::Graphics &g, Knob &k)
{
    auto b = k.getBounds().toFloat();
    float d = k.diameter(), ring = d + 14.0f;
    float cx = b.getCentreX(), cy = b.getY() + ring * 0.5f + 1.0f;
    auto *info = ks_param_info(k.index());
    bool step = info->kind == PK_CHOICE;
    int n = step ? (int)ks_param_max(k.index()) : 10;
    for (int i = 0; i <= n; i++) {
        float a = -0.75f * PI + 1.5f * PI * (float)i / (float)n;
        bool major = step || i == 0 || i == 10 || i == 5;
        float r0 = ring * 0.5f - (major ? 5.0f : 3.5f), r1 = ring * 0.5f;
        g.setColour(major ? Colour(0xffdcdee2) : Colour(0xff8a8e94));
        g.drawLine(cx + std::sin(a) * r0, cy - std::cos(a) * r0, cx + std::sin(a) * r1, cy - std::cos(a) * r1, major ? 1.4f : 1.0f);
        if (step && i < (int)k.stepLabels.size()) {     /* a rotary switch's positions */
            float rr = r1 + 11.0f;
            g.setFont(Fonts::get().label(9.5f));
            g.setColour(i == (int)std::lround(k.value()) ? C_WHITE : C_DIM);
            g.drawText(k.stepLabels[(size_t)i], juce::Rectangle<float>(cx + std::sin(a) * rr - 22, cy - std::cos(a) * rr - 7, 44, 14).withSizeKeepingCentre(60.0f, 14.0f), juce::Justification::centred, false);
        }
    }
    if (!step && (k.minText.isNotEmpty() || k.maxText.isNotEmpty())) {   /* the scale's ends, beside it */
        g.setFont(Fonts::get().label(9.0f));
        g.setColour(C_DIM);
        float rr = ring * 0.5f + 4.0f;
        if (k.minText.isNotEmpty()) g.drawText(k.minText, juce::Rectangle<float>(cx - rr - 30, cy + rr * 0.42f - 1, 28, 13), juce::Justification::right);
        if (k.maxText.isNotEmpty()) g.drawText(k.maxText, juce::Rectangle<float>(cx + rr + 2, cy + rr * 0.42f - 1, 32, 13), juce::Justification::left);
    }
    auto img = ks_art::knob(d, (juce::uint32)(k.label.hashCode() ^ (k.getX() * 31 + k.getY())), k.cap);
    float size = d + 26.0f;
    g.drawImage(img, juce::Rectangle<float>(cx - size * 0.5f, cy - size * 0.5f + 2.0f, size, size), juce::RectanglePlacement::stretchToFit);
    bool alt = k.alt >= 0 && shift;
    g.setColour(alt ? amber.brighter(0.3f) : C_TEXT);
    g.setFont(Fonts::get().label(11.5f));
    g.drawFittedText(k.shownLabel(), (int)b.getX() + 1, (int)(b.getY() + ring + 4), (int)b.getWidth() - 2, 17, juce::Justification::centredTop, 1, 0.55f);
}

void Panel::paint(juce::Graphics &g)
{
    using namespace ks_art;
    if (!face.isValid()) {
        face = ks_art::panel(W - 2 * CHEEK, H);
        cheekL = woodCheek(CHEEK, H, false);
        cheekR = woodCheek(CHEEK, H, true);
    }
    g.drawImage(face, juce::Rectangle<float>((float)CHEEK, 0, (float)(W - 2 * CHEEK), (float)H), juce::RectanglePlacement::stretchToFit);
    g.drawImage(cheekL, juce::Rectangle<float>(0, 0, (float)CHEEK, (float)H), juce::RectanglePlacement::stretchToFit);
    g.drawImage(cheekR, juce::Rectangle<float>((float)(W - CHEEK), 0, (float)CHEEK, (float)H), juce::RectanglePlacement::stretchToFit);
    /* the cheeks' shadow on the panel */
    for (int s = 0; s < 2; s++) {
        float x0 = s ? (float)(W - CHEEK) : (float)CHEEK;
        juce::ColourGradient sh(Colour(0x90000000), x0, 0, Colour(0x00000000), x0 + (s ? -14.0f : 14.0f), 0, false);
        g.setGradientFill(sh);
        g.fillRect(s ? juce::Rectangle<float>(x0 - 14, 0, 14, (float)H) : juce::Rectangle<float>(x0, 0, 14, (float)H));
    }
    for (float y : { 22.0f, (float)H - 22.0f }) {
        screw(g, { (float)CHEEK + 12.0f, y }, 4.6f, 0.4f + y * 0.01f);
        screw(g, { (float)(W - CHEEK) - 12.0f, y }, 4.6f, 1.1f - y * 0.013f);
    }
    auto &F = Fonts::get();
    /* the header: the name, set in wide caps, and what it is */
    auto brand = F.heading(34.0f).withExtraKerningFactor(0.30f);
    juce::String nm = "KONSEQUENT", num = "73";
    float nw = juce::GlyphArrangement::getStringWidth(brand, nm);
    g.setFont(brand);
    g.setColour(Colour(0x66000000)); g.drawText(nm, 67, 25, 520, 44, juce::Justification::left);
    g.setColour(C_WHITE); g.drawText(nm, 66, 24, 520, 44, juce::Justification::left);
    auto numf = F.heading(34.0f).withExtraKerningFactor(0.10f);
    g.setFont(numf);
    g.setColour(amber); g.drawText(num, 66 + (int)nw + 12, 24, 80, 44, juce::Justification::left);
    float lx = 66 + nw + 12 + juce::GlyphArrangement::getStringWidth(numf, num) + 22;
    g.setColour(C_DIM); g.drawLine(lx, 30, lx, 62, 1.0f);
    g.setColour(C_TEXT);
    g.setFont(F.heading(11.0f));
    g.drawText("PARAPHONIC ANALOG MODELLING SYNTHESIZER", (int)lx + 16, 30, 420, 14, juce::Justification::left);
    g.setColour(C_DIM);
    g.drawText(juce::String::fromUTF8("2 OSC + SUB  \xc2\xb7  LADDER FILTER  \xc2\xb7  MULTIDRIVE  \xc2\xb7  DUO"), (int)lx + 16, 48, 420, 14, juce::Justification::left);
    auto groove = [&](float y) {
        g.setColour(Colour(0xcc000000)); g.drawLine((float)CHEEK + 16, y, (float)(W - CHEEK) - 16, y, 1.0f);
        g.setColour(Colour(0x1effffff)); g.drawLine((float)CHEEK + 16, y + 1.0f, (float)(W - CHEEK) - 16, y + 1.0f, 1.0f);
    };
    groove(102.0f);
    /* the sections */
    for (size_t i = 0; i < modules.size(); i++) {
        auto &m = modules[i];
        juce::Rectangle<float> plate((float)m.x + 5.0f, (float)m.y + 20.0f, (float)m.w - 10.0f, (float)m.h - 20.0f);
        g.setColour(Colour(m.edit ? 0x30000000 : 0x22000000)); g.fillRoundedRectangle(plate, 4.0f);
        g.setColour(Colour(0x3a000000)); g.drawRoundedRectangle(plate, 4.0f, 1.0f);
        g.setColour(Colour(0x16ffffff)); g.drawLine(plate.getX() + 4, plate.getBottom() + 0.5f, plate.getRight() - 4, plate.getBottom() + 0.5f, 1.0f);
        auto hf = F.heading(11.5f);
        float tw = juce::GlyphArrangement::getStringWidth(hf, m.title);
        float cx = (float)m.x + (float)m.w * 0.5f, hy = (float)m.y + 9.0f;
        auto col = sectionColour(m.title);                    /* the section's colour, as its knobs' caps */
        g.setColour(col.withAlpha(0.85f));
        g.fillRoundedRectangle((float)m.x + 12, hy - 1.2f, cx - tw * 0.5f - 8 - ((float)m.x + 12), 2.4f, 1.2f);
        g.fillRoundedRectangle(cx + tw * 0.5f + 8, hy - 1.2f, (float)(m.x + m.w) - 12 - (cx + tw * 0.5f + 8), 2.4f, 1.2f);
        g.setColour(C_WHITE);
        g.setFont(hf);
        g.drawText(m.title, juce::Rectangle<float>(cx - tw * 0.5f - 4, hy - 8, tw + 8, 16), juce::Justification::centred);
    }
    /* the EG rows' divider, the oscillators' divider */
    for (auto &m : modules) {
        if (m.title == "ENVELOPE GENERATORS" || m.title == "OSCILLATORS") {
            float y = m.title == "OSCILLATORS" ? (float)m.y + 170.0f : (float)m.y + 250.0f;
            g.setColour(Colour(0x90000000)); g.drawLine((float)m.x + 16, y, (float)(m.x + m.w) - 16, y, 1.0f);
            g.setColour(Colour(0x14ffffff)); g.drawLine((float)m.x + 16, y + 1, (float)(m.x + m.w) - 16, y + 1, 1.0f);
        }
    }
    /* the EDIT band's title */
    groove(624.0f);
    for (auto &t : texts) {
        g.setFont(F.heading(10.0f));
        bool tag2 = t.second.startsWith("#") || t.second == "FILTER" || t.second == "AMP";
        if (tag2) {                                       /* a small boxed tag: #1, #2, FILTER, AMP */
            juce::String s = t.second.startsWith("#") ? t.second.substring(1) : t.second;
            float w = juce::GlyphArrangement::getStringWidth(F.heading(10.0f), s) + 10.0f;
            juce::Rectangle<float> r(t.first.x, t.first.y - 8, w, 16);
            g.setColour(C_WHITE); g.drawRoundedRectangle(r, 2.0f, 1.0f);
            g.drawText(s, r, juce::Justification::centred);
        } else {
            g.setColour(C_TEXT);
            g.drawText(t.second, juce::Rectangle<float>(t.first.x - 70, t.first.y - 7, 140, 14), juce::Justification::centred);
        }
    }
    grime.paint(g);                          /* the dust and the smudges: on the paint, under the knobs */
    for (auto *k : knobs) paintKnob(g, *k);
    /* the footer */
    groove((float)H - 46.0f);
    g.setColour(C_DIM);
    g.setFont(F.heading(11.0f));
    g.drawText(juce::String::fromUTF8("EDIT  \xc2\xb7  THE PARAMETERS A HARDWARE PANEL HIDES"), 64, 618 - 10, 600, 14, juce::Justification::left);
    g.drawText(juce::String::fromUTF8("VST3  \xc2\xb7  AU  \xc2\xb7  LV2  \xc2\xb7  STANDALONE  \xc2\xb7  MPC"), 64, H - 36, 500, 20, juce::Justification::left);
    if (tag.isValid()) {
        float th = 14.0f, tw = th * (float)tag.getWidth() / (float)tag.getHeight();
        g.setOpacity(0.92f);
        g.drawImage(tag, juce::Rectangle<float>((float)(W - CHEEK) - 22.0f - tw, (float)H - 33.0f, tw, th), juce::RectanglePlacement::centred);
        g.setOpacity(1.0f);
    }
}

void Panel::timerCallback()
{
    blinkPhase++;
    bool all = shift != shownShift;
    shownShift = shift;
    for (auto &c : controls) {
        auto *b = dynamic_cast<Button *>(c.get());
        if (c->changed() || all || (b && b->blink)) c->repaint();
    }
    if (all) repaint();
    int sp = proc.seqPos.load(), sl = proc.seqLen.load();
    if (sp != shownSeq || sl != shownLen) { shownSeq = sp; shownLen = sl; seqScreen.repaint(); }
    display.repaint();
}

/* the section zoom's sections: each module, its name in the middle of its top line (paint) */
std::vector<szoom::Section> Panel::zoomSections() const
{
    std::vector<szoom::Section> v;
    auto hf = Fonts::get().heading(11.5f);
    for (auto &m : modules) {
        float tw = juce::GlyphArrangement::getStringWidth(hf, m.title);
        float cx = (float)m.x + (float)m.w * 0.5f, hy = (float)m.y + 9.0f;
        v.push_back({{(float)m.x, (float)m.y, (float)m.w, (float)m.h}, {cx - tw * 0.5f - 4.0f, hy - 8.0f, tw + 8.0f + 14.0f, 16.0f}});
    }
    return v;
}

/* ----------------------------------------------------------------------------------- editor --- */
KsEditor::KsEditor(KsProcessor &p) : AudioProcessorEditor(&p), proc(p), panel(p)
{
    /* the size: the project's (or, in a new instance, the last one used); read before the limits below, which resize
       the editor on their own and would otherwise overwrite it with their minimum */
    Fonts::printScale = 1.3f;            /* (the desktop panel's print: larger, readable on a 1080p screen too) */
    /* (never set: as large as the screen comfortably allows, at most the panel's own size) */
    float s = proc.uiScale.load();
    if (s <= 0.0f) {
        auto area = juce::Rectangle<int>(0, 0, 1920, 1080);
        if (auto *d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            area = d->userArea;
        s = juce::jmin((float)(area.getWidth() - 40) / (float)ks_ui::Panel::W, (float)(area.getHeight() - 90) / (float)ks_ui::Panel::H, 1.0f);
    }
    s = juce::jlimit(0.4f, 1.5f, s);
    addAndMakeVisible(panel);
    zoom.setSections(panel.zoomSections());   /* (the section zoom: a click on a module's name) */
    setResizable(true, true);
    getConstrainer()->setFixedAspectRatio((double)ks_ui::Panel::W / ks_ui::Panel::H);
    setResizeLimits(ks_ui::Panel::W * 2 / 5, ks_ui::Panel::H * 2 / 5, ks_ui::Panel::W * 3 / 2, ks_ui::Panel::H * 3 / 2);
    ready = true;
    setSize((int)std::lround(ks_ui::Panel::W * s), (int)std::lround(ks_ui::Panel::H * s));
    addAndMakeVisible(help);
    help.place(0.55f, 0.035f, 0.013f);
    swtd::fitToScreen(*this);   /* never larger than the screen it opens on */
    tips.setFinder([this](juce::Component &c, juce::Point<int> pt) -> swtd::Found {
        juce::ignoreUnused(c, pt);
        swtd::Found f;
        if (auto *k = dynamic_cast<ks_ui::Control *>(&c)) { int i = k->index(); if (i >= 0 && i < (int)proc.getParameters().size()) f.param = proc.param(i); f.label = k->label; }
        return f;
    });
}

KsEditor::~KsEditor() { KsProcessor::rememberScale(proc.uiScale.load()); }

void KsEditor::resized()
{
    help.place(0.55f, 0.035f, 0.013f);
    float s = (float)getWidth() / (float)ks_ui::Panel::W;
    zoom.resized();                          /* (the panel's scale, or the zoomed module's) */
    if (ready) proc.uiScale.store(s);    /* (not the sizes the editor passes through while it is made) */
}
