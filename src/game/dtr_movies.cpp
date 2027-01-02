// Dead to Rights: Retribution: the startup logos.
//
// The publisher's and maker's logos take about ten seconds and no button ends them. The title
// screen's script asks whether to show them (ffIsIntroSplashAvailable, sub_8252E4C8); with
// skip_intro the answer is no. The legal text before them is on screen while the game loads.
#include "dtr/game.h"
#include "xdk/hle.h"
#include "dtr/options.h"


PPC_EXTERN_FUNC(__imp__sub_8252E4C8);
PPC_FUNC(sub_8252E4C8)
{
    __imp__sub_8252E4C8(ctx, base);
    if (!uint32_t(ctx.r[3]) || !dtr::options::SkipIntro())
        return;
    static bool s_said = false;
    if (!s_said)
        dtr::Log("Skip intro: straight to the title screen");
    s_said = true;
    ctx.r[3] = 0;
}
