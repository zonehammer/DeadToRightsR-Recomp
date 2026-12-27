// Dead to Rights Retribution: the startup logos.
//
// Both logos are one movie (common/movies/bng_eu.bik) that takes no button. sub_825AE580 moves a
// movie on by one frame (r3 = the game's movie object, with its state at +160; 7 = finished).
// With skip_intro the logo movie counts as finished straight away. kernel/fs.cpp tells which movie
// is open; the story's opening movie, which any button skips, is left alone.
#include "game.h"
#if GAME_AFRO
#include "ppc_recomp_shared.h"
#include "input.h"
#include "log.h"

extern "C" void __imp__sub_825AE580(PPCContext& ctx, uint8_t* base);
PPC_FUNC(sub_825AE580)
{
    const uint32_t movie = ctx.r3.u32;
    __imp__sub_825AE580(ctx, base);
    if (dtr::SkippingIntro())
    {
        if (PPC_LOAD_U32(movie + 160) != 7)
            dtr::Log("Skip intro: logo movie ended early");
        PPC_STORE_U32(movie + 160, 7);
    }
}
#endif
