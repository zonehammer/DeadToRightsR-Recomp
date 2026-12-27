// What the editor (customise.h) can change: DTR, young DTR and the sword; which part of their
// textures is hair, skin or clothes; and what the player made of them, saved in
// <hdd>\customise. The game's own files are never changed: for each texture that is different,
// customise\game has the picture the game is to show instead (dtr_custom.cpp).
#pragma once

#include "easel.h"

#include <cstdio>
#include <set>

namespace dtr::custom
{
    // ---- Things and their looks ----
    // A look with the same key is one look: the outer dtr is one texture for both of them.
    struct Choice { const wchar_t* name; const char* key; };
    struct Thing
    {
        const wchar_t* name;
        bool weapon;
        std::vector<Choice> parts;
    };
    inline const std::vector<Thing>& Things()
    {
        static const std::vector<Thing> all = {
            { L"DTR", false, { { L"Hair", "hair" }, { L"Headband", "headband" }, { L"Skin", "skin" }, { L"Robe", "robe" }, { L"Trousers", "trousers" },
                                { L"Sandals", "sandals" }, { L"Bangles and earrings", "bangles" }, { L"Eyes", "eyes" } } },
            { L"Young DTR", false, { { L"Hair", "hair" }, { L"Skin", "young_skin" }, { L"Robe", "young_robe" }, { L"Trousers", "young_trousers" },
                                      { L"Sandals", "young_sandals" }, { L"Bangles and earrings", "young_bangles" }, { L"Eyes", "young_eyes" } } },
            { L"Sword", true, { { L"Blade", "blade" }, { L"Grip", "grip" }, { L"Guard", "guard" }, { L"Scabbard", "scabbard" }, { L"Charm", "charm" } } },
        };
        return all;
    }

    // ---- The textures ----
    // file: whose name ends so, in the level; at: where the texture starts in it. scale: how many
    // times larger ours is (not the hair: hundreds of cards share it). dyes: which looks go on which part of it (Weight).
    struct Dye { const char* key; char part; };
    struct Cloth
    {
        const char *texture, *level, *file;
        size_t at;
        int w, h, scale;
        std::vector<Dye> dyes;
    };
    inline const std::vector<Cloth>& Cloths()
    {
        static const char *intro = "levels/combatintro/combatintro", *school = "levels/school/level_school1/level_school1";
        static const std::vector<Cloth> all = {
            { "body", intro, "\\dtr\\dtr.txd.bin", 0xB0000, 2048, 2048, 1,
              { { "hair", 'h' }, { "headband", 'b' }, { "skin", 's' }, { "robe", 'r' }, { "trousers", 't' }, { "sandals", 'f' }, { "bangles", 'm' }, { "eyes", 'e' } } },
            { "young", school, "\\teenage_dtr\\teenage_dtr.txd.bin", 0, 2048, 2048, 1,
              { { "hair", 'h' }, { "young_skin", 's' }, { "young_robe", 'r' }, { "young_trousers", 't' }, { "young_sandals", 'f' }, { "young_bangles", 'm' }, { "young_eyes", 'e' } } },
            { "hair", intro, "\\dtrs_dtr.txd.bin", 0, 512, 512, 1, { { "hair", '*' } } },
            { "sword", intro, "\\katana_color.dds.raw", 0, 256, 256, 4, { { "blade", 'k' }, { "grip", 'g' }, { "guard", 'u' }, { "scabbard", 'c' } } },
            { "charm", intro, "\\fathers_charm_color.dds.raw", 0, 128, 128, 4, { { "charm", '*' } } },
            // DTR in his last fight, his headband lost: "body" but for his forehead. It gets the same paint.
            { "bare", "levels/justicearena/justicearena", "\\dtr_noheadband.txd.bin", 0xB0000, 2048, 2048, 1,
              { { "hair", 'h' }, { "skin", 's' }, { "robe", 'r' }, { "trousers", 't' }, { "sandals", 'f' }, { "bangles", 'm' }, { "eyes", 'e' } } },
        };
        return all;
    }
    // The headband's tails are cloth of one colour, no texture; what it looks like in the game
    // (the same in dtr_custom.cpp).
    constexpr Colour kTails{ 196, 196, 178 };

    // ---- What is hair, skin, clothes ----
    // Both bodies have their pieces in the same places. The places here are in 1400ths of it.
    using Shape = std::vector<std::array<float, 2>>;
    inline float Depth(const Shape& s, float x, float y)   // how far inside; below 0 outside
    {
        bool in = false;
        float least = 1e9f;
        for (size_t i = 0, j = s.size() - 1; i < s.size(); j = i++)
        {
            const float ax = s[j][0], ay = s[j][1], bx = s[i][0], by = s[i][1];
            if ((by > y) != (ay > y) && x < (ax - bx) * (y - by) / (ay - by) + bx)
                in = !in;
            const float dx = bx - ax, dy = by - ay, t = std::clamp(((x - ax) * dx + (y - ay) * dy) / std::max(1e-6f, dx * dx + dy * dy), 0.0f, 1.0f);
            least = std::min(least, std::hypot(x - ax - dx * t, y - ay - dy * t));
        }
        return in ? least : -least;
    }
    inline const Shape kBand = { { 878, 376 }, { 930, 362 }, { 1040, 362 }, { 1180, 368 }, { 1192, 400 }, { 1164, 413 }, { 1100, 419 }, { 1050, 423 }, { 990, 417 }, { 930, 408 }, { 900, 402 } };   // the headband
    // Which piece each place of the texture belongs to, 700 x 700: a letter as in Weight, 'H' for the
    // front of the head, 'E' for an eye. The pieces are found by the model's triangles that hang
    // together, and told apart by where their middles are; the space between goes to the nearest.
    constexpr int kMap = 700;
    inline Bytes Pieces(const Part& body)
    {
        struct Seed { char what; float x, y; };
        static const Seed seeds[] = {
            { 'H', 1035, 358 }, { 'h', 516, 574 }, { 'E', 85, 80 },
            { 'r', 600, 192 }, { 'r', 192, 661 }, { 'r', 96, 1049 }, { 'r', 936, 1074 }, { 'r', 439, 293 }, { 'r', 391, 244 }, { 'r', 783, 75 }, { 'r', 418, 84 },
            { 't', 501, 1060 }, { 't', 93, 379 }, { 't', 179, 378 }, { 't', 752, 698 }, { 't', 190, 442 }, { 't', 198, 319 }, { 't', 165, 319 },
            { 's', 1093, 807 }, { 's', 1155, 1272 }, { 's', 258, 231 }, { 's', 1118, 1076 }, { 's', 946, 1349 }, { 's', 285, 487 }, { 's', 348, 433 }, { 's', 1010, 1353 }, { 's', 1006, 1383 },
            { 'm', 37, 735 }, { 'f', 1341, 1229 }, { 'f', 1330, 1336 }, { 'f', 1309, 76 }, { 'f', 1337, 1077 }, { 'f', 1367, 75 }, { 'f', 1239, 1063 },
        };
        const size_t nv = body.verts.size();
        std::vector<int> up(nv);
        std::map<std::array<int, 2>, int> first;
        for (size_t i = 0; i < nv; i++)
            up[i] = first.try_emplace({ int(std::lround(body.verts[i].u * 4096)), int(std::lround(body.verts[i].v * 4096)) }, int(i)).first->second;
        auto root = [&](int i) {
            while (up[size_t(i)] != i)
                i = up[size_t(i)] = up[size_t(up[size_t(i)])];
            return i;
        };
        for (size_t t = 0; t + 2 < body.tris.size(); t += 3)
        {
            const int a = root(body.tris[t]);
            up[size_t(root(body.tris[t + 1]))] = a, up[size_t(root(body.tris[t + 2]))] = root(a);
        }
        struct Box { float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; };
        std::map<int, Box> boxes;
        for (uint16_t t : body.tris)
        {
            Box& b = boxes[root(t)];
            const Vertex& v = body.verts[t];
            b = { std::min(b.x0, v.u), std::min(b.y0, v.v), std::max(b.x1, v.u), std::max(b.y1, v.v) };
        }
        std::map<int, char> what;
        for (auto& [id, b] : boxes)
        {
            const float mx = (b.x0 + b.x1) / 2, my = (b.y0 + b.y1) / 2, x = (mx - std::floor(mx)) * 1400, y = (my - std::floor(my)) * 1400;
            float least = 14;
            for (const Seed& s : seeds)
                if (const float d = std::hypot(s.x - x, s.y - y); d < least)
                    least = d, what[id] = s.what;
            if (x < 70 && y > 690 && y < 775)   // the earrings
                what[id] = 'm';
        }
        Bytes map(size_t(kMap) * kMap);
        for (size_t t = 0; t + 2 < body.tris.size(); t += 3)
        {
            const auto it = what.find(root(body.tris[t]));
            if (it == what.end())
                continue;
            const Vertex &a = body.verts[body.tris[t]], &b = body.verts[body.tris[t + 1]], &c = body.verts[body.tris[t + 2]];
            const float ax = a.u * kMap, ay = a.v * kMap, bx = b.u * kMap, by = b.v * kMap, cx = c.u * kMap, cy = c.v * kMap;
            const float area = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay);
            if (std::abs(area) < 1e-6f)
                continue;
            for (int y = int(std::floor(std::min({ ay, by, cy }))); y <= int(std::max({ ay, by, cy })); y++)
                for (int x = int(std::floor(std::min({ ax, bx, cx }))); x <= int(std::max({ ax, bx, cx })); x++)
                {
                    const float px = float(x) + 0.5f - ax, py = float(y) + 0.5f - ay;
                    const float v = (px * (cy - ay) - (cx - ax) * py) / area, u = ((bx - ax) * py - px * (by - ay)) / area;
                    if (u >= -0.02f && v >= -0.02f && u + v <= 1.02f)
                        map[size_t((y % kMap + kMap) % kMap) * kMap + size_t((x % kMap + kMap) % kMap)] = uint8_t(it->second);
                }
        }
        std::vector<int> edge, next;
        for (int i = 0; i < kMap * kMap; i++)
            if (map[size_t(i)])
                edge.push_back(i);
        for (int step = 0; step < 40; step++, edge.swap(next))
        {
            next.clear();
            for (int i : edge)
                for (int d : { -1, 1, -kMap, kMap })
                {
                    const int to = i + d, x = i % kMap;
                    if (to < 0 || to >= kMap * kMap || (d == -1 && !x) || (d == 1 && x == kMap - 1) || map[size_t(to)])
                        continue;
                    map[size_t(to)] = map[size_t(i)];
                    next.push_back(to);
                }
        }
        return map;
    }
    // How much of the head's front is hair, by its colour: near black or greenish, where skin is brown.
    inline std::vector<float> HeadHair(const Picture& m)
    {
        std::vector<float> hair(size_t(m.w) * size_t(m.h));
        const float k = float(m.w) / 1400;
        auto round = [](float x, float y, float mx, float my, float rx, float ry) { return std::hypot((x - mx) / rx, (y - my) / ry) < 1; };
        Rows(0, int(760 * k), [&](int from, int to) {
            for (int y = from; y < to; y++)
                for (int x = int(660 * k); x < m.w; x++)
                {
                    const float px = float(x) / k, py = float(y) / k;
                    // Never the ears, nor the eyes, nose and mouth with their dark lines.
                    if (round(px, py, 772, 500, 40, 68) || round(px, py, 1318, 500, 44, 72) || (px > 940 && px < 1138 && py > 482 && py < 700) || py > 662)
                        continue;
                    const uint8_t* c = m.At(x, y);
                    const float r = c[0], g = c[1], light = r * 0.30f + g * 0.59f + c[2] * 0.11f;
                    hair[size_t(y) * size_t(m.w) + size_t(x)] = std::clamp((g + 7 - r) / 7, 0.0f, 1.0f) * std::clamp((70 - light) / 20, 0.0f, 1.0f);
                }
        });
        // Smoothed, so that single dark lines aren't.
        std::vector<float> row(hair.size());
        const int reach = std::max(1, int(2.5f * k));
        for (int pass = 0; pass < 2; pass++)
        {
            Rows(0, std::min(m.h, int(760 * k)), [&](int from, int to) {
                for (int y = from; y < to; y++)
                    for (int x = int(660 * k); x < m.w; x++)
                    {
                        float sum = 0;
                        for (int d = -reach; d <= reach; d++)
                            sum += pass ? row[size_t(std::clamp(y + d, 0, m.h - 1)) * size_t(m.w) + size_t(x)] : hair[size_t(y) * size_t(m.w) + size_t(std::clamp(x + d, 0, m.w - 1))];
                        (pass ? hair : row)[size_t(y) * size_t(m.w) + size_t(x)] = sum / float(reach * 2 + 1);
                    }
            });
        }
        for (float& h : hair)
            h = std::clamp((h - 0.35f) / 0.3f, 0.0f, 1.0f);
        return hair;
    }
    inline Bytes Weight(const std::string& texture, char part, const Picture& m, const Bytes& pieces, const std::vector<float>& head)
    {
        if (part == '*')
            return {};
        Bytes out(size_t(m.w) * size_t(m.h));
        const float k = float(m.w) / 1400;
        const bool sword = texture == "sword", band = texture == "body";
        Rows(0, m.h, [&](int from, int to) {
            for (int y = from; y < to; y++)
                for (int x = 0; x < m.w; x++)
                {
                    const float px = (float(x) + 0.5f) / k, py = (float(y) + 0.5f) / k;
                    float w = 0;
                    if (sword)   // its pieces are boxes, in 1024ths
                    {
                        const float sx = px * 1024 / 1400, sy = py * 1024 / 1400;
                        const char is = sy > 862 ? 'k' : sx > 913 ? 'c' : sx < 298 ? 'g' : 'u';
                        w = is == part ? 1.0f : 0.0f;
                    }
                    else
                    {
                        const char is = char(pieces[size_t(y) * kMap / size_t(m.h) * kMap + size_t(x) * kMap / size_t(m.w)]);
                        if (is == 'E')
                            w = part == 'e' ? std::clamp(24 - std::hypot(px - 85, py - 80), 0.0f, 1.0f) : 0;
                        else if (is != 'H')
                            w = is == part ? 1.0f : 0.0f;
                        else
                        {
                            const size_t i = size_t(y) * size_t(m.w) + size_t(x);
                            const uint8_t* c = m.At(x, y);
                            float hair = head[i], cloth = 0;
                            if (band)
                            {
                                // Its lettering stays in, the hair that hangs over its top doesn't; its red sun keeps its red.
                                const float in = std::clamp(Depth(kBand, px, py) / 2 + 0.5f, 0.0f, 1.0f), light = float(std::max({ c[0], c[1], c[2] }));
                                const float over = std::clamp((383 - py) / 6, 0.0f, 1.0f) * std::clamp((70 - light) / 30, 0.0f, 1.0f);
                                cloth = in * (1 - over);
                                hair *= 1 - cloth;
                            }
                            w = part == 'h' ? hair : part == 'b' ? cloth * (1 - std::clamp((float(c[0]) - float(c[1]) - 45) / 30, 0.0f, 1.0f)) : part == 's' ? (1 - hair) * (1 - cloth) : 0;
                        }
                    }
                    out[size_t(y) * size_t(m.w) + size_t(x)] = uint8_t(w * 255 + 0.5f);
                }
        });
        return out;
    }

    // ---- From the disc ----
    class Disc
    {
    public:
        Disc() = default;
        explicit Disc(fs::path extracted) : m_root(std::move(extracted)) {}
        const Bytes& File(const std::string& level, const std::string& end, size_t from = 0, size_t most = ~size_t(0))
        {
            return Keep(end + "+" + std::to_string(from), level, [&](Level& l) { return l.Get(end, from, most); });
        }
        const Bytes& Object(const std::string& level, const std::string& name)
        {
            return Keep("obj " + name, level, [&](Level& l) { return l.Object(name); });
        }
        Picture Texture(const Cloth& c)
        {
            const size_t size = size_t(c.w) * size_t(c.h) / 2;
            const Bytes& b = File(c.level, c.file, c.at, size);
            return b.size() == size ? Decode(b.data(), size, c.w, c.h) : Picture();
        }
        uint64_t Print(const Cloth& c)   // as in dtr_custom.cpp
        {
            const Bytes& b = File(c.level, c.file, c.at, size_t(c.w) * size_t(c.h) / 2);
            uint64_t h = 0xcbf29ce484222325ull;
            for (size_t from : { size_t(0), b.size() / 32 * 9 })
                for (size_t i = from; i < from + 4096 && i < b.size(); i++)
                    h = (h ^ b[i]) * 0x100000001b3ull;
            return h;
        }
        bool Model(const std::string& level, const std::string& name, uint32_t pieces, int sheet, Part& out)
        {
            return LoadPart(Object(level, name), File(level, "\\" + name + ".vib.bin"), pieces, sheet, out);
        }
        // DTR (or as a boy) without his outer hair.
        bool Body(bool young, Part& out)
        {
            const Cloth& c = Cloths()[young ? 1 : 0];   // without the inside of his mouth
            return Model(c.level, young ? "teenage_dtr" : "dtr", young ? 0b1011 : 0b110, 0, out);
        }

    private:
        const Bytes& Keep(const std::string& key, const std::string& level, const std::function<Bytes(Level&)>& read)
        {
            const auto at = m_files.find(level + key);
            if (at != m_files.end())
                return at->second;
            if (m_open != level && !m_root.empty())
                m_level = {}, m_level.Open(m_root / "xbox2" / fs::path(level)), m_open = level;
            return m_files[level + key] = read(m_level);
        }
        fs::path m_root;
        std::string m_open;   // the last level read stays unpacked
        Level m_level;
        std::map<std::string, Bytes> m_files;
    };

    // ---- What the player made ----
    //   customise\looks.txt            a line for each look: key = RRGGBB strength brightness
    //   customise\paint\<texture>      "AFPAINT1", width, height (4 bytes each), the layer (a zlib stream)
    //   customise\game\<texture>.look  for the game: see Bake; tails.txt: the headband's tails
    class Wardrobe
    {
    public:
        std::map<std::string, Look> looks;
        std::map<std::string, Picture> paint;

        Wardrobe() = default;
        explicit Wardrobe(fs::path folder) : m_folder(std::move(folder)) {}
        const fs::path& Folder() const { return m_folder; }
        void Load()
        {
            looks.clear(), paint.clear();
            std::ifstream in(m_folder / "looks.txt");
            for (std::string line; std::getline(in, line);)
            {
                char key[64];
                unsigned rgb = 0;
                int strength = 0, bright = 100;
                if (std::sscanf(line.c_str(), "%63s = %x %d %d", key, &rgb, &strength, &bright) == 4)
                    looks[key] = { { uint8_t(rgb >> 16), uint8_t(rgb >> 8), uint8_t(rgb) }, std::clamp(strength, 0, 100), std::clamp(bright, 30, 200) };
            }
            for (const Cloth& c : Cloths())
            {
                const Bytes b = ReadFile(m_folder / "paint" / c.texture);
                Bytes raw;
                if (b.size() < 20 || std::memcmp(b.data(), "AFPAINT1", 8))
                    continue;
                Picture p(int(std::min(U32(&b[8]), 4096u)), int(std::min(U32(&b[12]), 4096u)));
                if (zip::Inflate(&b[16], b.size() - 16, raw, p.rgba.size()) && raw.size() == p.rgba.size())
                    p.rgba = std::move(raw), paint[c.texture] = std::move(p);
            }
        }
        // Keeps it, and makes the pictures for the game. progress: how many of how many are done.
        // What went wrong, or nothing.
        std::string Save(Disc& disc, const std::function<void(int, int)>& progress = {})
        {
            std::string text = "# Dead to Rights Retribution Recomp: the colours chosen in the launcher (Customise)\n";
            for (auto& [key, l] : looks)
                if (!l.Plain())
                {
                    char line[128];
                    std::snprintf(line, sizeof(line), "%s = %02X%02X%02X %d %d\n", key.c_str(), l.tint.r, l.tint.g, l.tint.b, l.strength, l.brightness);
                    text += line;
                }
            if (!WriteFile(m_folder / "looks.txt", Bytes(text.begin(), text.end())))
                return "the folder game\\hdd\\customise can't be written";
            std::error_code ec;
            int done = 0;
            std::string wrong;
            const fs::path tails = m_folder / "game" / "tails.txt";
            if (looks["headband"].Plain())
                fs::remove(tails, ec);
            else
            {
                const Sheet s = TailSheet(0, { looks["headband"] });
                char line[16];
                std::snprintf(line, sizeof(line), "%02X%02X%02X\n", s.colours.rgba[0], s.colours.rgba[1], s.colours.rgba[2]);
                if (!WriteFile(tails, Bytes(line, line + std::strlen(line))))
                    wrong = "the headband's colour can't be written";
            }
            for (const Cloth& c : Cloths())
            {
                if (progress)
                    progress(done++, int(Cloths().size()));
                const bool bare = !std::strcmp(c.texture, "bare");
                Picture under;
                auto at = paint.find(bare ? "body" : c.texture);
                const bool painted = at != paint.end() && HasPaint(at->second);
                if (painted && bare)   // not what is on the headband
                {
                    under = at->second;
                    for (int y = 0; y < under.h; y++)
                        for (int x = 0; x < under.w; x++)
                            if (Depth(kBand, (float(x) + 0.5f) * 1400 / float(under.w), (float(y) + 0.5f) * 1400 / float(under.h)) > 0)
                                under.At(x, y)[3] = 0;
                }
                const fs::path layer = m_folder / "paint" / c.texture, made = m_folder / "game" / (std::string(c.texture) + ".look");
                if (painted && !bare)
                {
                    zip::Writer w;
                    w.out.assign({ 'A', 'F', 'P', 'A', 'I', 'N', 'T', '1' });
                    Put(w.out, uint32_t(at->second.w)), Put(w.out, uint32_t(at->second.h));
                    w.out.insert(w.out.end(), { 0x78, 0xDA });
                    zip::Compress(at->second.rgba, w);
                    w.Bits(3, 3), w.Bits(0, 7), w.Align();
                    w.out.insert(w.out.end(), 4, 0);   // no checksum: only Inflate above reads it
                    if (!WriteFile(layer, w.out))
                        wrong = "the paint can't be written";
                }
                else if (!bare)
                    fs::remove(layer, ec);
                bool dyed = false;
                for (const Dye& d : c.dyes)
                    dyed = dyed || !looks[d.key].Plain();
                if (!painted && !dyed)
                {
                    fs::remove(made, ec);
                    continue;
                }
                if (std::string s = Bake(disc, c, bare && painted ? &under : painted ? &at->second : nullptr, made); !s.empty())
                    wrong = s;
            }
            return wrong;
        }
        void Remove()
        {
            std::error_code ec;
            for (const Cloth& c : Cloths())
                fs::remove(m_folder / "paint" / c.texture, ec), fs::remove(m_folder / "game" / (std::string(c.texture) + ".look"), ec);
            fs::remove(m_folder / "game" / "tails.txt", ec);
            fs::remove(m_folder / "looks.txt", ec);
            for (const char* sub : { "paint", "game" })   // only if nothing else is in them
                fs::remove(m_folder / sub, ec);
            fs::remove(m_folder, ec);
            looks.clear(), paint.clear();
        }
        static bool HasPaint(const Picture& p)
        {
            for (size_t i = 3; i < p.rgba.size(); i += 4)
                if (p.rgba[i])
                    return true;
            return false;
        }
        // body: the model it is for (only the two bodies need it).
        static Sheet MakeSheet(const Cloth& cloth, const Picture& own, const Part& body, const std::vector<std::string>& keys)
        {
            Sheet s;
            s.base = Larger(own, cloth.scale);
            const bool person = cloth.w == 2048;
            const Bytes pieces = person ? Pieces(body) : Bytes();
            const std::vector<float> head = person ? HeadHair(s.base) : std::vector<float>();
            s.whites.assign(size_t(s.base.w) * size_t(s.base.h), 200);
            for (const Dye& d : cloth.dyes)
            {
                const auto at = std::find(keys.begin(), keys.end(), d.key);
                if (at == keys.end())
                    continue;
                Coat c;
                c.look = int(at - keys.begin()), c.weight = Weight(cloth.texture, d.part, s.base, pieces, head), c.white = White(s.base, c.weight);
                c.least = !std::strcmp(d.key, "hair") ? 0.6f : d.part == 'e' ? 0.5f : 0.0f;
                for (size_t i = 0; i < s.whites.size(); i++)
                    if (c.weight.empty() || c.weight[i] > 127)
                        s.whites[i] = uint8_t(c.white);
                s.coats.push_back(std::move(c));
            }
            return s;
        }
        static Sheet TailSheet(int look, const std::vector<Look>& looks)
        {
            Sheet s;
            s.base = Picture(8, 8), s.paint = Picture(8, 8), s.flat = true;
            for (size_t i = 0; i < s.base.rgba.size(); i += 4)
                s.base.rgba[i] = kTails.r, s.base.rgba[i + 1] = kTails.g, s.base.rgba[i + 2] = kTails.b, s.base.rgba[i + 3] = 255;
            Coat c;
            c.look = look, c.white = White(s.base, {});
            s.coats.push_back(c);
            Mix(s.base, s.paint, s.coats, looks, s.whites, s.colours);
            return s;
        }

    private:
        static void Put(Bytes& b, uint32_t v) { b.insert(b.end(), { uint8_t(v >> 24), uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v) }); }
        // For the game: "AFLOOK2\0", the fingerprint of the game's own texture (8 bytes), its width and
        // height, how many times larger this is (4 bytes each, all big-endian), then the picture, RGBA.
        std::string Bake(Disc& disc, const Cloth& cloth, const Picture* layer, const fs::path& to)
        {
            const Picture own = disc.Texture(cloth);
            Part body;
            if (!own || (cloth.w == 2048 && !disc.Body(cloth.texture == std::string("young"), body)))
                return std::string("the game's texture ") + cloth.texture + " can't be read";
            std::vector<std::string> keys;
            std::vector<Look> list;
            for (const Dye& d : cloth.dyes)
                keys.push_back(d.key), list.push_back(looks[d.key]);
            const Sheet s = MakeSheet(cloth, own, body, keys);
            const Picture none = layer ? Picture() : Picture(s.base.w, s.base.h);
            if (layer && (layer->w != s.base.w || layer->h != s.base.h))
                return std::string("the paint isn't for this ") + cloth.texture;
            Picture now;
            Mix(s.base, layer ? *layer : none, s.coats, list, s.whites, now);
            Bytes out{ 'A', 'F', 'L', 'O', 'O', 'K', '2', 0 };
            const uint64_t print = disc.Print(cloth);
            Put(out, uint32_t(print >> 32)), Put(out, uint32_t(print)), Put(out, uint32_t(cloth.w)), Put(out, uint32_t(cloth.h)), Put(out, uint32_t(cloth.scale));
            out.insert(out.end(), now.rgba.begin(), now.rgba.end());
            return WriteFile(to, out) ? std::string() : std::string("the folder game\\hdd\\customise can't be written");
        }
        fs::path m_folder;
    };

    // ---- A thing, ready for the easel ----
    // textures: the name of each sheet, empty for one that isn't a texture.
    inline bool LoadThing(Disc& disc, int thing, Wardrobe& wardrobe, const std::vector<std::string>& keys, const std::vector<Look>& looks, std::vector<Part>& parts,
                          std::vector<Sheet>& sheets, std::vector<std::string>& textures)
    {
        parts.clear(), sheets.clear(), textures.clear();
        const auto& cloths = Cloths();
        auto add = [&](const Cloth& c, const Part& body) {
            const Picture own = disc.Texture(c);
            if (!own)
                return false;
            sheets.push_back(Wardrobe::MakeSheet(c, own, body, keys));
            if (const Picture& p = wardrobe.paint[c.texture]; p.w == sheets.back().base.w && p.h == sheets.back().base.h)
                sheets.back().paint = p;
            textures.push_back(c.texture);
            return true;
        };
        if (thing == 2)
        {
            Part sword, charm, scabbard;
            if (!disc.Model(cloths[3].level, "dtr_katana", 1, 0, sword) || !disc.Model(cloths[3].level, "dtr_katana", 2, 1, charm) ||
                !disc.Model(cloths[3].level, "dtr_saya", 1, 0, scabbard) || !add(cloths[3], sword) || !add(cloths[4], charm))
                return false;
            // Side on: the sword, its scabbard under it with the same bend, and the charm, which
            // hangs on a string, near them and larger.
            for (Vertex& v : scabbard.verts)
                v.y = -v.y, v.z = -v.z - 0.16f;
            float mid[3] = {}, all = 0;
            for (uint16_t t : charm.tris)
                mid[0] += charm.verts[t].x, mid[1] += charm.verts[t].y, mid[2] += charm.verts[t].z, all++;
            for (Vertex& v : charm.verts)
                v.x = (v.x - mid[0] / all) * 3 + 0.12f, v.y = (v.y - mid[1] / all) * 3, v.z = (v.z - mid[2] / all) * 3 - 0.24f;
            parts = { std::move(sword), std::move(charm), std::move(scabbard) };
            for (Part& p : parts)
                for (Vertex& v : p.verts)
                    std::swap(v.x, v.y), v.x = -v.x;
        }
        else
        {
            Part body, hair;
            if (!disc.Body(thing == 1, body) || !disc.Model(cloths[2].level, "dtrs_dtr", 1, 1, hair) || !add(cloths[size_t(thing)], body) || !add(cloths[2], body))
                return false;
            // On his head: its own x is forward, y up. In its file it leans to one side; the game's
            // physics hold it up.
            const float lean = -0.56f, c = std::cos(lean), s = std::sin(lean);
            for (Vertex& v : hair.verts)
            {
                const float up = v.z - 0.12f, side = -v.x;
                v.x = v.y - 0.043f, v.y = up * s + side * c, v.z = 1.856f + up * c - side * s;
            }
            parts = { std::move(body), std::move(hair) };
            if (thing == 0)   // the tails of the headband, hanging down his back
            {
                Part tails;
                tails.sheet = 2;
                for (int side = -1; side <= 1; side += 2)
                    for (int i = 0; i <= 12; i++)
                    {
                        const float t = float(i) / 12, bend = std::sin(t * 5 + float(side)) * 0.018f;
                        for (int edge = 0; edge < 2; edge++)
                            tails.verts.push_back({ 0.5f, 0.5f, -0.175f - 0.16f * std::sqrt(t) + bend, float(side) * (0.02f + 0.05f * t) + (float(edge) - 0.5f) * 0.024f, 1.80f - 0.50f * t - 0.012f * float(edge) });
                        if (i)
                        {
                            const uint16_t n = uint16_t(tails.verts.size() - 4);
                            tails.tris.insert(tails.tris.end(), { n, uint16_t(n + 1), uint16_t(n + 2), uint16_t(n + 1), uint16_t(n + 3), uint16_t(n + 2) });
                        }
                    }
                parts.push_back(std::move(tails));
                sheets.push_back(Wardrobe::TailSheet(1, looks));
                textures.push_back("");
            }
        }
        for (Part& p : parts)
            Face(p);
        return true;
    }
}
