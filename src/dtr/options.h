// The player's options, kept in dtr.ini beside the exe (key = value lines). The launcher writes the
// same file; in the game they are changed with the F1 menu (menu.cpp) or keys.
#pragma once
#include <string>

namespace dtr::options
{
    void Load();
    void Save();
    void Set(const std::string& line);   // key=value, as in the file (tests)
    void ResetDefaults();           // F1: not the key bindings, the window or what was chosen for the graphics card
    void ApplyHandheldPreset();

    // The frame rate: 30 (the game's own) to 360, or 0 = the monitor's.
    int Fps();                      // in effect
    int ConfiguredFps();
    int MonitorRefreshRate();
    void SetFps(int fps);
    void CycleFps();                // F6
    void SetFpsOverride(int fps);   // 30 while a full-screen video plays (video_mode), 0 = none
    float PacedFps();               // V-Sync and a rate that divides the screen's: what the limiter aims for, or 0
    bool UnevenPacing();            // V-Sync is on and the rate doesn't fit the screen
    double GameSpeed();             // dtr_fps.cpp

    constexpr int kGameCameraFov = 65, kMinCameraFov = 60, kMaxCameraFov = 110;   // degrees across, at 16:9
    constexpr int kMinAimView = 80, kMaxAimView = 200;                            // percent of the game's own

// Name, its key in dtr.ini, the default, the lowest and highest. On or off: 0 and 1.
#define DTR_OPTIONS(X)                                                 \
    X(ResolutionScale, resolution_scale, 1, 1, 3)                      \
    X(Antialiasing, antialiasing, 0, 0, 3)                             \
    X(Filter, filter, 0, 0, 3)                                         \
    X(Sharpness, sharpness, 50, 0, 100)                                \
    X(Vibration, vibration, 1, 0, 1)                                   \
    X(StickDeadzoneLeft, stick_deadzone_left, 0, 0, 50)                \
    X(StickDeadzoneRight, stick_deadzone_right, 0, 0, 50)              \
    X(Bloom, bloom, 100, 0, 100)                                       \
    X(MotionStrength, motion_strength, 50, 0, 100)                     \
    X(DofStrength, dof_strength, 50, 0, 100)                           \
    X(ColourStrength, colour_strength, 100, 0, 100)                    \
    X(ShakeStrength, shake_strength, 100, 0, 100)                      \
    X(OneHitKills, one_hit_kills, 0, 0, 1)                             \
    X(InfiniteAmmo, infinite_ammo, 0, 0, 1)                            \
    X(InfiniteGauge, infinite_focus, 0, 0, 1)                          \
    X(GodMode, god_mode, 0, 0, 1)                                      \
    X(CameraFov, field_of_view, kGameCameraFov, kMinCameraFov, kMaxCameraFov) \
    X(AimView, aim_view, 100, kMinAimView, kMaxAimView)                \
    X(AchievementPopups, achievement_popups, 1, 0, 1)                  \
    X(VideoMode, video_mode, 0, 0, 1)                                  \
    X(Brightness, brightness, 0, -50, 50)                              \
    X(Contrast, contrast, 100, 50, 150)                                \
    X(Gamma, gamma, 100, 50, 150)                                      \
    X(Saturation, saturation, 100, 0, 200)                             \
    X(ScreenFilter, screen_filter, 0, 0, 9)                            \
    X(ScreenFilterStrength, screen_filter_strength, 100, 0, 100)       \
    X(Ultrawide, ultrawide, 1, 0, 3)                                   \
    X(UltrawideScenes, ultrawide_scenes, 1, 0, 1)                      \
    X(Vsync, vsync, 0, 0, 1)                                           \
    X(ButtonPrompts, button_prompts, 0, 0, 3)                          \
    X(MouseAim, mouse_aim, 1, 0, 1)                                    \
    X(MouseSensitivity, mouse_sensitivity, 50, 1, 200)                 \
    X(MouseInvertY, mouse_invert_y, 0, 0, 1)                           \
    X(MouseNative, mouse_native, 1, 0, 1)                              \
    X(SkipIntro, skip_intro, 1, 0, 1)                                  \
    X(AnisotropicFiltering, anisotropic_filtering, 1, 0, 1)            \
    X(SaveBackups, save_backups, 1, 0, 1)                              \
    X(AsyncShaders, async_shaders, 1, 0, 1)                            \
    X(LanguageSetting, language, 0, 0, 6)                              \
    X(Fullscreen, fullscreen, 0, 0, 1)                                 \
    X(ShowFps, show_fps, 0, 0, 1)                                      \
    X(Renderer, renderer, 0, 0, 3)

#define X(name, key, fallback, lo, hi) \
    int name();                        \
    void Set##name(int v);
    DTR_OPTIONS(X)
#undef X

    struct Effects { int glow, motion, distance, colour, shake; };
    void SetEffects(const Effects& e);
    void SetColour(int brightness, int contrast, int gamma, int saturation);

    std::string Monitor();          // \\.\DISPLAY2, empty = the main one
    // Keys: "KEY", "KEY, KEY" or "NONE" for each of keybinds.h's actions; mouse buttons 0 to 4
    // (left, right, middle, back, forward): a controller button, ATTACK, AIM or NONE.
    std::string KeyBinding(int action);
    void SetKeyBinding(int action, const std::string& keys);
    std::string MouseBinding(int button);
    void SetMouseBinding(int button, const std::string& pad);
    int KeyBindingsVersion();       // another number whenever one of them changes
}
