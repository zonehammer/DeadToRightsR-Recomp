#pragma once
#include <cstdint>

// dtr_cheats.cpp: who the player controls just now (guest address; Jack or the dog), 0 = nobody yet.
namespace dtr::player
{
    uint32_t Current();
    // What the player is doing: some mouse buttons and keys go by it. Menu: nobody has moved for a moment.
    enum class Doing { Menu, Fists, Gun, Dog };
    Doing Now();
    bool AsDog();   // the same in menus as in the play before them
}
