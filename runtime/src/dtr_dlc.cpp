// Dead to Rights: Retribution: the downloadable content (the GAC Pack).
//
// Each package has a list of what is in it (*_data.bin), which the game reads whole and then goes
// through in place: 16 letters, a version, a hash, the number of entries at +24, the entries from
// +28. The pack that was sold is version 4, whose head is one word longer (a 0 before the number),
// and the disc's program knows nothing of that word: it finds "0 entries", so the main menu's
// Downloadable Content stays grey and opens the console's shop. The entries themselves are what
// the disc's program expects, so taking the word out is all it needs.
//
// Done on the game's copy in memory, once a package has been read (sub_8263DE00); the player's
// files stay as they are. DTR_NO_DLC_FIX=1 leaves it out.
#include "game.h"

#if GAME_DTR && !GAME_DTR_TU1   // the updated program knows version 4
#include "log.h"
#include "memory.h"

#include "ppc_context.h"

#include <cstdlib>
#include <cstring>

extern "C" void __imp__sub_8263DE00(PPCContext& ctx, uint8_t* base);

namespace
{
    // The enumerator: 328 bytes a package from +8, their number at 0x50000 + 8544.
    constexpr uint32_t kPackageSize = 328, kState = 332, kData = 324, kCount = 0x50000 + 8544, kMaxPackages = 1024;
    constexpr uint32_t kStateRead = 2;
    constexpr uint32_t kVersion = 16, kEntries = 24, kFirst = 28;

    // Where the entries end, or 0 if they don't look like entries.
    uint32_t EntriesEnd(uint8_t* base, uint32_t at, uint32_t count)
    {
        for (uint32_t i = 0; i < count; i++)
        {
            uint32_t files = PPC_LOAD_U32(at + 268), languages = PPC_LOAD_U32(at + 272), texts = PPC_LOAD_U32(at + 276);
            if (files > 256 || languages > 32 || texts > 16)
                return 0;
            at += 280 + files * 260 + languages * (4 + texts * 256);
        }
        return at;
    }

    void ShortenHead(uint8_t* base, uint32_t data)
    {
        if (std::memcmp(base + data, "D2RDLC_ABC_V", 12) || PPC_LOAD_U32(data + kVersion) != 4 ||
            PPC_LOAD_U32(data + kEntries) != 0)
            return;
        uint32_t count = PPC_LOAD_U32(data + kFirst);
        uint32_t end = count && count <= 64 ? EntriesEnd(base, data + kFirst + 4, count) : 0;
        if (!end)
        {
            dtr::Log("DLC: a version 4 list that isn't understood (%u entries); left as it is", count);
            return;
        }
        std::memmove(base + data + kEntries, base + data + kEntries + 4, end - (data + kEntries + 4));
        dtr::Log("DLC: version 4 list, %u entries", count);
    }
}

// The packages found, one step further: opened, then their lists read.
PPC_FUNC(sub_8263DE00)
{
    uint32_t self = ctx.r3.u32;
    __imp__sub_8263DE00(ctx, base);
    static const bool s_off = std::getenv("DTR_NO_DLC_FIX") != nullptr;
    if (s_off)
        return;
    uint32_t count = PPC_LOAD_U32(self + kCount);
    for (uint32_t i = 0; i < count && i < kMaxPackages; i++)
    {
        uint32_t package = self + i * kPackageSize, data = PPC_LOAD_U32(package + kData);
        if (PPC_LOAD_U32(package + kState) == kStateRead && data)
            ShortenHead(base, data);
    }
}
#endif
