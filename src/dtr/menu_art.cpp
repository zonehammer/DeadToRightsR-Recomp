// Puts the files in the program as they are (.incbin): no tool, no copy next to the exe.
#include "menu_art.h"

#include <cstring>

#define ART_SECTION ".section .rdata,\"dr\"\n"
#define ART(name, file)                                                                                     \
    __asm__(ART_SECTION ".balign 16\n.globl dtr_art_" #name "\ndtr_art_" #name ":\n.incbin \"" DTR_ART_DIR "/" file \
            "\"\n.globl dtr_art_" #name "_end\ndtr_art_" #name "_end:\n.byte 0\n.text\n");                 \
    extern "C" const uint8_t dtr_art_##name[], dtr_art_##name##_end[];

ART(menu, "art/menu.png")
ART(box, "art/box.png")
ART(bar, "art/bar.png")
ART(stroke, "art/stroke.png")
// (each followed by a zero: text as it is)
ART(smaa, "shaders/smaa.hlsl")
ART(smaa_area, "shaders/smaa_area.bin")
ART(smaa_search, "shaders/smaa_search.bin")
ART(fxaa, "shaders/fxaa.hlsl")
ART(nis, "shaders/nis.hlsl")
ART(colour, "shaders/colour.hlsl")
ART(scale, "shaders/scale.hlsl")

namespace dtr::menu_art
{
    const File* Find(const char* name)
    {
#define FILE_(n) { #n, dtr_art_##n, size_t(dtr_art_##n##_end - dtr_art_##n) }
        static const File files[] = { FILE_(menu), FILE_(box), FILE_(bar), FILE_(stroke), FILE_(smaa), FILE_(smaa_area),
                                      FILE_(smaa_search), FILE_(fxaa), FILE_(nis), FILE_(colour), FILE_(scale) };
        for (const File& f : files)
            if (!std::strcmp(f.name, name))
                return &f;
        return nullptr;
    }
}
