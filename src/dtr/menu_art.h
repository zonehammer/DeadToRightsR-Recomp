// The pictures of the F1 menu and the shaders of the picture options, kept inside the program on every system.
#pragma once

#include <cstddef>
#include <cstdint>

namespace dtr::menu_art
{
    struct File { const char* name; const uint8_t* data; size_t size; };
    const File* Find(const char* name);   // as the files are called
}
