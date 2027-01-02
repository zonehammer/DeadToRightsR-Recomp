// The picture on its way to the screen: colours, screen filters, anti-aliasing and scaling; and the HUD's place in the
// ultrawide picture.
#include "render.h"

#include "game.h"
#include "menu_art.h"
#include "options.h"
#include "renderer.h"

#include "app/app.h"
#include "gpu/shader_object.h"

#include "gpu/hooks_common.h"
#include "gpu/render_hooks.h"
#include "gpu/shader_object.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <set>
#include <string>

namespace dtr::render
{
    bool IsHud(uint64_t shader)
    {
        return shader == 0x08D1411E24E4EDFBull || shader == 0x6B3DFD86B1D084CBull;
    }

    namespace
    {
        using namespace gpu;

        const char* Text(const char* name) { return reinterpret_cast<const char*>(menu_art::Find(name)->data); }

        class Hooks final : public RenderHooks
        {
        public:
            bool OnDraws() const override { return false; }
            void Reset(RenderContext&) override
            {
                for (Picture*& p : made_)
                    p = nullptr;
            }

            Picture* Frame(RenderContext& ctx, Picture* front) override
            {
                if (!front)
                    return nullptr;
                Picture* now = front;
                const int aa = options::Antialiasing();
                const bool colours = options::Brightness() || options::Contrast() != 100 || options::Gamma() != 100 ||
                                     options::Saturation() != 100 || (options::ScreenFilter() && options::ScreenFilterStrength());
                if (colours || aa)   // (also the brightness FXAA looks at)
                {
                    struct { float size[2], brightness, contrast, gammaInv, saturation; uint32_t filter, frame; float strength; uint32_t swapped; } c{
                        { float(now->w), float(now->h) }, options::Brightness() / 100.0f, options::Contrast() / 100.0f, 100.0f / float(options::Gamma()),
                        options::Saturation() / 100.0f, uint32_t(options::ScreenFilter()), uint32_t(ctx.Presents()), options::ScreenFilterStrength() / 100.0f,
                        g_front_swizzle == 2 };
                    now = Pass(ctx, kColour, Text("colour"), "colour_main", { now }, &c, sizeof(c), now->w, now->h);
                }
                if (now && (aa == 1 || aa == 2))
                {
                    static const std::string s_source[2] = { std::string("#define EXTREME 0\n") + Text("fxaa"), std::string("#define EXTREME 1\n") + Text("fxaa") };
                    const float c[2] = { 1.0f / now->w, 1.0f / now->h };
                    now = Pass(ctx, kSmooth, s_source[aa - 1].c_str(), "fxaa_main", { now }, c, sizeof(c), now->w, now->h);
                }
                else if (now && aa == 3)
                    now = Smaa(ctx, now);
                if (now)
                    now = Scaled(ctx, now);
                if (!now && !failed_)
                {
                    failed_ = true;
                    Log("Picture options: a pass didn't work, the picture is shown as it is");
                }
                else if (now && !said_)
                {
                    said_ = true;
                    Log("Picture options: %ux%u shown at %ux%u (anti-aliasing %d, scaling %d, red from %u)", front->w, front->h, now->w, now->h, aa, options::Filter(), g_front_swizzle);
                }
                return now;
            }

        private:
            enum Role { kColour, kSmooth, kEdges, kWeights, kArea, kSearch, kStretch, kStretch2, kSharp, kRoles };

            Picture* Make(RenderContext& ctx, Role role, uint32_t w, uint32_t h, DXGI_FORMAT format, const void* pixels = nullptr, uint32_t pitch = 0)
            {
                Picture*& p = made_[role];
                if (p && (p->w != w || p->h != h))
                {
                    ctx.ReleasePicture(p);
                    p = nullptr;
                }
                if (!p)
                    p = ctx.MakePicture(w, h, format, pixels, pitch);
                return p;
            }
            Picture* Pass(RenderContext& ctx, Role role, const char* hlsl, const char* entry, std::initializer_list<const Picture*> in, const void* constants, size_t bytes,
                          uint32_t w, uint32_t h, DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM)
            {
                Picture* out = Make(ctx, role, w, h, format);
                if (!out)
                    return nullptr;
                PassInfo p;
                p.hlsl = hlsl;
                p.ps = entry;
                std::copy(in.begin(), in.end(), p.in);
                p.constants = constants;
                p.bytes = bytes;
                return ctx.RunPass(p, *out) ? out : nullptr;
            }

            Picture* Smaa(RenderContext& ctx, Picture* from)
            {
                const uint32_t w = from->w, h = from->h;
                const float metrics[4] = { 1.0f / w, 1.0f / h, float(w), float(h) };
                Picture* area = Make(ctx, kArea, 160, 560, DXGI_FORMAT_R8G8_UNORM, menu_art::Find("smaa_area")->data, 160 * 2);
                Picture* search = Make(ctx, kSearch, 64, 16, DXGI_FORMAT_R8_UNORM, menu_art::Find("smaa_search")->data, 64);
                if (!area || !search)
                    return nullptr;
                Picture* edges = Pass(ctx, kEdges, Text("smaa"), "edges_main", { from }, metrics, sizeof(metrics), w, h, DXGI_FORMAT_R8G8_UNORM);
                Picture* weights = edges ? Pass(ctx, kWeights, Text("smaa"), "weights_main", { edges, area, search }, metrics, sizeof(metrics), w, h) : nullptr;
                return weights ? Pass(ctx, kSmooth, Text("smaa"), "blend_main", { from, weights }, metrics, sizeof(metrics), w, h) : nullptr;
            }

            // To the size it is shown at, where the last step only copies it.
            Picture* Scaled(RenderContext& ctx, Picture* from)
            {
                const int filter = options::Filter();
                RECT r{};
                HWND window = static_cast<HWND>(app::Window());
                if (!filter || !window || !GetClientRect(window, &r) || r.right < 16 || r.bottom < 16)
                    return from;
                const float shape = app::FrameAspect(), wide = std::min(float(r.right), float(r.bottom) * shape);
                const uint32_t w = std::max(16u, uint32_t(std::lround(wide))), h = std::max(16u, uint32_t(std::lround(wide / shape)));
                struct { float in[2], out[2], sharp; } c{};
                auto sizes = [&](const Picture* p, uint32_t ow, uint32_t oh) { c = { { float(p->w), float(p->h) }, { float(ow), float(oh) }, 0 }; };
                const bool larger = w > from->w || h > from->h;
                if (filter == 3 && larger)   // NVIDIA Image Scaling: up to twice
                {
                    const uint32_t ow = std::min(w, from->w * 2), oh = std::min(h, from->h * 2);
                    const float n[3] = { float(from->w) / ow, float(from->h) / oh, options::Sharpness() / 100.0f };
                    return Pass(ctx, kSharp, Text("nis"), "nis_main", { from }, n, sizeof(n), ow, oh);
                }
                Role role = kStretch;
                if (filter == 2 && larger)   // AMD FSR 1: up to twice at a time
                    for (; from && (from->w < w || from->h < h); role = role == kStretch ? kStretch2 : kStretch)
                    {
                        const uint32_t ow = std::min(w, from->w * 2), oh = std::min(h, from->h * 2);
                        sizes(from, ow, oh);
                        from = Pass(ctx, role, Text("scale"), "easu_main", { from }, &c, sizeof(c), ow, oh);
                    }
                else if (from->w != w || from->h != h)
                {
                    sizes(from, w, h);
                    from = Pass(ctx, role, Text("scale"), "linear_main", { from }, &c, sizeof(c), w, h);
                }
                if (!from)
                    return nullptr;
                sizes(from, from->w, from->h);
                const bool fsr = filter == 2 && larger;
                c.sharp = fsr ? std::exp2(-0.2f) : -1.0f / 8;
                return Pass(ctx, kSharp, Text("scale"), fsr ? "rcas_main" : "cas_main", { from }, &c, sizeof(c), from->w, from->h);
            }

            Picture* made_[kRoles] = {};
            bool failed_ = false, said_ = false;
        };

        uint32_t Be(const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return __builtin_bswap32(v); }
        float BeF(const uint8_t* p) { const uint32_t v = Be(p); float f; std::memcpy(&f, &v, 4); return f; }

        // The game draws its menus and HUD with two vertex shaders and a matrix in c0 to c3, 1280 units across. In the
        // ultrawide picture each of them is made narrower round the middle, so that it keeps its shape and its place in
        // the middle 16:9. Not a layer that covers the whole picture: the dark behind a menu, a fade, an effect.
        const uint8_t* NarrowHud(const State& s, const uint8_t* floats)
        {
            const float wide = renderer::PictureWide();
            static const bool s_show = std::getenv("DTRX_HUD") != nullptr;
            if ((wide < 1.01f && !s_show) || !g_draw_args || g_draw_args->indices || (s.Reg(kRbSurfaceInfo) & 0x3FFF) != 1280)
                return floats;
            const DrawArgs& a = *g_draw_args;
            if (Be(floats + 48) || Be(floats + 52) || Be(floats + 56) || Be(floats + 60) != 0x3F800000)
                return floats;
            if (s_show)
            {
                static std::mutex s_lock;
                static std::set<uint64_t> s_seen;
                std::lock_guard lock(s_lock);
                if (s_seen.insert(s.vs->hash ^ a.count).second)
                    Log("HUD? vertex shader %016llX, %zu words, %u vertices, kind %u, c0 %g %g %g %g", (unsigned long long)s.vs->hash, s.vs->code.size(), a.count, a.prim,
                        BeF(floats), BeF(floats + 4), BeF(floats + 8), BeF(floats + 12));
                if (wide < 1.01f)
                    return floats;
            }
            if (!IsHud(s.vs->hash))
                return floats;
            if ((a.count <= 4 || a.count == 16) && a.streams && a.streams[0].data)
            {
                const StreamFetch& f = a.streams[0];
                float lo = 1e9f, hi = -1e9f;
                for (uint32_t i = 0; i < a.count; i++)
                {
                    const uint64_t at = uint64_t(f.first) + uint64_t(a.start + i) * f.fetch.stride + f.fetch.address;
                    if (f.fetch.stride < 12 || at + 12 > f.size)
                    {
                        lo = 0;
                        break;
                    }
                    float x = BeF(floats + 12);
                    for (uint32_t k = 0; k < 3; k++)
                        x += BeF(f.data + at + k * 4) * BeF(floats + k * 4);
                    lo = std::min(lo, x), hi = std::max(hi, x);
                    if (s_show && a.count == 16)
                    {
                        static std::atomic<int> s_points{ 0 };
                        if (s_points++ < 32)
                            Log("HUD point: %g (%g %g %g)", x, BeF(f.data + at), BeF(f.data + at + 4), BeF(f.data + at + 8));
                    }
                }
                if (s_show)
                {
                    static std::atomic<int> s_said{ 0 };
                    if (s_said++ < 60)
                        Log("HUD quad: %u vertices, x %g to %g (stride %u, first %u, size %u, address %u, start %u)", a.count, lo, hi, f.fetch.stride, f.first, f.size, f.fetch.address, a.start);
                }
                if (lo <= -0.99f && hi >= 0.99f)
                    return floats;
            }
            if (s_show)
            {
                static std::mutex s_lock;
                static std::set<uint64_t> s_seen;
                std::lock_guard lock(s_lock);
                const uint64_t tag = s.vs->hash ^ a.count ^ uint64_t(a.streams ? a.streams[0].fetch.stride : 0) << 32 ^ (s.ps ? s.ps->hash : 0);
                if (s_seen.insert(tag).second)
                    Log("HUD narrowed: %u vertices, kind %u, both %d, stride %u, first %u, size %u, address %u, start %u, pixel shader %016llX, c0 %g %g", a.count, a.prim, a.streams != nullptr,
                        a.streams ? a.streams[0].fetch.stride : 0, a.streams ? a.streams[0].first : 0, a.streams ? a.streams[0].size : 0, a.streams ? a.streams[0].fetch.address : 0, a.start,
                        (unsigned long long)(s.ps ? s.ps->hash : 0), BeF(floats), BeF(floats + 12));
            }
            static std::once_flag s_once;
            std::call_once(s_once, [&] { Log("Ultrawide: the HUD keeps its shape (%.3f)", 1 / wide); });
            static thread_local uint8_t t_copy[512 * 16];
            std::memcpy(t_copy, floats, sizeof(t_copy));
            for (uint32_t i = 0; i < 4; i++)
            {
                const float v = BeF(floats + i * 4) / wide;
                uint32_t bits;
                std::memcpy(&bits, &v, 4);
                bits = __builtin_bswap32(bits);
                std::memcpy(t_copy + i * 4, &bits, 4);
            }
            return t_copy;
        }
    }

    void Init()
    {
        SetRenderHooks(std::make_unique<Hooks>());
        if (!std::getenv("DTRX_NO_HUD"))
            g_edit_floats = NarrowHud;
    }
}
