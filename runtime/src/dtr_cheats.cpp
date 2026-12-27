// Dead to Rights: Retribution: the cheats.
//
// Everybody is one kind of object: +24 is 1 when the player controls them, +740 their health,
// +1504 their focus (the slow motion), and slot 384 of their function table gives what they carry.
// Nearly all of it is the game's own: its level scripts use the same functions for scenes in
// which nobody may die (faSetInvincibility) or run dry (FaSetInfiniteAmmo).
#include "game.h"

#if GAME_DTR
#include "dtr_player.h"
#include "log.h"
#include "memory.h"
#include "options.h"

#include "ppc_context.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>

extern "C" void __imp__sub_825E0A28(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_825C9BA8(PPCContext& ctx, uint8_t* base);
void sub_82535F78(PPCContext& ctx, uint8_t* base);   // what they carry, weapon slot (6 = both), endless ammunition or not
void sub_8231CAB0(PPCContext& ctx, uint8_t* base);   // health -> f1, the full amount

namespace
{
    constexpr uint32_t kControl = 24, kHealth = 740, kFocus = 1504;
    constexpr uint32_t kHumanTable = 0x8200AA08, kPlayerTable = 0x8200ACB0, kDogTable = 0x820149D0;

    float LoadF(uint8_t* base, uint32_t a)
    {
        uint32_t u = PPC_LOAD_U32(a);
        float f;
        std::memcpy(&f, &u, 4);
        return f;
    }

    void Once(std::atomic<bool>& said, const char* what)
    {
        if (!said.exchange(true))
            dtr::Log("Cheats: %s", what);
    }

    std::atomic<uint32_t> s_player{ 0 };
    uint32_t s_ammoFor = 0;   // who was given endless ammunition

    bool IsDog(uint8_t* base, uint32_t who) { return PPC_LOAD_U32(who) == kDogTable; }
    bool Ours(uint8_t* base, uint32_t who) { return who && (PPC_LOAD_U32(who + kControl) == 1 || IsDog(base, who)); }

    void EndlessAmmo(PPCContext ctx, uint8_t* base, uint32_t who, bool on)
    {
        ctx.r3.u64 = who;
        PPC_CALL_INDIRECT_FUNC(PPC_LOAD_U32(PPC_LOAD_U32(who) + 384));
        if (!ctx.r3.u32)
            return;
        ctx.r4.u64 = 6;
        ctx.r5.u64 = on;
        sub_82535F78(ctx, base);
    }
}

uint32_t dtr::player::Current() { return s_player; }

// Everybody's own update starts here (r3 = who).
PPC_FUNC(sub_825C9BA8)
{
    const uint32_t who = ctx.r3.u32;
    if (PPC_LOAD_U32(who + kControl) == 1)
    {
        if (s_player.exchange(who) != who)
        {
            dtr::Log("Player: %08X (functions at %08X)%s", who, PPC_LOAD_U32(who), IsDog(base, who) ? ", the dog" : "");
            s_ammoFor = 0;
        }
        static std::atomic<bool> s_saidAmmo{ false }, s_saidFocus{ false };
        if (!IsDog(base, who))
        {
            // Weapons picked up later need it as well.
            static int s_wait = 0;
            const bool want = dtr::options::InfiniteAmmo();
            if (want && (s_ammoFor != who || --s_wait <= 0))
            {
                EndlessAmmo(ctx, base, who, true);
                s_ammoFor = who;
                s_wait = 15;
                Once(s_saidAmmo, "endless ammunition is on");
            }
            else if (!want && s_ammoFor == who)
            {
                EndlessAmmo(ctx, base, who, false);
                s_ammoFor = 0;
            }
        }
        if (dtr::options::InfiniteGauge())
            if (uint32_t focus = PPC_LOAD_U32(who + kFocus); focus && PPC_LOAD_U32(focus + 4))
            {
                // sub_82320030 adds to the charge, up to the most there is (+12), in the same place.
                const uint32_t data = PPC_LOAD_U32(PPC_LOAD_U32(PPC_LOAD_U32(focus + 4) + 8) + 92);
                if (data && LoadF(base, data + 792) < LoadF(base, focus + 12))
                {
                    PPC_STORE_U32(data + 792, PPC_LOAD_U32(focus + 12));
                    Once(s_saidFocus, "the slow motion charge is kept full");
                }
            }
    }
    __imp__sub_825C9BA8(ctx, base);
}

// Every loss of health: r3 = who, f1 = how much, r5 = who did it, r8 = not 0: exactly that much.
PPC_FUNC(sub_825E0A28)
{
    static std::atomic<bool> s_saidGod{ false }, s_saidHit{ false };
    static const bool s_log = std::getenv("DTR_HIT_LOG") != nullptr;
    const uint32_t who = ctx.r3.u32, by = ctx.r5.u32;
    if (s_log)
        dtr::Log("Hit: %08X (control %u) by %08X (control %u), %.2f, r6 %08X r7 %u r8 %u", who, PPC_LOAD_U32(who + kControl), by,
                 by ? PPC_LOAD_U32(by + kControl) : 0, ctx.f1.f64, ctx.r6.u32, ctx.r7.u32, ctx.r8.u32);
    if (ctx.f1.f64 > 0)
    {
        const bool ours = Ours(base, who);
        if (ours && dtr::options::GodMode())
        {
            Once(s_saidGod, "no damage: a hit took no health");
            return;
        }
        if (!ours && by && by != who && Ours(base, by) && dtr::options::OneHitKills())
            if (uint32_t health = PPC_LOAD_U32(who + kHealth))
            {
                PPCContext c = ctx;
                c.r3.u64 = health;
                sub_8231CAB0(c, base);
                if (c.f1.f64 > ctx.f1.f64)
                {
                    ctx.f1.f64 = c.f1.f64;
                    ctx.r8.u64 = 1;
                    Once(s_saidHit, "one-hit kills: a hit took all health");
                }
            }
    }
    auto left = [&]() -> double {
        const uint32_t health = PPC_LOAD_U32(who + kHealth);
        if (!health)
            return -1;
        PPCContext c = ctx;
        c.r3.u64 = health;
        sub_8231CAB0(c, base);
        return c.f1.f64;
    };
    const double before = s_log ? left() : 0;
    __imp__sub_825E0A28(ctx, base);
    if (s_log)
        dtr::Log("Hit: %08X had %.2f, has %.2f", who, before, left());
}

// sub_825E4A30: +52 which chapter to start (0 the prologue), -1 for a level by its name at +53.
extern "C" void __imp__sub_825E4A30(PPCContext& ctx, uint8_t* base);
PPC_FUNC(sub_825E4A30)
{
    if (const uint32_t at = ctx.r3.u32)
        dtr::Log("Chapter: %d \"%.40s\"", int8_t(PPC_LOAD_U8(at + 52)), reinterpret_cast<const char*>(base + at + 53));
    __imp__sub_825E4A30(ctx, base);
}

// DTR_CHAPTER=n (tests): straight into chapter n from the title screen, DTR_CHAPTER_AT seconds
// (12) after the start.
namespace
{
    void StartChapter(PPCContext ctx, uint8_t* base)
    {
        static const char* s_want = std::getenv("DTR_CHAPTER");
        if (!s_want)
            return;
        static const auto s_begin = std::chrono::steady_clock::now();
        static const char* s_at = std::getenv("DTR_CHAPTER_AT");
        static const double s_wait = s_at ? std::atof(s_at) : 12;
        if (std::chrono::duration<double>(std::chrono::steady_clock::now() - s_begin).count() < s_wait)
            return;
        const uint32_t what = dtr::SystemAlloc(256);
        PPC_STORE_U8(what + 52, uint8_t(std::atoi(s_want)));
        s_want = nullptr;
        ctx.r3.u64 = what;
        sub_825E4A30(ctx, base);
    }
}

namespace dtr::cheats
{
    void Tick(PPCContext& ctx, uint8_t* base) { StartChapter(ctx, base); }
}
#endif
