// Dead to Rights: Retribution: the startup logos.
//
// The publisher's and maker's logos take about ten seconds and no button ends them. The title
// screen's script asks whether to show them (ffIsIntroSplashAvailable, sub_8252E4C8); with
// skip_intro the answer is no. The legal text before them is on screen while the game loads.
#include "game.h"
#if GAME_DTR
#include "log.h"
#include "options.h"

#include "ppc_context.h"

extern "C" void __imp__sub_8252E4C8(PPCContext& ctx, uint8_t* base);
PPC_FUNC(sub_8252E4C8)
{
    __imp__sub_8252E4C8(ctx, base);
    if (!ctx.r3.u32 || !dtr::options::SkipIntro())
        return;
    static bool s_said = false;
    if (!s_said)
        dtr::Log("Skip intro: straight to the title screen");
    s_said = true;
    ctx.r3.u64 = 0;
}
#endif
