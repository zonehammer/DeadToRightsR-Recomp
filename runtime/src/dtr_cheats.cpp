// Dead to Rights Retribution: the cheats and the strength of the game's own screen effects.
//
// DTR's health and focus sit in his stats (player + 2004: +0 health, +4 focus), and only
// sub_826620B8 and sub_826622E0 set them. Everybody's hits go through sub_82733960
// (attacker, who is hit, how much).
#include "game.h"

#if GAME_AFRO
#include "log.h"
#include "options.h"

#include "ppc_context.h"

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>

extern "C" void __imp__sub_826620B8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_826622E0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_82733960(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_826FABA0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_826FB728(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_827BB298(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_827BB170(PPCContext& ctx, uint8_t* base);

namespace
{
    constexpr uint32_t kPlayer = 0x828E629C, kStats = 2004;
    constexpr uint32_t kHealth = 640;   // of any character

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

    void Once(std::atomic<bool>& said, const char* what)
    {
        if (!said.exchange(true))
            dtr::Log("Cheats: %s", what);
    }

    uint32_t PlayerStats(uint8_t* base)
    {
        uint32_t player = PPC_LOAD_U32(kPlayer);
        return player ? PPC_LOAD_U32(player + kStats) : 0;
    }
}

namespace dtr::cheats
{
    // Once a frame, from the main loop: focus is filled as well as kept.
    void Tick(PPCContext& ctx, uint8_t* base)
    {
        if (!options::InfiniteGauge())
            return;
        if (uint32_t stats = PlayerStats(base))
        {
            ctx.r3.u64 = stats;
            ctx.f1.f64 = 1.0e6;
            ctx.r5.u64 = 0;
            __imp__sub_826622E0(ctx, base);
        }
    }
}

PPC_FUNC(sub_826620B8)
{
    static std::atomic<bool> s_said{ false };
    if (dtr::options::GodMode() && ctx.r3.u32 == PlayerStats(base) && ctx.f1.f64 < LoadF(base, ctx.r3.u32))
    {
        Once(s_said, "god mode, a hit took no health");
        return;
    }
    __imp__sub_826620B8(ctx, base);
}

PPC_FUNC(sub_826622E0)
{
    static std::atomic<bool> s_said{ false };
    if (dtr::options::InfiniteGauge() && ctx.r3.u32 == PlayerStats(base) && ctx.f1.f64 < LoadF(base, ctx.r3.u32 + 4))
    {
        Once(s_said, "infinite focus, focus stayed full");
        return;
    }
    __imp__sub_826622E0(ctx, base);
}

PPC_FUNC(sub_82733960)
{
    static std::atomic<bool> s_said{ false };
    static const bool s_log = std::getenv("DTR_HIT_LOG") != nullptr;
    const uint32_t attacker = ctx.r3.u32, hit = ctx.r4.u32, player = PPC_LOAD_U32(kPlayer);
    if (hit && hit != player && attacker == player && ctx.f1.f64 > 0 && dtr::options::OneHitKills())
    {
        float health = LoadF(base, hit + kHealth);
        if (health > ctx.f1.f64)
        {
            ctx.f1.f64 = health;
            Once(s_said, "one-hit kills, a hit took all of an enemy's health");
        }
    }
    if (s_log && hit)
        dtr::Log("Hit: %08X -> %08X (player %08X) %.2f of %.2f / %.2f", attacker, hit, player, ctx.f1.f64,
                  LoadF(base, hit + kHealth), LoadF(base, hit + kHealth + 4));
    __imp__sub_82733960(ctx, base);
}

// ---- Screen effects ----
// Every frame the game works out one block of settings (828B0D20) and draws depth of field with
// sub_826FABA0 and the rest with sub_826FB728. The block is made anew for the next frame.
namespace
{
    constexpr uint32_t kBloomPicture = 12, kBloomGlow = 16, kDofLevel = 112;

    void ScaleEffects(uint8_t* base, uint32_t block)
    {
        static std::atomic<bool> s_logged{ false };
        const float bloom = dtr::options::Bloom() / 100.0f, dof = dtr::options::DofStrength() / 100.0f;
        const float glow = LoadF(base, block + kBloomGlow), level = LoadF(base, block + kDofLevel);
        if (!s_logged.exchange(true))
            dtr::Log("Effects: bloom %.2f x %.2f, depth of field %.2f x %.2f", glow, bloom, level, dof);
        if (bloom != 1)
        {
            // The glow lights the whole picture too: what is taken from it goes to the picture itself.
            StoreF(base, block + kBloomGlow, glow * bloom);
            StoreF(base, block + kBloomPicture, LoadF(base, block + kBloomPicture) + glow * (1 - bloom) * 0.8f);
        }
        if (dof != 1)
            StoreF(base, block + kDofLevel, level * dof);
    }
    bool s_scaled = false;   // render thread only
}

PPC_FUNC(sub_826FABA0)
{
    ScaleEffects(base, ctx.r7.u32);
    s_scaled = true;
    __imp__sub_826FABA0(ctx, base);
}

PPC_FUNC(sub_826FB728)
{
    if (!s_scaled)
        ScaleEffects(base, ctx.r7.u32);
    s_scaled = false;
    __imp__sub_826FB728(ctx, base);
}

// The camera shakes by f1, f2 and f3 for f4 seconds.
static void ScaleShake(PPCContext& ctx)
{
    const double share = dtr::options::ShakeStrength() / 100.0;
    ctx.f1.f64 = float(ctx.f1.f64 * share);
    ctx.f2.f64 = float(ctx.f2.f64 * share);
    ctx.f3.f64 = float(ctx.f3.f64 * share);
}
PPC_FUNC(sub_827BB298)
{
    ScaleShake(ctx);
    __imp__sub_827BB298(ctx, base);
}
PPC_FUNC(sub_827BB170)
{
    ScaleShake(ctx);
    __imp__sub_827BB170(ctx, base);
}
#endif
