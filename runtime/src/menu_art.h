// The pictures of the F1 menu (launcher/art, made by tools/make_menu_art.py) and the splash,
// kept inside the program on every system.
#pragma once

#include <cstddef>
#include <cstdint>

namespace dtr::menu_art
{
    struct File { const char* name; const uint8_t* data; size_t size; };
    const File* Find(const char* name);   // "menu", "box", "ink_general", ... as the files are called
}
