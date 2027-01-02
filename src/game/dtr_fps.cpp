// Dead to Rights: Retribution: frame rate and game speed.
//
// The game goes by the clock. Its main loop (sub_8291E168) ends every frame in sub_828A4828 (the
// main object), which measures the frame and leaves behind
//     8306CF3C  frames a second as measured
//     8306CF94  the step in seconds, no longer than the slowest rate allows, times the game's scale
//     8306CF7C  the same step in 60ths of a second,  8306CF90 the measured rate over 60
//     8306CF84  all steps so far in seconds,         8306CF9C all steps so far in 60ths
// so any frame rate runs at the right speed. What is done here: the measured time wobbles by a
// millisecond while pictures are shown evenly, which makes everything that moves tremble a
// little; near the wanted rate the game moves on by the even step instead, and the difference is
// made up bit by bit.
#include "dtr/game.h"
#include "xdk/hle.h"

#include "dtr/options.h"
#include "dtr/dtr_world.h"
#include "dtr/renderer.h"


#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace dtr::cheats { void Tick(PPCContext& ctx, uint8_t* base); }   // dtr_cheats.cpp
namespace dtr::tests { void LogFrames(); }

namespace
{
    constexpr dtr::Addr kRate = DTR_ADDR(0x8306CF3C, 0x8309FEFC), kStep = DTR_ADDR(0x8306CF94, 0x8309FF54);
    constexpr dtr::Addr kStep60 = DTR_ADDR(0x8306CF7C, 0x8309FF3C), kRate60 = DTR_ADDR(0x8306CF90, 0x8309FF50);
    constexpr dtr::Addr kTotal = DTR_ADDR(0x8306CF84, 0x8309FF44), kTotal60 = DTR_ADDR(0x8306CF9C, 0x8309FF5C);
    std::atomic<double> s_gameSeconds{ 0 }, s_realSeconds{ 0 };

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

PPC_EXTERN_FUNC(__imp__sub_828A4828);
PPC_FUNC(sub_828A4828)
{
    __imp__sub_828A4828(ctx, base);

    static const bool s_raw = std::getenv("DTR_OLD_PACING") != nullptr;
    const float rate = LoadF(base, kRate);
    if (!(rate > 0) || !std::isfinite(rate))
        return;
    const float real = 1 / rate;
    float used = real;
    static float s_owed = 0;
    const float fps = dtr::options::PacedFps() > 0 ? dtr::options::PacedFps() : float(dtr::options::Fps());
    const float even = fps > 0 ? 1 / fps : 0;
    if (!s_raw && even > 0 && std::fabs(real - even) < even * 0.45f)
    {
        s_owed += real - even;
        const float back = s_owed * 0.05f;
        s_owed -= back;
        used = even + back;
        const float k = used / real, step = LoadF(base, kStep), step60 = LoadF(base, kStep60);
        StoreF(base, kStep, step * k);
        StoreF(base, kStep60, step60 * k);
        StoreF(base, kRate, rate / k);
        StoreF(base, kRate60, LoadF(base, kRate60) / k);
        StoreF(base, kTotal, LoadF(base, kTotal) + step * (k - 1));
        StoreF(base, kTotal60, LoadF(base, kTotal60) + step60 * (k - 1));
    }
    else
        s_owed = 0;
    s_realSeconds = s_realSeconds + real;
    s_gameSeconds = s_gameSeconds + LoadF(base, kStep);
    dtr::tests::LogFrames();
    dtr::world::EndOfFrame(base);
    PPCContext saved = ctx;
    dtr::cheats::Tick(saved, base);
}

// A screen effect turns by a set angle every picture (sub_82799598: +40 is added to +36 each time
// it is drawn), made for 30 a second: at 240 it ran eight times too fast.
PPC_EXTERN_FUNC(__imp__sub_82799598);
PPC_FUNC(sub_82799598)
{
    constexpr dtr::Addr kAngleStep = DTR_ADDR(0x83046440, 0x83079400);
    static const bool s_off = std::getenv("DTR_OLD_TURNING") != nullptr;
    const uint32_t step = PPC_LOAD_U32(kAngleStep);
    const float seconds = dtr::world::PictureSeconds();   // (drawn every picture, also while the world waits)
    if (s_off || !(seconds > 0 && seconds < 1 / 30.f))
        return __imp__sub_82799598(ctx, base);
    StoreF(base, kAngleStep, LoadF(base, kAngleStep) * 30 * seconds);
    __imp__sub_82799598(ctx, base);
    PPC_STORE_U32(kAngleStep, step);
}

// The action that turns things in the levels (82636A38: the lights on the police cars, fans, signs) adds a set number of
// degrees every picture, 16 for the police lights. It allows for slow motion, not for the frame rate: at 240 the
// lights turned eight times too fast. Here sub_82605950 makes the action's copy of its settings, and no other code
// uses it: +64, +68 and +72 are the degrees.
PPC_EXTERN_FUNC(__imp__sub_82605950);
PPC_FUNC(sub_82605950)
{
    const uint32_t settings = uint32_t(ctx.r[3]);
    __imp__sub_82605950(ctx, base);
    static const bool s_off = std::getenv("DTR_OLD_TURNING") != nullptr;
    const float seconds = LoadF(base, kRate);
    if (s_off || !(seconds > 0 && seconds < 1 / 30.f))
        return;
    for (uint32_t at : { 64u, 68u, 72u })
        StoreF(base, settings + at, LoadF(base, settings + at) * 30 * seconds);
}

namespace dtr::options
{
    double GameSpeed()
    {
        double game = s_gameSeconds.exchange(0), real = s_realSeconds.exchange(0);
        return real > 0 ? game / real : 0;
    }
}
