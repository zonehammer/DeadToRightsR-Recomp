#include "dtr/dtr_world.h"
#include "input.h"

#include "game.h"
#include "dtr_player.h"
#include "keybinds.h"
#include "options.h"
#include "renderer.h"
#include "stick.h"
#include "common/test_tools.h"

#include "app/app.h"
#include "core/input.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

namespace dtr
{
    namespace
    {
        using namespace input;
        using Clock = std::chrono::steady_clock;

        // keybinds::kActions' order: four ways to move, then these buttons (0 = a trigger or sprint).
        constexpr uint16_t kActionBits[keybinds::kActionCount] = {
            0, 0, 0, 0, kA, kB, kX, kY, kLeftShoulder, kRightShoulder, 0, 0, kLeftThumb, kRightThumb, kStart, kBack,
            kDpadUp, kDpadDown, kDpadLeft, kDpadRight, 0,
        };
        enum { kMoveUp, kMoveDown, kMoveLeft, kMoveRight, kTriggerL = 10, kTriggerR = 11, kSprint = 20 };

        // What a mouse button is bound to, onto the pad. ATTACK and AIM go by what the player is doing.
        void Press(const std::string& name, Pad& p)
        {
            static const struct { const char* name; uint16_t bit; } kNames[] = {
                { "UP", kDpadUp }, { "DOWN", kDpadDown }, { "LEFT", kDpadLeft }, { "RIGHT", kDpadRight }, { "START", kStart }, { "BACK", kBack },
                { "LTHUMB", kLeftThumb }, { "RTHUMB", kRightThumb }, { "LB", kLeftShoulder }, { "RB", kRightShoulder },
                { "A", kA }, { "B", kB }, { "X", kX }, { "Y", kY },
            };
            using player::Doing;
            if (name == "LT")
                p.left_trigger = 255;
            else if (name == "RT")
                p.right_trigger = 255;
            else if (name == "AIM")
            {
                const Doing doing = player::Now();
                if (doing == Doing::Gun || doing == Doing::Dog)
                    p.left_trigger = 255;
                else
                    p.buttons |= kB;
            }
            else if (name == "ATTACK")
            {
                const Doing doing = player::Now();
                if (doing == Doing::Gun && p.left_trigger)   // aiming: shoot
                    p.right_trigger = 255;
                else
                    p.buttons |= doing == Doing::Gun || doing == Doing::Fists ? kY : kA;
            }
            else
                for (auto& n : kNames)
                    if (name == n.name)
                        p.buttons |= n.bit;
        }

        bool Down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
        HWND Focused()   // the game's window when it is in front
        {
            HWND window = static_cast<HWND>(app::Window());
            return window && GetForegroundWindow() == window ? window : nullptr;
        }

        std::atomic<bool> s_keyboardInUse{ false };

        // ---- The mouse: the cursor is hidden, kept in the window and put back in its middle ----
        struct Mouse
        {
            bool captured = false;
            POINT center{};
            double stickX = 0, stickY = 0, accX = 0, accY = 0, lookX = 0, lookY = 0;
            Clock::time_point last = Clock::now(), lastLook{};
        };
        Mouse s_mouse;
        std::mutex s_mouseLock;

        void Release()
        {
            if (!s_mouse.captured)
                return;
            ClipCursor(nullptr);
            renderer::SetCursorHidden(false);
            const auto lastLook = s_mouse.lastLook;
            s_mouse = {};
            s_mouse.lastLook = lastLook;
        }

        // Takes the movement, and turns it into the right stick where the view doesn't ask for it itself.
        void Aim(HWND window, Pad& pad)
        {
            std::lock_guard lock(s_mouseLock);
            RECT r{};
            POINT at{};
            GetClientRect(window, &r);
            MapWindowPoints(window, nullptr, reinterpret_cast<POINT*>(&r), 2);
            if (!window || !options::MouseAim() || renderer::OverlayOpen() || !GetCursorPos(&at) || !PtInRect(&r, at))
                return Release();
            const POINT center{ (r.left + r.right) / 2, (r.top + r.bottom) / 2 };
            if (!s_mouse.captured)
            {
                s_mouse.captured = true;
                renderer::SetCursorHidden(true);
                s_mouse.last = Clock::now();
            }
            else
            {
                const double dx = at.x - s_mouse.center.x, dy = at.y - s_mouse.center.y;
                s_mouse.accX += dx, s_mouse.accY += dy;
                s_mouse.lookX += dx, s_mouse.lookY += dy;
            }
            ClipCursor(&r);
            SetCursorPos(center.x, center.y);
            s_mouse.center = center;
            for (const bool attack : { false, true })   // (what ATTACK does goes by whether another button aims)
                for (int i = 0; i < 5; i++)
                {
                    static constexpr int kButtons[5] = { VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2 };
                    const std::string bound = options::MouseBinding(i);
                    if ((bound == "ATTACK") == attack && Down(kButtons[i]))
                        Press(bound, pad);
                }
            const auto now = Clock::now();
            if (options::MouseNative() && now - s_mouse.lastLook < std::chrono::milliseconds(300))
            {
                s_mouse.accX = s_mouse.accY = s_mouse.stickX = s_mouse.stickY = 0;
                return;
            }
            s_mouse.lookX = s_mouse.lookY = 0;
            // A speed every few ms, so that several reads in one frame don't see nothing and make it jitter.
            if (double dt = std::chrono::duration<double>(now - s_mouse.last).count(); dt >= 0.004)
            {
                dt = std::min(dt, 0.05);
                const double k = options::MouseSensitivity() / 100.0 / 600.0 / dt;   // 100: 600 a second is all the way
                double x = s_mouse.accX * k, y = -s_mouse.accY * k * (options::MouseInvertY() ? -1 : 1);
                const double reach = std::sqrt(x * x + y * y);
                if (reach > 0.002)
                {
                    const double out = std::min(1.0, 0.24 + 0.76 * reach) / reach;   // past the game's dead zone
                    x *= out, y *= out;
                }
                else
                    x = y = 0;
                s_mouse.accX = s_mouse.accY = 0;
                s_mouse.last = now;
                s_mouse.stickX = (s_mouse.stickX + x) / 2;
                s_mouse.stickY = (s_mouse.stickY + y) / 2;
                if (std::fabs(s_mouse.stickX) < 0.01) s_mouse.stickX = 0;
                if (std::fabs(s_mouse.stickY) < 0.01) s_mouse.stickY = 0;
            }
            pad.rx = int16_t(std::clamp(s_mouse.stickX, -1.0, 1.0) * 32767);
            pad.ry = int16_t(std::clamp(s_mouse.stickY, -1.0, 1.0) * 32767);
        }

        // The mouse's own counts, read on a hidden window: no pointer speed or acceleration of Windows'.
        std::atomic<long long> s_rawX{ 0 }, s_rawY{ 0 };
        std::atomic<bool> s_rawOk{ false };
        LRESULT CALLBACK RawProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
        {
            RAWINPUT ri;
            UINT size = sizeof(ri);
            if (msg == WM_INPUT && GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &ri, &size, sizeof(RAWINPUTHEADER)) != UINT(-1) &&
                ri.header.dwType == RIM_TYPEMOUSE && !(ri.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE))
            {
                s_rawX += ri.data.mouse.lLastX;
                s_rawY += ri.data.mouse.lLastY;
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        }
        void StartRawMouse()
        {
            static std::once_flag once;
            std::call_once(once, [] {
                std::thread([] {
                    WNDCLASSW wc{};
                    wc.lpfnWndProc = RawProc;
                    wc.hInstance = GetModuleHandleW(nullptr);
                    wc.lpszClassName = L"DTRRawMouse";
                    RegisterClassW(&wc);
                    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
                    RAWINPUTDEVICE rid{ 0x01, 0x02, RIDEV_INPUTSINK, hwnd };
                    s_rawOk = hwnd && RegisterRawInputDevices(&rid, 1, sizeof(rid));
                    Log(s_rawOk ? "Mouse: its own counts" : "Mouse: its own counts can't be read; the cursor's instead");
                    for (MSG m; GetMessageW(&m, nullptr, 0, 0) > 0;)
                        DispatchMessageW(&m);
                }).detach();
            });
        }

        Pad KeyboardPad()
        {
            static std::vector<int> s_keys[keybinds::kActionCount];
            static int s_version = -1;
            Pad p;
            if (const int v = options::KeyBindingsVersion(); v != s_version)
            {
                s_version = v;
                for (int i = 0; i < keybinds::kActionCount; i++)
                    s_keys[i] = keybinds::Parse(options::KeyBinding(i));
            }
            auto held = [](int action) { return std::any_of(s_keys[action].begin(), s_keys[action].end(), Down); };
            for (int i = 0; i < keybinds::kActionCount; i++)
                if (kActionBits[i] && held(i))
                    p.buttons |= kActionBits[i];
            if (held(kTriggerL)) p.left_trigger = 255;
            if (held(kTriggerR)) p.right_trigger = 255;
            if (held(kSprint))
            {
                if (player::Now() == player::Doing::Dog) p.right_trigger = 255;
                else p.buttons |= kA;
            }
            const int x = held(kMoveRight) - held(kMoveLeft), y = held(kMoveUp) - held(kMoveDown);
            const double reach = x && y ? 23170 : 32767;
            p.lx = int16_t(x * reach), p.ly = int16_t(y * reach);
            return p;
        }

        bool Pushed(int16_t a, int16_t b) { return std::max(std::abs(int(a)), std::abs(int(b))) > 12000; }
        bool Used(const Pad& p) { return p.buttons || p.left_trigger > 60 || p.right_trigger > 60 || Pushed(p.lx, p.ly) || Pushed(p.rx, p.ry); }
    }

    bool KeyboardInUse() { return s_keyboardInUse; }
    // The prompts follow the device in use. With both in use at once (a mouse nudged while the stick is held) they stay
    // with the one they show until that has been left alone for a moment, or they'd flash from one to the other.
    void NoteDevice(bool keyboard)
    {
        using namespace std::chrono;
        static std::atomic<long long> s_used[2] = { -1000000, -1000000 };
        const long long now = duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
        s_used[keyboard] = now;
        if (s_keyboardInUse != keyboard && now - s_used[!keyboard] < 500)
            return;
        if (s_keyboardInUse.exchange(keyboard) != keyboard)
            Log("Input: now playing with %s", keyboard ? "the keyboard / mouse" : "a controller");
    }
    std::vector<std::string> ConnectedControllers()
    {
        std::vector<std::string> out;
        for (int i = 0; i < 4; i++)
            out.push_back(PadName(i));
        return out;
    }
    bool PlayStationControllerConnected()
    {
        for (int i = 0; i < 4; i++)
            if (!PadName(i).empty())
                return PadIsPlayStation(i);
        return false;
    }
    bool OverlayPadState(Pad& out)
    {
        if (test::Scripted())
        {
            out = test::ScriptPad();
            return true;
        }
        out = Focused() ? HeldOnAnyControllerPad() : Pad{};
        return AnyConnected();
    }

    bool TakeLookDelta(double& dx, double& dy)
    {
        dx = dy = 0;
        StartRawMouse();
        std::lock_guard lock(s_mouseLock);
        const auto now = Clock::now();
        const bool resumed = now - s_mouse.lastLook > std::chrono::milliseconds(300);
        s_mouse.lastLook = now;
        const long long rx = s_rawX.exchange(0), ry = s_rawY.exchange(0);
        if (test::TakeMouse(dx, dy))
            return true;
        if (!s_mouse.captured)
            return false;
        if (!resumed)   // (what moved while the view wasn't asking isn't a turn)
            dx = s_rawOk ? double(rx) : s_mouse.lookX, dy = s_rawOk ? double(ry) : s_mouse.lookY;
        s_mouse.lookX = s_mouse.lookY = 0;
        return true;
    }

    bool PeekLookDelta(double& dx, double& dy)
    {
        dx = dy = 0;
        if (test::PeekMouse(dx, dy))
            return true;
        std::lock_guard lock(s_mouseLock);
        if (!s_mouse.captured || Clock::now() - s_mouse.lastLook > std::chrono::milliseconds(300))
            return false;
        dx = s_rawOk ? double(s_rawX.load()) : s_mouse.lookX, dy = s_rawOk ? double(s_rawY.load()) : s_mouse.lookY;
        return true;
    }

    void InputKeyDown(uint32_t vk)
    {
        if (vk == VK_F1)
        {
            NoteDevice(true);
            renderer::ToggleOverlay();
        }
        else if (vk == VK_F6)
            options::CycleFps();
        else if (vk == VK_F11)
            renderer::ToggleFullscreen();
        else if (vk == VK_F12)
            renderer::SaveScreenshot();
    }

    static void ReadPad(int port, Pad& pad)
    {
        pad = {};
        if (port)   // one player: nothing else is ever plugged in
            return;
        static std::mutex s_lock;
        std::lock_guard lock(s_lock);
        const bool scripted = test::Scripted();
        HWND window = scripted ? nullptr : Focused();
        pad = scripted ? test::ScriptPad() : window ? HeldOnAnyControllerPad() : Pad{};
        pad.connected = true;   // (the keyboard is there without a controller)
        ApplyDeadzone(pad.lx, pad.ly, options::StickDeadzoneLeft());
        ApplyDeadzone(pad.rx, pad.ry, options::StickDeadzoneRight());
        if (!scripted && Used(pad))
            NoteDevice(false);

        // Back + Start: the F1 menu. The game sees neither the pair nor any button still held when the menu
        // opens or closes.
        static bool s_combo = false, s_wasOpen = false;
        static uint16_t s_hidden = 0;
        const bool combo = (pad.buttons & (kBack | kStart)) == (kBack | kStart);
        if (combo && !s_combo)
            renderer::ToggleOverlay();
        s_combo = combo;
        const bool open = renderer::OverlayOpen();
        if (combo || open != s_wasOpen)
            s_hidden |= pad.buttons;
        s_wasOpen = open;
        s_hidden &= pad.buttons;
        pad.buttons &= ~s_hidden;

        Aim(window, pad);   // (also lets the mouse go)
        if (open)           // the menu has everything to itself
        {
            if (window)
                for (int vk : { VK_LBUTTON, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_ESCAPE, VK_TAB })
                    if (Down(vk))
                        NoteDevice(true);
            pad = {};
            pad.connected = true;
            return;
        }
        if (!window)
            return;
        bool mouse = false;
        for (int vk : { VK_LBUTTON, VK_RBUTTON, VK_MBUTTON })
            mouse |= Down(vk);
        {
            std::lock_guard mouseLock(s_mouseLock);
            mouse |= std::fabs(s_mouse.lookX) + std::fabs(s_mouse.lookY) > 25 || Pushed(int16_t(s_mouse.stickX * 32767), int16_t(s_mouse.stickY * 32767));
        }
        const Pad keys = KeyboardPad();
        if (mouse || Used(keys))
            NoteDevice(true);
        pad.buttons |= keys.buttons;
        pad.left_trigger = std::max(pad.left_trigger, keys.left_trigger);
        pad.right_trigger = std::max(pad.right_trigger, keys.right_trigger);
        if (keys.lx) pad.lx = keys.lx;
        if (keys.ly) pad.ly = keys.ly;
    }

    // The world moves on 30 times a second: in between it keeps what it got, and a button pressed and let go
    // again between two steps still counts.
    void PadHook(int port, Pad& pad)
    {
        ReadPad(port, pad);
        if (port) return;
        static std::mutex s_lock;
        std::lock_guard lock(s_lock);
        static Pad s_given{};
        static uint16_t s_pressed = 0;
        static uint8_t s_lt = 0, s_rt = 0;
        s_pressed |= pad.buttons, s_lt = std::max(s_lt, pad.left_trigger), s_rt = std::max(s_rt, pad.right_trigger);
        if (world::Held())
        {
            pad = s_given;
            return;
        }
        pad.buttons = s_pressed, pad.left_trigger = s_lt, pad.right_trigger = s_rt;
        s_pressed = 0, s_lt = s_rt = 0;
        s_given = pad;
    }

    void RumbleHook(int port, uint16_t& left, uint16_t& right)
    {
        if (!options::Vibration() || test::Scripted())
            left = right = 0;
        if (port == 0)
            RumbleAll(left, right);
        left = right = 0;   // (each of them has it already)
    }
}
