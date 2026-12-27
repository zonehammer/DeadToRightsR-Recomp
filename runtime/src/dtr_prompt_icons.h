// Dead to Rights Retribution's button pictures, drawn again: sharper for an Xbox pad, and for a PlayStation
// pad or the keyboard and mouse. Plain functions with no runtime dependencies but the letters'
// font, so they can be tried without the game (tools/button_sheet.cpp).
//
// The game has eight, each a DXT5 texture of its own, recognised by a hash of its blocks
// (LinearBlocks in prompts.cpp). They are made of two materials, and so are the new ones:
//   glass    a glossy ball with a black edge, a soft light from above and a pale letter
//   plate    a light grey key with bevelled sides and the name pressed into it
#pragma once
#include "dtr_letters.h"
#include "prompt_art.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <vector>

namespace dtr::icons
{
    using prompt_art::Label;
    using prompt_art::Rgba;
    using prompt_art::Seg;

    enum class Style { Xbox, PlayStation, Keyboard };

    struct Button { uint64_t hash; const char* pad; int w, h; };
    inline const Button* Find(uint32_t w, uint32_t h, uint64_t hash)
    {
        static const Button k[] = {
            { 0x758D16BCF27AEBD7ull, "A", 64, 64 },   { 0xE907E7B2220CA146ull, "B", 64, 64 },
            { 0x7A2F3D5B7EA05DEBull, "X", 64, 64 },   { 0x9BCF40E783552CFDull, "Y", 64, 64 },
            { 0x9CD007B6C830DF6Bull, "DPAD_DOWN", 64, 64 }, { 0x147970DC9EEEE00Eull, "LB", 128, 64 },
            { 0xC1B8D0621EF82983ull, "LT", 64, 128 }, { 0xE0136A39BD5482C0ull, "RT", 64, 128 },
        };
        for (auto& b : k)
            if (b.hash == hash && uint32_t(b.w) == w && uint32_t(b.h) == h)
                return &b;
        return nullptr;
    }

    struct Canvas
    {
        int w = 0, h = 0;
        std::vector<uint8_t> px;
    };

    // Another picture as the GPU's own filter would enlarge it.
    inline Canvas Enlarge(const std::vector<Rgba>& src, int w, int h, int scale)
    {
        Canvas c{ w * scale, h * scale, {} };
        c.px.resize(size_t(c.w) * c.h * 4);
        for (int y = 0; y < c.h; y++)
        {
            const float fy = (y + 0.5f) / scale - 0.5f;
            const int y0 = int(std::floor(fy));
            const float ty = fy - y0;
            const Rgba *up = &src[size_t(std::clamp(y0, 0, h - 1)) * w], *down = &src[size_t(std::clamp(y0 + 1, 0, h - 1)) * w];
            for (int x = 0; x < c.w; x++)
            {
                const float fx = (x + 0.5f) / scale - 0.5f;
                const int x0 = int(std::floor(fx)), l = std::clamp(x0, 0, w - 1), r = std::clamp(x0 + 1, 0, w - 1);
                const float tx = fx - x0;
                auto mix = [&](uint8_t a, uint8_t b, uint8_t d, uint8_t e) {
                    return uint8_t((a * (1 - tx) + b * tx) * (1 - ty) + (d * (1 - tx) + e * tx) * ty + 0.5f);
                };
                uint8_t* o = &c.px[(size_t(y) * c.w + x) * 4];
                o[0] = mix(up[l].r, up[r].r, down[l].r, down[r].r);
                o[1] = mix(up[l].g, up[r].g, down[l].g, down[r].g);
                o[2] = mix(up[l].b, up[r].b, down[l].b, down[r].b);
                o[3] = mix(up[l].a, up[r].a, down[l].a, down[r].a);
            }
        }
        return c;
    }

    // ---- Drawing: a function gives the colour at a point, in the texture's own pixels ----
    struct Ink
    {
        float r = 0, g = 0, b = 0, a = 0;
        void Over(float r_, float g_, float b_, float a_)
        {
            a_ = std::clamp(a_, 0.0f, 1.0f);
            const float oa = a_ + a * (1 - a_);
            if (oa <= 0)
                return;
            r = (r_ * a_ + r * a * (1 - a_)) / oa;
            g = (g_ * a_ + g * a * (1 - a_)) / oa;
            b = (b_ * a_ + b * a * (1 - a_)) / oa;
            a = oa;
        }
    };
    template <typename F>
    Canvas Paint(int w, int h, float scale, F&& shade)
    {
        Canvas c{ w, h, {} };
        c.px.resize(size_t(w) * h * 4);
        constexpr int kSub = 4;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
            {
                float sum[4] = {};
                for (int j = 0; j < kSub; j++)
                    for (int i = 0; i < kSub; i++)
                    {
                        const Ink p = shade((x + (i + 0.5f) / kSub) / scale, (y + (j + 0.5f) / kSub) / scale);
                        sum[0] += p.r * p.a, sum[1] += p.g * p.a, sum[2] += p.b * p.a, sum[3] += p.a;
                    }
                uint8_t* d = &c.px[(size_t(y) * w + x) * 4];
                if (sum[3] <= 0)
                    continue;
                for (int k = 0; k < 3; k++)
                    d[k] = uint8_t(std::clamp(sum[k] / sum[3] + 0.5f, 0.0f, 255.0f));
                d[3] = uint8_t(std::min(255.0f, sum[3] / (kSub * kSub) * 255 + 0.5f));
            }
        return c;
    }
    inline float Step(float a, float b, float v) { const float t = std::clamp((v - a) / (b - a), 0.0f, 1.0f); return t * t * (3 - 2 * t); }
    inline float Mix(float a, float b, float t) { return a + (b - a) * t; }
    inline float RoundBox(float x, float y, float hx, float hy, float r)   // below 0 inside
    {
        const float dx = std::fabs(x) - hx + r, dy = std::fabs(y) - hy + r;
        return std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f)) + std::min(std::max(dx, dy), 0.0f) - r;
    }

    // What is on a button: letters or a sign. Dist: how far a point (from the middle) is outside.
    struct Mark
    {
        std::vector<Seg> segs;
        float width = 6, ring = 0;
        std::vector<float> field;   // letters: their distances at kField x kField points
        static constexpr int kField = 256;
        static constexpr float kReach = 60;
        float Dist(float x, float y) const
        {
            if (!field.empty())
            {
                const float k = (kField - 1) / (2 * kReach), fx = std::clamp((x + kReach) * k, 0.0f, kField - 1.001f), fy = std::clamp((y + kReach) * k, 0.0f, kField - 1.001f);
                const int i = int(fx), j = int(fy);
                const float u = fx - i, v = fy - j, *f = &field[size_t(j) * kField + i];
                return (f[0] * (1 - u) + f[1] * u) * (1 - v) + (f[kField] * (1 - u) + f[kField + 1] * u) * v;
            }
            float d = ring > 0 ? std::fabs(std::hypot(x, y) - ring) - width / 2 : 1e9f;
            for (auto& s : segs)
                d = std::min(d, prompt_art::SegDist(x, y, s) - width / 2);
            return d;
        }
        void Outline(const std::vector<Seg>& lines)
        {
            field.resize(size_t(kField) * kField);
            for (int j = 0; j < kField; j++)
                for (int i = 0; i < kField; i++)
                {
                    const float x = (2.0f * i / (kField - 1) - 1) * kReach, y = (2.0f * j / (kField - 1) - 1) * kReach;
                    float d = 1e9f;
                    int turns = 0;
                    for (auto& s : lines)
                    {
                        d = std::min(d, prompt_art::SegDist(x, y, s));
                        if ((s.y0 <= y) != (s.y1 <= y) && s.x0 + (y - s.y0) / (s.y1 - s.y0) * (s.x1 - s.x0) > x)
                            turns += s.y1 > s.y0 ? 1 : -1;
                    }
                    field[size_t(j) * kField + i] = turns ? -d : d;
                }
        }
    };
    // A word no wider and no higher than this, in the middle.
    inline Mark Words(const std::string& text, float wide, float high)
    {
        Mark m;
        if (text.size() == 1 && std::strchr("<>^v", text[0]))   // the arrow keys: a drawn arrow
        {
            const float s = high * 0.5f, k = s * 0.8f;
            const int way = text[0] == '<' ? 0 : text[0] == '>' ? 1 : text[0] == '^' ? 2 : 3;
            auto turned = [&](float a, float b, float c, float d) {   // drawn pointing left
                auto t = [&](float x, float y, float& ox, float& oy) {
                    ox = way == 0 ? x : way == 1 ? -x : y, oy = way < 2 ? y : way == 2 ? x : -x;
                };
                Seg g;
                t(a, b, g.x0, g.y0), t(c, d, g.x1, g.y1);
                m.segs.push_back(g);
            };
            turned(-s, 0, s, 0), turned(-s, 0, -s + k, -k), turned(-s, 0, -s + k, k);
            m.width = high * 0.24f;
            return m;
        }
        if (const auto lines = letters::Word(text, 0, 0, wide, high); !lines.empty())
        {
            m.Outline(lines);
            return m;
        }
        Label l;   // no font on this PC: plain strokes
        l.text = text;
        std::vector<prompt_art::Box> none;
        prompt_art::LabelStrokes(l, 0, 0, wide, high, m.segs, none, m.width);
        return m;
    }
    inline Mark Sign(char pad)   // A cross, B circle, X square, Y triangle
    {
        Mark m;
        m.width = 6.4f;
        if (pad == 'A')
            m.segs = { { -10.5f, -10.5f, 10.5f, 10.5f }, { 10.5f, -10.5f, -10.5f, 10.5f } };
        else if (pad == 'B')
            m.ring = 12.6f;
        else if (pad == 'X')
            m.segs = { { -10.5f, -10.5f, 10.5f, -10.5f }, { 10.5f, -10.5f, 10.5f, 10.5f }, { 10.5f, 10.5f, -10.5f, 10.5f }, { -10.5f, 10.5f, -10.5f, -10.5f } };
        else
            m.segs = { { 0, -14, 13.4f, 8.6f }, { 13.4f, 8.6f, -13.4f, 8.6f }, { -13.4f, 8.6f, 0, -14 } };
        return m;
    }

    // ---- Glass: a ball of radius 27.5 round (0, 0). lit, deep: its colour at the rim and in the
    // depth; sign: what colour the mark is, nullptr for the game's pale letters ----
    struct Glass { float lit[3], mid[3], deep[3]; };
    inline Ink Ball(float x, float y, const Glass& g, const Mark& mark, const float* sign)
    {
        Ink p;
        const float r = std::hypot(x, y);
        p.Over(0, 0, 0, 0.62f * (1 - Step(20, 32.5f, std::hypot(x * 1.03f, y - 4))));   // the shadow under it
        if (r > 28.6f)
            return p;
        p.Over(8, 6, 8, 1);   // the edge
        if (r > 27.0f)
            return p;
        // Dark towards the lower middle, a bright rim all round, brightest at the bottom.
        const float depth = 1 - Step(7, 26, std::hypot(x * 0.92f, (y - 10) * 1.02f)), rim = Step(20, 27, r);
        for (float *c = &p.r, i = 0; i < 3; i++, c++)
            *c = Mix(Mix(g.mid[int(i)], g.deep[int(i)], depth), g.lit[int(i)], rim * (0.75f + 0.25f * std::clamp(y / 27, 0.0f, 1.0f)));
        // The light on top of it: strong at the upper edge, thinner downwards, with a clear end.
        const float ex = x / 21.5f, ey = (y + 11.5f) / 14.6f, in = ex * ex + ey * ey;
        if (in < 1)
            p.Over(255, 255, 255, Mix(0.80f, 0.16f, std::clamp((y + 26) / 26, 0.0f, 1.0f)));
        const float d = mark.Dist(x, y);
        if (sign)
        {
            p.Over(0, 0, 0, 0.45f * (1 - Step(0, 1.6f, d)));
            if (d < 0)
                p.Over(sign[0], sign[1], sign[2], 1);
            if (d < 0 && in < 1)
                p.Over(255, 255, 255, 0.24f);
        }
        else if (d < 0)
            p.Over(255, 255, 255, 0.70f);
        return p;
    }
    inline const Glass& XboxGlass(char pad)
    {
        static const Glass k[4] = {
            { { 116, 196, 80 }, { 74, 150, 44 }, { 34, 84, 18 } }, { { 226, 40, 40 }, { 190, 16, 16 }, { 100, 4, 4 } },
            { { 62, 110, 246 }, { 22, 74, 224 }, { 6, 38, 134 } }, { { 255, 172, 44 }, { 238, 146, 22 }, { 146, 84, 4 } },
        };
        return k[pad == 'A' ? 0 : pad == 'B' ? 1 : pad == 'X' ? 2 : 3];
    }
    inline const Glass& DarkGlass()   // the PlayStation pad's buttons
    {
        static const Glass k = { { 104, 104, 112 }, { 58, 58, 66 }, { 20, 20, 25 } };
        return k;
    }
    inline const float* SignColour(char pad)
    {
        static const float k[4][3] = { { 150, 196, 255 }, { 255, 104, 104 }, { 255, 164, 224 }, { 92, 240, 192 } };
        return k[pad == 'A' ? 0 : pad == 'B' ? 1 : pad == 'X' ? 2 : 3];
    }

    // ---- Plate: a grey key hx by hy (half sizes) round (0, 0), its name pressed into it ----
    inline Ink Plate(float x, float y, float hx, float hy, float corner, const Mark* mark)
    {
        Ink p;
        p.Over(0, 0, 0, 0.62f * (1 - Step(-4, 5, RoundBox(x, y - 3.5f, hx, hy, corner + 2))));
        const float d = RoundBox(x, y, hx, hy, corner);
        if (d > 0)
            return p;
        p.Over(12, 12, 13, 1);
        if (d > -1.5f)
            return p;
        // The top face, a little darker above; round it the bevel, lit from the upper left.
        const float face = Mix(206, 226, std::clamp(y / hy * 0.5f + 0.5f, 0.0f, 1.0f));
        const float bevel = std::min(7.5f, hy * 0.36f);
        float v = face;
        if (d > -bevel - 1.5f)
        {
            const float up = -y - hy + bevel, down = y - hy + bevel, left = -x - hx + bevel, right = x - hx + bevel;
            const float side = std::max({ up, down, left, right });
            v = side == down ? 152 : side == right ? 178 : side == left ? 234 : 246;
            v = Mix(face, v, Step(-bevel - 1.5f, -bevel + 1.2f, d));
        }
        p.r = v, p.g = v, p.b = v;
        if (mark)
        {
            // Pressed in: a light edge below right, a shadow at the upper left inside.
            const float m = mark->Dist(x, y);
            if (mark->Dist(x - 0.9f, y - 1.0f) < 0)
                p.Over(255, 255, 255, 0.85f);
            if (m < 0)
            {
                p.Over(104, 104, 106, 1);
                if (mark->Dist(x - 1.0f, y - 1.2f) > 0)
                    p.Over(48, 48, 50, 1);
            }
        }
        return p;
    }
    // A mouse as such a plate, the button meant in the game's red (0 left, 1 right, 2 the
    // wheel, -1 none).
    inline Ink Mouse(float x, float y, int button)
    {
        constexpr float hx = 18.5f, hy = 26;
        Ink p = Plate(x, y, hx, hy, 17, nullptr);
        const float d = RoundBox(x, y, hx, hy, 17);
        if (d > -1.5f)
            return p;
        const float split = -5;
        const bool wheel = RoundBox(x, y + 13, 3.6f, 6.4f, 3.6f) < 0;
        const bool lit = button == 2 ? wheel : button >= 0 && y < split && !wheel && (button == 0 ? x < 0 : x > 0);
        if (lit)
        {
            const float k = 0.55f + 0.45f * p.r / 255;
            p.r = 214 * k, p.g = 20 * k, p.b = 18 * k;
        }
        if (std::fabs(y - split) < 0.9f || (std::fabs(x) < 0.9f && y < split) || std::fabs(RoundBox(x, y + 13, 3.6f, 6.4f, 3.6f)) < 0.8f)
            p.Over(40, 40, 42, 1);
        return p;
    }

    // The D-pad of a PlayStation pad: four keys pointing at the middle, the lower one marked red.
    inline Ink Arrows(float x, float y)
    {
        Ink p;
        p.Over(0, 0, 0, 0.5f * (1 - Step(20, 33, std::hypot(x, y - 3))));
        for (int i = 0; i < 4; i++)
        {
            // Turned so that this one points up: u across, v outwards from the middle.
            const float u = i == 0 ? x : i == 1 ? y : i == 2 ? -x : -y, v = i == 0 ? -y : i == 1 ? x : i == 2 ? y : -x;
            const float d = std::max(RoundBox(u, v - 16, 9, 12, 2.5f), (std::fabs(u) - (v - 2)) * 0.7071f);
            if (d > 0)
                continue;
            p.Over(10, 10, 11, 1);
            if (d < -1.4f)
            {
                const float s = d > -4 ? (y - x * 0.4f < (i == 0 ? -17 : i == 2 ? 13 : 0) ? 176.0f : 66.0f) : 112.0f;
                p.r = p.g = p.b = s;
                if (i == 2 && d < -3.2f)
                    p.r = 235, p.g = 16, p.b = 14;
            }
        }
        return p;
    }
    // The Xbox pad's, as the game shows it: a dark dish with a cross, a red dot on the lower arm.
    inline Ink Dish(float x, float y)
    {
        Ink p;
        const float r = std::hypot(x, y);
        p.Over(0, 0, 0, 0.62f * (1 - Step(20, 32.5f, std::hypot(x, y - 4))));
        if (r > 28.6f)
            return p;
        p.Over(10, 10, 10, 1);
        if (r > 27.2f)
            return p;
        // Four hollows between the arms, their edges lit from above.
        const float hollow = std::hypot(std::fabs(x) - 23, std::fabs(y) - 23) - 14;
        float v = Mix(116, 78, std::clamp(y / 54 + 0.5f, 0.0f, 1.0f));
        if (hollow < 0)
            v = Mix(v, 62, 0.8f);
        const float edge = 1 - Step(0, 1.7f, std::fabs(hollow));
        v = Mix(v, y < 0 ? 168.0f : 34.0f, edge * 0.85f);
        v = Mix(v, 150, Step(24.5f, 27.2f, r) * 0.45f);
        p.r = p.g = p.b = v;
        if (std::hypot(x, y - 15.5f) < 7.4f)
            p.r = 250, p.g = 8, p.b = 6;
        return p;
    }

    // One of the game's eight, for the pad or the keys in use. keys: what the pad's button is on
    // the keyboard or mouse, false if nothing.
    using Keys = std::function<bool(const char* pad, Label& label)>;
    inline Canvas Draw(const Button& b, Style style, int scale, const Keys& keys)
    {
        const int w = b.w * scale, h = b.h * scale;
        const float cx = b.w / 2.0f, cy = b.h == 128 ? 60.5f : 29.6f, s = float(scale);
        const bool face = !b.pad[1];
        if (style == Style::Keyboard)
        {
            Label label;
            if (keys(b.pad, label))
            {
                if (label.kind == Label::Kind::Mouse)
                {
                    const float big = b.h == 128 ? 1.6f : 1.0f;   // (the tall pictures are shown smaller)
                    return Paint(w, h, s, [&](float x, float y) { return Mouse((x - cx) / big, (y - cy) / big, label.mouseButton); });
                }
                const float hx = b.w == 128 ? 45.0f : 28.0f, hy = b.w == 128 ? 21.5f : b.h == 128 ? 32.0f : 25.0f;
                const Mark m = Words(label.text, 2 * hx - 15, label.text.size() == 1 ? 27.0f : 22.0f);
                return Paint(w, h, s, [&](float x, float y) { return Plate(x - cx, y - cy, hx, hy, 5, &m); });
            }
        }
        const bool ps = style == Style::PlayStation;
        if (face)
        {
            const Mark m = ps ? Sign(*b.pad) : Words(b.pad, 34, 31);
            const Glass& g = ps ? DarkGlass() : XboxGlass(*b.pad);
            return Paint(w, h, s, [&](float x, float y) { return Ball(x - cx, y - cy, g, m, ps ? SignColour(*b.pad) : nullptr); });
        }
        if (b.pad[0] == 'D')
            return Paint(w, h, s, [&](float x, float y) { return ps ? Arrows(x - cx, y - cy) : Dish(x - cx, y - cy); });
        const std::string name = ps ? std::string(1, b.pad[0]) + (b.pad[1] == 'B' ? "1" : "2") : b.pad;
        const Mark m = Words(name, 36, 20);
        const float hx = b.w == 128 ? 54.0f : 25.0f, hy = b.w == 128 ? 21.5f : 58.0f;
        return Paint(w, h, s, [&](float x, float y) { return Plate(x - cx, y - cy, hx, hy, 6, &m); });
    }

    // A button for the F1 menu, h pixels high: "X" (cross), "O" (circle), "A", "B", or a key with
    // its name ("L1", "LB", "F1").
    inline Canvas ForMenu(const char* name, int h)
    {
        if (!name[1])
        {
            const bool ps = *name == 'X' || *name == 'O';
            const char pad = *name == 'X' ? 'A' : *name == 'O' ? 'B' : *name;
            const Mark m = ps ? Sign(pad) : Words(name, 34, 31);
            return Paint(h, h, h / 60.0f, [&](float x, float y) { return Ball(x - 30, y - 29, ps ? DarkGlass() : XboxGlass(pad), m, ps ? SignColour(pad) : nullptr); });
        }
        const float s = h / 52.0f;
        const Mark m = Words(name, 58, 24);
        return Paint(h * 3 / 2, h, s, [&](float x, float y) { return Plate(x - 39, y - 25, 37, 21.5f, 6, &m); });
    }
}
