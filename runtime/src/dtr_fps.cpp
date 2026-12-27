// Dead to Rights Retribution: frame rate and game speed.
//
// The game was made for 30 FPS and moves on by the same step every frame, whatever the time
// taken: the main loop (sub_826A0AE8) measures the frame (828B1BF0), holds it between 1/59.94 and
// 1/15 s (828B1C08), and then divides the time out again by half the refresh rate (828B1414):
//     step (828B1C04) = 828B1C08 * time scales * 828B1BEC / (0.5 * 828B1414 * 828B1C08)
// which is always 1/30 s. At 60 FPS everything would run twice as fast. With 2 / 828B1C08 in
// place of the refresh rate the step is the time of the frame itself; slow motion (focus) and
// the time scales stay. sub_826E3060 is called right after the limits, sub_826864A8 (which
// updates everything) right after the step.
#include "game.h"

#if GAME_AFRO
#include "log.h"
#include "options.h"
#include "os.h"
#include "gpu/renderer.h"

#include "ppc_context.h"

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace dtr::cheats { void Tick(PPCContext& ctx, uint8_t* base); }   // dtr_cheats.cpp

namespace
{
    std::atomic<double> s_gameSeconds{ 0 }, s_realSeconds{ 0 };

    constexpr uint32_t kRealTime = 0x828B1BF0, kFrameTime = 0x828B1C08;
    constexpr uint32_t kRefreshRate = 0x828B1414, kStep = 0x828B1C04;
    float s_refreshRate = 0;   // the game's, while ours is in its place
    constexpr uint32_t kFromMainLoop = 0x826A0C18;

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
}

extern "C" void __imp__sub_826864A8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_826E3060(PPCContext& ctx, uint8_t* base);
PPC_FUNC(sub_826E3060)
{
    const bool main = uint32_t(ctx.lr) == kFromMainLoop;
    if (main)
    {
        static const bool s_off = std::getenv("DTR_NO_FPS_UNLOCK") != nullptr;
        static std::atomic<bool> s_logged{ false };
        float real = LoadF(base, kRealTime);
        if (!s_off && std::isfinite(real) && real > 0.0005f && real < LoadF(base, kFrameTime))
        {
            StoreF(base, kFrameTime, real);
            if (!s_logged.exchange(true))
                dtr::Log("Frame rate: the game's shortest frame time is lifted (first frame of %.2f ms)", real * 1000);
        }
        if (float used = LoadF(base, kFrameTime); !s_off && used > 0)
        {
            // Frames are shown evenly, but the time measured between them wobbles by a
            // millisecond: near the frame rate wanted, move on by the even step and make up
            // the difference bit by bit, or everything that moves trembles a little.
            static const bool s_raw = std::getenv("DTR_OLD_PACING") != nullptr;
            static float s_owed = 0;
            const float fps = dtr::options::PacedFps() > 0 ? dtr::options::PacedFps() : float(dtr::options::Fps());
            const float even = fps > 0 ? 1 / fps : 0;
            if (!s_raw && even > 0 && std::abs(used - even) < even * 0.45f)
            {
                s_owed += used - even;
                const float back = s_owed * 0.05f;
                s_owed -= back;
                used = even + back;
                StoreF(base, kFrameTime, used);
            }
            else
                s_owed = 0;
            dtr::renderer::NotePace(0, used * 1000);
            s_refreshRate = LoadF(base, kRefreshRate);
            if (s_refreshRate > 0)
                StoreF(base, kRefreshRate, 2 / used);
        }
        s_realSeconds = s_realSeconds + real;
        PPCContext saved = ctx;
        dtr::cheats::Tick(saved, base);
    }
    __imp__sub_826E3060(ctx, base);
}

PPC_FUNC(sub_826864A8)
{
    if (s_refreshRate > 0)
    {
        StoreF(base, kRefreshRate, s_refreshRate);
        s_refreshRate = 0;
    }
    s_gameSeconds = s_gameSeconds + LoadF(base, kStep);
    __imp__sub_826864A8(ctx, base);
}

namespace dtr::options
{
    double GameSpeed()
    {
        double game = s_gameSeconds.exchange(0), real = s_realSeconds.exchange(0);
        return real > 0 ? game / real : 0;
    }
}
#endif
