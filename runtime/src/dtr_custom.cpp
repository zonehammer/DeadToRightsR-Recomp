// The edited look: what the player made of DTR in the launcher (launcher/customise.h).
//
// The game's files stay as they are. The launcher saves <hdd>\customise\game\*.look, one for
// each texture that is different: "AFLOOK2\0", the fingerprint of the game's own texture (FNV-1a
// of the 4 KB in memory at its start, then of the 4 KB from 9/32 of it on: DTR with and without
// his headband start the same; 8 bytes), its width and height, how many times larger ours is
// (4 bytes each, all big-endian), then ours: RGBA, 4 bytes a pixel. When the game shows a texture
// with that fingerprint, ours is shown in its place. It is the same data in every level.
//
// The tails of the headband are cloth the game makes itself (class dtr::Headband), all in one
// colour. sub_8265F388 draws them, and nothing else, with a block of shader values it fills in the
// first time; the colour is in it. Ours is in customise\game\tails.txt: RRGGBB.
#include "game.h"

#if GAME_AFRO
#include "dtr_custom.h"
#include "log.h"
#include "options.h"
#include "prompt_art.h"

#include "ppc_context.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>

extern "C" void __imp__sub_8265F388(PPCContext& ctx, uint8_t* base);

namespace
{
    // The tails' shader values, whether they are filled in (bit 0), and the colour in them: three
    // floats. The game's own looks like kTailsLook does in the launcher.
    constexpr uint32_t kTailsBlock = 0x82A9F460, kTailsFilled = 0x82A9F450, kTailsColour = kTailsBlock + 100;
    constexpr float kTailsOwn[3] = { 0.385f, 0.385f, 0.35f }, kTailsLook[3] = { 196, 196, 178 };   // as launcher/wardrobe.h

    struct Look
    {
        std::string name;
        uint64_t print = 0;
        uint32_t w = 0, h = 0, scale = 1;
        std::vector<uint8_t> rgba;
        std::atomic<int> said{ 0 };   // bit 0: shown, bit 1: the game's own shown
    };
    std::vector<std::unique_ptr<Look>> s_looks;
    std::atomic<uint32_t> s_tails{ 0 };

    uint32_t U32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
    uint64_t Print(const uint8_t* p, size_t size)
    {
        uint64_t h = 0xcbf29ce484222325ull;
        for (size_t from : { size_t(0), size / 32 * 9 })
            for (size_t i = from; i < from + 4096 && i < size; i++)
                h = (h ^ p[i]) * 0x100000001b3ull;
        return h;
    }
    // Where block (x, y) of a tiled DXT1 texture is, in bytes. pitch: in blocks.
    uint32_t Tiled(uint32_t x, uint32_t y, uint32_t pitch)
    {
        const uint32_t macro = ((x >> 5) + (y >> 5) * (pitch >> 5)) << 10;
        const uint32_t micro = ((x & 7) + ((y & 14) << 2)) << 3;
        const uint32_t o = macro + ((micro & ~15u) << 1) + (micro & 15) + ((y & 1) << 4);
        return ((o & ~511u) << 3) + ((y & 16) << 7) + ((o & 448) << 2) + ((((y & 8) >> 2) + (x >> 3)) & 3) * 64 + (o & 63);
    }
    // The texture as the game has it, each pixel `scale` times across and down (smoothly).
    void Own(const Look& look, uint32_t pitch, const uint8_t* data, std::vector<uint8_t>& out)
    {
        const uint32_t bw = look.w / 4, bh = look.h / 4;
        std::vector<uint8_t> lin(size_t(bw) * bh * 8);
        for (uint32_t y = 0; y < bh; y++)
            for (uint32_t x = 0; x < bw; x++)
                std::memcpy(&lin[(size_t(y) * bw + x) * 8], data + Tiled(x, y, pitch), 8);
        std::vector<dtr::prompt_art::Rgba> px(size_t(look.w) * look.h);
        dtr::prompt_art::DecodeDxt1(lin.data(), int(look.w), int(look.h), px.data());
        const int w = int(look.w), h = int(look.h), k = int(look.scale);
        out.resize(size_t(w * k) * size_t(h * k) * 4);
        if (k == 1)
        {
            std::memcpy(out.data(), px.data(), out.size());
            return;
        }
        const uint8_t* src = reinterpret_cast<const uint8_t*>(px.data());
        for (int y = 0; y < h * k; y++)
        {
            const float v = (float(y) + 0.5f) / float(k) - 0.5f;
            const int y0 = std::clamp(int(std::floor(v)), 0, h - 1), y1 = std::min(y0 + 1, h - 1);
            const float fy = std::clamp(v - float(y0), 0.0f, 1.0f);
            for (int x = 0; x < w * k; x++)
            {
                const float u = (float(x) + 0.5f) / float(k) - 0.5f;
                const int x0 = std::clamp(int(std::floor(u)), 0, w - 1), x1 = std::min(x0 + 1, w - 1);
                const float fx = std::clamp(u - float(x0), 0.0f, 1.0f);
                uint8_t* to = &out[(size_t(y) * size_t(w * k) + size_t(x)) * 4];
                for (int i = 0; i < 4; i++)
                {
                    auto at = [&](int a, int b) { return float(src[(size_t(b) * size_t(w) + size_t(a)) * 4 + size_t(i)]); };
                    to[i] = uint8_t((at(x0, y0) * (1 - fx) + at(x1, y0) * fx) * (1 - fy) + (at(x0, y1) * (1 - fx) + at(x1, y1) * fx) * fy + 0.5f);
                }
            }
        }
    }

}

namespace xe::gpu { extern std::atomic<const uint8_t*> dtr_black_hair; }   // command_processor.cc

namespace dtr::custom
{
    // The hair in close views is black whatever its texture is, unless the renderer is told.
    void Hair(const uint8_t* data, bool ours)
    {
        if (ours)
            xe::gpu::dtr_black_hair = data;
        else if (xe::gpu::dtr_black_hair == data)
            xe::gpu::dtr_black_hair = nullptr;
    }

    bool Any() { return !s_looks.empty() || s_tails.load() != 0; }

    void Load(const std::filesystem::path& hddDir)
    {
        if (std::getenv("DTR_NO_CUSTOM_LOOK"))
            return;
        const std::filesystem::path dir = hddDir / "customise" / "game";
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
        {
            if (entry.path().extension() != ".look")
                continue;
            std::ifstream in(entry.path(), std::ios::binary);
            uint8_t head[28];
            if (!in.read(reinterpret_cast<char*>(head), sizeof(head)) || std::memcmp(head, "AFLOOK2", 8))
                continue;
            auto look = std::make_unique<Look>();
            look->name = entry.path().stem().string();
            look->print = uint64_t(U32(head + 8)) << 32 | U32(head + 12);
            look->w = U32(head + 16), look->h = U32(head + 20), look->scale = U32(head + 24);
            if (!look->w || !look->h || look->w > 4096 || look->h > 4096 || look->w % 4 || look->h % 4 || !look->scale || look->scale > 8 ||
                look->w * look->scale > 8192 || look->h * look->scale > 8192)
                continue;
            look->rgba.resize(size_t(look->w) * look->h * look->scale * look->scale * 4);
            if (!in.read(reinterpret_cast<char*>(look->rgba.data()), std::streamsize(look->rgba.size())))
            {
                Log("Edited look: %s is cut short, not used", look->name.c_str());
                continue;
            }
            s_looks.push_back(std::move(look));
        }
        std::ifstream tails(dir / "tails.txt");
        std::string text;
        unsigned rgb = 0;
        if (tails >> text && std::sscanf(text.c_str(), "%6x", &rgb) == 1)
            s_tails = 0xFF000000u | rgb;
        if (Any())
            Log("Edited look: %zu textures%s, %s", s_looks.size(), s_tails.load() ? " and the headband's tails" : "", options::CustomLook() ? "on" : "off");
    }

    bool Replace(uint32_t format, uint32_t w, uint32_t h, bool tiled, uint32_t pitch, const uint8_t* data,
                 uint32_t& scale, std::vector<uint8_t>* rgba)
    {
        if (format != 18 || !tiled || !data)
            return false;
        Look* size = nullptr;   // one of this size, for a place that had an edited one before
        for (auto& look : s_looks)
        {
            if (look->w != w || look->h != h)
                continue;
            size = look.get();
            if (Print(data, size_t(w) * h / 2) != look->print)
                continue;
            if (!rgba)
            {
                scale = look->scale;
                return true;
            }
            if (look->scale != scale)
                break;
            const bool on = options::CustomLook();
            Hair(data, on && look->name == "hair");
            if (on)
                *rgba = look->rgba;
            else
                Own(*look, pitch, data, *rgba);
            if (const int bit = on ? 1 : 2; !(look->said.fetch_or(bit) & bit))
                Log("Edited look: %s, %s", look->name.c_str(), on ? "yours" : "the game's own");
            return true;
        }
        if (!rgba || !size)
            return false;
        Hair(data, false);
        Look other;   // something else is there now
        other.w = w, other.h = h, other.scale = scale;
        Own(other, pitch, data, *rgba);
        return true;
    }
}

// Drawing the tails.
PPC_FUNC(sub_8265F388)
{
    const uint32_t ours = s_tails.load(std::memory_order_relaxed);
    if (ours && (PPC_LOAD_U32(kTailsFilled) & 1))
    {
        const bool on = dtr::options::CustomLook();
        for (uint32_t i = 0; i < 3; i++)
        {
            const float v = on ? kTailsOwn[i] / kTailsLook[i] * float(ours >> (16 - i * 8) & 255) : kTailsOwn[i];
            uint32_t u;
            std::memcpy(&u, &v, 4);
            PPC_STORE_U32(kTailsColour + i * 4, u);
        }
    }
    __imp__sub_8265F388(ctx, base);
}
#endif
