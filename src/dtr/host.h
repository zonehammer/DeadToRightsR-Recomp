// The window, the runtime's own settings, screenshots and save backups (host.cpp).
#pragma once
#include <cstdint>

namespace dtr::host
{
    void Init();                 // GameInfo::init: the options, then a copy of the saves
    void Window(void* hwnd);
    bool Message(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result);
    void Draw(double fps);       // GameInfo::ui
    float FrameAspect();         // the shape the picture is shown at
}
