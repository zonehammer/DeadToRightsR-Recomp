// Test helpers, asleep unless their environment variables are set:
//   DTRX_VOLUME=5        sound volume in percent (read in sdk/runtime/audio/xaudio2.cpp)
//   DTRX_PRESS=20:START,WAIT:3,A,MOVE:UP:2,LOOK:LEFT:1,HOLD:RT:1   scripted controller, first number = seconds to wait
//     LB+RB two at once; MENU the F1 menu; MOUSE:x:y mouse counts; DEVICE:1 as if the keyboard had been used (0 a
//     controller); SET:key=value an option as in dtr.ini; SHOT a picture to screenshots; EXIT quits
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <chrono>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include "core/input.h"
#include "core/log.h"
#include "test_tools.h"
#include "dtr/input.h"
#include "dtr/options.h"
#include "dtr/renderer.h"

namespace test {
namespace {

struct Step {
    std::string what, arg;
    double at, end;
};

const std::vector<Step>& Steps() {
    static const std::vector<Step> steps = [] {
        std::vector<Step> out;
        const char* env = std::getenv("DTRX_PRESS");
        if (!env) return out;
        std::string text = env;
        size_t colon = text.find(':');
        double t = std::atof(text.c_str());
        std::istringstream list(text.substr(colon + 1));
        for (std::string item; std::getline(list, item, ',');) {
            std::vector<std::string> p;
            std::istringstream parts(item);
            for (std::string s; std::getline(parts, s, ':');) p.push_back(s);
            if (p.empty()) continue;
            if (p[0] == "WAIT") {
                t += p.size() > 1 ? std::atof(p[1].c_str()) : 1;
            } else if (p[0] == "MOVE" || p[0] == "LOOK") {
                double len = p.size() > 2 ? std::atof(p[2].c_str()) : 1;
                out.push_back({p[0], p.size() > 1 ? p[1] : "UP", t, t + len});
                t += len;
            } else if (p[0] == "HOLD") {
                double len = p.size() > 2 ? std::atof(p[2].c_str()) : 1;
                out.push_back({p.size() > 1 ? p[1] : "A", "", t, t + len});
                t += len;
            } else if (p[0] == "MENU" || p[0] == "MOUSE" || p[0] == "DEVICE" || p[0] == "SET" || p[0] == "SHOT" || p[0] == "EXIT") {
                out.push_back({p[0], p.size() > 2 ? p[1] + "/" + p[2] : p.size() > 1 ? p[1] : "", t, t});
                t += 0.3;
            } else {
                out.push_back({p[0], "", t, t + 0.15});
                t += 0.65;
            }
        }
        return out;
    }();
    return steps;
}

double Now() {
    static const ULONGLONG start = GetTickCount64();
    return double(GetTickCount64() - start) / 1000;
}

}  // namespace

bool Scripted() { return !Steps().empty(); }

input::Pad ScriptPad() {
    double now = Now();
    static const std::map<std::string, uint16_t> kButtons = {
        {"UP", 0x1}, {"DOWN", 0x2}, {"LEFT", 0x4}, {"RIGHT", 0x8}, {"START", 0x10}, {"BACK", 0x20}, {"LS", 0x40},
        {"RS", 0x80}, {"LB", 0x100}, {"RB", 0x200}, {"A", 0x1000}, {"B", 0x2000}, {"X", 0x4000}, {"Y", 0x8000}};
    input::Pad pad;
    pad.connected = true;
    for (const Step& s : Steps()) {
        if (now < s.at || now >= s.end) continue;
        int x = s.arg == "LEFT" ? -32767 : s.arg == "RIGHT" ? 32767 : 0, y = s.arg == "DOWN" ? -32767 : s.arg == "UP" ? 32767 : 0;
        if (s.what == "MOVE") pad.lx = int16_t(x), pad.ly = int16_t(y);
        else if (s.what == "LOOK") pad.rx = int16_t(x), pad.ry = int16_t(y);
        else {
            std::istringstream names(s.what);
            for (std::string n; std::getline(names, n, '+');) {
                if (n == "LT") pad.left_trigger = 255;
                else if (n == "RT") pad.right_trigger = 255;
                else if (n == "LL" || n == "LR") pad.lx = n == "LL" ? -32767 : 32767;   // the left stick with a button
                else if (n == "LU" || n == "LD") pad.ly = n == "LD" ? -32767 : 32767;
                else if (auto b = kButtons.find(n); b != kButtons.end()) pad.buttons |= b->second;
            }
        }
    }
    return pad;
}

static std::atomic<int> g_mouse_x{0}, g_mouse_y{0};
// DTRX_MOUSE=from:to:counts : an even movement to the right, so many counts a second between those seconds
static void EvenMouse() {
    static const char* e = std::getenv("DTRX_MOUSE");
    static double from = 0, to = 0, rate = 0, given = 0, down = 0, given_down = 0;
    static const bool on = e && std::sscanf(e, "%lf:%lf:%lf:%lf", &from, &to, &rate, &down) >= 3;
    if (!on) return;
    static const auto t0 = std::chrono::steady_clock::now();
    const double t = std::clamp(std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), from, to) - from;
    const int more = int(t * rate - given);
    given += more, g_mouse_x += more;
    const int lower = int(t * down - given_down);
    given_down += lower, g_mouse_y += lower;
}
bool PeekMouse(double& dx, double& dy) {
    EvenMouse();
    dx = g_mouse_x, dy = g_mouse_y;
    return dx || dy;
}
bool TakeMouse(double& dx, double& dy) {
    EvenMouse();
    dx = g_mouse_x.exchange(0);
    dy = g_mouse_y.exchange(0);
    return dx || dy;
}

void Tick() {
    static size_t next = 0;
    for (; next < Steps().size() && Now() >= Steps()[next].at; next++) {
        const Step& s = Steps()[next];
        if (s.what == "MENU") dtr::renderer::ToggleOverlay();
        else if (s.what == "DEVICE") dtr::NoteDevice(s.arg == "1");
        else if (s.what == "SHOT") dtr::renderer::SaveScreenshot();
        else if (s.what == "EXIT") dtr::renderer::QuitGame();
        else if (s.what == "SET") dtr::options::Set(s.arg);
        else if (s.what == "MOUSE") {
            int x = 0, y = 0;
            std::sscanf(s.arg.c_str(), "%d/%d", &x, &y);
            g_mouse_x += x;
            g_mouse_y += y;
        } else continue;
        LOGR("test: %s %s", s.what.c_str(), s.arg.c_str());
    }
}

}  // namespace test
