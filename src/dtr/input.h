// Controllers, keyboard and mouse as the game gets them (input.cpp): everything drives player 1.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace input { struct Pad; }

namespace dtr
{
    void PadHook(int port, input::Pad& pad);                            // GameInfo::pad
    void RumbleHook(int port, uint16_t& left, uint16_t& right);         // GameInfo::rumble
    void InputKeyDown(uint32_t vk);      // window thread: F6, F11, F12 and the menu's F1

    // Every connected controller merged, for the F1 menu; the keyboard is left out. In a scripted
    // test the script's alone. False: none is plugged in.
    bool OverlayPadState(input::Pad& out);
    std::vector<std::string> ConnectedControllers();   // names by slot, empty = none
    bool PlayStationControllerConnected();
    bool KeyboardInUse();                // what was used last: the keyboard / mouse, not a controller
    void NoteDevice(bool keyboard);
    // Mouse movement in its own counts since the last call; false while it doesn't aim. Asking also
    // keeps the mouse away from the right stick for the next 300 ms.
    bool TakeLookDelta(double& dx, double& dy);
    bool PeekLookDelta(double& dx, double& dy);   // what the next call will get
}
