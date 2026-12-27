#pragma once
#include <cstdint>

// dtr_cheats.cpp: who the player controls just now (guest address; Jack or the dog), 0 = nobody yet.
namespace dtr::player
{
    uint32_t Current();
}
