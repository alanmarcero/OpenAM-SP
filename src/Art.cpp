/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (KONSEQUENT 73) */
#include "Art.h"
#include <cmath>
#include <map>
#include <vector>
#include <thread>

using juce::Colour;
using juce::Image;

namespace {
constexpr float PI = 3.14159265f;
constexpr float LIGHT = -2.36f;          /* the light's direction (radians, 0 = up, clockwise): the top left */

struct Rng {
    juce::uint32 s;
    explicit Rng(juce::uint32 seed) : s(seed | 1u) {}
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(s >> 8) / 16777216.0f; }   /* 0..1 */
    float bi() { return next() * 2.0f - 1.0f; }
};

inline juce::uint8 clamp8(float v) { return (juce::uint8)juce::jlimit(0, 255, (int)std::lround(v)); }

/* a brushed metal field: v(x, y) = base + streaks along the brushing + grain; dir 0 horizontal, 1 vertical */
void brushed(Image &img, std::function<float(float, float)> base, float streak, float grain, int dir, juce::uint32 seed)
{
    const int w = img.getWidth(), h = img.getHeight();
    Image::BitmapData bd(img, Image::BitmapData::writeOnly);
    Rng rng(seed);
    const int lines = dir == 0 ? h : w, len = dir == 0 ? w : h;
    std::vector<float> n((size_t)len + 64), sm((size_t)len);
    for (int L = 0; L < lines; L++) {
        float row = rng.bi() * 0.8f;
        for (auto &v : n) v = rng.bi();
        float acc = 0; const int box = 48;        /* (long streaks: the noise blurred along the brushing) */
        for (int i = 0; i < box; i++) acc += n[(size_t)i];
        for (int i = 0; i < len; i++) { sm[(size_t)i] = acc / (float)box; acc += n[(size_t)(i + box)] - n[(size_t)i]; }
        for (int i = 0; i < len; i++) {
            int x = dir == 0 ? i : L, y = dir == 0 ? L : i;
            float v = base((float)x / (float)w, (float)y / (float)h) + row * streak + sm[(size_t)i] * streak * 3.0f + rng.bi() * grain;
            bd.setPixelColour(x, y, Colour(clamp8(v), clamp8(v + 0.6f), clamp8(v + 1.6f)));
        }
    }
}
} // namespace

namespace ks_art {

/* a field's smooth value noise: a lattice of random heights, eased between (for the paint's wrinkle) */
static void valueNoise(std::vector<float> &out, int W, int H, float cell, juce::uint32 seed)
{
    const int gw = (int)((float)W / cell) + 3, gh = (int)((float)H / cell) + 3;
    std::vector<float> lat((size_t)(gw * gh));
    Rng r(seed);
    for (auto &v : lat) v = r.bi();
    out.assign((size_t)(W * H), 0.0f);
    for (int y = 0; y < H; y++) {
        float fy = (float)y / cell; int iy = (int)fy; float ty = fy - (float)iy; ty = ty * ty * (3 - 2 * ty);
        for (int x = 0; x < W; x++) {
            float fx = (float)x / cell; int ix = (int)fx; float tx = fx - (float)ix; tx = tx * tx * (3 - 2 * tx);
            float a = lat[(size_t)(iy * gw + ix)], b = lat[(size_t)(iy * gw + ix + 1)];
            float c = lat[(size_t)((iy + 1) * gw + ix)], d = lat[(size_t)((iy + 1) * gw + ix + 1)];
            out[(size_t)(y * W + x)] = (a + (b - a) * tx) * (1 - ty) + (c + (d - c) * tx) * ty;
        }
    }
}

/* the face: graphite anodised aluminium, finely brushed side to side; the lamp at the top left a soft pool and, as
 * brushed metal does, a long vertical streak of its reflection across the grain - seen only where the lamp catches it */
Image panel(int w, int h)
{
    Image img(Image::RGB, (int)(w * SCALE), (int)(h * SCALE), false);
    std::vector<float> tone;
    const int W = img.getWidth(), H = img.getHeight();
    valueNoise(tone, W / 8 + 2, H / 8 + 2, 22.0f, 0x0D44u);
    brushed(img, [&](float x, float y) {
        float v = 50.0f - 12.0f * y;
        float dx = (x - 0.30f) / 0.55f, dy = (y + 0.05f) / 0.5f;
        v += 10.0f * std::exp(-(dx * dx + dy * dy));                       /* the lamp's pool */
        float sx = (x - 0.27f) / 0.035f;
        float patchy = juce::jlimit(0.0f, 1.0f, 0.45f + 1.4f * tone[(size_t)((int)(y * (float)(H / 8)) * (W / 8 + 2) + (int)(x * (float)(W / 8)))]);
        v += 16.0f * std::exp(-sx * sx) * std::exp(-y * 1.6f) * patchy;    /* the streak across the grain */
        float ex = std::min(x, 1.0f - x) * 14.0f, ey = std::min(y, 1.0f - y) * 9.0f;
        v *= 0.84f + 0.16f * std::min(1.0f, std::min(ex, ey));
        return v;
    }, 0.6f, 0.9f, 0, 0xA51Au);
    juce::Graphics g(img);
    g.addTransform(juce::AffineTransform::scale(SCALE));
    g.setColour(Colour(0x40ffffff)); g.drawHorizontalLine(0, 0, (float)w);
    g.setColour(Colour(0x18ffffff)); g.drawHorizontalLine(1, 0, (float)w);
    g.setColour(Colour(0x80000000)); g.drawHorizontalLine(h - 1, 0, (float)w);
    return img;
}

/* the side: oiled teak, lighter than walnut, its grain running down, its edge rounded */
Image woodCheek(int w, int h, bool right)
{
    Image img(Image::RGB, (int)(w * SCALE), (int)(h * SCALE), false);
    const int W = img.getWidth(), H = img.getHeight();
    Image::BitmapData bd(img, Image::BitmapData::writeOnly);
    Rng rng(right ? 0x5EEDu : 0xC0DEu);
    /* the grain: lines running down, each wandering a little, wider and narrower bands of early and late wood */
    std::vector<float> phase((size_t)W), freq((size_t)W);
    for (int x = 0; x < W; x++) { phase[(size_t)x] = rng.next() * 6.28f; freq[(size_t)x] = 0.002f + rng.next() * 0.004f; }
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            float fx = (float)x / (float)W;
            float wander = 9.0f * std::sin((float)y * 0.0035f + fx * 3.0f) + 4.0f * std::sin((float)y * 0.011f + 1.7f);
            float u = ((float)x + wander) * 0.55f;
            float ring = 0.5f + 0.5f * std::sin(u + 2.3f * std::sin(u * 0.21f));
            ring = std::pow(ring, 3.0f);
            float fine = rng.bi() * 0.06f + 0.05f * std::sin((float)y * freq[(size_t)x] * 40.0f + phase[(size_t)x]);
            /* the round edge: lit on the outside face, darker into the inner edge */
            float t = right ? 1.0f - fx : fx;                       /* 0 at the outside */
            float shade = 0.62f + 0.38f * std::sin(std::min(1.0f, t * 1.1f) * PI * 0.9f);
            if (t > 0.9f) shade *= 0.55f;                             /* (the edge against the panel, in shadow) */
            float ly = 1.0f - 0.25f * (float)y / (float)H;            /* (lit from above) */
            float r = (150.0f - 52.0f * ring + 34.0f * fine) * shade * ly;
            float g = (98.0f - 36.0f * ring + 22.0f * fine) * shade * ly;
            float b = (58.0f - 22.0f * ring + 12.0f * fine) * shade * ly;
            bd.setPixelColour(x, y, Colour(clamp8(r), clamp8(g), clamp8(b)));
        }
    }
    return img;
}

/* the drawn images kept: plain pointers, freed by releaseCaches when the last editor closes (never function statics,
 * which would be freed while the host unloads the DLL; see ks_ui::UiResources) */
static std::map<long, Image> *knobCache = nullptr;
static Image *faderImg = nullptr;
static std::map<long, Image> *knobBase = nullptr;
void releaseCaches()
{
    delete knobCache; knobCache = nullptr;
    delete knobBase; knobBase = nullptr;
    delete faderImg; faderImg = nullptr;
}

/* ------------------------------------------------------------------------------------ the knob ---
 * Rendered, not drawn: the knob is a solid (a flat skirt with a rounded rim, a fluted grip, a shallow dome with a
 * chamfer) seen from a little in front of the panel, so its front wall shows; a ray per sub-pixel finds its surface,
 * and the surface is lit like phenolic resin under a clear gloss - the lamp at the top left (its diffuse light, its
 * sharp reflection, a soft sheen), the dim room reflected at grazing angles, the grip's own shadow on the skirt and
 * the darkness down in the flutes. Four base knobs per size (newer, older, glossier, duller), each knob then its own
 * dust and smudges. */
namespace {
constexpr float KS_ = KNOB_SIN, KC_ = KNOB_COS;          /* the view: 26 degrees from straight on */
constexpr float SK_R = 1.0f, SK_H = 0.10f, GR_R = KNOB_GRIP, GR_H = KNOB_TOP;
struct V3 { float x, y, z; };
inline V3 v3n(V3 a) { float l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); return { a.x / l, a.y / l, a.z / l }; }
inline float dot3(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

struct KnobShape {
    int flutes;
    bool dish;
    float rid(float th) const { return std::pow(std::abs(std::sin(th * (float)flutes * 0.5f)), 1.2f); }   /* 1 on a ridge, 0 down a flute */
    float edge(float th) const { return GR_R * (1.0f - 0.06f * (1.0f - rid(th))); }
    float h(float x, float y) const {
        float r = std::sqrt(x * x + y * y);
        if (r > SK_R) return -1.0f;
        float e = juce::jlimit(0.0f, 1.0f, (SK_R - r) / 0.06f);
        float hs = SK_H * std::sqrt(1.0f - (1.0f - e) * (1.0f - e));            /* the skirt's rounded rim */
        if (r > GR_R + 0.03f) return hs;
        float th = std::atan2(y, x), re = edge(th);
        float w = juce::jlimit(0.0f, 1.0f, (re + 0.025f - r) / 0.05f);
        w = w * w * (3.0f - 2.0f * w);
        float ch = juce::jlimit(0.0f, 1.0f, (r - (re - 0.10f)) / 0.10f);       /* the top's chamfer */
        float top = GR_H + 0.05f * (1.0f - (r / GR_R) * (r / GR_R)) - 0.07f * std::pow(ch, 1.6f);
        const float rc = GR_R * 0.94f - 0.12f;
        if (dish && r < rc) top -= 0.012f * (1.0f - (r / rc) * (r / rc));      /* (a coloured cap's shallow dish) */
        return hs + (top - hs) * w;
    }
};

/* one knob rendered: its rows shared out over the cores */
Image renderKnob(float d, int base, int cap)
{
    const float size = d + 26.0f, R = d * 0.5f;
    const int N = (int)(size * SCALE);
    Image img(Image::ARGB, N, N, true);
    const float cx = size * 0.5f * SCALE, cy = (size * 0.5f - 2.0f) * SCALE, Rp = R * SCALE;
    static const float AGE[4] = { 0.05f, 0.55f, 0.25f, 0.9f }, GLOSS[4] = { 1.0f, 0.85f, 1.15f, 0.62f };
    const float age = AGE[base & 3], gloss = GLOSS[base & 3];
    const KnobShape K{ juce::jmax(22, (int)(d * 0.5f)), cap > 0 };
    const V3 L = v3n({ -0.55f, -0.66f, 0.72f }), V = { 0.0f, KS_, KC_ };
    const V3 Hh = v3n({ L.x + V.x, L.y + V.y, L.z + V.z }), SB = v3n({ -0.2f, -0.8f, 0.55f });
    const float lt = std::atan2(L.y, L.x);
    const V3 alb = { 0.016f + 0.026f * age, 0.015f + 0.015f * age, 0.014f + 0.005f * age };
    static const V3 CAP[5] = { { 0, 0, 0 }, { 0.50f, 0.45f, 0.33f }, { 0.30f, 0.022f, 0.016f }, { 0.024f, 0.07f, 0.25f }, { 0.15f, 0.16f, 0.175f } };
    const float rcap = GR_R * 0.94f - 0.12f;
    Image::BitmapData bd(img, Image::BitmapData::writeOnly);
    auto rows = [&](int y0, int y1) {
        for (int py = y0; py < y1; py++)
            for (int px = 0; px < N; px++) {
                float ar = 0, ag = 0, ab = 0; int hits = 0;
                for (int sy = 0; sy < 3; sy++)
                    for (int sx = 0; sx < 3; sx++) {
                        float u = ((float)px + (0.5f + (float)sx) / 3.0f - cx) / Rp, v = ((float)py + (0.5f + (float)sy) / 3.0f - cy) / Rp;
                        if (std::abs(u) > 1.02f) continue;
                        auto P = [&](float t) { return V3{ u, v * KC_ - t * KS_, -v * KS_ - t * KC_ }; };
                        float t0 = (-v * KS_ - (GR_H + 0.08f)) / KC_, t1 = (-v * KS_) / KC_;
                        float tp = t0, tHit = 0.0f; bool found = false;
                        for (float t = t0; t <= t1; t += 0.01f) {
                            V3 q = P(t);
                            if (q.z <= K.h(q.x, q.y)) { tHit = t; found = true; break; }
                            tp = t;
                        }
                        if (!found) continue;
                        for (int b = 0; b < 8; b++) {
                            float tm = 0.5f * (tp + tHit); V3 q = P(tm);
                            if (q.z <= K.h(q.x, q.y)) tHit = tm; else tp = tm;
                        }
                        V3 q = P(tHit);
                        const float e = 0.003f;
                        float dx = (K.h(q.x + e, q.y) - K.h(q.x - e, q.y)) / (2 * e), dy = (K.h(q.x, q.y + e) - K.h(q.x, q.y - e)) / (2 * e);
                        juce::uint32 hsh = (juce::uint32)(px * 73856093 + sx * 31) ^ (juce::uint32)(py * 19349663 + sy * 17) ^ (juce::uint32)(base * 83492791);
                        hsh ^= hsh >> 13; hsh *= 0x5bd1e995; hsh ^= hsh >> 15;
                        float jx = ((float)(hsh & 1023) / 1023.0f - 0.5f) * 0.012f, jy = ((float)((hsh >> 10) & 1023) / 1023.0f - 0.5f) * 0.012f;
                        V3 n = v3n({ -dx + jx, -dy + jy, 1.0f });
                        float r = std::sqrt(q.x * q.x + q.y * q.y), th = std::atan2(q.y, q.x), re = K.edge(th);
                        float ao = 1.0f;                             /* down in the flutes; the skirt close round the grip */
                        if (r > re) ao *= 1.0f - 0.55f * std::exp(-(r - re) / 0.05f);
                        else if (q.z < GR_H - 0.08f) { float f = 1.0f - K.rid(th); ao *= 1.0f - 0.5f * f * f; }
                        float sh = 1.0f;                             /* the grip's shadow on the skirt */
                        if (q.z < SK_H + 0.03f)
                            for (float k = 0.02f; k < 1.2f; k += 0.025f) {
                                V3 s2 = { q.x + L.x * k, q.y + L.y * k, q.z + L.z * k };
                                if (s2.z > GR_H + 0.08f) break;
                                if (s2.z < K.h(s2.x, s2.y)) { sh = 0.3f; break; }
                            }
                        bool isCap = cap > 0 && r < rcap && q.z > GR_H - 0.03f;
                        V3 a = alb;
                        float g = gloss, fresK = 1.0f, aniso = 0.0f;
                        if (isCap) {                                 /* the coloured cap: satin, spun in rings */
                            a = CAP[cap]; g = 0.45f; fresK = 0.6f;
                            if (r > rcap - 0.03f) a = { a.x * 0.4f, a.y * 0.4f, a.z * 0.4f };   /* (its seam) */
                            float da = std::remainder(th - lt, 2.0f * PI), db = std::remainder(th - lt - PI, 2.0f * PI);
                            float rr = juce::jlimit(0.0f, 1.0f, r / rcap);
                            aniso = (std::exp(-da * da / 0.05f) * 0.10f + std::exp(-db * db / 0.05f) * 0.05f) * rr;
                        }
                        float ndl = juce::jmax(0.0f, dot3(n, L)), ndv = juce::jmax(0.0f, dot3(n, V)), ndh = juce::jmax(0.0f, dot3(n, Hh));
                        V3 Rv = { 2 * ndv * n.x - V.x, 2 * ndv * n.y - V.y, 2 * ndv * n.z - V.z };
                        float fres = 0.04f + 0.96f * std::pow(1.0f - ndv, 5.0f);
                        float rz = juce::jmax(0.0f, Rv.z);
                        float env = 0.015f + 0.10f * rz * rz + 3.0f * std::pow(juce::jmax(0.0f, dot3(Rv, L)), 80.0f)
                                    + 0.35f * std::pow(juce::jmax(0.0f, dot3(Rv, SB)), 12.0f);     /* the lamp, a softbox, the room */
                        float sharp = (std::pow(ndh, 160.0f) * 3.0f + std::pow(ndh, 700.0f) * 6.0f) * sh;
                        float soft = std::pow(ndh, 14.0f) * 0.06f * sh;
                        float light = 2.0f * ndl * sh * ao + 0.25f * (0.55f + 0.45f * n.z) * ao;
                        float spec = (sharp * g + soft) * ao + fres * env * ao * fresK * (isCap ? 1.0f : gloss) + aniso;
                        ar += a.x * light + spec; ag += a.y * light + spec * 0.99f; ab += a.z * light + spec * 0.97f; hits++;
                    }
                if (hits == 0) continue;
                auto toS = [](float c) { c = c / (1.0f + c * 0.5f); return clamp8(255.0f * std::pow(juce::jmax(0.0f, c), 1.0f / 2.2f)); };
                float al = (float)hits / 9.0f;
                juce::PixelARGB pix(clamp8(255.0f * al), toS(ar / (float)hits), toS(ag / (float)hits), toS(ab / (float)hits));
                pix.premultiply();
                *(juce::PixelARGB *)bd.getPixelPointer(px, py) = pix;
            }
    };
    const int nt = juce::jlimit(1, 16, (int)std::thread::hardware_concurrency());
    std::vector<std::thread> pool;
    for (int t = 0; t < nt; t++) pool.emplace_back(rows, N * t / nt, N * (t + 1) / nt);
    for (auto &t : pool) t.join();
    return img;
}
} // namespace

Image knob(float d, juce::uint32 variant, int cap)
{
    if (knobCache == nullptr) knobCache = new std::map<long, Image>();
    if (knobBase == nullptr) knobBase = new std::map<long, Image>();
    auto &cache = *knobCache;
    int key = (int)std::lround(d * 10.0f);
    long ck = ((long)key * 100000L + (long)(variant % 99991u)) * 8L + cap;
    if (auto it = cache.find(ck); it != cache.end()) return it->second;
    Rng rv(variant * 2654435761u + 0x51EDu);
    int base = (int)(rv.next() * 4.0f) & 3;
    long bk = ((long)key * 8L + base) * 8L + cap;
    if (knobBase->find(bk) == knobBase->end()) (*knobBase)[bk] = renderKnob(d, base, cap);
    const float size = d + 26.0f, R = d * 0.5f, cx = size * 0.5f, cy = size * 0.5f - 2.0f;
    Image img(Image::ARGB, (int)(size * SCALE), (int)(size * SCALE), true);
    juce::Graphics g(img);
    g.addTransform(juce::AffineTransform::scale(SCALE));
    /* its shadows on the panel: tight where it stands, and long and soft away from the lamp */
    {
        juce::Path foot; foot.addEllipse(cx - R, cy - R * KC_, 2 * R, 2 * R * KC_);
        juce::DropShadow(Colour(0x70000000), (int)(R * 0.7f), { (int)(R * 0.28f), (int)(R * 0.36f) }).drawForPath(g, foot);
        juce::DropShadow(Colour(0xb0000000), 3, { 1, 2 }).drawForPath(g, foot);
    }
    g.drawImage((*knobBase)[bk], juce::Rectangle<float>(0, 0, size, size));
    /* this knob's own life: dust on the skirt and in the flutes, now and then a print on the top */
    const float tx = cx, ty = cy - GR_H * R * KS_, rt = GR_R * R * 0.86f;
    for (int i = 0, n = 2 + (int)(rv.next() * 5.0f); i < n; i++) {
        float a = rv.next() * 2.0f * PI, rr = R * (GR_R + 0.04f + (0.95f - GR_R) * rv.next()), sz = 0.18f + rv.next() * 0.22f;
        g.setColour(Colour(0xffd8d4c6).withAlpha(0.20f + 0.35f * rv.next()));
        g.fillEllipse(cx + std::cos(a) * rr - sz, cy + std::sin(a) * rr * KC_ - SK_H * R * KS_ - sz, 2 * sz, 2 * sz);
    }
    if (rv.next() < 0.45f) {
        float fx = tx + rv.bi() * rt * 0.3f, fy = ty + rv.bi() * rt * 0.25f, fw = rt * (0.55f + 0.3f * rv.next());
        juce::ColourGradient fp(Colour(0x14ffffff), fx, fy, Colour(0x00ffffff), fx + fw, fy, true);
        g.setGradientFill(fp); g.fillEllipse(fx - fw, fy - fw * KC_ * 0.8f, 2 * fw, 1.6f * fw * KC_);
        g.setColour(Colour(0x0affffff));
        for (float r = 1.0f; r < fw; r += 0.75f) g.drawEllipse(fx - r, fy - r * 0.78f * KC_, 2 * r, 1.56f * r * KC_, 0.22f);
    }
    cache[ck] = img;
    return img;
}

/* -------------------------------------------------------------------- toggles, lamps, push buttons --- */
static const juce::Point<float> LV{ -0.62f, -0.78f };    /* the light as a direction */

static Colour chromeAt(juce::Point<float> n, float t, float spec = 1.0f)
{
    float facing = juce::jlimit(-1.0f, 1.0f, n.x * LV.x + n.y * LV.y);
    float base = 0.22f + 0.30f * (1.0f - t) + 0.35f * juce::jmax(0.0f, facing) * t;
    float hot = std::pow(juce::jmax(0.0f, facing), 18.0f) * spec * t;
    float v = juce::jlimit(0.0f, 1.0f, base + hot * 0.9f - juce::jmax(0.0f, -facing) * 0.16f * t);
    return Colour::fromFloatRGBA(v * 0.97f, v * 0.98f, v, 1.0f);
}

void toggleMount(juce::Graphics &g, juce::Point<float> c, float nut, juce::uint32 variant)
{
    Rng rv(variant * 2654435761u + 7u);
    const float washer = nut * 1.32f;
    for (int i = 6; i >= 1; i--) {
        g.setColour(Colour(0xff000000).withAlpha(0.07f));
        float e = (float)i * 0.9f;
        g.fillEllipse(c.x - washer - e + 0.8f, c.y - washer - e + 1.6f, 2 * (washer + e), 2 * (washer + e));
    }
    {
        juce::ColourGradient wg(Colour(0xffb9bcc0), c.x + LV.x * washer, c.y + LV.y * washer, Colour(0xff2c2e31),
                                c.x - LV.x * washer, c.y - LV.y * washer, false);
        wg.addColour(0.45, Colour(0xff6c6f73));
        g.setGradientFill(wg);
        g.fillEllipse(c.x - washer, c.y - washer, 2 * washer, 2 * washer);
        Rng br(variant + 11u);
        for (int i = 0; i < 9; i++) {
            float rr = nut * 0.98f + (washer - nut) * br.next();
            g.setColour(Colour(br.next() < 0.5f ? 0x14ffffff : 0x18000000));
            g.drawEllipse(c.x - rr, c.y - rr, 2 * rr, 2 * rr, 0.35f);
        }
        g.setColour(Colour(0x70ffffff));
        juce::Path rim; rim.addCentredArc(c.x, c.y, washer - 0.4f, washer - 0.4f, 0.0f, -2.3f, -0.6f, true);
        g.strokePath(rim, juce::PathStrokeType(0.8f));
        g.setColour(Colour(0xc0000000)); g.drawEllipse(c.x - washer, c.y - washer, 2 * washer, 2 * washer, 0.6f);
    }
    {
        float rot = rv.next() * PI / 3.0f;
        juce::Point<float> v[6], in[6];
        const float top = nut * 0.74f;
        for (int i = 0; i < 6; i++) {
            float a = rot + (float)i * PI / 3.0f;
            v[i] = c + juce::Point<float>(std::cos(a), std::sin(a)) * nut;
            in[i] = c + juce::Point<float>(std::cos(a), std::sin(a)) * top;
        }
        juce::Path outline;
        outline.startNewSubPath(v[0]);
        for (int i = 1; i < 6; i++) outline.lineTo(v[i]);
        outline.closeSubPath();
        juce::DropShadow(Colour(0xa0000000), 3, { 1, 2 }).drawForPath(g, outline);
        for (int i = 0; i < 6; i++) {
            int j = (i + 1) % 6;
            juce::Path f;
            f.startNewSubPath(v[i]); f.lineTo(v[j]); f.lineTo(in[j]); f.lineTo(in[i]); f.closeSubPath();
            auto mid = (v[i] + v[j]) * 0.5f - c;
            float len = std::sqrt(mid.x * mid.x + mid.y * mid.y);
            juce::Point<float> n(mid.x / len, mid.y / len);
            auto col = chromeAt(n, 0.85f, 0.9f + 0.2f * rv.next());
            juce::ColourGradient fg(col.brighter(0.08f), in[i].x, in[i].y, col.darker(0.25f), v[j].x, v[j].y, false);
            g.setGradientFill(fg); g.fillPath(f);
            g.setColour(Colour(0x60000000)); g.strokePath(f, juce::PathStrokeType(0.35f));
        }
        juce::Path topFace;
        topFace.startNewSubPath(in[0]);
        for (int i = 1; i < 6; i++) topFace.lineTo(in[i]);
        topFace.closeSubPath();
        juce::ColourGradient tg(Colour(0xff9da0a5), c.x + LV.x * top, c.y + LV.y * top, Colour(0xff45474b),
                                c.x - LV.x * top, c.y - LV.y * top, false);
        g.setGradientFill(tg); g.fillPath(topFace);
        g.setColour(Colour(0x90000000)); g.strokePath(outline, juce::PathStrokeType(0.5f));
    }
    {
        const float bu = nut * 0.5f;
        juce::ColourGradient bg(Colour(0xffd9dce0), c.x + LV.x * bu, c.y + LV.y * bu, Colour(0xff1d1e20), c.x - LV.x * bu,
                                c.y - LV.y * bu, false);
        bg.addColour(0.35, Colour(0xff8a8d92));
        g.setGradientFill(bg); g.fillEllipse(c.x - bu, c.y - bu, 2 * bu, 2 * bu);
        const float hole = bu * 0.52f;
        juce::ColourGradient hg(Colour(0xff000000), c.x - hole * 0.3f, c.y - hole * 0.3f, Colour(0xff26272a), c.x + hole, c.y + hole, true);
        g.setGradientFill(hg); g.fillEllipse(c.x - hole, c.y - hole, 2 * hole, 2 * hole);
    }
}

void toggleBat(juce::Graphics &g, juce::Point<float> c, juce::Point<float> tilt, float length, juce::uint32 variant)
{
    Rng rv(variant * 40503u + 3u);
    auto tip = c + tilt * length;
    auto d = tip - c;
    float L = std::sqrt(d.x * d.x + d.y * d.y);
    const float w0 = length * 0.17f, w1 = length * 0.11f, ball = length * 0.2f;
    juce::Point<float> ax = L > 0.5f ? juce::Point<float>(d.x / L, d.y / L) : juce::Point<float>(0.0f, -1.0f);
    juce::Point<float> nx(-ax.y, ax.x);
    {
        juce::Point<float> sh(-LV.x * length * 0.55f, -LV.y * length * 0.55f);
        for (int i = 0; i < 5; i++) {
            float k = (float)i;
            g.setColour(Colour(0xff000000).withAlpha(0.13f - 0.02f * k));
            juce::Path s;
            s.startNewSubPath(c);
            s.lineTo(tip + sh * (0.6f + 0.1f * k));
            g.strokePath(s, juce::PathStrokeType(w0 * (1.4f + 0.45f * k), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        auto bs = tip + sh * 0.75f;
        g.setColour(Colour(0x50000000)); g.fillEllipse(bs.x - ball * 1.3f, bs.y - ball * 1.1f, ball * 2.6f, ball * 2.2f);
    }
    if (L > 0.5f) {
        juce::Path rod;
        rod.startNewSubPath(c + nx * w0); rod.lineTo(tip + nx * w1); rod.lineTo(tip - nx * w1); rod.lineTo(c - nx * w0); rod.closeSubPath();
        float side = nx.x * LV.x + nx.y * LV.y;
        auto lit = side > 0 ? 1.0f : -1.0f;
        auto mid = (c + tip) * 0.5f;
        juce::ColourGradient cg(Colour(0xff1b1c1e), mid.x + nx.x * w0 * lit, mid.y + nx.y * w0 * lit, Colour(0xff1b1c1e),
                                mid.x - nx.x * w0 * lit, mid.y - nx.y * w0 * lit, false);
        cg.addColour(0.12, Colour(0xff8c9096));
        cg.addColour(0.26, Colour(0xfff6f8fa));
        cg.addColour(0.38, Colour(0xffa5a9ae));
        cg.addColour(0.62, Colour(0xff3b3d40));
        cg.addColour(0.84, Colour(0xff6f7277));
        g.setGradientFill(cg); g.fillPath(rod);
        juce::ColourGradient lg(Colour(0x40000000), c.x, c.y, Colour(0x00000000), tip.x, tip.y, false);
        g.setGradientFill(lg); g.fillPath(rod);
        g.setColour(Colour(0x70000000)); g.strokePath(rod, juce::PathStrokeType(0.4f));
        for (int i = 0; i < 2; i++) {
            float t0 = 0.2f + 0.6f * rv.next(), off = rv.bi() * w1 * 0.6f;
            auto p0 = c + d * t0 + nx * off;
            g.setColour(Colour(0x30ffffff)); g.drawLine(p0.x, p0.y, p0.x + ax.x * 2.5f, p0.y + ax.y * 2.5f, 0.25f);
        }
    }
    {
        juce::ColourGradient sg(Colour(0xffe9ecef), tip.x + LV.x * ball * 0.45f, tip.y + LV.y * ball * 0.45f, Colour(0xff16171a),
                                tip.x - LV.x * ball * 1.1f, tip.y - LV.y * ball * 1.1f, true);
        sg.addColour(0.35, Colour(0xff8e9298));
        sg.addColour(0.7, Colour(0xff35373b));
        g.setGradientFill(sg); g.fillEllipse(tip.x - ball, tip.y - ball, 2 * ball, 2 * ball);
        juce::Path rim; rim.addCentredArc(tip.x, tip.y, ball - 0.35f, ball - 0.35f, 0.0f, 1.9f, 3.6f, true);
        g.setColour(Colour(0x55c8ccd2)); g.strokePath(rim, juce::PathStrokeType(0.6f));
        auto hs = tip + LV * (ball * 0.42f);
        juce::ColourGradient hg(Colour(0xf0ffffff), hs.x, hs.y, Colour(0x00ffffff), hs.x + ball * 0.5f, hs.y, true);
        g.setGradientFill(hg); g.fillEllipse(hs.x - ball * 0.5f, hs.y - ball * 0.5f, ball, ball);
        g.setColour(Colour(0xffffffff)); g.fillEllipse(hs.x - ball * 0.13f, hs.y - ball * 0.1f, ball * 0.26f, ball * 0.2f);
        g.setColour(Colour(0x90000000)); g.drawEllipse(tip.x - ball, tip.y - ball, 2 * ball, 2 * ball, 0.4f);
        if (rv.next() < 0.4f) {
            g.setColour(Colour(0x14ffffff));
            g.fillEllipse(tip.x - ball * 0.6f + rv.bi() * ball * 0.2f, tip.y - ball * 0.2f, ball * 1.0f, ball * 0.8f);
        }
    }
}

/* a pilot lamp: a faceted glass jewel in a knurled chrome bezel; lit, it glows and throws a little light round it */
void jewelLamp(juce::Graphics &g, juce::Point<float> c, float r, Colour col, float on, juce::uint32 variant)
{
    Rng rv(variant * 2246822519u + 5u);
    const float rb = r * 1.45f;
    g.setColour(Colour(0x80000000)); g.fillEllipse(c.x - rb + 0.8f, c.y - rb + 1.6f, 2 * rb, 2 * rb);
    juce::ColourGradient bz(Colour(0xffc9ccd0), c.x + LV.x * rb, c.y + LV.y * rb, Colour(0xff2a2c2f), c.x - LV.x * rb, c.y - LV.y * rb, false);
    bz.addColour(0.5, Colour(0xff70737a));
    g.setGradientFill(bz); g.fillEllipse(c.x - rb, c.y - rb, 2 * rb, 2 * rb);
    for (int i = 0; i < 24; i++) {                                  /* the bezel's knurl */
        float a = 2.0f * PI * (float)i / 24.0f;
        g.setColour(Colour(i % 2 ? 0x30000000 : 0x20ffffff));
        g.drawLine(c.x + std::sin(a) * r * 1.12f, c.y - std::cos(a) * r * 1.12f, c.x + std::sin(a) * rb * 0.97f, c.y - std::cos(a) * rb * 0.97f, 0.5f);
    }
    g.setColour(Colour(0xff0b0b0c)); g.drawEllipse(c.x - rb, c.y - rb, 2 * rb, 2 * rb, 0.5f);
    if (on > 0.01f) {                                               /* its glow on the panel */
        for (int i = 4; i >= 1; i--) {
            float e = r * (1.0f + 0.9f * (float)i);
            g.setColour(col.withAlpha(0.06f * on));
            g.fillEllipse(c.x - e, c.y - e, 2 * e, 2 * e);
        }
    }
    auto dark = col.withMultipliedBrightness(0.22f).withMultipliedSaturation(0.8f);
    auto lit = col.interpolatedWith(Colour(0xffffffff), 0.35f);
    juce::ColourGradient jg(on > 0.01f ? lit : dark.brighter(0.4f), c.x - r * 0.2f, c.y - r * 0.2f,
                            on > 0.01f ? col.withMultipliedBrightness(0.7f) : dark.darker(0.6f), c.x + r, c.y + r, true);
    g.setGradientFill(jg); g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
    for (int i = 0; i < 6; i++) {                                   /* the facets */
        float a = 2.0f * PI * (float)i / 6.0f + 0.3f;
        g.setColour(Colour(i % 2 ? 0x22000000 : 0x26ffffff));
        juce::Path f; f.addPieSegment(juce::Rectangle<float>(c.x - r, c.y - r, 2 * r, 2 * r), a, a + PI / 3.0f, 0.45f);
        g.fillPath(f);
    }
    g.setColour(Colour(0xd0ffffff)); g.fillEllipse(c.x - r * 0.55f, c.y - r * 0.62f, r * 0.42f, r * 0.3f);
    if (rv.next() < 0.3f) { g.setColour(Colour(0x18ffffff)); g.fillEllipse(c.x - r * 0.2f, c.y, r * 0.8f, r * 0.6f); }
}

/* a push button: a square black phenolic cap in a chrome-edged collar; down, it sits lower and its shadow shrinks */
void pushButton(juce::Graphics &g, juce::Rectangle<float> r, bool down, juce::uint32 variant)
{
    /* a square black cap standing in a chrome-edged well: seen a little from the front, its top face, its front face
     * (deeper when it is up), the lamp in a soft streak along its top edge */
    Rng rv(variant * 2654435761u + 77u);
    const float age = rv.next();
    auto blk = [&](float v) { return Colour(clamp8(v * (1.0f + 0.25f * age)), clamp8(v * (1.0f + 0.12f * age)), clamp8(v)); };
    auto well = r.expanded(3.0f, 2.6f).withTrimmedBottom(-1.5f);
    g.setColour(Colour(0x80000000)); g.fillRoundedRectangle(well.translated(0.8f, 1.8f), 3.5f);
    juce::ColourGradient cg(Colour(0xffc4c7cb), well.getX(), well.getY(), Colour(0xff2a2c2f), well.getRight(), well.getBottom(), false);
    cg.addColour(0.45, Colour(0xff6a6d73));
    g.setGradientFill(cg); g.fillRoundedRectangle(well, 3.5f);
    g.setColour(Colour(0xff030303)); g.fillRoundedRectangle(well.reduced(1.4f), 2.6f);
    const float lift = down ? 1.2f : 3.6f;                                  /* how far it stands up */
    auto top = r.withHeight(r.getHeight() - lift).translated(0.0f, down ? 1.0f : 0.0f);
    juce::Rectangle<float> front(top.getX(), top.getBottom() - 2.0f, top.getWidth(), lift + 2.0f);
    juce::ColourGradient fg(blk(14), 0, front.getY(), blk(4), 0, front.getBottom(), false);
    g.setGradientFill(fg); g.fillRoundedRectangle(front, 2.0f);
    g.setColour(Colour(0x1effffff)); g.drawLine(front.getX() + 2, front.getBottom() - 0.6f, front.getRight() - 2, front.getBottom() - 0.6f, 0.5f);
    juce::ColourGradient tg(blk(40), top.getX(), top.getY(), blk(10), top.getRight(), top.getBottom(), false);
    g.setGradientFill(tg); g.fillRoundedRectangle(top, 2.2f);
    /* the gloss: the lamp along the top edge, fading; a faint second reflection low on the face */
    juce::ColourGradient sh(Colour(0x55ffffff), top.getX() + top.getWidth() * 0.3f, top.getY(), Colour(0x00ffffff),
                            top.getX() + top.getWidth() * 0.3f, top.getY() + top.getHeight() * 0.55f, false);
    g.setGradientFill(sh); g.fillRoundedRectangle(top.reduced(1.2f, 0.8f), 1.8f);
    g.setColour(Colour(0x90ffffff)); g.drawLine(top.getX() + 2.5f, top.getY() + 0.7f, top.getX() + top.getWidth() * 0.62f, top.getY() + 0.7f, 0.7f);
    g.setColour(Colour(0xff020202)); g.drawRoundedRectangle(top, 2.2f, 0.5f);
    if (age > 0.55f) {                                                     /* a thumb's dull patch, a speck of dust */
        juce::ColourGradient th(Colour(0x16ffffff), top.getCentreX(), top.getCentreY(), Colour(0x00ffffff), top.getCentreX() + 6, top.getCentreY(), true);
        g.setGradientFill(th); g.fillEllipse(top.getCentreX() - 6, top.getCentreY() - 3, 12, 6);
    }
    if (rv.next() < 0.5f) { g.setColour(Colour(0x80d8d4c6)); g.fillEllipse(top.getX() + 2 + rv.next() * (top.getWidth() - 4), top.getY() + 2 + rv.next() * 3, 0.7f, 0.7f); }
}

/* a black anodised name plate, riveted on: a brushed face, a bevelled edge lit at the top left */
void namePlate(juce::Graphics &g, juce::Rectangle<float> pl, juce::uint32 variant)
{
    Rng rv(variant * 2654435761u + 91u);
    g.setColour(Colour(0x80000000)); g.fillRoundedRectangle(pl.translated(1.2f, 2.2f).expanded(0.5f), 2.5f);
    juce::ColourGradient bg(Colour(0xff2c2e27), pl.getX(), pl.getY(), Colour(0xff0a0b08), pl.getRight(), pl.getBottom(), false);
    g.setGradientFill(bg); g.fillRoundedRectangle(pl, 2.5f);
    auto face = pl.reduced(1.3f);
    juce::ColourGradient fg(Colour(0xff1b1c17), face.getX(), face.getY(), Colour(0xff121310), face.getRight(), face.getBottom(), false);
    g.setGradientFill(fg); g.fillRoundedRectangle(face, 1.8f);
    {   /* the brushing */
        juce::Graphics::ScopedSaveState ss(g);
        g.reduceClipRegion(face.toNearestInt());
        for (float y = face.getY(); y < face.getBottom(); y += 0.6f) {
            g.setColour((rv.next() < 0.5f ? Colour(0xffffffff) : Colour(0xff000000)).withAlpha(0.03f + 0.03f * rv.next()));
            g.drawHorizontalLine((int)y, face.getX(), face.getRight());
        }
        juce::ColourGradient sheen(Colour(0x22ffffff), face.getX(), face.getY(), Colour(0x00ffffff), face.getX() + face.getWidth() * 0.5f, face.getBottom(), false);
        g.setGradientFill(sheen); g.fillRect(face);
    }
    g.setColour(Colour(0x48ffffff)); g.drawLine(pl.getX() + 2.5f, pl.getY() + 0.6f, pl.getRight() - 2.5f, pl.getY() + 0.6f, 0.7f);
    g.setColour(Colour(0x30ffffff)); g.drawLine(pl.getX() + 0.6f, pl.getY() + 2.5f, pl.getX() + 0.6f, pl.getBottom() - 2.5f, 0.6f);
    for (float rx : { pl.getX() + 4.8f, pl.getRight() - 4.8f }) {          /* the rivets */
        float ry = pl.getCentreY();
        g.setColour(Colour(0x90000000)); g.fillEllipse(rx - 1.6f, ry - 1.2f, 3.6f, 3.6f);
        juce::ColourGradient rg(Colour(0xffe2e4dc), rx - 1.0f, ry - 1.1f, Colour(0xff3a3b34), rx + 1.3f, ry + 1.5f, true);
        g.setGradientFill(rg); g.fillEllipse(rx - 1.8f, ry - 1.8f, 3.6f, 3.6f);
    }
}

/* the case's carrying handle on a side rail: a bent steel bar in two blocks, its paint worn where the hand goes */
void handle(juce::Graphics &g, juce::Rectangle<float> rail, float y0, float y1)
{
    float cx = rail.getCentreX(), w = rail.getWidth() * 0.34f;
    for (float y : { y0, y1 }) {                                   /* the mounting blocks */
        juce::Rectangle<float> b(cx - rail.getWidth() * 0.34f, y - 16, rail.getWidth() * 0.68f, 32);
        g.setColour(Colour(0x90000000)); g.fillRoundedRectangle(b.translated(1.5f, 3.0f), 4.0f);
        juce::ColourGradient bg(Colour(0xff40432f), b.getX(), b.getY(), Colour(0xff15160f), b.getRight(), b.getBottom(), false);
        g.setGradientFill(bg); g.fillRoundedRectangle(b, 4.0f);
        g.setColour(Colour(0x30ffffff)); g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 0.7f);
        screw(g, { cx, y - 8 }, 3.4f, 0.7f + y * 0.01f);
        screw(g, { cx, y + 8 }, 3.4f, 1.9f - y * 0.02f);
    }
    juce::Rectangle<float> bar(cx - w * 0.5f, y0 + 14, w, y1 - y0 - 28);
    g.setColour(Colour(0xa0000000)); g.fillRoundedRectangle(bar.translated(5.0f, 7.0f).expanded(1.0f), w * 0.5f);   /* (its shadow, away from the lamp) */
    juce::ColourGradient hg(Colour(0xff2a2c20), bar.getX(), 0, Colour(0xff121309), bar.getRight(), 0, false);
    hg.addColour(0.22, Colour(0xff626850));
    hg.addColour(0.36, Colour(0xffb9bcaa));   /* the lamp along it */
    hg.addColour(0.52, Colour(0xff55593f));
    hg.addColour(0.80, Colour(0xff2b2d20));
    g.setGradientFill(hg); g.fillRoundedRectangle(bar, w * 0.5f);
    /* worn to the bare steel in the middle, where it is held */
    juce::ColourGradient wear(Colour(0x00a8a9a2), 0, bar.getCentreY() - 90, Colour(0x55a8a9a2), 0, bar.getCentreY(), false);
    wear.addColour(1.0, Colour(0x00a8a9a2));
    juce::ColourGradient wear2(Colour(0x55a8a9a2), 0, bar.getCentreY(), Colour(0x00a8a9a2), 0, bar.getCentreY() + 90, false);
    g.setGradientFill(wear); g.fillRect(bar.getX() + w * 0.3f, bar.getCentreY() - 90, w * 0.25f, 90.0f);
    g.setGradientFill(wear2); g.fillRect(bar.getX() + w * 0.3f, bar.getCentreY(), w * 0.25f, 90.0f);
    g.setColour(Colour(0xff050505)); g.drawRoundedRectangle(bar, w * 0.5f, 0.6f);
}

/* the life on a panel that gets played: dust (single specks, a few lint fibres, more of it toward the bottom and the
 * corners), grease smudges with the ridges of a fingerprint, fine scratches; transparent, laid over everything */
Image grime(int w, int h, float scale, juce::uint32 seed)
{
    Image img(Image::ARGB, (int)((float)w * scale), (int)((float)h * scale), true);
    juce::Graphics g(img);
    g.addTransform(juce::AffineTransform::scale(scale));
    Rng r(seed);
    const float W = (float)w, H = (float)h;
    /* smudges: never round, a streak of overlapping traces, a wipe's faint arcs, now and then a print */
    for (int i = 0, n = 7 + (int)(r.next() * 5.0f); i < n; i++) {
        float x = r.next() * W, y = H * (0.12f + 0.84f * r.next()), len = 30.0f + r.next() * 80.0f, rot = r.bi() * 1.4f;
        juce::Graphics::ScopedSaveState ss(g);
        g.addTransform(juce::AffineTransform::rotation(rot, x, y));
        for (int b = 0, nb = 5 + (int)(r.next() * 6.0f); b < nb; b++) {
            float bx = x + (r.next() - 0.5f) * len, by = y + r.bi() * len * 0.12f;
            float rx = 6.0f + r.next() * len * 0.35f, ry = rx * (0.3f + 0.4f * r.next());
            juce::ColourGradient sm(Colour(0x0cffffff), bx, by, Colour(0x00ffffff), bx + rx, by, true);
            g.setGradientFill(sm); g.fillEllipse(bx - rx, by - ry, 2 * rx, 2 * ry);
        }
        if (r.next() < 0.5f) {                                     /* a cloth's wipe: faint parallel arcs */
            for (int a = 0; a < 7; a++) {
                juce::Path arc;
                float rr = len * (0.6f + 0.05f * (float)a);
                arc.addCentredArc(x, y + rr * 0.9f, rr, rr * 0.9f, 0.0f, -0.5f, 0.5f, true);
                g.setColour(Colour(0xffffffff).withAlpha(0.012f + 0.01f * r.next()));
                g.strokePath(arc, juce::PathStrokeType(0.5f + r.next()));
            }
        }
        if (r.next() < 0.55f) {                                    /* a print */
            float fw = 7.0f + r.next() * 5.0f, cx = x + r.bi() * len * 0.3f, cy = y + r.bi() * 4.0f;
            juce::ColourGradient pg(Colour(0x0affffff), cx, cy, Colour(0x00ffffff), cx + fw * 1.4f, cy, true);
            g.setGradientFill(pg); g.fillEllipse(cx - fw * 1.2f, cy - fw * 1.6f, fw * 2.4f, fw * 3.2f);
            g.setColour(Colour(0x09ffffff));
            for (float q = 1.0f; q < fw; q += 0.8f) {
                juce::Path ridge;
                ridge.addCentredArc(cx, cy, q, q * 1.35f, 0.0f, -2.6f + r.bi() * 0.2f, 2.6f + r.bi() * 0.2f, true);
                g.strokePath(ridge, juce::PathStrokeType(0.28f));
            }
        }
    }
    /* scratches */
    for (int i = 0, n = 26 + (int)(r.next() * 14.0f); i < n; i++) {
        float x = r.next() * W, y = r.next() * H, len = 6.0f + r.next() * r.next() * 70.0f, a = r.bi() * 0.6f + (r.next() < 0.5f ? 0.0f : 1.57f);
        float x2 = x + std::cos(a) * len, y2 = y + std::sin(a) * len;
        g.setColour(Colour(0xffffffff).withAlpha(0.035f + 0.07f * r.next()));
        g.drawLine(x, y, x2, y2, 0.35f);
        g.setColour(Colour(0xff000000).withAlpha(0.05f));
        g.drawLine(x, y + 0.5f, x2, y2 + 0.5f, 0.3f);
    }
    /* dust: specks, denser toward the bottom and the corners */
    int n = (int)(W * H / 700.0f);
    for (int i = 0; i < n; i++) {
        float x = r.next() * W, y = r.next() * H;
        float ex = std::min(x, W - x) / (W * 0.5f), ey = y / H;
        float keep = 0.35f + 0.45f * ey + 0.35f * (1.0f - ex);
        if (r.next() > keep) continue;
        float sz = 0.18f + r.next() * r.next() * 0.9f;
        g.setColour(Colour(0xffdcd9d0).withAlpha(0.10f + 0.32f * r.next()));
        g.fillEllipse(x - sz, y - sz, 2 * sz, 2 * sz);
    }
    for (int i = 0, m = (int)(W * H / 60000.0f); i < m; i++) {    /* lint */
        float x = r.next() * W, y = H * (0.3f + 0.7f * r.next()), len = 3.0f + r.next() * 9.0f, a = r.next() * 6.28f;
        juce::Path p;
        p.startNewSubPath(x, y);
        p.quadraticTo(x + std::cos(a) * len * 0.5f + r.bi() * 3.0f, y + std::sin(a) * len * 0.5f + r.bi() * 3.0f, x + std::cos(a) * len, y + std::sin(a) * len);
        g.setColour(Colour(0xffd8d4ca).withAlpha(0.12f + 0.12f * r.next()));
        g.strokePath(p, juce::PathStrokeType(0.3f));
    }
    return img;
}

Image faderCap()
{
    if (faderImg != nullptr) return *faderImg;
    faderImg = new Image([] {
        Image im(Image::ARGB, (int)(32 * SCALE), (int)(26 * SCALE), true);
        juce::Graphics g(im);
        g.addTransform(juce::AffineTransform::scale(SCALE));
        juce::Rectangle<float> c(4, 4, 24, 14);
        juce::Path p; p.addRoundedRectangle(c, 2.0f);
        juce::DropShadow(Colour(0xc0000000), 5, { 0, 4 }).drawForPath(g, p);
        juce::ColourGradient body(Colour(0xff3c3d41), 0, c.getY(), Colour(0xff111214), 0, c.getBottom(), false);
        body.addColour(0.45, Colour(0xff222326));
        g.setGradientFill(body); g.fillPath(p);
        g.setColour(Colour(0x70ffffff)); g.drawLine(c.getX() + 1.5f, c.getY() + 0.6f, c.getRight() - 1.5f, c.getY() + 0.6f, 0.8f);
        juce::ColourGradient gl(Colour(0x30ffffff), 0, c.getY(), Colour(0x00ffffff), 0, c.getCentreY(), false);
        g.setGradientFill(gl); g.fillRoundedRectangle(c.withHeight(7).reduced(1, 0.5f), 1.5f);
        g.setColour(Colour(0xff050505)); g.drawRoundedRectangle(c, 2.0f, 0.8f);
        g.setColour(Colour(0xff000000)); g.fillRect(c.getX() + 1.5f, c.getCentreY() - 0.2f, c.getWidth() - 3.0f, 2.2f);
        g.setColour(Colour(0xfff4f4f4)); g.fillRect(c.getX() + 1.5f, c.getCentreY() - 1.2f, c.getWidth() - 3.0f, 1.6f);
        return im;
    }());
    return *faderImg;
}

void screw(juce::Graphics &g, juce::Point<float> c, float r, float angle)
{
    juce::Rectangle<float> e(c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour(Colour(0xa0000000)); g.fillEllipse(e.expanded(1.2f).translated(0, 0.8f));
    juce::ColourGradient m(Colour(0xffb9bcbf), e.getX() + r * 0.5f, e.getY() + r * 0.4f, Colour(0xff2a2b2e), e.getRight(), e.getBottom(), true);
    g.setGradientFill(m); g.fillEllipse(e);
    g.setColour(Colour(0xff0b0b0c)); g.drawEllipse(e, 0.7f);
    for (float a : { angle, angle + PI * 0.5f }) {
        float dx = std::cos(a) * r * 0.62f, dy = std::sin(a) * r * 0.62f;
        g.setColour(Colour(0xff111112)); g.drawLine(c.x - dx, c.y - dy, c.x + dx, c.y + dy, r * 0.32f);
        g.setColour(Colour(0x40ffffff)); g.drawLine(c.x - dx, c.y - dy + 0.5f, c.x + dx, c.y + dy + 0.5f, 0.4f);
    }
}

void bezel(juce::Graphics &g, juce::Rectangle<float> r)
{
    auto o = r.expanded(3.0f);
    g.setColour(Colour(0x50ffffff)); g.fillRoundedRectangle(o.translated(0, 1.0f), 6.0f);   /* the lip catching the light */
    juce::ColourGradient rec(Colour(0xff000000), 0, o.getY(), Colour(0xff1a1b1e), 0, o.getBottom(), false);
    g.setGradientFill(rec); g.fillRoundedRectangle(o, 6.0f);
    juce::ColourGradient gl(Colour(0xff040506), r.getX(), r.getY(), Colour(0xff0d1013), r.getRight(), r.getBottom(), false);
    g.setGradientFill(gl); g.fillRoundedRectangle(r, 4.0f);
    g.setColour(Colour(0xff000000)); g.drawRoundedRectangle(r, 4.0f, 1.2f);
}

void glass(juce::Graphics &g, juce::Rectangle<float> r)
{
    juce::Graphics::ScopedSaveState ss(g);
    juce::Path clip; clip.addRoundedRectangle(r, 4.0f);
    g.reduceClipRegion(clip);
    juce::Path refl;
    refl.startNewSubPath(r.getX(), r.getY());
    refl.lineTo(r.getX() + r.getWidth() * 0.62f, r.getY());
    refl.lineTo(r.getX() + r.getWidth() * 0.38f, r.getBottom());
    refl.lineTo(r.getX(), r.getBottom());
    refl.closeSubPath();
    juce::ColourGradient rg(Colour(0x14ffffff), r.getX(), r.getY(), Colour(0x02ffffff), r.getX() + r.getWidth() * 0.5f, r.getBottom(), false);
    g.setGradientFill(rg); g.fillPath(refl);
    g.setColour(Colour(0x0affffff));
    for (float y = r.getY() + 1.0f; y < r.getBottom(); y += 2.0f) g.drawHorizontalLine((int)y, r.getX(), r.getRight());   /* (the pixel rows) */
    g.setColour(Colour(0x22ffffff)); g.drawHorizontalLine((int)r.getY() + 1, r.getX() + 4, r.getRight() - 4);
}

void glowText(juce::Graphics &g, const juce::String &t, juce::Rectangle<float> r, Colour c, juce::Justification j, float glow)
{
    if (glow > 0.0f) {
        g.setColour(c.withAlpha(0.10f * glow));
        for (auto o : { juce::Point<float>(-1.2f, 0), { 1.2f, 0 }, { 0, -1.2f }, { 0, 1.2f }, { -0.8f, -0.8f }, { 0.8f, 0.8f } })
            g.drawText(t, r.translated(o.x, o.y), j, false);
    }
    g.setColour(c);
    g.drawText(t, r, j, false);
}

} // namespace ks_art
