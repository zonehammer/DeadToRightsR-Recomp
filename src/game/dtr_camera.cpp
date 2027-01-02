// Dead to Rights: Retribution: the mouse turning the view 1:1, the field of view, and ultrawide.
//
// Where somebody looks is kept with them: +1040 is the tilt and +1044 the turn, in radians. Each
// frame sub_822537F0 (Jack and everybody else on two legs) and sub_822E2868 (the dog) work out how
// far the stick turns it, let sub_82580AB8 pull it towards a target, and add it on within the
// limits of what they are doing. The mouse goes in at that point, past the stick's dead zone,
// curve and top speed; the limits (cover, a hostage, a ladder) stay.
//
// The view itself comes from the camera conductor (8300EBEC): +444 is the camera in use, +884 the
// field of view it asks for, in degrees across, and sub_8237C2C0 hands that to the engine's camera
// with sub_8289AF80.
#include "dtr/game.h"
#include "xdk/hle.h"

#include "dtr/dtr_player.h"
#include "dtr/renderer.h"
#include "dtr/input.h"
#include "dtr/options.h"
#include "dtr/dtr_world.h"


#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace
{
    using Clock = std::chrono::steady_clock;
    constexpr dtr::Addr kConductor = DTR_ADDR(0x8300EBEC, 0x8303F0CC), kCamera = 444, kFov = 884;
    constexpr dtr::Addr kPlayCamera = DTR_ADDR(0x8237FBF8, 0x82386240);
    constexpr dtr::Addr kFromHuman = DTR_ADDR(0x82253EC8, 0x82254900), kFromDog = DTR_ADDR(0x822E2A20, 0x822E5778),
                       kFromConductor = DTR_ADDR(0x8237C4B0, 0x823828B8);
    constexpr double kDeg = 3.14159265358979 / 180;
    Clock::time_point s_moved{};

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
    bool Log()
    {
        static const bool s_log = std::getenv("DTR_CAMERA_LOG") != nullptr;
        return s_log;
    }
    double Widened(double degrees, double k) { return 2 / kDeg * std::atan(std::tan(degrees * kDeg / 2) * k); }
}

PPC_EXTERN_FUNC(__imp__sub_82580AB8);
PPC_FUNC(sub_82580AB8)
{
    const uint32_t who = uint32_t(ctx.r[3]), turn = uint32_t(ctx.r[4]), from = uint32_t(ctx.lr);
    __imp__sub_82580AB8(ctx, base);   // may pull the stick's turn towards a target; never the mouse's
    if (Log() && who == dtr::player::Current())
    {
        static Clock::time_point s_last{};
        if (Clock::now() - s_last > std::chrono::milliseconds(500))
        {
            s_last = Clock::now();
            dtr::Log("Look: turn %.2f tilt %.2f", LoadF(base, who + 1044) / kDeg, LoadF(base, who + 1040) / kDeg);
        }
        static const bool s_every = std::getenv("DTR_MOVE_LOG") != nullptr;   // where the camera is, each frame
        if (const uint32_t c = PPC_LOAD_U32(kConductor); s_every && c)
            dtr::Log("Move: %.3f %.3f %.3f", LoadF(base, c + 848), LoadF(base, c + 852), LoadF(base, c + 856));
    }
    double dx = 0, dy = 0;
    if (who != dtr::player::Current() || (from != kFromHuman && from != kFromDog))
        return;
    if (dtr::options::MouseAim() && dtr::options::MouseNative() && dtr::TakeLookDelta(dx, dy) && (dx || dy))
    {
        s_moved = Clock::now();
        // Sensitivity 100: 0.035 degrees per mouse count; less when zoomed in, so that the same
        // movement covers the same distance on the screen.
        double zoom = 1;
        if (uint32_t conductor = PPC_LOAD_U32(kConductor))
            if (const float fov = LoadF(base, conductor + kFov); fov > 5 && fov < dtr::options::kGameCameraFov)
                zoom = std::tan(fov * kDeg / 2) / std::tan(dtr::options::kGameCameraFov * kDeg / 2);
        const double k = dtr::options::MouseSensitivity() / 100.0 * 0.035 * kDeg * zoom;
        const float right = float(dx * k), down = float(dy * k * (dtr::options::MouseInvertY() ? -1 : 1));
        // Both keep this frame's numbers beside each other on their stack.
        const uint32_t turnTo = from == kFromHuman ? turn + 48 : turn, tiltTo = from == kFromHuman ? turn + 44 : turn + 16;
        StoreF(base, turnTo, LoadF(base, turnTo) + right);
        dtr::world::Turned(right, down, k);
        StoreF(base, tiltTo, LoadF(base, tiltTo) + down);
        static std::atomic<bool> s_said{ false };
        if (!s_said.exchange(true))
            dtr::Log("Mouse: turns the view directly");
        if (Log())
            dtr::Log("Mouse: %+.0f %+.0f -> %+.3f %+.3f deg", dx, dy, right / kDeg, down / kDeg);
    }
    if (Clock::now() - s_moved < std::chrono::milliseconds(1500))
    {
        // How long the stick has been held (up and down, across): 0 lets the camera swing back by itself.
        StoreF(base, who + 1112, std::max(LoadF(base, who + 1112), 1.0f));
        StoreF(base, who + 1116, std::max(LoadF(base, who + 1116), 1.0f));
    }
}

// r3 = camera, f1 = degrees across, f2 = degrees up and down (below 0: from f1, for 16:9), r6 = 0: leave it.
// Every view of the game is set here. Ultrawide: the 16:9 picture is shown stretched to the wider
// shape, so each view sees that much more to the sides; what is worth drawing is worked out from
// the same numbers.
PPC_EXTERN_FUNC(__imp__sub_8289AF80);
PPC_FUNC(sub_8289AF80)
{
    const uint32_t from = uint32_t(ctx.lr);
    const uint32_t conductor = PPC_LOAD_U32(kConductor);
    const uint32_t camera = from == kFromConductor && conductor ? PPC_LOAD_U32(conductor + kCamera) : 0;
    // The cameras of play share their first function; the others are for story scenes.
    const bool play = camera && PPC_LOAD_U32(PPC_LOAD_U32(camera)) == kPlayCamera;
    const double asked = ctx.f[1];
    if (Log())
    {
        static uint32_t s_from[32]{}, s_table = 0;
        static double s_fov = 0;
        const uint32_t table = camera ? PPC_LOAD_U32(camera) : 0;
        if (from != kFromConductor)
        {
            for (auto& f : s_from)
            {
                if (f == from)
                    break;
                if (!f)
                {
                    f = from;
                    dtr::Log("Camera: %08X set from %08X to %.2f x %.2f (r6 %u)", uint32_t(ctx.r[3]), from, asked, ctx.f[2], uint32_t(ctx.r[6]));
                    break;
                }
            }
        }
        else if (table != s_table || std::fabs(asked - s_fov) > 2)
        {
            s_table = table, s_fov = asked;
            dtr::Log("Camera: %s camera %08X (functions at %08X) %.2f x %.2f", play ? "play" : "scene", camera, table, asked, ctx.f[2]);
        }
    }
    if (from == kFromConductor)
    {
        dtr::renderer::NoteStoryScene(!play);
        dtr::renderer::NoteGameplayView();
        if (play && asked > 5 && asked < 170)
        {
            constexpr double kOwn = dtr::options::kGameCameraFov;
            const int fov = dtr::options::CameraFov(), aim = dtr::options::AimView();
            double k = fov == dtr::options::kGameCameraFov ? 1 : std::tan(fov * kDeg / 2) / std::tan(kOwn * kDeg / 2);
            // While aiming the game goes down to 40 degrees.
            k *= 1 + (aim / 100.0 - 1) * std::clamp((kOwn - asked) / (kOwn - 40), 0.0, 1.0);
            if (k != 1)
                ctx.f[1] = float(std::min(Widened(asked, k), 150.0));
        }
    }
    const double wide = dtr::renderer::PictureWide();
    if (wide > 1.01 && uint32_t(ctx.r[6]) && ctx.f[1] > 1 && ctx.f[1] < 170 && ctx.f[2] < 0)
    {
        ctx.f[2] = float(Widened(ctx.f[1], 9.0 / 16));
        ctx.f[1] = float(Widened(ctx.f[1], wide));
    }
    __imp__sub_8289AF80(ctx, base);
}
