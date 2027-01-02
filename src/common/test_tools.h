#pragma once
#include "core/input.h"
// Test helpers, asleep unless their environment variables are set (test_tools.cpp).
namespace test {
bool Scripted();               // a script runs: no real controller, keyboard or mouse reaches the game
input::Pad ScriptPad();        // what it holds just now
bool TakeMouse(double& dx, double& dy);
bool PeekMouse(double& dx, double& dy);   // the same, left where it is
void Tick();                   // the script's other steps, once a frame
}
