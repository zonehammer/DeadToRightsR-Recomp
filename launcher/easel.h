// Painting on DTR or his sword in 3D (gamefile.h loads them): colours, a brush, pictures, and the
// view of it. Drawn by the processor, no graphics API. Plain C++17, no platform code. From
// the mask maker of our Splatterhouse recomp.
//
// The paint is a layer of its own over the texture's colours, so either can change without the
// other. The brush is a ball in the model's space: paint runs on over seams in the texture.
// Pictures are thrown on from where you look, onto what you can see.
#pragma once

#include "gamefile.h"

#include <atomic>
#include <functional>
#include <thread>

namespace dtr::custom
{
    struct Colour { uint8_t r = 0, g = 0, b = 0; };
    struct Look   // of a whole part: her hair, her skin ..
    {
        Colour tint{ 170, 30, 24 };
        int strength = 0;       // of the tint, percent
        int brightness = 100;   // percent
        bool Plain() const { return !strength && brightness == 100; }
    };

    // How a look goes on part of a texture. weight: how much each pixel takes of it, 0 to 255;
    // empty is all of it. white: how light that part is at its lightest. least: how much of a
    // colour the darkest of it takes (hair is all but black: no colour would show on it).
    struct Coat
    {
        int look = 0;
        Bytes weight;
        float white = 255, least = 0;
    };

    // Does the work for the rows 0 to h, shared out over the processor's cores.
    inline void Rows(int y0, int y1, const std::function<void(int, int)>& work)
    {
        const int n = y1 - y0 < 256 ? 1 : std::clamp(int(std::thread::hardware_concurrency()), 1, 12);
        std::vector<std::thread> more;
        for (int i = 1; i < n; i++)
            more.emplace_back(work, y0 + (y1 - y0) * i / n, y0 + (y1 - y0) * (i + 1) / n);
        work(y0, y0 + (y1 - y0) / n);
        for (std::thread& t : more)
            t.join();
    }

    // The texture's colours with the looks and the paint on them. whites: how light the part each
    // pixel is in is at its lightest. Only the pixels of `area` when that isn't empty.
    struct Area { int x0 = 0, y0 = 0, x1 = 0, y1 = 0; };
    inline void Mix(const Picture& base, const Picture& paint, const std::vector<Coat>& coats, const std::vector<Look>& looks, const Bytes& whites, Picture& out, Area area = {})
    {
        if (out.w != base.w || out.h != base.h)
            out = Picture(base.w, base.h), area = {};
        if (area.x1 <= area.x0)
            area = { 0, 0, base.w, base.h };
        std::vector<const Coat*> wet;
        for (const Coat& c : coats)
            if (!looks[size_t(c.look)].Plain())
                wet.push_back(&c);
        Rows(area.y0, area.y1, [&](int from, int to_) {
        for (int y = from; y < to_; y++)
        for (int x = area.x0; x < area.x1; x++)
        {
            const size_t i = (size_t(y) * size_t(base.w) + size_t(x)) * 4;
            const uint8_t *b = &base.rgba[i], *p = &paint.rgba[i];
            float v[3] = { float(b[0]), float(b[1]), float(b[2]) };
            const float grey = b[0] * 0.30f + b[1] * 0.59f + b[2] * 0.11f;
            for (const Coat* c : wet)
            {
                const Look& look = looks[size_t(c->look)];
                const float takes = c->weight.empty() ? 1 : c->weight[i / 4] / 255.0f;
                if (takes <= 0)
                    continue;
                const float light = c->least + (1 - c->least) * std::min(1.25f, grey / c->white), tint = look.strength / 100.0f * takes, bright = 1 + (look.brightness / 100.0f - 1) * takes;
                const float to[3] = { float(look.tint.r), float(look.tint.g), float(look.tint.b) };
                for (int k = 0; k < 3; k++)
                {
                    // The tint: its dark, itself, and towards white where the texture shines.
                    const float dyed = light < 1 ? to[k] * light : to[k] + (255 - to[k]) * (light - 1);
                    v[k] = (v[k] + (dyed - v[k]) * tint) * bright;
                }
            }
            const float a = p[3] / 255.0f, worn = 0.55f + 0.45f * std::min(1.2f, grey / (whites.empty() ? 255.0f : float(whites[i / 4])));   // paint keeps the folds and shadows
            for (int k = 0; k < 3; k++)
                out.rgba[i + size_t(k)] = uint8_t(std::clamp(v[k] + (p[k] * worn - v[k]) * a, 0.0f, 255.0f));
            out.rgba[i + 3] = b[3];
        }
        });
    }
    // How light a part of the texture is at its lightest (all but the top 5%).
    inline float White(const Picture& m, const Bytes& weight)
    {
        std::array<size_t, 256> count{};
        size_t all = 0;
        for (size_t i = 0; i < m.rgba.size(); i += 4)
            if (weight.empty() || weight[i / 4] > 127)
                count[size_t(m.rgba[i] * 0.30f + m.rgba[i + 1] * 0.59f + m.rgba[i + 2] * 0.11f)]++, all++;
        size_t left = all / 20;
        for (int v = 255; v > 24; v--)
        {
            if (count[size_t(v)] > left)
                return float(v);
            left -= count[size_t(v)];
        }
        return 24;
    }

    struct Vec { float x = 0, y = 0, z = 0; };
    inline float Dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

    // Where the model is seen from. The screen: x right, y down, z towards the eye.
    struct Camera
    {
        float yaw = -0.45f, pitch = 0.08f, zoom = 1;
        Vec centre;
        float size = 1, wide = 1, tall = 1;   // of the model: its longest side; across, however it's turned; up
        int w = 0, h = 0;

        float Scale() const { return std::min(float(w) / wide, float(h) / tall) * 0.93f * zoom; }
        Vec Turn(Vec p) const   // model to view directions (y up)
        {
            const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
            const Vec a{ p.y * cy + p.x * sy, p.z, -p.y * sy + p.x * cy };
            return { a.x, a.y * cp - a.z * sp, a.y * sp + a.z * cp };
        }
        Vec Project(Vec p) const
        {
            const Vec t = Turn({ p.x - centre.x, p.y - centre.y, p.z - centre.z });
            return { w * 0.5f + t.x * Scale(), h * 0.5f - t.y * Scale(), t.z };
        }
        Vec Unproject(Vec s) const
        {
            const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
            const float x = (s.x - w * 0.5f) / Scale(), y = (h * 0.5f - s.y) / Scale();
            const float up = y * cp + s.z * sp, out = -y * sp + s.z * cp;
            return { x * sy + out * cy + centre.x, x * cy - out * sy + centre.y, up + centre.z };
        }
    };

    // A picture the model wears, and what is painted on it.
    struct Sheet
    {
        Picture base, paint, colours;   // as it came; the layer; what it looks like now
        std::vector<Coat> coats;        // which of the easel's looks it takes, and where
        Bytes whites;                   // for Mix
        bool flat = false;              // one colour in the game: can't be painted on
    };

    class Easel
    {
    public:
        std::vector<Part> parts;
        std::vector<Sheet> sheets;
        std::vector<Look> looks;
        Camera camera;

        // person: its middle, for painting both sides, is where it stands.
        void Show(std::vector<Part> newParts, std::vector<Sheet> newSheets, bool person)
        {
            parts = std::move(newParts), sheets = std::move(newSheets);
            for (Sheet& s : sheets)
                if (!s.paint)
                    s.paint = Picture(s.base.w, s.base.h);
            m_undo.clear();
            m_dirty.assign(sheets.size(), {});
            Vec lo{ 1e9f, 1e9f, 1e9f }, hi{ -1e9f, -1e9f, -1e9f };
            for (const Part& p : parts)
                for (uint16_t t : p.tris)
                {
                    const Vertex& v = p.verts[t];
                    lo = { std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z) };
                    hi = { std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z) };
                }
            camera.centre = { (lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2 };
            camera.size = std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z, 0.001f });
            m_middle = person ? 0 : camera.centre.y;
            camera.wide = std::max(std::hypot(hi.x - lo.x, hi.y - lo.y), 0.001f), camera.tall = std::max(hi.z - lo.z, 0.001f);
            Spread();
            Refresh();
        }
        void Refresh()
        {
            for (Sheet& s : sheets)
                Mix(s.base, s.paint, s.coats, looks, s.whites, s.colours);
            m_dirty.assign(sheets.size(), {});
        }
        void RefreshPainted()   // only what was painted on since
        {
            for (size_t i = 0; i < sheets.size(); i++)
                if (m_dirty[i].x1 > m_dirty[i].x0)
                {
                    Sheet& s = sheets[i];
                    Mix(s.base, s.paint, s.coats, looks, s.whites, s.colours, m_dirty[i]);
                    m_dirty[i] = {};
                }
        }

        // ---- Undo: the paint before each stroke ----
        void Begin()
        {
            std::vector<Bytes> now;
            size_t size = 1;
            for (const Sheet& s : sheets)
                now.push_back(s.paint.rgba), size += s.paint.rgba.size();
            m_undo.push_back(std::move(now));
            if (m_undo.size() > std::clamp<size_t>((size_t(240) << 20) / size, 6, 24))
                m_undo.erase(m_undo.begin());
        }
        bool CanUndo() const { return !m_undo.empty(); }
        void Undo()
        {
            if (m_undo.empty())
                return;
            for (size_t i = 0; i < sheets.size(); i++)
                sheets[i].paint.rgba = std::move(m_undo.back()[i]);
            m_undo.pop_back();
            Refresh();
        }
        void ClearPaint()
        {
            for (Sheet& s : sheets)
                std::fill(s.paint.rgba.begin(), s.paint.rgba.end(), uint8_t(0));
        }

        // ---- The view ----
        // out: camera.w x camera.h, see-through where there is no model.
        void Draw(Picture& out)
        {
            const int w = camera.w, h = camera.h;
            if (out.w != w || out.h != h)
                out = Picture(w, h);
            std::fill(out.rgba.begin(), out.rgba.end(), uint8_t(0));
            m_depth.assign(size_t(w) * h, -1e9f);
            m_drawn = camera;
            for (const Part& p : parts)
            {
                const Picture& skin = sheets[size_t(p.sheet)].colours;
                std::vector<Vec> at(p.verts.size()), n(p.verts.size());
                for (size_t i = 0; i < at.size(); i++)
                {
                    const Vertex& v = p.verts[i];
                    at[i] = camera.Project({ v.x, v.y, v.z }), n[i] = camera.Turn({ v.nx, v.ny, v.nz });
                }
                for (size_t t = 0; t + 2 < p.tris.size(); t += 3)
                {
                    const uint16_t i[3] = { p.tris[t], p.tris[t + 1], p.tris[t + 2] };
                    const Vec a = at[i[0]], b = at[i[1]], c = at[i[2]];
                    const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
                    if (std::abs(area) < 1e-6f)
                        continue;
                    const int x0 = std::max(0, int(std::min({ a.x, b.x, c.x }))), x1 = std::min(w - 1, int(std::max({ a.x, b.x, c.x })) + 1);
                    const int y0 = std::max(0, int(std::min({ a.y, b.y, c.y }))), y1 = std::min(h - 1, int(std::max({ a.y, b.y, c.y })) + 1);
                    for (int y = y0; y <= y1; y++)
                        for (int x = x0; x <= x1; x++)
                        {
                            const float px = x + 0.5f - a.x, py = y + 0.5f - a.y;
                            const float v = (px * (c.y - a.y) - (c.x - a.x) * py) / area, u = ((b.x - a.x) * py - px * (b.y - a.y)) / area, s = 1 - u - v;
                            if (u < -1e-4f || v < -1e-4f || s < -1e-4f)
                                continue;
                            const float z = a.z * s + b.z * v + c.z * u;
                            float& deep = m_depth[size_t(y) * w + x];
                            if (z <= deep)
                                continue;
                            const Vertex &va = p.verts[i[0]], &vb = p.verts[i[1]], &vc = p.verts[i[2]];
                            float col[4];
                            Sample(skin, va.u * s + vb.u * v + vc.u * u, va.v * s + vb.v * v + vc.v * u, col);
                            if (col[3] < 90)
                                continue;   // between two strands of hair
                            deep = z;
                            Vec m{ n[i[0]].x * s + n[i[1]].x * v + n[i[2]].x * u, n[i[0]].y * s + n[i[1]].y * v + n[i[2]].y * u,
                                   n[i[0]].z * s + n[i[1]].z * v + n[i[2]].z * u };
                            const float len = std::max(1e-6f, std::sqrt(Dot(m, m)));
                            m = { m.x / len, m.y / len, m.z / len };
                            if (m.z < 0)
                                m = { -m.x, -m.y, -m.z };   // seen from inside
                            const float key = std::max(0.0f, Dot(m, { -0.42f, 0.50f, 0.757f })), rim = std::pow(1 - m.z, 3.0f);
                            const float shine = std::pow(std::max(0.0f, Dot(m, { -0.224f, 0.267f, 0.937f })), 40.0f) * 14;
                            uint8_t* to = out.At(x, y);
                            to[0] = uint8_t(std::min(255.0f, col[0] * (0.46f + 0.86f * key) + shine + 46 * rim));
                            to[1] = uint8_t(std::min(255.0f, col[1] * (0.45f + 0.86f * key) + shine + 36 * rim));
                            to[2] = uint8_t(std::min(255.0f, col[2] * (0.46f + 0.86f * key) + shine + 26 * rim));
                            to[3] = 255;
                        }
                }
            }
        }
        // Is there model at this pixel of the last picture drawn? Where, in the model's space?
        bool Hit(float x, float y, Vec& at) const
        {
            const int ix = int(std::floor(x)), iy = int(std::floor(y));
            if (ix < 0 || iy < 0 || ix >= m_drawn.w || iy >= m_drawn.h || m_depth.empty() || m_depth[size_t(iy) * m_drawn.w + ix] < -1e8f)
                return false;
            at = m_drawn.Unproject({ x, y, m_depth[size_t(iy) * m_drawn.w + ix] });
            return true;
        }

        // ---- Painting ----
        // A ball of paint; radius in the model's size. rub: takes paint away instead.
        void Dab(Vec at, float radius, Colour c, bool rub, bool both)
        {
            const float r = radius * camera.size, hard = r * 0.72f;
            const Vec eye = Eye();
            for (int side = 0; side < (both ? 2 : 1); side++)
            {
                const float y = side ? m_middle * 2 - at.y : at.y, ey = side ? -eye.y : eye.y;
                for (const Run& run : m_runs)
                {
                    if (at.x + r < run.lo.x || at.x - r > run.hi.x || y + r < run.lo.y || y - r > run.hi.y || at.z + r < run.lo.z || at.z - r > run.hi.z)
                        continue;
                    for (size_t i = run.first; i < run.last; i++)
                    {
                        const Spot& s = m_spots[i];
                        const float dx = s.at.x - at.x, dy = s.at.y - y, dz = s.at.z - at.z, d2 = dx * dx + dy * dy + dz * dz;
                        if (d2 >= r * r || Dot(s.n, { eye.x, ey, eye.z }) < -0.25f)   // not through to the other side
                            continue;
                        const float d = std::sqrt(d2);
                        Lay(run.sheet, s.texel, c, d < hard ? 1 : (r - d) / (r - hard), rub);
                    }
                }
            }
        }
        // From the last dab to this one, without gaps.
        void Stroke(float x0, float y0, float x1, float y1, float radius, Colour c, bool rub, bool both)
        {
            const float step = std::max(1.0f, radius * camera.size * m_drawn.Scale() * 0.3f), along = std::hypot(x1 - x0, y1 - y0);
            const int n = std::max(1, int(along / step));
            for (int i = 1; i <= n; i++)
            {
                Vec at;
                if (Hit(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n, at))
                    Dab(at, radius, c, rub, both);
            }
        }
        // A picture on what is seen, its middle at (x, y), `wide` pixels across.
        void Throw(const Picture& pic, float x, float y, float wide, bool both)
        {
            if (!pic || m_depth.empty())
                return;
            const float k = pic.w / std::max(1.0f, wide), slack = camera.size * 0.012f;
            const Vec eye = Eye();
            for (int side = 0; side < (both ? 2 : 1); side++)
                for (const Run& run : m_runs)
                for (size_t i = run.first; i < run.last; i++)
                {
                    const Spot& s = m_spots[i];
                    const Vec at = side ? Vec{ s.at.x, m_middle * 2 - s.at.y, s.at.z } : s.at, n = side ? Vec{ s.n.x, -s.n.y, s.n.z } : s.n;
                    if (Dot(n, eye) < 0.05f)
                        continue;
                    const Vec p = m_drawn.Project(at);
                    const float u = (p.x - x) * k + pic.w * 0.5f, v = (p.y - y) * k + pic.h * 0.5f;
                    if (u < 0 || v < 0 || u >= pic.w || v >= pic.h)
                        continue;
                    const int ix = int(p.x), iy = int(p.y);
                    if (ix < 0 || iy < 0 || ix >= m_drawn.w || iy >= m_drawn.h || p.z < m_depth[size_t(iy) * m_drawn.w + ix] - slack * (side ? 3 : 1))
                        continue;   // behind something
                    const uint8_t* c = pic.At(int(u), int(v));
                    Lay(run.sheet, s.texel, { c[0], c[1], c[2] }, c[3] / 255.0f, false);
                }
        }

    private:
        struct Spot { uint32_t texel; Vec at, n; };   // where a texel is on the model
        struct Run { size_t first, last, sheet; Vec lo, hi; };   // of spots, and the box they are in
        std::vector<Spot> m_spots;
        std::vector<Run> m_runs;
        std::vector<Area> m_dirty;   // of each sheet
        std::vector<std::vector<Bytes>> m_undo;
        std::vector<float> m_depth;
        Camera m_drawn;   // of the last picture drawn: m_depth is its
        float m_middle = 0;

        Vec Eye() const   // towards the eye, in the model's space
        {
            const Vec a = m_drawn.Unproject({ 0, 0, 0 }), b = m_drawn.Unproject({ 0, 0, 1 });
            return { b.x - a.x, b.y - a.y, b.z - a.z };
        }
        static void Sample(const Picture& m, float u, float v, float (&to)[4])
        {
            u = (u - std::floor(u)) * m.w - 0.5f, v = (v - std::floor(v)) * m.h - 0.5f;
            const int x = int(std::floor(u)), y = int(std::floor(v));
            const float fx = u - x, fy = v - y;
            auto at = [&](int i, int j) { return m.At((i + m.w) % m.w, (j + m.h) % m.h); };
            const uint8_t *a = at(x, y), *b = at(x + 1, y), *c = at(x, y + 1), *d = at(x + 1, y + 1);
            for (int i = 0; i < 4; i++)
                to[i] = (a[i] * (1 - fx) + b[i] * fx) * (1 - fy) + (c[i] * (1 - fx) + d[i] * fx) * fy;
        }
        void Lay(size_t sheet, uint32_t texel, Colour c, float a, bool rub)
        {
            Picture& paint = sheets[sheet].paint;
            const int x = int(texel % uint32_t(paint.w)), y = int(texel / uint32_t(paint.w));
            Area& d = m_dirty[sheet];
            d = d.x1 > d.x0 ? Area{ std::min(d.x0, x), std::min(d.y0, y), std::max(d.x1, x + 1), std::max(d.y1, y + 1) } : Area{ x, y, x + 1, y + 1 };
            uint8_t* p = &paint.rgba[size_t(texel) * 4];
            if (rub)
            {
                p[3] = uint8_t(std::min(float(p[3]), 255 * (1 - a)));
                return;
            }
            const float under = p[3] / 255.0f * (1 - a), all = a + under;
            if (all <= 0.002f)
                return;
            p[0] = uint8_t((c.r * a + p[0] * under) / all + 0.5f), p[1] = uint8_t((c.g * a + p[1] * under) / all + 0.5f);
            p[2] = uint8_t((c.b * a + p[2] * under) / all + 0.5f), p[3] = uint8_t(all * 255 + 0.5f);
        }
        // Finds where each texel is on the model, and a rim of two past each piece's edge, so
        // that no old colour shines through at the seams.
        void Spread()
        {
            m_spots.clear();
            m_runs.clear();
            for (size_t sheet = 0; sheet < sheets.size(); sheet++)
            {
                if (sheets[sheet].flat)
                    continue;
                const size_t first = m_spots.size();
                Spread(int(sheet), sheets[sheet].base.w, sheets[sheet].base.h);
                for (size_t i = first; i < m_spots.size(); i += 512)
                {
                    Run run{ i, std::min(i + 512, m_spots.size()), sheet, m_spots[i].at, m_spots[i].at };
                    for (size_t k = i; k < run.last; k++)
                    {
                        const Vec& v = m_spots[k].at;
                        run.lo = { std::min(run.lo.x, v.x), std::min(run.lo.y, v.y), std::min(run.lo.z, v.z) };
                        run.hi = { std::max(run.hi.x, v.x), std::max(run.hi.y, v.y), std::max(run.hi.z, v.z) };
                    }
                    m_runs.push_back(run);
                }
            }
        }
        void Spread(int sheet, int w, int h)
        {
            std::vector<std::atomic<uint8_t>> have(size_t(w) * h);
            for (int pass = 0; pass < 2; pass++)
                for (const Part& p : parts)
                {
                    if (p.sheet != sheet)
                        continue;
                    const int n = p.tris.size() < 3000 ? 1 : std::clamp(int(std::thread::hardware_concurrency()), 1, 12);
                    std::vector<std::vector<Spot>> found(static_cast<size_t>(n));
                    std::vector<std::thread> more;
                    std::atomic<size_t> next{ 0 };   // some triangles are far larger than others
                    auto work = [&](std::vector<Spot>& spots) {
                    for (size_t first; (first = next.fetch_add(96)) < p.tris.size();)
                    for (size_t t = first; t < first + 96 && t + 2 < p.tris.size(); t += 3)
                    {
                        const Vertex &a = p.verts[p.tris[t]], &b = p.verts[p.tris[t + 1]], &c = p.verts[p.tris[t + 2]];
                        const float ax = a.u * w, ay = a.v * h, bx = b.u * w, by = b.v * h, cx = c.u * w, cy = c.v * h;
                        const float area = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay);
                        const float x0 = std::min({ ax, bx, cx }) - 2, x1 = std::max({ ax, bx, cx }) + 2, y0 = std::min({ ay, by, cy }) - 2, y1 = std::max({ ay, by, cy }) + 2;
                        if (std::abs(area) < 1e-4f || !(x1 - x0 < 2 * w) || !(y1 - y0 < 2 * h) || std::abs(x0) > 1e5f || std::abs(y0) > 1e5f)
                            continue;
                        for (int y = int(std::floor(y0)); y <= int(y1); y++)
                            for (int x = int(std::floor(x0)); x <= int(x1); x++)
                            {
                                const float px = x + 0.5f - ax, py = y + 0.5f - ay;
                                float v = (px * (cy - ay) - (cx - ax) * py) / area, u = ((bx - ax) * py - px * (by - ay)) / area, s = 1 - u - v;
                                const bool in = u >= 0 && v >= 0 && s >= 0;
                                const uint32_t texel = uint32_t(((y % h + h) % h) * w + (x % w + w) % w);
                                if (pass ? in || have[texel].load(std::memory_order_relaxed) : !in)
                                    continue;
                                if (pass)
                                {
                                    u = std::max(u, 0.0f), v = std::max(v, 0.0f), s = std::max(s, 0.0f);
                                    const float all = u + v + s;
                                    u /= all, v /= all, s /= all;
                                    if (std::hypot(ax * s + bx * v + cx * u - x - 0.5f, ay * s + by * v + cy * u - y - 0.5f) > 2)
                                        continue;
                                }
                                else
                                    have[texel].store(1, std::memory_order_relaxed);
                                spots.push_back({ texel, { a.x * s + b.x * v + c.x * u, a.y * s + b.y * v + c.y * u, a.z * s + b.z * v + c.z * u },
                                                    { a.nx * s + b.nx * v + c.nx * u, a.ny * s + b.ny * v + c.ny * u, a.nz * s + b.nz * v + c.nz * u } });
                            }
                    }
                    };
                    for (int i = 1; i < n; i++)
                        more.emplace_back(work, std::ref(found[size_t(i)]));
                    work(found[0]);
                    for (std::thread& t : more)
                        t.join();
                    for (auto& f : found)
                    {
                        m_spots.insert(m_spots.end(), f.begin(), f.end());
                        std::vector<Spot>().swap(f);
                    }
                }
        }
    };
}
