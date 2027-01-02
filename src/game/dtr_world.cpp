// The world at its own 30 steps a second under any frame rate. Much in it was made for 30 pictures a second and came
// out differently at more of them (the sidestep in a fist fight covered a fifth of its way at 240). The main loop
// (see dtr_fps.cpp) still draws every picture, but the engine's layers only get their calls 1 and 2, which move them
// on, when a 30th of a second has gone by, and the clock then shows a whole step. What is drawn lies between the last
// two steps (gpu/between.h), so it's up to a 30th of a second behind; the mouse's turning is put on top at once.
#include "dtr/game.h"
#include "xdk/hle.h"
#include "dtr/dtr_world.h"
#include "dtr/dtr_player.h"
#include "dtr/input.h"
#include "dtr/options.h"
#include "gpu/between.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace
{
    constexpr dtr::Addr kRate = DTR_ADDR(0x8306CF3C, 0x8309FEFC), kStep = DTR_ADDR(0x8306CF94, 0x8309FF54);
    constexpr dtr::Addr kStep60 = DTR_ADDR(0x8306CF7C, 0x8309FF3C), kRate60 = DTR_ADDR(0x8306CF90, 0x8309FF50);
    constexpr dtr::Addr kTotal = DTR_ADDR(0x8306CF84, 0x8309FF44), kTotal60 = DTR_ADDR(0x8306CF9C, 0x8309FF5C);
    constexpr double kWorld = 1 / 30.0;
    std::atomic<bool> s_held{ false };
    double s_owed = 0;
    float LoadF(uint8_t* base, uint32_t a) { uint32_t u = PPC_LOAD_U32(a); float f; std::memcpy(&f, &u, 4); return f; }
    void StoreF(uint8_t* base, uint32_t a, float f) { uint32_t u; std::memcpy(&u, &f, 4); PPC_STORE_U32(a, u); }
    bool On()
    {
        static const bool s_off = std::getenv("DTR_OLD_WORLD") != nullptr;
        return !s_off;
    }
    float s_real = 0;
    bool s_cut = false;   // between the last two steps

}

namespace { double s_right = 0, s_down = 0, s_perCount = 0; }
namespace dtr::world
{
    void Turned(double right, double down, double perCount) { s_right = right, s_down = down, s_perCount = perCount; }
    bool Held() { return s_held; }
    float PictureSeconds() { return s_real; }
    void EndOfFrame(uint8_t* base)
    {
        const float sec = s_real = LoadF(base, kRate);
        if (!On()) gpu::between::picture++;   // (tests count them)
        // Whole steps even where a picture took long: the story scenes have a key every 30th, and a step that ends between
        // the last one of a shot and the first of the next shows a place halfway from one camera to the other.
        static const bool s_oldSlow = std::getenv("DTRX_OLD_SLOW") != nullptr;
        const float paced = dtr::options::PacedFps() > 0 ? dtr::options::PacedFps() : float(dtr::options::Fps());
        const bool slow = sec > 0.03f;
        if (!On() || !(sec > 0) || (slow && (s_oldSlow || (paced > 0 && paced < 31)))) { s_held = false; s_owed = 0; gpu::between::on = false; return; }
        // (the game cuts a long picture's step short, so how fast its time runs comes from the last short one)
        static float s_scale = 1;
        const float step = LoadF(base, kStep);
        if (!slow) s_scale = step / sec;
        const float scale = s_scale;
        s_owed += slow && scale > 0 ? std::min(sec, step / scale) : sec;
        const int steps = int(s_owed / kWorld + 1e-6);
        const bool run = steps > 0;
        if (run) s_owed = std::max(0.0, s_owed - steps * kWorld);
        const float now = float(steps * kWorld) * scale, lasts = float(std::max(steps, 1) * kWorld);
        StoreF(base, kTotal, LoadF(base, kTotal) + now - step); StoreF(base, kTotal60, LoadF(base, kTotal60) + (now - step) * 60);
        StoreF(base, kStep, now); StoreF(base, kStep60, now * 60); StoreF(base, kRate, lasts); StoreF(base, kRate60, lasts * 60);
        s_held = !run;
        if (run) s_right = s_down = 0;
        // the next picture lies between the last two steps; a view that jumps starts anew
        static const bool s_plain = std::getenv("DTRX_NO_BETWEEN") != nullptr;
        gpu::between::on = !s_plain, gpu::between::stepped = run, gpu::between::at = float(s_owed / kWorld);
        gpu::between::cut = s_cut;
        gpu::between::picture++;
        gpu::between::blur_shader = 0x6d07048b0eaacd49, gpu::between::blur_at = 5, gpu::between::blur = std::min(1.0f, s_real * 30);
    }
}

// the engine's layers, one call each: 1 and 2 move the world on, 3 draws it
PPC_EXTERN_FUNC(__imp__sub_828AB618);
PPC_FUNC(sub_828AB618)
{
    struct Held { uint32_t at, was; };
    std::vector<Held> off;
    if (s_held)
    {
        const uint32_t r3 = uint32_t(ctx.r[3]), list = PPC_LOAD_U32(r3 + 4), at = PPC_LOAD_U32(list), n = PPC_LOAD_U32(list + 12);
        for (uint32_t i = 0; i < n; i++)
            if (const uint32_t a = at + i * 8 + 4, w = PPC_LOAD_U32(a), op = (w >> 16) & 255; op == 1 || op == 2)
            {
                off.push_back({ a, w });
                PPC_STORE_U32(a, 0x3F000000 | (w & 0xFFFFFF));   // (a layer nobody has)
            }
    }
    __imp__sub_828AB618(ctx, base);
    for (const Held& h : off) PPC_STORE_U32(h.at, h.was);
}

PPC_EXTERN_FUNC(__imp__sub_8259E9A0);
PPC_FUNC(sub_8259E9A0)
{
    // The picture lies up to a step behind. The mouse turns it all the way all the same: by what the newest step
    // has of its turning and the picture not yet, and by what came in since.
    static const bool s_late = std::getenv("DTRX_NO_LATE") == nullptr;
    gpu::between::turns = false;
    // a view that jumps (another shot of a story scene) has nothing in between
    constexpr dtr::Addr kConductor = DTR_ADDR(0x8300EBEC, 0x8303F0CC);
    if (const uint32_t c = PPC_LOAD_U32(kConductor); c && gpu::between::stepped)
    {
        // how far it went and how far round it turned (+848 is where it stands, +864 what it looks at), against the
        // step before: a camera speeds up bit by bit, another shot is simply elsewhere, often no more than a metre away
        static float s_was[7]{}, s_went = 0, s_round = 0;
        const float is[7] = { LoadF(base, c + 848), LoadF(base, c + 852), LoadF(base, c + 856), LoadF(base, c + 884),
                              LoadF(base, c + 864) - LoadF(base, c + 848), LoadF(base, c + 868) - LoadF(base, c + 852), LoadF(base, c + 872) - LoadF(base, c + 856) };
        const float away = std::hypot(is[0] - s_was[0], is[1] - s_was[1], is[2] - s_was[2]);
        const float length = std::hypot(is[4], is[5], is[6]) * std::hypot(s_was[4], s_was[5], s_was[6]);
        const float round = length > 0 ? std::acos(std::clamp((is[4] * s_was[4] + is[5] * s_was[5] + is[6] * s_was[6]) / length, -1.0f, 1.0f)) * 57.3f : 0;
        const bool mouse = s_right != 0 || s_down != 0;   // (that may turn as fast as it likes)
        static const bool s_oldCuts = std::getenv("DTRX_OLD_CUTS") != nullptr;
        // (the first step of a shot still has lights and shadows chosen for the one before: nothing is blended from it either)
        static bool s_jumped = false;
        const bool again = s_jumped;
        s_jumped = away > 120 || std::fabs(is[3] - s_was[3]) > 8 ||
                (!s_oldCuts && ((away > 75 && away > s_went * 4 + 15) || (!mouse && round > 15 && round > s_round * 3 + 5)));
        s_cut = s_jumped || (again && !s_oldCuts);
        s_went = away, s_round = round;
        std::memcpy(s_was, is, sizeof is);
        static const bool s_log = std::getenv("DTRX_WHERE") != nullptr;
        if (s_jumped && s_log) dtr::Log("cut: the view jumped %.0f, turned %.1f, %.1f degrees across", away, round, is[3]);
    }
    gpu::between::cut = s_cut;
    if (const uint32_t who = dtr::player::Current(); gpu::between::on && s_late && who && s_perCount > 0)
    {
        double dx = 0, dy = 0;
        dtr::PeekLookDelta(dx, dy);
        const double left = 1 - gpu::between::at, sign = dtr::options::MouseInvertY() ? -1 : 1;
        gpu::between::right = s_right * left + dx * s_perCount, gpu::between::down = s_down * left + dy * s_perCount * sign;
        uint32_t p = PPC_LOAD_U32(who + 0x24);
        if (p) p = PPC_LOAD_U32(p + 0x28);
        if (p) p = PPC_LOAD_U32(p + 0x44);
        if (p)
        {
            for (int i = 0; i < 3; i++) gpu::between::about[i] = LoadF(base, p + 16 + i * 4);
            gpu::between::about[1] += 150;
            gpu::between::turns = true;
        }
    }
    __imp__sub_8259E9A0(ctx, base);
}
