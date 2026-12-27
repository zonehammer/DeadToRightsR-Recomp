// Puts the files in the program as they are (.incbin): no tool, no copy next to the exe.
#include "menu_art.h"

#include <cstring>

#ifdef _WIN32
#define ART_SECTION ".section .rdata,\"dr\"\n"
#else
#define ART_SECTION ".section .rodata\n"
#endif
#define ART(name, file)                                                                                     \
    __asm__(ART_SECTION ".balign 16\n.globl dtr_art_" #name "\ndtr_art_" #name ":\n.incbin \"" DTR_ART_DIR "/" file \
            "\"\n.globl dtr_art_" #name "_end\ndtr_art_" #name "_end:\n.byte 0\n.text\n");                 \
    extern "C" const uint8_t dtr_art_##name[], dtr_art_##name##_end[];

ART(menu, "art/menu.png")
ART(box, "art/box.png")
ART(bar, "art/bar.png")
ART(stroke, "art/stroke.png")
ART(ink_general, "art/ink_general.png")
ART(ink_display, "art/ink_display.png")
ART(ink_graphics, "art/ink_graphics.png")
ART(ink_performance, "art/ink_performance.png")
ART(ink_controls, "art/ink_controls.png")
ART(ink_cheats, "art/ink_cheats.png")
ART(ink_achievements, "art/ink_achievements.png")
ART(splash, "splash.jpg")

namespace dtr::menu_art
{
    const File* Find(const char* name)
    {
#define FILE_(n) { #n, dtr_art_##n, size_t(dtr_art_##n##_end - dtr_art_##n) }
        static const File files[] = { FILE_(menu), FILE_(box), FILE_(bar), FILE_(stroke), FILE_(ink_general), FILE_(ink_display), FILE_(ink_graphics),
                                      FILE_(ink_performance), FILE_(ink_controls), FILE_(ink_cheats), FILE_(ink_achievements), FILE_(splash) };
        for (const File& f : files)
            if (!std::strcmp(f.name, name))
                return &f;
        return nullptr;
    }
}
