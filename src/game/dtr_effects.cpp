// Dead to Rights: Retribution: how strong the game's own picture effects are.
//
// The game's picture filters (glow, blur of what moves, colours, distance blur, dark edges) each
// hold a few values that slide from one setting to the next, 96 bytes apart. When a filter is
// about to draw, one function hands its values to the shader, asking for each with sub_822903D0.
// The values are scaled there, on their way out: the game's own settings stay as they are, and at
// 100 nothing is changed at all.
#include "dtr/game.h"
#include "xdk/hle.h"

#include "dtr/options.h"


#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cmath>
#include <cstring>

PPC_EXTERN_FUNC(__imp__sub_822903D0);

namespace
{
    enum Filter { kNone, kGlow, kMotion, kColour, kDistance, kCorners, kEdges, kFilters };
    struct Now { Filter filter = kNone; uint32_t values = 0; };
    thread_local Now t_now;

    const bool s_log = std::getenv("DTR_EFFECTS_LOG") != nullptr;

    double Scaled(double v, double none, int percent) { return percent == 100 ? v : none + (v - none) * percent / 100; }

    struct Scope
    {
        Now was = t_now;
        Scope(Filter f, uint32_t values) { t_now = { f, values }; }
        ~Scope() { t_now = was; }
    };
}

PPC_FUNC(sub_822903D0)
{
    const Now now = t_now;
    const uint32_t which = (uint32_t(ctx.r[3]) - now.values) / 96;
    __imp__sub_822903D0(ctx, base);
    if (now.filter == kNone || which > 15)
        return;
    const double had = ctx.f[1];
    switch (now.filter)
    {
    case kGlow:       // 0 the strength (1 to 3: what counts as bright)
        if (which == 0)
            ctx.f[1] = Scaled(had, 0, dtr::options::Bloom());
        break;
    case kMotion:     // 0 how far, 1 at most
        if (which < 2)
            ctx.f[1] = Scaled(had, 0, dtr::options::MotionStrength());
        break;
    case kColour:     // 0 to 3 a factor each, 4 and 5 how colourful (0: black and white)
        if (which < 6)
            ctx.f[1] = Scaled(had, 1, dtr::options::ColourStrength());
        break;
    case kDistance:   // 2 how far apart the blur's samples are
        if (which == 2)
            ctx.f[1] = Scaled(had, 0, dtr::options::DofStrength());
        break;
    default: break;
    }
    if (s_log)
    {
        static float s_was[kFilters][16];
        static bool s_seen[kFilters][16];
        static const char* kNames[] = { "", "glow", "motion", "colour", "distance", "corners", "edges" };
        const float v = float(had);
        if (!s_seen[now.filter][which] || std::fabs(v - s_was[now.filter][which]) > 0.02f + 0.1f * std::fabs(s_was[now.filter][which]))
        {
            s_seen[now.filter][which] = true;
            s_was[now.filter][which] = v;
            dtr::Log("Effect: %s %u = %.4f", kNames[now.filter], which, v);
        }
    }
}

#define DTR_FILTER(address, which)                                          \
    PPC_EXTERN_FUNC(__imp__sub_##address);                                  \
    PPC_FUNC(sub_##address)                                                 \
    {                                                                       \
        Scope scope(which, PPC_LOAD_U32(uint32_t(ctx.r[3]) + 132));                 \
        __imp__sub_##address(ctx, base);                                    \
    }

DTR_FILTER(82291740, kGlow)
DTR_FILTER(82291828, kMotion)
DTR_FILTER(822919F8, kColour)
DTR_FILTER(82291BA0, kDistance)
DTR_FILTER(82291DA0, kCorners)   // the shading in corners and creases
DTR_FILTER(822920F8, kEdges)

// What moves the camera beside the player: fourteen little functions, called one after the other just
// before the view is made. Each gives what to add to where the camera is (r4 + 16) and to what it
// looks at (r4 + 32), both zero to begin with.
namespace
{
    void Shaker(int which, bool shakes, PPCContext& ctx, uint8_t* base, PPCFunc* original)
    {
        const uint32_t add = uint32_t(ctx.r[4]) + 16;
        original(ctx, base);
        const int percent = shakes ? dtr::options::ShakeStrength() : 100;
        if (percent == 100 && !s_log)
            return;
        float most = 0;
        for (int i = 0; i < 7; i++)
            if (i != 3)
            {
                uint32_t u = PPC_LOAD_U32(add + i * 4);
                float f;
                std::memcpy(&f, &u, 4);
                most = std::max(most, std::fabs(f));
                if (percent != 100 && f != 0)
                {
                    f = f * float(percent) / 100;
                    std::memcpy(&u, &f, 4);
                    PPC_STORE_U32(add + i * 4, u);
                }
            }
        if (s_log)
        {
            static int s_n[14] = {};
            static float s_most[14] = {};
            s_most[which] = std::max(s_most[which], most);
            if (++s_n[which] % 60 == 0)
            {
                if (s_most[which] > 0)
                    dtr::Log("Effect: shaker %d, at most %.3f", which, s_most[which]);
                s_most[which] = 0;
            }
        }
    }
}

#define DTR_SHAKER(address, which, shakes)                                  \
    PPC_EXTERN_FUNC(__imp__sub_##address);                                  \
    PPC_FUNC(sub_##address) { Shaker(which, shakes, ctx, base, __imp__sub_##address); }

// (4 and 11 are the camera's own framing: aiming, close fights)
DTR_SHAKER(82376618, 0, false)
DTR_SHAKER(82374438, 1, true)     // faStartCameraShudder
DTR_SHAKER(8236E2B8, 2, false)
DTR_SHAKER(8236E550, 3, false)
DTR_SHAKER(82375F18, 4, false)
DTR_SHAKER(8237A468, 5, true)     // firing
DTR_SHAKER(82375C90, 6, false)
DTR_SHAKER(82374FA0, 7, true)     // firing
DTR_SHAKER(82376110, 8, false)
DTR_SHAKER(8237A298, 9, true)     // the hand-held sway
DTR_SHAKER(8237AD08, 10, false)
DTR_SHAKER(8237A9F0, 11, false)
DTR_SHAKER(8237A0E0, 12, true)    // faStartCameraRumble
DTR_SHAKER(82375AB8, 13, false)

// For the build, which looks for the functions replaced here by these words:
// PPC_FUNC(sub_82291740)
// PPC_FUNC(sub_82291828)
// PPC_FUNC(sub_822919F8)
// PPC_FUNC(sub_82291BA0)
// PPC_FUNC(sub_82291DA0)
// PPC_FUNC(sub_822920F8)
// PPC_FUNC(sub_82376618)
// PPC_FUNC(sub_82374438)
// PPC_FUNC(sub_8236E2B8)
// PPC_FUNC(sub_8236E550)
// PPC_FUNC(sub_82375F18)
// PPC_FUNC(sub_8237A468)
// PPC_FUNC(sub_82375C90)
// PPC_FUNC(sub_82374FA0)
// PPC_FUNC(sub_82376110)
// PPC_FUNC(sub_8237A298)
// PPC_FUNC(sub_8237AD08)
// PPC_FUNC(sub_8237A9F0)
// PPC_FUNC(sub_8237A0E0)
// PPC_FUNC(sub_82375AB8)
