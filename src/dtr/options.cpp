#include "options.h"

#include "game.h"
#include "gpu_info.h"
#include "keybinds.h"
#include "renderer.h"

#include "app/app.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <vector>

namespace dtr::options
{
    namespace
    {
        struct Option { const char* key; int fallback, lo, hi; std::atomic<int> value; };
        enum {
#define X(name, key, fallback, lo, hi) k##name,
            DTR_OPTIONS(X)
#undef X
            kCount
        };
        Option s_options[kCount] = {
#define X(name, key, fallback, lo, hi) { #key, fallback, lo, hi, { fallback } },
            DTR_OPTIONS(X)
#undef X
        };

        constexpr int kRates[] = { 30, 40, 60, 120, 144, 165, 240, 0 };   // F6 goes through these
        constexpr int kMaxFps = 360;
        std::atomic<int> s_fps{ 60 }, s_override{ 0 }, s_keyVersion{ 0 };
        std::atomic<float> s_paced{ 0 };
        std::mutex s_lock;              // the texts below, and the file
        std::string s_monitor, s_keys[keybinds::kActionCount], s_mouse[5];
        bool s_ready = false;
        // What the launcher keeps in the file and the game doesn't use, as it was.
        std::map<std::string, std::string> s_others;

        std::filesystem::path File() { return app::ExeDir() / "dtr.ini"; }

        std::string Trim(const std::string& s)
        {
            const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
            return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
        }
        std::string Upper(std::string s)
        {
            for (auto& c : s)
                c = char(std::toupper(uint8_t(c)));
            return Trim(s);
        }
        int ValidFps(int fps) { return fps == 0 ? 0 : std::clamp(fps, 30, kMaxFps); }

        double MonitorHz()   // with its fraction: Windows calls 119.88 Hz "119"
        {
            static std::atomic<double> s_hz{ 0 };
            static std::atomic<ULONGLONG> s_next{ 0 };
            if (const ULONGLONG now = GetTickCount64(); now >= s_next)
            {
                s_next = now + 2000;
                MONITORINFOEXW mi{};
                mi.cbSize = sizeof(mi);
                HWND window = static_cast<HWND>(app::Window());
                HMONITOR monitor = window ? MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY) : static_cast<HMONITOR>(app::FindMonitor(Monitor()));
                double hz = 60;
                if (GetMonitorInfoW(monitor, &mi))
                {
                    DEVMODEW mode{};
                    mode.dmSize = sizeof(mode);
                    if (EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1)
                        hz = mode.dmDisplayFrequency;
                    UINT32 paths = 0, modes = 0;
                    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &paths, &modes) == ERROR_SUCCESS)
                    {
                        std::vector<DISPLAYCONFIG_PATH_INFO> p(paths);
                        std::vector<DISPLAYCONFIG_MODE_INFO> m(modes);
                        if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &paths, p.data(), &modes, m.data(), nullptr) == ERROR_SUCCESS)
                            for (UINT32 i = 0; i < paths; i++)
                            {
                                DISPLAYCONFIG_SOURCE_DEVICE_NAME name{};
                                name.header = { DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof(name), p[i].sourceInfo.adapterId, p[i].sourceInfo.id };
                                const auto& rate = p[i].targetInfo.refreshRate;
                                if (DisplayConfigGetDeviceInfo(&name.header) == ERROR_SUCCESS && !std::wcscmp(name.viewGdiDeviceName, mi.szDevice) &&
                                    rate.Denominator && std::fabs(double(rate.Numerator) / rate.Denominator - hz) < 1.5)
                                    hz = double(rate.Numerator) / rate.Denominator;
                            }
                    }
                }
                s_hz = hz;
            }
            return s_hz;
        }

        // To the runtime: how fast, and how long each picture stays up. With V-Sync on and a rate that
        // divides the screen's (40 at 120 Hz), every picture is shown for the same number of refreshes
        // and the limiter aims a hair above it, so one is always waiting.
        void ApplyPace()
        {
            const int fps = Fps();
            const double hz = MonitorHz();
            uint32_t interval = 0;
            if (Vsync() && fps > 0)
                for (uint32_t n = 1; n <= 4 && !interval; n++)
                    if (std::fabs(hz / n - fps) < fps * 0.005)
                        interval = n;
            const float paced = interval ? float(hz / interval * 1.0002) : 0.0f;
            s_paced = paced;
            app::g_present_interval = interval;
            app::g_pace_rate = paced > 0 ? paced : float(fps);
            static std::atomic<int> s_said{ -1 };
            if (s_said.exchange(fps * 8 + int(interval)) != fps * 8 + int(interval))
                Log("Frame rate: %d (the screen has %.2f Hz%s)", fps, hz, interval ? ", each picture up for the same time" : "");
        }

        void Comment(std::ostream& out, const char* text) { out << "# " << text << "\n"; }
        // The file's texts, before the option they are about.
        const std::map<std::string, const char*>& Comments()
        {
            static const std::map<std::string, const char*> all = {
                { "resolution_scale", "resolution_scale: 1 = 720p (the game's own), 2 = 1440p, 3 = 2160p (4K)" },
                { "antialiasing", "antialiasing: 0 = off, 1 = FXAA, 2 = FXAA extreme, 3 = SMAA (sharper)" },
                { "filter", "filter (scaling to the window): 0 = bilinear, 1 = AMD CAS sharpening, 2 = AMD FSR, 3 = NVIDIA Image Scaling" },
                { "sharpness", "sharpness (NVIDIA Image Scaling): 0 to 100" },
                { "vibration", "vibration: controller rumble on (1) or off (0)" },
                { "stick_deadzone_left", "stick_deadzone_left / _right: 0-50, in % of the stick's travel, on top of the game's own (for sticks that drift)" },
                { "bloom", "bloom, motion_strength, dof_strength, colour_strength, shake_strength: how strong the game's own glow, motion blur,\n# distance blur, colour effects and camera shake are, 0 to 100 (100 = as designed)" },
                { "one_hit_kills", "cheats (work at once): one_hit_kills, infinite_ammo = never reload or run out, infinite_focus, god_mode = hits do no damage" },
                { "field_of_view", "field_of_view: horizontal field of view in degrees at 16:9, 60-110 (65 = the game's own)" },
                { "aim_view", "aim_view: how much you see while holding aim, 80-200 % (100 = the game's own zoom, higher zooms in less)" },
                { "achievement_popups", "achievement_popups: show \"Achievement unlocked\" pop-ups (1) or not (0)" },
                { "video_mode", "video_mode: 1 = 30 FPS while a full-screen video plays" },
                { "brightness", "brightness: -50 to 50 (0 = as the game has it); contrast and gamma 50-150, saturation (colour) 0-200: percent, 100 = as the game has it" },
                { "screen_filter", "screen_filter: 0 off, 1 Film Grit (grain), 2 Cold Front (drained, red kept), 3 Comic Ink, 5 Arcade (CRT), 9 Vivid; strength 0-100" },
                { "ultrawide", "ultrawide: the picture's shape - 0 = 16:9, 1 = as wide as the screen or window, 2 = 21:9, 3 = 32:9" },
                { "ultrawide_scenes", "ultrawide_scenes: 1 = story scenes too, 0 = those stay 16:9 (some sets end just outside the original picture)" },
                { "vsync", "vsync: 1 = never tear (frames wait for the screen's refresh); 0 = present at once (best with G-Sync / FreeSync)" },
                { "button_prompts", "button_prompts: 0 = automatic (what was used last), 1 = A B X Y, 2 = PlayStation, 3 = keyboard / mouse" },
                { "mouse_aim", "mouse_aim: 1 = the mouse turns the camera / aims while the game window is active" },
                { "mouse_sensitivity", "mouse_sensitivity: 1-200; mouse_invert_y: 1 = up/down inverted" },
                { "mouse_native", "mouse_native: 1 = the mouse turns the camera directly; 0 = through the right stick" },
                { "skip_intro", "skip_intro: 1 = straight to the title screen" },
                { "anisotropic_filtering", "anisotropic_filtering: 1 = 16x (sharper floors and walls at an angle), 0 = as the game sets it" },
                { "save_backups", "save_backups: 1 = copy the saves to hdd\\save-backups at each start (the last 10 are kept)" },
                { "async_shaders", "async_shaders: 1 = don't wait for new shaders (an object may appear a frame or two late instead of a stutter), 0 = wait" },
                { "language", "language: 0 = Windows' language if the game has it, else English; 1 = English, 4 = French, 5 = Spanish, 6 = Italian (restart)" },
                { "renderer", "renderer: 0 = automatic, 1 = Direct3D 12, 2 = Vulkan, 3 = Direct3D 11 (restart)" },
            };
            return all;
        }

        std::string Written()   // s_lock held
        {
            std::ostringstream out;
            out << "# Dead to Rights Retribution Recompiled options (F1 in game opens the menu)\n"
                << "# fps: 30 (the game's own) up to 360, or 0 = match the monitor's refresh rate - F6 cycles in game\n"
                << "fps = " << s_fps << "\n";
            for (auto& o : s_options)
            {
                if (auto c = Comments().find(o.key); c != Comments().end())
                    Comment(out, c->second);
                out << o.key << " = " << o.value << "\n";
            }
            Comment(out, "controls: the version of the default keys (leave it)");
            out << "controls = " << keybinds::kControlsVersion << "\n";
            Comment(out, "mouse buttons: ATTACK AIM A B X Y LB RB LT RT LTHUMB RTHUMB START BACK UP DOWN LEFT RIGHT or NONE");
            for (int i = 0; i < 5; i++)
                out << keybinds::kMouseButtons[i].id << " = " << s_mouse[i] << "\n";
            Comment(out, "keyboard: key_<action> = KEY or KEY, KEY or NONE. Keys: A-Z 0-9 SPACE ENTER ESC BACKSPACE TAB LSHIFT RSHIFT\n"
                         "# LCTRL RCTRL LALT RALT CAPSLOCK UP DOWN LEFT RIGHT INSERT DELETE HOME END PAGEUP PAGEDOWN NUM0-NUM9\n"
                         "# F2-F5 F12 MINUS EQUALS LBRACKET RBRACKET SEMICOLON APOSTROPHE COMMA PERIOD SLASH BACKSLASH GRAVE");
            for (int i = 0; i < keybinds::kActionCount; i++)
                out << "key_" << keybinds::kActions[i].id << " = " << s_keys[i] << "\n";
            Comment(out, "monitor: the display the game opens on (as the launcher lists it, e.g. \\\\.\\DISPLAY2); empty = the main display");
            out << "monitor = " << s_monitor << "\n";
            for (auto& [key, value] : s_others)
                out << key << " = " << value << "\n";
            return out.str();
        }

        void Defaults()   // s_lock held
        {
            s_fps = 60;
            for (auto& o : s_options)
                o.value = o.fallback;
            for (int i = 0; i < keybinds::kActionCount; i++)
                s_keys[i] = keybinds::kActions[i].fallback;
            for (int i = 0; i < 5; i++)
                s_mouse[i] = keybinds::kMouseButtons[i].fallback;
            s_monitor.clear();
        }

        void Take(const std::string& key, const std::string& value)   // s_lock held
        {
            const int number = std::atoi(value.c_str());
            if (key.rfind("key_", 0) == 0)
            {
                for (int i = 0; i < keybinds::kActionCount; i++)
                    if (key.substr(4) == keybinds::kActions[i].id)
                        s_keys[i] = Upper(value);
                return;
            }
            for (int i = 0; i < 5; i++)
                if (key == keybinds::kMouseButtons[i].id)
                {
                    s_mouse[i] = Upper(value);
                    return;
                }
            if (key == "fps")
                s_fps = ValidFps(number);
            else if (key == "monitor")
                s_monitor = value.find("DISPLAY") != std::string::npos ? value : std::string();
            else if (key != "controls")
            {
                for (auto& o : s_options)
                    if (key == o.key)
                    {
                        o.value = std::clamp(number, o.lo, o.hi);
                        return;
                    }
                s_others[key] = value;
            }
        }
    }

    void Save()
    {
        {
            std::lock_guard lock(s_lock);
            std::ofstream out(File(), std::ios::binary | std::ios::trunc);
            out << Written();
        }
        if (s_ready)
        {
            ApplyPace();
            renderer::OptionsChanged();
        }
    }

    void Load()
    {
        std::ifstream in(File());
        const bool there = bool(in);
        {
            std::lock_guard lock(s_lock);
            Defaults();
            int controls = 1;
            for (std::string line; std::getline(in, line);)
            {
                line = Trim(line);
                const size_t eq = line.find('=');
                if (line.empty() || line[0] == '#' || eq == std::string::npos)
                    continue;
                const std::string key = Trim(line.substr(0, eq)), value = Trim(line.substr(eq + 1));
                if (key == "controls")
                    controls = std::atoi(value.c_str());
                Take(key, value);
            }
            if (there && controls < keybinds::kControlsVersion)   // a key still on an old default: the new one
            {
                for (int i = 0; i < keybinds::kActionCount; i++)
                    if (s_keys[i] == keybinds::kOldKeys[i])
                        s_keys[i] = keybinds::kActions[i].fallback;
                for (int i = 0; i < 5; i++)
                    if (s_mouse[i] == keybinds::kOldMouse[i])
                        s_mouse[i] = keybinds::kMouseButtons[i].fallback;
            }
            // not offered
            if (const int f = s_options[kScreenFilter].value; f == 4 || (f >= 6 && f <= 8))
                s_options[kScreenFilter].value = 0;
            if (const int l = s_options[kLanguageSetting].value; l == 2 || l == 3)
                s_options[kLanguageSetting].value = 0;
        }
        s_keyVersion++;
        if (!there)   // the first start: what suits the graphics card
        {
            const gpu_info::Info gpu = gpu_info::Query();
            const gpu_info::Recommended r = gpu_info::Recommend(gpu);
            s_options[kResolutionScale].value = r.scale;
            s_options[kAntialiasing].value = r.aa;
            s_options[kFilter].value = r.filter;
            s_options[kVsync].value = 1;
            Log("Options: first start, %s: resolution scale %d, anti-aliasing %d, scaling %d", r.tier, r.scale, r.aa, r.filter);
        }
        // Tests: DTR_SET="key=value,key=value", for this run on top of the file.
        if (const char* set = std::getenv("DTR_SET"))
        {
            std::lock_guard lock(s_lock);
            std::istringstream items(set);
            for (std::string item; std::getline(items, item, ',');)
                if (const size_t eq = item.find('='); eq != std::string::npos)
                    Take(item.substr(0, eq), item.substr(eq + 1));
        }
        s_ready = true;
        Save();
        Log("Options: %d FPS, %dp, anti-aliasing %d, scaling %d", Fps(), 720 * ResolutionScale(), Antialiasing(), Filter());
    }

    void Set(const std::string& line)
    {
        if (const size_t eq = line.find('='); eq != std::string::npos)
        {
            std::lock_guard lock(s_lock);
            Take(Trim(line.substr(0, eq)), Trim(line.substr(eq + 1)));
        }
        s_keyVersion++;
        Save();
    }

    void ResetDefaults()
    {
        {
            std::lock_guard lock(s_lock);
            static constexpr int kKeep[] = { kResolutionScale, kAntialiasing, kFilter, kFullscreen, kRenderer };
            s_fps = 60;
            for (int i = 0; i < kCount; i++)
                if (std::find(std::begin(kKeep), std::end(kKeep), i) == std::end(kKeep))
                    s_options[i].value = s_options[i].fallback;
            for (int i = 0; i < 5; i++)
                s_mouse[i] = keybinds::kMouseButtons[i].fallback;
        }
        s_keyVersion++;
        Save();
        Log("Options: reset to defaults");
    }

    void ApplyHandheldPreset()
    {
        s_options[kResolutionScale].value = 1;
        s_options[kAntialiasing].value = 1;
        s_options[kFilter].value = 2;
        s_options[kAsyncShaders].value = 1;
        s_options[kVsync].value = 1;
        s_fps = 40;
        Save();
        Log("Options: handheld preset");
    }

#define X(name, key, fallback, least, most)                                       \
    int name() { return s_options[k##name].value.load(std::memory_order_relaxed); } \
    void Set##name(int v)                                                         \
    {                                                                             \
        auto& o = s_options[k##name];                                             \
        v = std::clamp(v, o.lo, o.hi);                                            \
        if (o.value.exchange(v) != v)                                             \
            Save();                                                               \
    }
    DTR_OPTIONS(X)
#undef X

    int MonitorRefreshRate() { return std::clamp(int(std::lround(MonitorHz())), 30, kMaxFps); }
    int ConfiguredFps() { return s_fps; }
    int Fps()
    {
        if (const int o = s_override)
            return o;
        const int fps = s_fps;
        return fps ? fps : MonitorRefreshRate();
    }
    void SetFps(int fps)
    {
        s_fps = ValidFps(fps);
        Save();
    }
    void CycleFps()
    {
        const int n = int(std::size(kRates));
        int next = kRates[0];
        for (int i = 0; i < n; i++)
            if (kRates[i] == s_fps)
                next = kRates[(i + 1) % n];
        SetFps(next);
    }
    void SetFpsOverride(int fps)
    {
        s_override = fps;
        ApplyPace();
    }
    float PacedFps() { return s_paced; }
    bool UnevenPacing() { return Vsync() && s_paced <= 0; }

    void SetEffects(const Effects& e)
    {
        s_options[kBloom].value = std::clamp(e.glow, 0, 100);
        s_options[kMotionStrength].value = std::clamp(e.motion, 0, 100);
        s_options[kDofStrength].value = std::clamp(e.distance, 0, 100);
        s_options[kColourStrength].value = std::clamp(e.colour, 0, 100);
        s_options[kShakeStrength].value = std::clamp(e.shake, 0, 100);
        Save();
    }
    void SetColour(int brightness, int contrast, int gamma, int saturation)
    {
        s_options[kBrightness].value = std::clamp(brightness, -50, 50);
        s_options[kContrast].value = std::clamp(contrast, 50, 150);
        s_options[kGamma].value = std::clamp(gamma, 50, 150);
        s_options[kSaturation].value = std::clamp(saturation, 0, 200);
        Save();
    }

    std::string Monitor()
    {
        std::lock_guard lock(s_lock);
        return s_monitor;
    }
    std::string KeyBinding(int action)
    {
        std::lock_guard lock(s_lock);
        return action >= 0 && action < keybinds::kActionCount ? s_keys[action] : std::string();
    }
    void SetKeyBinding(int action, const std::string& keys)
    {
        if (action < 0 || action >= keybinds::kActionCount)
            return;
        {
            std::lock_guard lock(s_lock);
            s_keys[action] = Upper(keys);
        }
        s_keyVersion++;
        Save();
    }
    std::string MouseBinding(int button)
    {
        std::lock_guard lock(s_lock);
        return button >= 0 && button < 5 ? s_mouse[button] : std::string();
    }
    void SetMouseBinding(int button, const std::string& pad)
    {
        if (button < 0 || button >= 5)
            return;
        {
            std::lock_guard lock(s_lock);
            s_mouse[button] = pad.empty() ? "NONE" : pad;
        }
        s_keyVersion++;
        Save();
    }
    int KeyBindingsVersion() { return s_keyVersion; }
}
