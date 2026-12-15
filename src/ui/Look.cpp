/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), OpenAM-SP changes Alan Marcero */
#include "Look.h"
#include "BinaryData.h"
#include "LcdFont.h"
#include <map>

namespace spui
{
namespace
{
// The light comes from the top left (11 o'clock), 45 degrees up; H is the half vector toward the viewer.
constexpr float LX = -0.354f, LY = -0.612f, LZ = 0.707f, HX = -0.192f, HY = -0.331f, HZ = 0.924f;
const juce::Colour recessColour{0xff070707}, capTop{0xff4a4948}, capBevel{0xff333232}, ringOff{0xff3a3433},
    ringCore{0xffffe58a}, ringBody{0xffff4b23}, ringGlow{0xffe0261a}, ledOff{0xff3e3a3b}, ledOn{0xffe8343a},
    ledCore{0xfffff6ee}, bezelColour{0xff0b0b0c}, ringBezel{0xff0e0d0d}, ringRim{0xff4a4a4c}, screwHead{0xff1b1b1d},
    screwLight{0xff5a5a5e}, steel{0xff1f1f21}, screen{0xffb2eef6}, menu{0xff1c1c1e};
// A lit button's colour and the hot spot at its centre, by Light
const juce::Colour lamp[] = {{}, juce::Colour(0xfff5333d), juce::Colour(0xfff99a12)},
                   lampCore[] = {{}, juce::Colour(0xfffff4c4), juce::Colour(0xfffff1b0)};

// The fonts and textures: plain pointers, made when first drawn and freed when the last editor closes. Never
// function statics: those are freed while the host unloads the plugin, under Windows' loader lock.
struct Store
{
    juce::Typeface::Ptr typeface[4];
    float capRatio[4] = {};
    juce::Image stipple;                             // the face's grain, one texel a pixel
    std::map<int, juce::Image> powder;               // the ears' coat, per pixel density
};
Store *store = nullptr;

// A line of text's outline, its baseline on y 0
juce::Path inkPath(const juce::Font &f, const juce::String &text)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText(f, text, 0.0f, 0.0f);
    juce::Path p;
    ga.createPath(p);
    return p;
}

Store &get()
{
    if (store != nullptr)
        return *store;
    store = new Store();
    const std::pair<const char *, int> files[] = {{BinaryData::FiraSansSemiBold_ttf, BinaryData::FiraSansSemiBold_ttfSize},
                                                  {BinaryData::JostBold_ttf, BinaryData::JostBold_ttfSize},
                                                  {BinaryData::JostMedium_ttf, BinaryData::JostMedium_ttfSize},
                                                  {BinaryData::JostSemiBold_ttf, BinaryData::JostSemiBold_ttfSize}};
    for (int i = 0; i < 4; i++) {
        store->typeface[i] = juce::Typeface::createSystemTypefaceFor(files[i].first, (size_t)files[i].second);
        // the capitals' height a unit of font height, measured on an H
        store->capRatio[i] = inkPath(juce::Font(juce::FontOptions(store->typeface[i]).withHeight(100.0f)), "H").getBounds().getHeight() / 100.0f;
    }

    // the grain: a little lighter or darker pixel by pixel, about four levels either way
    store->stipple = juce::Image(juce::Image::ARGB, 256, 256, true);
    juce::Image::BitmapData bd(store->stipple, juce::Image::BitmapData::writeOnly);
    juce::Random rnd(2207);
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 256; x++) {
            const float v = rnd.nextFloat() - 0.5f;
            bd.setPixelColour(x, y, (v > 0.0f ? juce::Colours::white : juce::Colours::black).withAlpha(std::abs(v) * (v > 0.0f ? 0.036f : 0.236f)));
        }
    return *store;
}

juce::Font font(Face f, float capHeight)
{
    const auto &s = get();
    const int i = (int)f;
    return juce::Font(juce::FontOptions(s.typeface[i]).withHeight(capHeight / s.capRatio[i]).withHorizontalScale(f == Face::option ? 0.72f : 1.0f));
}
} // namespace

UiResources::~UiResources()
{
    // When the last editor closes, the fonts and textures go, on the message thread.
    delete store;
    store = nullptr;
    juce::Typeface::clearTypefaceCache();
}

void drawText(juce::Graphics &g, const juce::String &text, juce::Point<float> at, Face f, float capHeight, juce::Colour c, int align,
              float maxWidth)
{
    const juce::Path p = inkPath(font(f, capHeight), text);
    const auto ink = p.getBounds();
    const float wide = ink.getWidth(), squeeze = maxWidth > 0.0f && wide > maxWidth ? maxWidth / wide : 1.0f;
    g.setColour(c);
    g.fillPath(p, juce::AffineTransform::translation(-ink.getX() - wide * 0.5f * (float)(align + 1), 0.0f)
                      .scaled(squeeze, 1.0f)
                      .translated(at));
}

// ------------------------------------------------------------------------------------------- menus and dialogs
Look::Look()
{
    setColour(juce::PopupMenu::backgroundColourId, menu);
    setColour(juce::PopupMenu::textColourId, col::ink);
    setColour(juce::PopupMenu::headerTextColourId, screen);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xffb8222b));
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour(juce::AlertWindow::backgroundColourId, menu);
    setColour(juce::AlertWindow::textColourId, col::ink);
    setColour(juce::AlertWindow::outlineColourId, capTop);
    setColour(juce::TextEditor::backgroundColourId, bezelColour);
    setColour(juce::TextEditor::textColourId, col::ink);
    setColour(juce::TextEditor::outlineColourId, capTop);
    setColour(juce::TextEditor::focusedOutlineColourId, screen);
    setColour(juce::ComboBox::backgroundColourId, bezelColour);
    setColour(juce::ComboBox::textColourId, col::ink);
    setColour(juce::ComboBox::outlineColourId, capTop);
    setColour(juce::ComboBox::arrowColourId, col::ink);
    setColour(juce::TextButton::buttonColourId, capBevel);
    setColour(juce::TextButton::textColourOffId, col::ink);
}
juce::Font Look::getPopupMenuFont() { return font(Face::menu, 10.0f); }
juce::Font Look::getAlertWindowTitleFont() { return font(Face::menu, 12.0f); }
juce::Font Look::getAlertWindowMessageFont() { return font(Face::menu, 10.0f); }
juce::Font Look::getAlertWindowFont() { return font(Face::menu, 9.5f); }
juce::Font Look::getTextButtonFont(juce::TextButton &, int) { return font(Face::menu, 9.5f); }
juce::Font Look::getComboBoxFont(juce::ComboBox &) { return font(Face::menu, 10.0f); }

void Look::drawPopupMenuBackground(juce::Graphics &g, int w, int h)
{
    g.fillAll(findColour(juce::PopupMenu::backgroundColourId));
    g.setColour(capTop);
    g.drawRect(0, 0, w, h, 1);
}

void Look::drawCornerResizer(juce::Graphics &g, int w, int h, bool isMouseOver, bool isMouseDragging)
{
    // three grooves cut across the ear's corner, lit along their lower edge, brighter under the mouse
    const float s = (float)juce::jmin(w, h), lit = isMouseOver || isMouseDragging ? 0.3f : 0.12f;
    for (const float k : {0.3f, 0.6f, 0.9f}) {
        const float x = (float)w - s * k, y = (float)h - s * k;
        g.setColour(juce::Colours::black.withAlpha(0.7f));
        g.drawLine(x, (float)h, (float)w, y, 1.0f);
        g.setColour(juce::Colours::white.withAlpha(lit));
        g.drawLine(x + 1.0f, (float)h, (float)w, y + 1.0f, 1.0f);
    }
}

// ------------------------------------------------------------------------------------------------------ print
juce::Rectangle<float> snapped(juce::Rectangle<float> r, float sc)
{
    const float x0 = std::round((r.getX() + EAR) * sc) / sc - EAR, x1 = std::round((r.getRight() + EAR) * sc) / sc - EAR;
    const float y0 = std::round(r.getY() * sc) / sc, y1 = std::round(r.getBottom() * sc) / sc;
    return {x0, y0, x1 - x0, y1 - y0};
}

void strokePrint(juce::Graphics &g, const juce::Path &path, float width, juce::Colour c)
{
    const float sc = g.getInternalContext().getPhysicalPixelScaleFactor();
    const float k = juce::jmax(1.0f, std::round(width * sc));
    // a stroke k pixels wide has crisp edges when its centre lies k / 2 pixels from a pixel boundary
    auto gx = [sc, k](float x) { return (std::round((x + EAR) * sc - k * 0.5f) + k * 0.5f) / sc - EAR; };
    auto gy = [sc, k](float y) { return (std::round(y * sc - k * 0.5f) + k * 0.5f) / sc; };
    juce::Path p;
    for (juce::Path::Iterator it(path); it.next();) {
        switch (it.elementType) {
        case juce::Path::Iterator::startNewSubPath: p.startNewSubPath(gx(it.x1), gy(it.y1)); break;
        case juce::Path::Iterator::lineTo: p.lineTo(gx(it.x1), gy(it.y1)); break;
        case juce::Path::Iterator::quadraticTo: p.quadraticTo(gx(it.x1), gy(it.y1), gx(it.x2), gy(it.y2)); break;
        case juce::Path::Iterator::cubicTo: p.cubicTo(gx(it.x1), gy(it.y1), gx(it.x2), gy(it.y2), gx(it.x3), gy(it.y3)); break;
        case juce::Path::Iterator::closePath: p.closeSubPath(); break;
        }
    }
    g.setColour(c);
    g.strokePath(p, juce::PathStrokeType(k / sc));
}

void drawFrame(juce::Graphics &g, float x0, float x1, float top, float bottom, float radius)
{
    juce::Path p;
    p.startNewSubPath(x0, top);
    p.lineTo(x0, bottom - radius);
    p.addCentredArc(x0 + radius, bottom - radius, radius, radius, 0.0f, 1.5f * PI, PI);
    p.lineTo(x1 - radius, bottom);
    p.addCentredArc(x1 - radius, bottom - radius, radius, radius, 0.0f, PI, 0.5f * PI);
    p.lineTo(x1, top);
    strokePrint(g, p, 0.4f, col::print);
}

void drawBracket(juce::Graphics &g, float x0, float x1, float y, float yUp, const juce::String &label, float baseline)
{
    const float r = 0.6f, cap = 2.25f, cx = (x0 + x1) * 0.5f;
    const float half = inkPath(font(Face::label, cap), label).getBounds().getWidth() * 0.5f + 1.0f;   // the break: the label and 1 mm either side
    juce::Path p;
    p.startNewSubPath(x0, yUp);
    p.addCentredArc(x0 + r, y - r, r, r, 0.0f, 1.5f * PI, PI);
    p.lineTo(cx - half, y);
    p.startNewSubPath(cx + half, y);
    p.addCentredArc(x1 - r, y - r, r, r, 0.0f, PI, 0.5f * PI);
    p.lineTo(x1, yUp);
    strokePrint(g, p, 0.4f, col::print);
    drawText(g, label, {cx, baseline}, Face::label, cap, col::ink);
}

void drawTicks(juce::Graphics &g, juce::Point<float> c, float r0, float r1, int n, float a0, float a1, float width, bool topBold)
{
    juce::Path plain, bold;
    for (int i = 0; i < n; i++) {
        const float deg = a0 + (a1 - a0) * (float)i / (float)(n - 1);
        const float a = juce::degreesToRadians(deg);
        const bool top = topBold && std::abs(deg) < 0.01f;
        const float in = top ? r0 - 0.3f : r0, out = top ? r1 + 0.1f : r1;
        auto &p = top ? bold : plain;
        p.startNewSubPath(c.getPointOnCircumference(in, a));
        p.lineTo(c.getPointOnCircumference(out, a));
    }
    g.setColour(col::ink);
    g.strokePath(plain, juce::PathStrokeType(width));
    g.strokePath(bold, juce::PathStrokeType(width * 1.4f));
}

// ------------------------------------------------------------------------------------------- face, ears, screws
void drawFace(juce::Graphics &g, float height)
{
    using namespace juce;
    const float sc = g.getInternalContext().getPhysicalPixelScaleFactor();
    const Rectangle<float> face(0.0f, 0.0f, FACE_W, height);
    g.setColour(col::face);
    g.fillRect(face);
    g.setFillType(FillType(get().stipple, AffineTransform::scale(1.0f / sc).translated(-EAR, 0.0f)));
    g.fillRect(face);
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.03f), 0.0f, 0.0f, Colours::transparentWhite, FACE_W * 0.35f, height * 1.3f, false));
    g.fillRect(face);

    // the printed overlay's edge: lit along its top and left, in shade along its bottom and right
    const Rectangle<float> overlay(7.5f, 8.9f, 416.7f, 115.1f);
    g.setColour(Colours::white.withAlpha(0.045f));
    g.fillRect(overlay.withHeight(0.2f));
    g.fillRect(overlay.withWidth(0.2f));
    g.setColour(Colours::black.withAlpha(0.3f));
    g.fillRect(overlay.withTrimmedTop(overlay.getHeight() - 0.2f));
    g.fillRect(overlay.withTrimmedLeft(overlay.getWidth() - 0.2f));

    // the end plates' front edges and the case's lips above and below the plate
    g.setColour(Colour(0xff2a2a2c));
    g.fillRect(Rectangle<float>(0.0f, 0.0f, 0.9f, height));
    g.fillRect(Rectangle<float>(430.2f, 0.0f, 1.6f, height));
    g.setColour(Colour(0xff56565a));
    g.fillRect(Rectangle<float>(0.0f, 0.0f, 0.3f, height));
    g.setColour(Colour(0xff313134));
    g.fillRect(Rectangle<float>(0.9f, 0.0f, 429.3f, 0.4f));
    g.setColour(Colours::black.withAlpha(0.45f));
    g.fillRect(Rectangle<float>(0.9f, 132.4f, 429.3f, height - 132.4f));
    g.fillRect(Rectangle<float>(430.2f, 0.0f, 0.25f, height));
}

void drawRackEar(juce::Graphics &g, juce::Rectangle<float> r, bool left)
{
    using namespace juce;
    const float sc = g.getInternalContext().getPhysicalPixelScaleFactor();
    const float x0 = r.getX(), x1 = r.getRight();
    const float outer = left ? x0 : x1, inner = left ? x1 : x0, in = left ? 1.0f : -1.0f;
    // the rack behind the chamfered corners
    g.setColour(Colour(0xff0c0c0d));
    g.fillRect(r);

    // the bracket: black textured steel, chamfered outer corners, a round fold along the unit's end plate
    Path plate;
    plate.startNewSubPath(inner, r.getY());
    plate.lineTo(outer + in * 3.0f, r.getY());
    plate.lineTo(outer, r.getY() + 3.0f);
    plate.lineTo(outer, r.getBottom() - 3.0f);
    plate.lineTo(outer + in * 3.0f, r.getBottom());
    plate.lineTo(inner, r.getBottom());
    plate.closeSubPath();
    g.setColour(steel);
    g.fillPath(plate);
    const float fold = 4.4f, f0 = left ? inner - fold : inner;
    ColourGradient ridge(steel.darker(0.25f), f0, 0.0f, Colour(0xff0d0d0f), f0 + fold, 0.0f, false);
    ridge.addColour(0.3, Colour(0xff3b3b3f));
    ridge.addColour(0.5, Colour(0xff2b2b2e));
    ridge.addColour(0.78, Colour(0xff101012));
    g.setGradientFill(ridge);
    g.fillRect(Rectangle<float>(f0, r.getY(), fold, r.getHeight()));

    // the powder coat: fine bumps lit from the top left, made at the density they are shown at
    const int key = jlimit(2, 40, roundToInt(sc * 4.0f));
    auto &tile = get().powder[key];
    if (tile.isNull()) {
        const int T = 256;
        const float density = (float)key / 4.0f, spacing = jmax(1.6f, 0.24f * density);
        const int n = jmax(1, (int)((float)T / spacing));
        const float cell = (float)T / (float)n;
        std::vector<float> h((size_t)(T * T), 0.0f);
        Random rnd(7719);
        for (int gy = 0; gy < n; gy++)
            for (int gx = 0; gx < n; gx++) {
                const float cx = ((float)gx + 0.2f + 0.6f * rnd.nextFloat()) * cell, cy = ((float)gy + 0.2f + 0.6f * rnd.nextFloat()) * cell;
                const float rad = cell * (0.45f + 0.2f * rnd.nextFloat()), amp = 0.6f + 0.6f * rnd.nextFloat();
                for (int y = (int)std::floor(cy - rad * 2.0f); y <= (int)std::ceil(cy + rad * 2.0f); y++)
                    for (int x = (int)std::floor(cx - rad * 2.0f); x <= (int)std::ceil(cx + rad * 2.0f); x++) {
                        const float dx = ((float)x - cx) / rad, dy = ((float)y - cy) / rad;
                        h[(size_t)(((y % T + T) % T) * T + ((x % T + T) % T))] += amp * std::exp(-(dx * dx + dy * dy));
                    }
            }
        tile = Image(Image::ARGB, T, T, true);
        Image::BitmapData bd(tile, Image::BitmapData::writeOnly);
        for (int y = 0; y < T; y++)
            for (int x = 0; x < T; x++) {
                const float dx = h[(size_t)(y * T + (x + 1) % T)] - h[(size_t)(y * T + (x + T - 1) % T)];
                const float dy = h[(size_t)(((y + 1) % T) * T + x)] - h[(size_t)(((y + T - 1) % T) * T + x)];
                const float nl = std::sqrt(dx * dx + dy * dy + 1.0f);
                const float v = (-dx * LX - dy * LY + LZ) / nl - LZ;
                const float alpha = jmin(v > 0.0f ? 0.12f : 0.35f, std::abs(v) * (v > 0.0f ? 0.3f : 0.6f));
                bd.setPixelColour(x, y, (v > 0.0f ? Colours::white : Colours::black).withAlpha(alpha));
            }
    }
    g.setFillType(FillType(tile, AffineTransform::scale(1.0f / sc).translated(-EAR, 0.0f)));
    g.fillPath(plate);

    // the edges: the top and the left ear's outer edge catch the light; the bottom and the right ear's outer edge do not
    g.setColour(Colours::white.withAlpha(0.13f));
    g.fillRect(Rectangle<float>(jmin(inner, outer + in * 3.0f), r.getY(), std::abs(inner - outer) - 3.0f, 0.3f));
    g.setColour((left ? Colours::white : Colours::black).withAlpha(left ? 0.1f : 0.5f));
    g.fillRect(Rectangle<float>(left ? outer : outer - 0.3f, r.getY() + 3.0f, 0.3f, r.getHeight() - 6.0f));
    g.setColour(Colours::black.withAlpha(0.55f));
    g.fillRect(Rectangle<float>(jmin(inner, outer + in * 3.0f), r.getBottom() - 0.35f, std::abs(inner - outer) - 3.0f, 0.35f));

    // the oval slots for the rack's screws: dark holes, their lower inner edge lit
    for (const float y : {22.2f, 110.7f}) {
        const auto slot = snapped(Rectangle<float>(9.6f, 5.2f).withCentre({outer + in * 10.7f, y}), sc);
        g.setColour(Colour(0xff050506));
        g.fillRoundedRectangle(slot, 2.6f);
        g.setGradientFill(ColourGradient(Colours::transparentWhite, 0.0f, slot.getCentreY(), Colours::white.withAlpha(0.16f), 0.0f, slot.getBottom(), false));
        g.drawRoundedRectangle(slot.reduced(0.15f), 2.45f, 0.3f);
    }
}

void drawScrew(juce::Graphics &g, juce::Point<float> c, float diameter)
{
    using namespace juce;
    const float r = diameter * 0.5f;
    const auto head = Rectangle<float>(diameter, diameter).withCentre(c);
    g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.55f), c.x + 0.45f, c.y + 0.55f, Colours::transparentBlack, c.x + 0.45f + r * 1.35f, c.y + 0.55f, true));
    g.fillEllipse(head.expanded(r * 0.35f).translated(0.45f, 0.55f));
    // a black pan head, domed: lit at its top left
    ColourGradient dome(screwLight, c.x - r * 0.45f, c.y - r * 0.5f, Colour(0xff060607), c.x + r * 0.75f, c.y + r * 0.85f, true);
    dome.addColour(0.42, screwHead);
    g.setGradientFill(dome);
    g.fillEllipse(head);
    g.setColour(Colours::black.withAlpha(0.7f));
    g.drawEllipse(head.reduced(0.06f), 0.12f);
    // the Phillips cross: two dark slots, each lit along its lower right side
    for (const float a : {PI * 0.25f, PI * 0.75f}) {
        Path slot;
        slot.addRoundedRectangle(-r * 0.62f, -r * 0.12f, r * 1.24f, r * 0.24f, r * 0.08f);
        const auto t = AffineTransform::rotation(a).translated(c);
        g.setColour(Colours::white.withAlpha(0.12f));
        g.fillPath(slot, t.translated(0.07f, 0.09f));
        g.setColour(Colour(0xff030303));
        g.fillPath(slot, t);
    }
    g.setColour(Colours::white.withAlpha(0.22f));
    g.fillEllipse(Rectangle<float>(r * 0.5f, r * 0.32f).withCentre({c.x - r * 0.42f, c.y - r * 0.5f}));
}

// --------------------------------------------------------------------------------------------------- icons
void drawIcon(juce::Graphics &g, Icon icon, juce::Rectangle<float> r, juce::Colour c)
{
    using namespace juce;
    // the shapes in a unit box, their strokes inside r
    const float thin = 0.3f, heavy = 0.85f;
    const auto box = r.reduced(thin * 0.5f);
    auto line = [box](std::initializer_list<Point<float>> pts) {
        Path p;
        p.startNewSubPath(box.getRelativePoint(pts.begin()->x, pts.begin()->y));
        for (auto it = pts.begin() + 1; it != pts.end(); ++it)
            p.lineTo(box.getRelativePoint(it->x, it->y));
        return p;
    };
    const PathStrokeType sharp(thin, PathStrokeType::mitered, PathStrokeType::butt), round(heavy, PathStrokeType::curved, PathStrokeType::rounded);
    g.setColour(c);
    switch (icon) {
    case Icon::triangle: g.strokePath(line({{0.0f, 1.0f}, {0.25f, 0.0f}, {0.5f, 1.0f}, {0.75f, 0.0f}, {1.0f, 1.0f}}), sharp); return;
    case Icon::saw: g.strokePath(line({{0.0f, 1.0f}, {0.05f, 0.0f}, {0.5f, 1.0f}, {0.53f, 0.0f}, {1.0f, 1.0f}}), sharp); return;
    case Icon::ramp: g.strokePath(line({{0.0f, 1.0f}, {0.47f, 0.0f}, {0.5f, 1.0f}, {0.97f, 0.0f}, {1.0f, 1.0f}}), sharp); return;
    case Icon::square:
        g.strokePath(line({{0.0f, 1.0f}, {0.12f, 1.0f}, {0.12f, 0.0f}, {0.37f, 0.0f}, {0.37f, 1.0f}, {0.62f, 1.0f}, {0.62f, 0.0f}, {0.87f, 0.0f}, {0.87f, 1.0f}, {1.0f, 1.0f}}), sharp);
        return;
    case Icon::pulse:
        g.strokePath(line({{0.0f, 1.0f}, {0.17f, 1.0f}, {0.17f, 0.0f}, {0.3f, 0.0f}, {0.3f, 1.0f}, {0.67f, 1.0f}, {0.67f, 0.0f}, {0.8f, 0.0f}, {0.8f, 1.0f}, {1.0f, 1.0f}}), sharp);
        return;
    case Icon::left:
    case Icon::right: {
        Path t;
        const float dir = icon == Icon::left ? -1.0f : 1.0f;
        t.addTriangle(r.getCentreX() + dir * r.getWidth() * 0.5f, r.getCentreY(), r.getCentreX() - dir * r.getWidth() * 0.5f, r.getY(),
                      r.getCentreX() - dir * r.getWidth() * 0.5f, r.getBottom());
        g.fillPath(t);
        return;
    }
    case Icon::polarity: {
        // a circular arrow open at the bottom, 0 at its top, - and + at its ends
        const Point<float> o(r.getCentreX(), r.getY() + r.getHeight() * 0.48f);
        const float rad = r.getWidth() * 0.36f;
        Path arc;
        arc.addCentredArc(o.x, o.y, rad, rad, 0.0f, -2.35f, -0.32f, true);
        arc.addCentredArc(o.x, o.y, rad, rad, 0.0f, 0.32f, 2.35f, true);
        g.strokePath(arc, PathStrokeType(0.28f));
        for (const float a : {-2.35f, 2.35f}) {
            const auto tip = o.getPointOnCircumference(rad, a);
            Path head;
            head.addTriangle(-0.5f, -0.45f, 0.5f, -0.45f, 0.0f, 0.5f);
            g.fillPath(head, AffineTransform::rotation(a + (a < 0.0f ? -0.25f : 0.25f)).translated(tip));
        }
        drawText(g, "0", {o.x, o.y - rad + 0.62f}, Face::label, 1.25f, c);
        g.fillRect(Rectangle<float>(0.8f, 0.26f).withCentre({r.getX() + 0.45f, r.getBottom() - 0.35f}));
        g.fillRect(Rectangle<float>(0.8f, 0.26f).withCentre({r.getRight() - 0.45f, r.getBottom() - 0.35f}));
        g.fillRect(Rectangle<float>(0.26f, 0.8f).withCentre({r.getRight() - 0.45f, r.getBottom() - 0.35f}));
        return;
    }
    case Icon::cutoff: {
        // the passband from the left into a heavy roll-off; the cutoff between two arrowheads on the middle upright
        g.strokePath(line({{0.0f, 0.6f}, {0.44f, 0.6f}}), PathStrokeType(thin));
        Path roll;
        roll.startNewSubPath(box.getRelativePoint(0.36f, 0.58f));
        roll.cubicTo(box.getRelativePoint(0.62f, 0.56f), box.getRelativePoint(0.7f, 0.7f), box.getRelativePoint(0.82f, 0.9f));
        g.strokePath(roll, round);
        for (const float x : {0.4f, 0.86f})
            g.strokePath(line({{x, 0.3f}, {x, 1.0f}}), PathStrokeType(thin));
        g.strokePath(line({{0.6f, 0.0f}, {0.6f, 1.0f}}), PathStrokeType(thin));
        Path arrows;
        arrows.addTriangle(box.getRelativePoint(0.45f, 0.17f), box.getRelativePoint(0.55f, 0.08f), box.getRelativePoint(0.55f, 0.26f));
        arrows.addTriangle(box.getRelativePoint(0.75f, 0.17f), box.getRelativePoint(0.65f, 0.08f), box.getRelativePoint(0.65f, 0.26f));
        g.fillPath(arrows);
        return;
    }
    case Icon::resonance: {
        // the passband as two lines, a heavy resonant peak, an upright with arrows pointing at the peak's level
        g.strokePath(line({{0.0f, 0.43f}, {0.47f, 0.43f}}), PathStrokeType(thin));
        g.strokePath(line({{0.0f, 0.58f}, {0.47f, 0.58f}}), PathStrokeType(thin));
        Path peak;
        peak.startNewSubPath(box.getRelativePoint(0.44f, 0.57f));
        peak.quadraticTo(box.getRelativePoint(0.58f, 0.52f), box.getRelativePoint(0.67f, 0.3f));
        peak.quadraticTo(box.getRelativePoint(0.75f, 0.42f), box.getRelativePoint(0.9f, 0.92f));
        g.strokePath(peak, round);
        g.strokePath(line({{0.3f, 0.0f}, {0.3f, 0.3f}}), PathStrokeType(thin));
        g.strokePath(line({{0.3f, 0.71f}, {0.3f, 1.0f}}), PathStrokeType(thin));
        Path arrows;
        arrows.addTriangle(box.getRelativePoint(0.3f, 0.37f), box.getRelativePoint(0.24f, 0.26f), box.getRelativePoint(0.36f, 0.26f));
        arrows.addTriangle(box.getRelativePoint(0.3f, 0.64f), box.getRelativePoint(0.24f, 0.75f), box.getRelativePoint(0.36f, 0.75f));
        g.fillPath(arrows);
        return;
    }
    case Icon::attack:
    case Icon::decay:
    case Icon::sustain:
    case Icon::release: {
        // the envelope's outline, its stage heavy between two uprights
        const Point<float> env[] = {{0.0f, 1.0f}, {0.24f, 0.05f}, {0.44f, 0.48f}, {0.72f, 0.48f}, {1.0f, 1.0f}};
        const int stage = (int)icon - (int)Icon::attack;
        g.strokePath(line({env[0], env[1], env[2], env[3], env[4]}), PathStrokeType(thin, PathStrokeType::curved));
        g.strokePath(line({{env[stage].x, 0.0f}, {env[stage].x, 1.0f}}), PathStrokeType(thin));
        g.strokePath(line({{env[stage + 1].x, 0.0f}, {env[stage + 1].x, 1.0f}}), PathStrokeType(thin));
        g.strokePath(line({env[stage], env[stage + 1]}), PathStrokeType(heavy * 0.8f, PathStrokeType::curved, PathStrokeType::butt));
        return;
    }
    }
}

// --------------------------------------------------------------------------------------------- LED rings
void drawRingBezel(juce::Graphics &g, juce::Point<float> c)
{
    using namespace juce;
    const float R = 17.6f;
    // the contact shadow, 0.6 mm down and right
    ColourGradient shadow(Colours::black.withAlpha(0.5f), c.x + 0.42f, c.y + 0.42f, Colours::transparentBlack, c.x + 0.42f + R + 0.9f, c.y + 0.42f, true);
    shadow.addColour((R - 0.7f) / (R + 0.9f), Colours::black.withAlpha(0.5f));
    g.setGradientFill(shadow);
    g.fillEllipse(Rectangle<float>(2.0f * R + 1.8f, 2.0f * R + 1.8f).withCentre(c.translated(0.42f, 0.42f)));
    // glossy black: a broad sheen on its upper left, a bright rim there, a darker well where the knob stands
    g.setColour(ringBezel);
    g.fillEllipse(Rectangle<float>(2.0f * R, 2.0f * R).withCentre(c));
    ColourGradient sheen(Colours::white.withAlpha(0.075f), c.x - R * 0.5f, c.y - R * 0.6f, Colours::transparentWhite, c.x + R * 0.2f, c.y + R * 0.25f, false);
    g.setGradientFill(sheen);
    g.fillEllipse(Rectangle<float>(2.0f * R, 2.0f * R).withCentre(c));
    Path rim;
    rim.addCentredArc(c.x, c.y, R - 0.22f, R - 0.22f, 0.0f, -2.6f, 0.75f, true);
    g.setGradientFill(ColourGradient(ringRim, c.x - R * 0.65f, c.y - R * 0.65f, ringRim.withAlpha(0.0f), c.x + R * 0.15f, c.y + R * 0.1f, false));
    g.strokePath(rim, PathStrokeType(0.35f));
    g.setColour(Colours::black.withAlpha(0.6f));
    g.drawEllipse(Rectangle<float>(24.0f, 24.0f).withCentre(c), 0.5f);

    // the 15 windows: smoky diffusers turned to the centre, a faint highlight inside their top edge
    for (int i = 0; i < 15; i++) {
        const float a = degreesToRadians(-150.0f + 300.0f * (float)i / 14.0f);
        const auto w = c.getPointOnCircumference(14.15f, a);
        Path window;
        window.addRoundedRectangle(-1.85f, -1.85f, 3.7f, 3.7f, 0.7f);
        window.applyTransform(AffineTransform::rotation(a).translated(w));
        g.setColour(Colours::black.withAlpha(0.75f));
        g.strokePath(window, PathStrokeType(0.3f));
        g.setColour(ringOff);
        g.fillPath(window);
        g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.09f), 0.0f, w.y - 1.85f, Colours::transparentWhite, 0.0f, w.y - 0.3f, false));
        g.fillPath(window);
    }
}

void drawRing(juce::Graphics &g, juce::Point<float> c, float pos)
{
    using namespace juce;
    // one window lit, its neighbours dim
    const int lit = roundToInt(jlimit(0.0f, 1.0f, pos) * 14.0f);
    for (int i = jmax(0, lit - 1); i <= jmin(14, lit + 1); i++) {
        const float level = i == lit ? 1.0f : 0.3f;
        const float a = degreesToRadians(-150.0f + 300.0f * (float)i / 14.0f);
        const auto w = c.getPointOnCircumference(14.15f, a);
        g.setGradientFill(ColourGradient(ringGlow.withAlpha(0.5f * level), w.x, w.y, ringGlow.withAlpha(0.0f), w.x + 3.9f, w.y, true));
        g.fillEllipse(Rectangle<float>(7.8f, 7.8f).withCentre(w));
        Path window;
        window.addRoundedRectangle(-1.85f, -1.85f, 3.7f, 3.7f, 0.7f);
        window.applyTransform(AffineTransform::rotation(a).translated(w));
        g.setColour(ringOff.interpolatedWith(ringBody, level));
        g.fillPath(window);
        ColourGradient core(ringCore.withAlpha(level), w.x, w.y, ringBody.withAlpha(0.0f), w.x + 1.7f, w.y, true);
        core.addColour(0.45, ringCore.interpolatedWith(ringBody, 0.4f).withAlpha(level * 0.85f));
        g.setGradientFill(core);
        g.fillPath(window);
    }
}

// --------------------------------------------------------------------------------------------------- knobs
Sprite renderKnob(KnobSize size, juce::Point<float> c, float sc)
{
    using namespace juce;
    const KnobDims &d = KNOBS[(int)size];
    const float extent = d.skirt + 3.2f;             // the shadow's
    const float cx = (c.x + EAR) * sc, cy = c.y * sc, px = 1.0f / sc;
    const int x0 = (int)std::floor(cx - extent * sc), y0 = (int)std::floor(cy - extent * sc), n = (int)std::ceil(2.0f * extent * sc) + 2;

    // the cap's spun rings: fine waves across the radius, each shown only when it spans two pixels or more
    Random rnd(311);
    const float waveLength[5] = {0.05f, 0.075f, 0.11f, 0.17f, 0.26f};
    float phase[5], weight[5];
    for (int k = 0; k < 5; k++) {
        phase[k] = rnd.nextFloat() * 2.0f * PI;
        weight[k] = jlimit(0.0f, 1.0f, (waveLength[k] / px - 2.0f) * 0.5f);
    }
    auto smooth = [](float e0, float e1, float v) {
        const float t = jlimit(0.0f, 1.0f, (v - e0) / (e1 - e0));
        return t * t * (3.0f - 2.0f * t);
    };
    // the black's cold tint and the aluminium's warm one
    const float black[3] = {1.0f, 1.0f, 1.04f}, aluminium[3] = {0.97f, 0.965f, 0.95f};

    Image im(Image::ARGB, n, n, true);
    Image::BitmapData bd(im, Image::BitmapData::writeOnly);
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            const float x = ((float)(x0 + i) + 0.5f - cx) * px, y = ((float)(y0 + j) + 0.5f - cy) * px;
            const float r = std::sqrt(x * x + y * y);
            // the drop shadow, 1.5 mm down and right, 3 mm soft; past the skirt it is all there is
            const float shadow = 0.55f * (1.0f - smooth(-1.5f, 1.5f, std::hypot(x - 1.06f, y - 1.06f) - d.skirt));
            if (r > d.skirt + px) {
                bd.setPixelColour(i, j, Colour::fromFloatRGBA(0.0f, 0.0f, 0.0f, shadow));
                continue;
            }
            const float a = std::atan2(y, x);
            const float ox = r > 1e-4f ? x / r : 0.0f, oy = r > 1e-4f ? y / r : 0.0f;
            // premultiplied, built from the back
            float pr = 0.0f, pg = 0.0f, pb = 0.0f, pa = shadow;
            auto over = [&](float v, float cover, const float (&tint)[3]) {
                pr += (jlimit(0.0f, 1.0f, v * tint[0]) - pr) * cover;
                pg += (jlimit(0.0f, 1.0f, v * tint[1]) - pg) * cover;
                pb += (jlimit(0.0f, 1.0f, v * tint[2]) - pb) * cover;
                pa += (1.0f - pa) * cover;
            };
            auto shine = [](float nx, float ny, float nz, float power) {
                const float l = std::sqrt(nx * nx + ny * ny + nz * nz);
                return std::make_pair(jmax(0.0f, (nx * LX + ny * LY + nz * LZ) / l), std::pow(jmax(0.0f, (nx * HX + ny * HY + nz * HZ) / l), power));
            };

            // the skirt: a flared cone of glossy black, shaded where it meets the body
            const float skirtCover = jlimit(0.0f, 1.0f, (d.skirt - r) / px + 0.5f);
            if (skirtCover > 0.0f) {
                const auto [diff, spec] = shine(ox * 0.77f, oy * 0.77f, 0.64f, 30.0f);
                const float v = (0.05f + 0.07f * diff + 0.42f * spec) * (0.45f + 0.55f * smooth(0.0f, 0.5f, r - d.body));
                over(v, skirtCover, black);
            }

            // the body: 8 flutes down its side (a scalloped edge), a flat glossy shoulder round the cap
            const float phi = 8.0f * a, groove = 0.5f + 0.5f * std::cos(phi);
            const float bodyCover = jlimit(0.0f, 1.0f, (d.body - 0.22f * groove * groove - r) / px + 0.5f);
            if (bodyCover > 0.0f) {
                const float flute = 0.6f * std::sin(phi), round = smooth(d.shoulder - 0.35f, d.shoulder + 0.2f, r);
                const float radial = 0.08f + 0.72f * round, tangent = flute * round;
                const auto [diff, spec] = shine(ox * radial - oy * tangent, oy * radial + ox * tangent, 1.0f - 0.45f * round, 22.0f);
                over(0.06f + 0.11f * diff + 0.5f * spec, bodyCover, black);
            }

            // the cap: spun aluminium, two bright lobes and a streak on the light's axis, fine rings, a dark lip
            const float capCover = jlimit(0.0f, 1.0f, (d.cap - r) / px + 0.5f);
            if (capCover > 0.0f) {
                const float da = a + 2.094f;
                float rings = 0.0f;
                for (int k = 0; k < 5; k++)
                    rings += weight[k] * std::sin(2.0f * PI * r / waveLength[k] + phase[k]);
                const float lit = 0.6f + 0.13f * std::cos(2.0f * da) + 0.24f * std::pow(std::abs(std::cos(da)), 18.0f) - 0.06f * (x * 0.5f + y * 0.866f) / d.cap + 0.02f * rings;
                over(lit + (0.2f - lit) * smooth(d.cap - 0.32f, d.cap - 0.04f, r), capCover, aluminium);
            }
            bd.setPixelColour(i, j, Colour::fromFloatRGBA(pa > 0.0f ? pr / pa : 0.0f, pa > 0.0f ? pg / pa : 0.0f, pa > 0.0f ? pb / pa : 0.0f, pa));
        }
    return {im, {x0, y0}};
}

void drawKnobDot(juce::Graphics &g, juce::Point<float> c, KnobSize size, float pos)
{
    const KnobDims &d = KNOBS[(int)size];
    const float a = juce::degreesToRadians(-150.0f + 300.0f * juce::jlimit(0.0f, 1.0f, pos));
    // on a big knob the dot sits on the shoulder by the cap, on a small one on the skirt
    const float at = size == KnobSize::big ? (d.cap + d.shoulder) * 0.5f : (d.body + d.skirt) * 0.5f;
    const float dia = size == KnobSize::cell ? 0.8f : 1.1f;
    const auto p = c.getPointOnCircumference(at, a);
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.fillEllipse(juce::Rectangle<float>(dia, dia).withCentre(p.translated(0.1f, 0.13f)));
    g.setColour(juce::Colour(0xfff2f2f0));
    g.fillEllipse(juce::Rectangle<float>(dia, dia).withCentre(p));
}

void drawSliderTrack(juce::Graphics &g, juce::Rectangle<float> track)
{
    using namespace juce;
    const float sc = g.getInternalContext().getPhysicalPixelScaleFactor();
    const float cx = track.getCentreX();
    Path ticks, bold;
    for (int i = 0; i < 11; i++) {
        const float y = track.getY() + track.getHeight() * (float)i / 10.0f;
        const bool major = i == 0 || i == 5 || i == 10;
        const float xOut = major ? 4.7f : 3.9f;
        auto &p = major ? bold : ticks;
        p.startNewSubPath(cx - xOut, y);
        p.lineTo(cx - 2.1f, y);
        p.startNewSubPath(cx + 2.1f, y);
        p.lineTo(cx + xOut, y);
    }
    strokePrint(g, ticks, 0.3f, col::ink.withAlpha(0.75f));
    strokePrint(g, bold, 0.42f, col::ink);

    const auto slot = snapped(Rectangle<float>(cx - 0.85f, track.getY() - 0.8f, 1.7f, track.getHeight() + 1.6f), sc);
    g.setColour(recessColour);
    g.fillRoundedRectangle(slot, 0.75f);
    g.setGradientFill(ColourGradient(Colours::transparentWhite, slot.getCentreX(), slot.getY(),
                                     Colours::white.withAlpha(0.12f), slot.getRight(), slot.getBottom(), false));
    g.drawRoundedRectangle(slot.reduced(0.1f), 0.65f, 0.2f);
}

void drawSliderCap(juce::Graphics &g, juce::Rectangle<float> track, float pos)
{
    using namespace juce;
    const float y = track.getBottom() - jlimit(0.0f, 1.0f, pos) * track.getHeight();
    const auto cap = Rectangle<float>(8.4f, 4.4f).withCentre({track.getCentreX(), y});
    g.setColour(Colours::black.withAlpha(0.6f));
    g.fillRoundedRectangle(cap.translated(0.35f, 0.55f), 0.75f);

    g.setColour(Colour(0xff141416));
    g.fillRoundedRectangle(cap, 0.7f);
    const auto body = cap.reduced(0.35f);
    ColourGradient sheen(Colour(0xff4c4c50), 0.0f, body.getY(), Colour(0xff1e1e21), 0.0f, body.getBottom(), false);
    sheen.addColour(0.45, Colour(0xff2c2c30));
    sheen.addColour(0.55, Colour(0xff1b1b1e));
    g.setGradientFill(sheen);
    g.fillRoundedRectangle(body, 0.45f);
    g.setColour(Colours::white.withAlpha(0.22f));
    g.fillRect(Rectangle<float>(body.getX() + 0.4f, body.getY() + 0.1f, body.getWidth() - 0.8f, 0.25f));
    g.setColour(Colours::black.withAlpha(0.55f));
    g.fillRect(Rectangle<float>(body.getX() + 0.6f, y + 0.15f, body.getWidth() - 1.2f, 0.35f));
    g.setColour(Colour(0xfff2f2f0));
    g.fillRoundedRectangle(Rectangle<float>(body.getX() + 0.6f, y - 0.3f, body.getWidth() - 1.2f, 0.55f), 0.2f);
}

// ----------------------------------------------------------------------------------------- buttons and LEDs
void drawRecess(juce::Graphics &g, juce::Rectangle<float> cap)
{
    const auto r = snapped(cap.expanded(0.9f), g.getInternalContext().getPhysicalPixelScaleFactor());
    g.setColour(recessColour);
    g.fillRoundedRectangle(r, 1.5f);
    // the far walls of the hole catch the light
    g.setGradientFill(juce::ColourGradient(juce::Colours::transparentWhite, r.getCentreX(), r.getCentreY(), juce::Colours::white.withAlpha(0.07f), r.getRight(), r.getBottom(), false));
    g.drawRoundedRectangle(r.reduced(0.1f), 1.4f, 0.2f);
}

void drawButton(juce::Graphics &g, juce::Rectangle<float> cap, Light light, bool down)
{
    using namespace juce;
    const Colour colour = lamp[(int)light], core = lampCore[(int)light];
    const auto r = cap.translated(down ? PRESS.x : 0.0f, down ? PRESS.y : 0.0f);
    const auto top = r.withTrimmedLeft(0.25f).withTrimmedTop(0.25f).withTrimmedRight(0.8f).withTrimmedBottom(0.8f);
    if (light != Light::off) {
        // the glow spills about 2 mm onto the face
        g.setColour(colour.withAlpha(0.045f));
        for (int k = 1; k <= 6; k++)
            g.fillRoundedRectangle(r.expanded(0.35f * (float)k), 1.0f + 0.35f * (float)k);
    }
    g.setColour(Colours::black.withAlpha(0.65f));
    g.fillRoundedRectangle(r.translated(0.3f, 0.4f), 1.0f);

    if (light == Light::off) {
        // grey rubber: a darker bevel along the bottom and right, a flat top lighter toward the top left
        g.setColour(capBevel.darker(down ? 0.15f : 0.0f));
        g.fillRoundedRectangle(r, 1.0f);
        const auto face = capTop.darker(down ? 0.12f : 0.0f);
        g.setGradientFill(ColourGradient(face.brighter(0.1f), top.getX(), top.getY(), face.darker(0.08f), top.getRight(), top.getBottom(), false));
        g.fillRoundedRectangle(top, 0.8f);
        g.setGradientFill(ColourGradient(Colours::white.withAlpha(down ? 0.08f : 0.18f), r.getX(), r.getY(), Colours::transparentWhite, r.getCentreX(), r.getCentreY(), false));
        g.drawRoundedRectangle(r.reduced(0.15f), 0.9f, 0.3f);
        return;
    }
    // lit from behind: the bevel deeper, the top glowing with a pale hot spot at its centre
    g.setColour(colour.darker(0.55f));
    g.fillRoundedRectangle(r, 1.0f);
    ColourGradient glow(core, top.getCentreX(), top.getCentreY(), colour.darker(0.15f), top.getX() - 0.4f, top.getY() - 0.4f, true);
    glow.addColour(0.3, core.interpolatedWith(colour, 0.55f));
    glow.addColour(0.62, colour);
    g.setGradientFill(glow);
    g.fillRoundedRectangle(top, 0.8f);
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.3f), r.getX(), r.getY(), Colours::transparentWhite, r.getCentreX(), r.getCentreY(), false));
    g.drawRoundedRectangle(r.reduced(0.15f), 0.9f, 0.3f);
}

void drawLed(juce::Graphics &g, juce::Point<float> c, float level)
{
    using namespace juce;
    const auto lens = Rectangle<float>(1.9f, 1.9f).withCentre(c);
    if (level > 0.0f) {
        g.setGradientFill(ColourGradient(ledOn.withAlpha(0.55f * level), c.x, c.y, ledOn.withAlpha(0.0f), c.x + 2.6f, c.y, true));
        g.fillEllipse(Rectangle<float>(5.2f, 5.2f).withCentre(c));
    }
    g.setColour(Colours::black.withAlpha(0.7f));
    g.fillRoundedRectangle(lens.expanded(0.2f), 0.4f);
    g.setColour(ledOff.interpolatedWith(ledOn, level));
    g.fillRoundedRectangle(lens, 0.25f);
    g.setGradientFill(ColourGradient(ledCore.withAlpha(level), c.x, c.y, ledOn.withAlpha(0.0f), c.x + 0.85f, c.y, true));
    g.fillRoundedRectangle(lens, 0.25f);
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.12f), 0.0f, lens.getY(), Colours::transparentWhite, 0.0f, c.y, false));
    g.fillRoundedRectangle(lens.reduced(0.1f), 0.2f);
}

// ------------------------------------------------------------------------------------------- LCD and readouts
void drawLcdBezel(juce::Graphics &g, juce::Rectangle<float> bezel, juce::Rectangle<float> opening)
{
    using namespace juce;
    const float sc = g.getInternalContext().getPhysicalPixelScaleFactor();
    const auto b = snapped(bezel, sc);
    g.setColour(Colours::black.withAlpha(0.22f));
    g.fillRoundedRectangle(b.translated(0.25f, 0.35f).expanded(0.2f), 1.7f);
    g.setColour(bezelColour);
    g.fillRoundedRectangle(b, 1.5f);
    // gloss: a 0.3 mm highlight along the top, a faint sheen down from it
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.07f), 0.0f, b.getY(), Colours::transparentWhite, 0.0f, b.getY() + 4.0f, false));
    g.fillRoundedRectangle(b, 1.5f);
    g.setColour(Colours::white.withAlpha(0.26f));
    g.fillRoundedRectangle(Rectangle<float>(b.getX() + 1.2f, b.getY() + 0.12f, b.getWidth() - 2.4f, 0.3f), 0.15f);
    g.setColour(Colours::black);
    g.fillRect(snapped(opening.expanded(0.25f), sc));
}

void drawLcd(juce::Graphics &g, juce::Rectangle<float> opening, juce::Point<float> textCentre, const juce::String &line1, const juce::String &line2)
{
    using namespace juce;
    const float sc = g.getInternalContext().getPhysicalPixelScaleFactor();
    const auto o = snapped(opening, sc);
    g.setColour(screen);
    g.fillRect(o);
    g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.3f), 0.0f, o.getY(), Colours::transparentBlack, 0.0f, o.getY() + 0.8f, false));
    g.fillRect(o.withHeight(0.8f));
    g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.14f), o.getX(), 0.0f, Colours::transparentBlack, o.getX() + 0.6f, 0.0f, false));
    g.fillRect(o.withWidth(0.6f));

    // 16 x 2 cells of 5 x 8 dots, a dot apart, the lines 1.7 dots apart. From two pixels up the pitch is whole
    // pixels from a whole-pixel origin, so every dot comes out the same; below that it stays true to size.
    const int cell = lcdfont::COLS + 1, dotCols = 16 * cell - 1, dotRows = 2 * lcdfont::ROWS;
    const float nominal = 0.587f * sc, whole = std::floor(nominal), pitchPx = nominal >= 2.0f ? whole : nominal;
    const float pitch = pitchPx / sc, lineGap = std::round(1.7f * pitchPx) / sc;
    const float dotPx = pitchPx - std::round(pitchPx * 0.14f), dot = nominal >= 2.0f ? dotPx / sc : pitch * 0.86f;
    const float width = pitch * (float)dotCols, height = pitch * (float)dotRows + lineGap;
    const auto origin = snapped(Rectangle<float>(width, height).withCentre(textCentre), sc).getTopLeft();
    const String lines[2] = {line1.paddedRight(' ', 16), line2.paddedRight(' ', 16)};
    const uint8_t *glyphs[2][16];
    for (int row = 0; row < 2; row++)
        for (int i = 0; i < 16; i++)
            glyphs[row][i] = lcdfont::glyph((uint32_t)lines[row][i]);
    Path ghost, ink;
    for (int y = 0; y < dotRows; y++) {
        const float rowTop = origin.y + (float)y * pitch + (float)(y / lcdfont::ROWS) * lineGap;
        for (int x = 0; x < dotCols; x++) {
            if (x % cell == lcdfont::COLS)
                continue;
            const uint8_t *glyph = glyphs[y / lcdfont::ROWS][x / cell];
            const bool on = (glyph[y % lcdfont::ROWS] >> (lcdfont::COLS - 1 - x % cell)) & 1;
            (on ? ink : ghost).addRectangle(origin.x + (float)x * pitch, rowTop, dot, dot);
        }
    }
    g.setColour(Colour(0xffa3e2ec));
    g.fillPath(ghost);
    g.setColour(Colour(0xff1f45c8));
    g.fillPath(ink);

    // the glass: a faint reflection from the top left
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.16f), o.getX(), o.getY(), Colours::transparentWhite, o.getX() + o.getWidth() * 0.4f, o.getBottom(), false));
    g.fillRect(o);
}

void drawReadout(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &text)
{
    using namespace juce;
    const auto w = snapped(r, g.getInternalContext().getPhysicalPixelScaleFactor());
    g.setColour(Colour(0xff09090a));
    g.fillRoundedRectangle(w, 0.5f);
    g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.6f), 0.0f, w.getY(), Colours::transparentBlack, 0.0f, w.getY() + 0.6f, false));
    g.fillRoundedRectangle(w, 0.5f);
    g.setGradientFill(ColourGradient(Colours::transparentWhite, 0.0f, w.getCentreY(), Colours::white.withAlpha(0.1f), 0.0f, w.getBottom(), false));
    g.drawRoundedRectangle(w.reduced(0.1f), 0.45f, 0.2f);
    drawText(g, text, {w.getCentreX(), w.getCentreY() + 0.95f}, Face::menu, 1.9f, screen.withAlpha(0.92f), 0, w.getWidth() - 1.6f);
}

void drawKeyboardDeck(juce::Graphics &g, float upperH, float totalH, juce::Rectangle<float> pitchSlot,
                      juce::Rectangle<float> modSlot, juce::Rectangle<float> kbWell)
{
    using namespace juce;
    const float sc = g.getInternalContext().getPhysicalPixelScaleFactor();
    const Rectangle<float> deck(0.0f, upperH, FACE_W, totalH - upperH);
    g.setGradientFill(ColourGradient(Colour(0xff1e1e20), 0.0f, deck.getY(), Colour(0xff141416), 0.0f, deck.getBottom(), false));
    g.fillRect(deck);
    g.setFillType(FillType(get().stipple, AffineTransform::scale(1.0f / sc).translated(-EAR, 0.0f)));
    g.fillRect(deck);

    // Angled Little Phatty panel-to-keybed hinge crease
    g.setColour(Colour(0xff080809));
    g.fillRect(snapped({0.9f, upperH, 429.3f, 1.6f}, sc));
    g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.55f), 0.0f, upperH + 1.6f, Colours::transparentBlack, 0.0f, upperH + 4.4f, false));
    g.fillRect(Rectangle<float>(0.9f, upperH + 1.6f, 429.3f, 2.8f));
    g.setColour(Colours::white.withAlpha(0.09f));
    g.fillRect(snapped({0.9f, upperH + 1.6f, 429.3f, 0.3f}, sc));

    // Continuous side end-plate trim and bottom chassis lip
    g.setColour(Colour(0xff2a2a2c));
    g.fillRect(Rectangle<float>(0.0f, upperH, 0.9f, deck.getHeight()));
    g.fillRect(Rectangle<float>(430.2f, upperH, 1.6f, deck.getHeight()));
    g.setColour(Colour(0xff56565a));
    g.fillRect(Rectangle<float>(0.0f, upperH, 0.3f, deck.getHeight()));
    g.setColour(Colours::black.withAlpha(0.5f));
    g.fillRect(Rectangle<float>(430.2f, upperH, 0.25f, deck.getHeight()));
    g.fillRect(Rectangle<float>(0.9f, totalH - 0.8f, 429.3f, 0.8f));

    // Little Phatty Stage II left-hand controller deck inset
    const auto lhcp = snapped({7.5f, upperH + 4.4f, 84.0f, totalH - upperH - 10.6f}, sc);
    g.setGradientFill(ColourGradient(Colour(0xff18181a), lhcp.getX(), lhcp.getY(), Colour(0xff101012), lhcp.getRight(), lhcp.getBottom(), false));
    g.fillRoundedRectangle(lhcp, 1.6f);
    g.setColour(Colours::white.withAlpha(0.08f));
    g.drawRoundedRectangle(lhcp.reduced(0.15f), 1.5f, 0.3f);
    g.setColour(Colours::black.withAlpha(0.65f));
    g.drawRoundedRectangle(lhcp.expanded(0.15f), 1.7f, 0.35f);

    // Authentic Moog Little Phatty white silkscreened tapered scales beside each wheel slot
    const float pScaleX = pitchSlot.getX() - 3.0f;
    Path pitchScale;
    pitchScale.addTriangle(pScaleX - 0.7f, pitchSlot.getY() + 1.0f, pScaleX + 0.7f, pitchSlot.getY() + 1.0f, pScaleX, pitchSlot.getCentreY() - 2.2f);
    pitchScale.addTriangle(pScaleX - 0.7f, pitchSlot.getBottom() - 1.0f, pScaleX + 0.7f, pitchSlot.getBottom() - 1.0f, pScaleX, pitchSlot.getCentreY() + 2.2f);
    g.setColour(col::print.withAlpha(0.88f));
    g.fillPath(pitchScale);
    g.fillRect(snapped({pScaleX - 1.1f, pitchSlot.getCentreY() - 0.25f, 2.2f, 0.5f}, sc));

    const float mScaleX = modSlot.getRight() + 3.0f;
    Path modScale;
    modScale.startNewSubPath(mScaleX - 0.9f, modSlot.getY() + 1.0f);
    modScale.lineTo(mScaleX + 0.9f, modSlot.getY() + 1.0f);
    modScale.lineTo(mScaleX + 0.18f, modSlot.getBottom() - 1.0f);
    modScale.lineTo(mScaleX - 0.18f, modSlot.getBottom() - 1.0f);
    modScale.closeSubPath();
    g.fillPath(modScale);

    // Crisp Jost labels matching the upper Slim Phatty legends
    const float labelY = pitchSlot.getBottom() + 5.6f;
    drawText(g, "PITCH", {pitchSlot.getCentreX(), labelY}, Face::label, 2.25f, col::ink);
    drawText(g, "MOD", {modSlot.getCentreX(), labelY}, Face::label, 2.25f, col::ink);

    // Recessed keybed surround bezel
    const auto kbFrame = snapped(kbWell.expanded(0.9f), sc);
    g.setColour(Colour(0xff060607));
    g.fillRoundedRectangle(kbFrame, 1.1f);
    g.setColour(Colours::white.withAlpha(0.11f));
    g.fillRect(snapped({kbFrame.getX() + 0.8f, kbFrame.getBottom() - 0.15f, kbFrame.getWidth() - 1.6f, 0.3f}, sc));
}

void drawPhattyWheel(juce::Graphics &g, juce::Rectangle<float> slot, float value, bool isPitch, bool dragging)
{
    using namespace juce;
    const float sc = g.getInternalContext().getPhysicalPixelScaleFactor();
    const auto well = snapped(slot, sc);
    const float v = jlimit(0.0f, 1.0f, value);
    const float glowBoost = dragging ? 1.16f : (isPitch ? 0.94f + 0.22f * std::abs(v - 0.5f) * 2.0f : 0.80f + 0.34f * v);

    // Recessed matte bezel around the wheel opening
    const auto outer = well.expanded(1.0f);
    g.setColour(Colour(0xff09090b));
    g.fillRoundedRectangle(outer, 1.8f);
    g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.8f), outer.getX(), outer.getY(),
                                     Colours::white.withAlpha(0.14f), outer.getRight(), outer.getBottom(), false));
    g.drawRoundedRectangle(outer.reduced(0.15f), 1.65f, 0.35f);

    // Deep dark wheel slot cavity
    g.setColour(Colour(0xff050506));
    g.fillRoundedRectangle(well, 1.3f);

    // Iconic Moog Little Phatty Stage II warm amber-orange internal LED backlighting glowing along both sides
    const float crestY = well.getBottom() - well.getHeight() * (0.18f + 0.64f * v);
    {
        Graphics::ScopedSaveState ss(g);
        Path clip;
        clip.addRoundedRectangle(well.reduced(0.25f), 1.1f);
        g.reduceClipRegion(clip);

        const Colour amberHot(0xffffcf78), amberMid(0xffff7818), amberDeep(0xff8c2004);
        ColourGradient sideGlow(amberHot.withAlpha(jmin(1.0f, 0.88f * glowBoost)), well.getCentreX(), crestY,
                                amberDeep.withAlpha(0.18f), well.getCentreX(), well.getY(), false);
        sideGlow.addColour(0.38, amberMid.withAlpha(jmin(1.0f, 0.72f * glowBoost)));
        g.setGradientFill(sideGlow);
        g.fillRect(well.reduced(0.35f, 0.6f));

        ColourGradient bottomGlow(amberHot.withAlpha(jmin(1.0f, 0.88f * glowBoost)), well.getCentreX(), crestY,
                                  amberDeep.withAlpha(0.16f), well.getCentreX(), well.getBottom(), false);
        bottomGlow.addColour(0.42, amberMid.withAlpha(jmin(1.0f, 0.68f * glowBoost)));
        g.setGradientFill(bottomGlow);
        g.fillRect(well.reduced(0.35f, 0.6f));

        // Molded matte charcoal rubberized Moog wheel drum with glowing translucent amber side piping
        const auto drum = well.reduced(1.55f, 1.0f);
        ColourGradient drumVert(Colour(0xff141417), drum.getX(), drum.getY(), Colour(0xff101012), drum.getX(), drum.getBottom(), false);
        drumVert.addColour(0.24, Colour(0xff34353a));
        drumVert.addColour(0.48, Colour(0xff4a4b52));
        drumVert.addColour(0.74, Colour(0xff27282c));
        g.setGradientFill(drumVert);
        g.fillRoundedRectangle(drum, 1.0f);

        // Subtle horizontal specular contour across drum width + warm amber edge bounce from translucent flanks
        ColourGradient drumEdge(amberHot.withAlpha(0.78f), drum.getX(), drum.getCentreY(),
                                amberHot.withAlpha(0.86f), drum.getRight(), drum.getCentreY(), false);
        drumEdge.addColour(0.14, Colours::transparentBlack);
        drumEdge.addColour(0.86, Colours::transparentBlack);
        g.setGradientFill(drumEdge);
        g.fillRoundedRectangle(drum, 1.0f);

        // Fine cylindrical perspective ribs rotating with wheel angle
        const float travelAngle = (v - 0.5f) * 1.15f;
        for (int i = -10; i <= 10; i++) {
            const float a = (float)i * 0.135f - travelAngle;
            if (std::abs(a) > 1.38f)
                continue;
            const float ry = drum.getCentreY() + std::sin(a) * drum.getHeight() * 0.47f;
            const float cosA = std::cos(a);
            g.setColour(Colours::black.withAlpha(0.24f * cosA));
            g.fillRect(drum.getX() + 0.9f, ry, drum.getWidth() - 1.8f, 0.28f);
            g.setColour(Colours::white.withAlpha(0.06f * cosA));
            g.fillRect(drum.getX() + 0.9f, ry + 0.28f, drum.getWidth() - 1.8f, 0.22f);
        }

        // Concave Moog finger scoop & bright illuminated center marker
        const auto scoop = Rectangle<float>(drum.getWidth() - 1.0f, 4.8f).withCentre({drum.getCentreX(), crestY});
        ColourGradient scoopGrad(Colour(0xff0b0b0d), scoop.getX(), scoop.getY(),
                                 Colour(0xff52535b), scoop.getX(), scoop.getBottom(), false);
        scoopGrad.addColour(0.45, Colour(0xff18181c));
        g.setGradientFill(scoopGrad);
        g.fillRoundedRectangle(scoop, 1.1f);
        g.setColour(amberHot.withAlpha(dragging ? 0.95f : 0.72f));
        g.fillRect(scoop.getX() + 0.8f, crestY - 0.35f, scoop.getWidth() - 1.6f, 0.7f);
        g.setColour(Colours::black.withAlpha(0.55f));
        g.drawRoundedRectangle(scoop, 1.1f, 0.25f);

        // Soft top/bottom slot shadow falloff for cylindrical depth
        g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.76f), 0.0f, well.getY(), Colours::transparentBlack, 0.0f, well.getY() + 7.5f, false));
        g.fillRect(well.withHeight(7.5f));
        g.setGradientFill(ColourGradient(Colours::transparentBlack, 0.0f, well.getBottom() - 7.5f, Colours::black.withAlpha(0.82f), 0.0f, well.getBottom(), false));
        g.fillRect(well.withTop(well.getBottom() - 7.5f));
    }

    // Subtle glowing amber spill cast just onto the slot's inner lips
    g.setColour(Colour(0xffff8a28).withAlpha(0.24f * glowBoost));
    g.drawRoundedRectangle(well.reduced(0.15f), 1.25f, 0.35f);
}
} // namespace spui
