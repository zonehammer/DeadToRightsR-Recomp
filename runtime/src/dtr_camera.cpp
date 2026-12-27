// Dead to Rights Retribution: the play camera - field of view and the mouse turning it 1:1.
//
// sub_827B9C58 (camera, f1 = seconds) is the camera behind DTR: +276 is its turn and +280 its
// tilt in radians, +436 the tilt it goes back to. It turns itself
// behind DTR while neither axis of the right stick (sub_827B20E8, sub_827B2090) is moved. Each
// frame it works distance, turn and tilt (+272 to +280) out anew from where the camera stands,
// moves them with the stick, and makes a place of them again with sub_82805118 (r4 = +272): the
// mouse's turn goes in there, its tilt at the start.
#include "game.h"

#if GAME_AFRO
#include "gpu/renderer.h"
#include "input.h"
#include "log.h"
#include "options.h"

#include "ppc_context.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <mutex>

extern "C" void __imp__sub_827B9C58(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_827B20E8(PPCContext& ctx, uint8_t* base);

namespace
{
    constexpr uint32_t kTurn = 276, kTilt = 280, kRestTilt = 436;
    using Clock = std::chrono::steady_clock;
    Clock::time_point s_moved{};
    bool s_inside = false;
    float s_mouseTurn = 0;   // radians, for this frame
    constexpr uint32_t kFromPlayCamera = 0x827BAA00;   // where sub_827B9C58 calls sub_82805118

    float LoadF(uint8_t* base, uint32_t a)
    {
        uint32_t u = PPC_LOAD_U32(a);
        float f;
        std::memcpy(&f, &u, 4);
        return f;
    }
    void StoreF(uint8_t* base, uint32_t a, float f)
    {
        uint32_t u;
        std::memcpy(&u, &f, 4);
        PPC_STORE_U32(a, u);
    }
    // While the mouse has just turned the camera, it isn't to turn back by itself.
    bool MouseHolds() { return Clock::now() - s_moved < std::chrono::milliseconds(1500); }
}

PPC_FUNC(sub_827B20E8)
{
    __imp__sub_827B20E8(ctx, base);
    if (s_inside && MouseHolds() && std::fabs(ctx.f1.f64) < 0.25)
        ctx.f1.f64 = 0.25;   // only asked "is the stick moved?" here
}

extern "C" void __imp__sub_82805118(PPCContext& ctx, uint8_t* base);
PPC_FUNC(sub_82805118)
{
    if (s_mouseTurn != 0 && uint32_t(ctx.lr) == kFromPlayCamera)
    {
        const uint32_t turn = ctx.r4.u32 + 4;
        StoreF(base, turn, std::remainder(LoadF(base, turn) + s_mouseTurn, 6.2831853f));
        s_mouseTurn = 0;
    }
    __imp__sub_82805118(ctx, base);
}

PPC_FUNC(sub_827B9C58)
{
    static std::atomic<bool> s_logged{ false };
    static const bool s_log = std::getenv("DTR_MLOOK_LOG") != nullptr;
    const uint32_t self = ctx.r3.u32;
    const float turn0 = LoadF(base, self + kTurn), tilt0 = LoadF(base, self + kTilt);
    double dx = 0, dy = 0;
    if (!s_logged.exchange(true))
        dtr::Log("Camera: the play camera runs");
    if (dtr::options::MouseAim() && dtr::options::MouseNative() && dtr::TakeLookDelta(dx, dy) && (dx || dy))
    {
        s_moved = Clock::now();
        // Sensitivity 100: 0.035 degrees per mouse count.
        const double radPerCount = dtr::options::MouseSensitivity() / 100.0 * 0.035 * 3.14159265358979 / 180.0;
        double tilt = dy * radPerCount * (dtr::options::MouseInvertY() ? 1 : -1);   // below 0 looks down
        s_mouseTurn = float(dx * radPerCount);
        StoreF(base, self + kTilt, float(LoadF(base, self + kTilt) + tilt));
        StoreF(base, self + kRestTilt, LoadF(base, self + kTilt));
    }
    s_inside = true;
    __imp__sub_827B9C58(ctx, base);
    s_inside = false;
    s_mouseTurn = 0;
    if (MouseHolds())
        StoreF(base, self + kRestTilt, LoadF(base, self + kTilt));
    if (s_log)
    {
        static auto s_last = Clock::now();
        if (dx || dy)
            dtr::Log("Mouse: %+.0f %+.0f turned %+.3f deg, tilted %+.3f deg", dx, dy,
                      std::remainder(LoadF(base, self + kTurn) - turn0, 6.2831853f) * 57.29578, (LoadF(base, self + kTilt) - tilt0) * 57.29578);
        if (Clock::now() - s_last > std::chrono::milliseconds(250))
        {
            s_last = Clock::now();
            dtr::Log("Camera: %08X turn %.2f deg tilt %.2f deg rest %.2f distance %.2f (mouse %+.0f %+.0f)", self,
                      LoadF(base, self + kTurn) * 57.29578, LoadF(base, self + kTilt) * 57.29578,
                      LoadF(base, self + kRestTilt) * 57.29578, LoadF(base, self + 272), dx, dy);
        }
    }
}

// ---- Field of view ----
// sub_826B10E8 (camera) makes a camera's projection (+352) from near +176, far +180, and the
// width +184 and height +188 of its picture at the near plane; +208 is 1 for a flat one. The
// wider size is left in the camera, so what is drawn at the sides is worked out from it too.
extern "C" void __imp__sub_826B10E8(PPCContext& ctx, uint8_t* base);
namespace dtr::camera
{
    void InterludeOpened();
}
namespace
{
    // 1 in a cutscene, and in a talk during play.
    constexpr uint32_t kCutscene = 0x828E6172, kTalk = 0x828E6173;
    struct Seen { uint32_t camera; float w, h, ourW, ourH; uint32_t call; bool known; };   // call: when last
    Seen s_seen[32]{};
    // Loading screens are small scenes ("interludes") with a camera of their own: the first real
    // one after the file is opened that wasn't there before. They all end with the close view of
    // DTR's eyes (20.41 degrees, far 950). The game's own camera runs along; when only that is
    // left, the loading screen is gone.
    std::atomic<bool> s_interludeOpened{ false };
    uint32_t s_interlude = 0, s_others = 0, s_calls = 0;
    bool s_loading = false;
    void Interlude(uint32_t camera, bool eyes)
    {
        if (s_interludeOpened && camera != s_interlude)
        {
            const bool known = std::any_of(std::begin(s_seen), std::end(s_seen), [&](const Seen& s) { return s.camera == camera && s.known; });
            if (!known)
            {
                s_interludeOpened = false;
                s_interlude = camera;
            }
        }
        if (camera == s_interlude || eyes)
        {
            s_others = 0;
            if (!s_loading)
                dtr::renderer::NoteLoading(s_loading = true);
        }
        else if (s_loading && ++s_others > 6)
        {
            s_interlude = 0;
            dtr::renderer::NoteLoading(s_loading = false);
        }
    }
    std::mutex s_seenLock;
}
void dtr::camera::InterludeOpened()
{
    std::lock_guard lock(s_seenLock);
    for (auto& s : s_seen)   // a camera not used lately may be gone, and its place used again
        s.known = s.camera && s_calls - s.call < 200;
    s_interludeOpened = true;
}
PPC_FUNC(sub_826B10E8)
{
    const uint32_t camera = ctx.r3.u32;
    static const bool s_log = std::getenv("DTR_FOV_LOG") != nullptr;
    const bool flat = PPC_LOAD_U32(camera + 208) == 1;
    {
        std::lock_guard lock(s_seenLock);
        float nearZ = LoadF(base, camera + 176), farZ = LoadF(base, camera + 180);
        float w = LoadF(base, camera + 184), h = LoadF(base, camera + 188);
        s_calls++;
        if (!flat)
            Interlude(camera, std::fabs(farZ - 950) < 0.5f && std::fabs(LoadF(base, camera + 188) - 0.02025f) < 0.0002f);
        Seen* seen = nullptr;
        for (auto& s : s_seen)
            if (s.camera == camera || (!s.camera && !seen))
            {
                seen = &s;
                if (s.camera == camera)
                    break;
            }
        if (seen && seen->camera == camera && seen->ourW == w && seen->ourH == h)
            w = seen->w, h = seen->h;   // ours from before
        // The camera behind DTR (83 degrees); close-ups have a shorter far distance.
        const bool wide = std::fabs(nearZ - 0.1f) < 0.001f && farZ > 2000 && h > 0 && std::fabs(w / h - 16.0f / 9) < 0.02f;
        dtr::renderer::NoteStoryScene(PPC_LOAD_U8(kCutscene) != 0);
        const bool play = !PPC_LOAD_U8(kCutscene) && !PPC_LOAD_U8(kTalk);
        const int fov = dtr::options::CameraFov();
        float k = 1;
        // Ultrawide: the 16:9 frame is shown stretched to the wider shape, so every camera of the
        // screen sees that much more to the sides. For the flat ones (HUD, menus) it means the same
        // things in the middle 16:9.
        const float across = h > 0 && std::fabs(std::fabs(w / h) - 16.0f / 9) < 0.02f ? dtr::renderer::PictureWide() : 1;
        if (!flat && wide && play && fov != dtr::options::kGameCameraFov)
            k = float(std::tan(fov * 3.14159265 / 360) / std::tan(dtr::options::kGameCameraFov * 3.14159265 / 360));
        if (s_log)
        {
            static uint32_t s_lastCamera = 0;
            static float s_lastW = 0;
            if (camera != s_lastCamera || std::fabs(w - s_lastW) > 0.001f)
                dtr::Log("Camera: %s projection of %08X near %.3f far %.1f, %.2f degrees wide (%.4f x %.4f), play %d",
                          flat ? "flat" : "real", camera, nearZ, farZ, 2 * std::atan(w / 2 / nearZ) * 57.29578, w, h, int(play));
            s_lastCamera = camera, s_lastW = w;
        }
        if (seen)
        {
            *seen = { camera, w, h, w * k * across, h * k, s_calls, seen->camera == camera && seen->known };
            StoreF(base, camera + 184, seen->ourW);
            StoreF(base, camera + 188, seen->ourH);
        }
    }
    __imp__sub_826B10E8(ctx, base);
}
#endif
