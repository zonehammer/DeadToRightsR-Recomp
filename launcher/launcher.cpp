// Dead to Rights Retribution Launcher: a small settings window that edits dtr.ini (the same file the
// in-game F1 overlay uses) and starts DTRRetribution.exe. Drawn like the F1 menu
// (menu_ui.h); plain Win32, no dependencies.
#ifndef UNICODE
#define UNICODE
#endif
#define NOMINMAX
#include "dtr_version.h"
#include "keybinds.h"
#include "gpu_info.h"
#include "maintenance.h"
#include "theme.h"
#include "menu_ui.h"
#include "extras.h"
#include "saves.h"
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <commctrl.h>
#include <shellapi.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <xinput.h>
#include <mmsystem.h>
#include <wincodec.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include "pad.h"   // needs the standard headers and NOMINMAX from above

namespace fs = std::filesystem;

namespace
{
    // ---- dtr.ini: the lines as they are, values updated in place ----
    struct Ini
    {
        std::vector<std::string> lines;
        std::map<std::string, std::string> values;

        static std::string Trim(const std::string& s)
        {
            size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
            return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
        }

        void Load(const fs::path& path)
        {
            std::ifstream in(path);
            std::string line;
            while (std::getline(in, line))
            {
                lines.push_back(line);
                std::string t = Trim(line);
                size_t eq = t.find('=');
                if (t.empty() || t[0] == '#' || eq == std::string::npos)
                    continue;
                values[Trim(t.substr(0, eq))] = Trim(t.substr(eq + 1));
            }
        }

        std::string GetString(const std::string& key, const std::string& fallback) const
        {
            auto it = values.find(key);
            return it == values.end() || it->second.empty() ? fallback : it->second;
        }

        int Get(const std::string& key, int fallback) const
        {
            auto it = values.find(key);
            return it == values.end() || it->second.empty() ? fallback : std::atoi(it->second.c_str());
        }

        void Set(const std::string& key, int value) { SetString(key, std::to_string(value)); }

        void SetString(const std::string& key, const std::string& v)
        {
            values[key] = v;
            for (auto& line : lines)
            {
                std::string t = Trim(line);
                size_t eq = t.find('=');
                if (!t.empty() && t[0] != '#' && eq != std::string::npos && Trim(t.substr(0, eq)) == key)
                {
                    line = key + " = " + v;
                    return;
                }
            }
            lines.push_back(key + " = " + v);
        }

        bool Save(const fs::path& path) const
        {
            std::ofstream out(path, std::ios::trunc);
            if (!out)
                return false;
            if (lines.empty())
                out << "# Dead to Rights Retribution Recomp options (F1 in game opens the settings overlay)\n";
            for (auto& line : lines)
                out << line << "\n";
            return bool(out);
        }
    };

    // ---- Controls ----
    enum : int
    {
        kFps = 100, kUltrawide, kWideScenes, kResolution, kFullscreen, kShowFps,
        kFilter, kSharpness, kAntialiasing,
        kMouseAim, kMouseNative, kSensitivity, kInvertY, kVibration,
        kVideoMode, kPopups, kSkipIntro, kAniso, kSaveBackups, kBrightness, kContrast, kGamma, kSaturation, kScreenFilter, kFilterStrength, kBloom, kMotion, kDof, kColourFx, kShake, kAimView, kFov, kAsyncShaders, kRenderer, kLanguage, kDeadLeft, kDeadRight,
        kStatus, kPlay, kSaves, kClearShaders, kKeyboard,
        kVsync, kCheckUpdates, kGoBack, kReportBug, kUpdateText, kPrompts,
        kMonitor, kPadTest, kAchievements, kHandheld, kAddDlc, kCheatGod, kCheatOneHit, kCheatAmmo, kCheatFocus, kHelp, kTabFirst,   // the sections, in order
        kMenuOpenSaves = 500, kMenuBackup, kMenuImportZip, kMenuImportFolder, kMenuClearShaders, kMenuFreeSpace,

        kKeyFirst = 300,                       // one combo per keybinds action
        kKeysOk = kKeyFirst + dtr::keybinds::kActionCount, kKeysReset, kKeysCancel,
        kMouseFirst = 400,                     // one combo per mouse button
    };

    HWND s_window = nullptr, s_keysWindow = nullptr;
    HFONT s_font = nullptr;
    double s_scale = 1.0;
    fs::path s_dir, s_iniPath, s_gameDir, s_hddDir;
    Ini s_ini;

    // 0 = match the monitor; a rate from dtr.ini that isn't listed gets its own item.
    std::vector<int> s_fpsValues = { 30, 40, 60, 120, 144, 165, 240, 360, 0 };

    int S(int v) { return int(v * s_scale + 0.5); }

    HWND s_parent = nullptr;   // where Make() puts controls (the main window or the keyboard window)

    // Screen filters offered (ids in dtr.ini / dtr_colour.h).
    constexpr int kFilterIds[] = { 0, 1, 2, 3, 5, 9 };
    inline int FilterIndex(int id)
    {
        for (int i = 0; i < int(std::size(kFilterIds)); i++)
            if (kFilterIds[i] == id)
                return i;
        return 0;
    }
    HWND Make(const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id)
    {
        HWND h_ = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h), s_parent,
                                  reinterpret_cast<HMENU>(intptr_t(id)), GetModuleHandleW(nullptr), nullptr);
        SendMessageW(h_, WM_SETFONT, WPARAM(s_font), TRUE);
        dtr::theme::Style(h_);
        return h_;
    }

    HWND Item(int id) { return GetDlgItem(s_window, id); }
    HWND KeyItem(int id) { return GetDlgItem(s_keysWindow, id); }

    std::wstring Wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }

    // ---- Keyboard bindings window ----
    // Each action gets a list of the key names; a binding the list doesn't have
    // (two keys, "Q, F") is shown as an extra item so it survives unchanged.
    void SelectKey(int action, const std::string& value)
    {
        HWND c = KeyItem(kKeyFirst + action);
        SendMessageW(c, CB_RESETCONTENT, 0, 0);
        SendMessageW(c, CB_ADDSTRING, 0, LPARAM(L"NONE"));
        int sel = 0;
        for (int k = 0; k < dtr::keybinds::kKeyCount; k++)
        {
            SendMessageW(c, CB_ADDSTRING, 0, LPARAM(Wide(dtr::keybinds::kKeys[k].name).c_str()));
            if (value == dtr::keybinds::kKeys[k].name)
                sel = k + 1;
        }
        if (sel == 0 && value != "NONE" && !value.empty())
        {
            SendMessageW(c, CB_ADDSTRING, 0, LPARAM(Wide(value).c_str()));
            sel = dtr::keybinds::kKeyCount + 1;
        }
        SendMessageW(c, CB_SETCURSEL, WPARAM(sel), 0);
    }

    std::string SelectedKey(int action)
    {
        HWND c = KeyItem(kKeyFirst + action);
        int sel = int(SendMessageW(c, CB_GETCURSEL, 0, 0));
        wchar_t text[64] = {};
        if (sel >= 0)
            SendMessageW(c, CB_GETLBTEXT, WPARAM(sel), LPARAM(text));
        std::string out;
        for (wchar_t* p = text; *p; p++)
            out += char(*p);
        return out.empty() ? "NONE" : out;
    }

    // Mouse button combos: the controller button each one presses.
    void SelectMouse(int button, const std::string& value)
    {
        HWND c = KeyItem(kMouseFirst + button);
        SendMessageW(c, CB_RESETCONTENT, 0, 0);
        int sel = 0;
        for (int i = 0; i < dtr::keybinds::kPadChoiceCount; i++)
        {
            SendMessageW(c, CB_ADDSTRING, 0, LPARAM(Wide(dtr::keybinds::kPadChoices[i].label).c_str()));
            if (value == dtr::keybinds::kPadChoices[i].name)
                sel = i;
        }
        SendMessageW(c, CB_SETCURSEL, WPARAM(sel), 0);
    }

    std::string SelectedMouse(int button)
    {
        int sel = int(SendMessageW(KeyItem(kMouseFirst + button), CB_GETCURSEL, 0, 0));
        return sel >= 0 && sel < dtr::keybinds::kPadChoiceCount ? dtr::keybinds::kPadChoices[sel].name : "NONE";
    }

    void CloseKeys()
    {
        if (!s_keysWindow)
            return;
        EnableWindow(s_window, TRUE);
        DestroyWindow(s_keysWindow);
        s_keysWindow = nullptr;
        SetForegroundWindow(s_window);
    }

    LRESULT CALLBACK KeysProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg)
        {
        case WM_COMMAND:
            switch (LOWORD(wp))
            {
            case kKeysOk:
                for (int i = 0; i < dtr::keybinds::kActionCount; i++)
                    s_ini.SetString(std::string("key_") + dtr::keybinds::kActions[i].id, SelectedKey(i));
                for (int b = 0; b < 5; b++)
                    s_ini.SetString(dtr::keybinds::kMouseButtons[b].id, SelectedMouse(b));
                s_ini.Set("controls", dtr::keybinds::kControlsVersion);
                CloseKeys();
                return 0;
            case kKeysReset:
                for (int i = 0; i < dtr::keybinds::kActionCount; i++)
                    SelectKey(i, dtr::keybinds::kActions[i].fallback);
                for (int b = 0; b < 5; b++)
                    SelectMouse(b, dtr::keybinds::kMouseButtons[b].fallback);
                return 0;
            case kKeysCancel:
            case IDCANCEL:
                CloseKeys();
                return 0;
            }
            break;
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
        case WM_CTLCOLORLISTBOX:
        case WM_CTLCOLOREDIT:
        {
            LRESULT r = 0;
            dtr::theme::CtlColor(msg, wp, lp, r);
            return r;
        }
        case WM_NOTIFY:
        {
            LRESULT r = 0;
            if (dtr::theme::Notify(lp, r))
                return r;
            break;
        }
        case WM_CLOSE:
            CloseKeys();
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    void OpenKeys()
    {
        if (s_keysWindow)
            return;
        constexpr int kRows = (dtr::keybinds::kActionCount + 1) / 2;
        constexpr int kMouseRows = 3;   // five mouse buttons, two per row, under a heading
        RECT rc{ 0, 0, S(560), S(kRows * 30 + 64 + 28 + kMouseRows * 30) };
        DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
        AdjustWindowRect(&rc, style, FALSE);
        RECT owner;
        GetWindowRect(s_window, &owner);
        int w = rc.right - rc.left, h = rc.bottom - rc.top;
        s_keysWindow = CreateWindowExW(WS_EX_DLGMODALFRAME, L"DTRLauncherKeys", L"Keyboard and mouse bindings", style,
                                       (owner.left + owner.right - w) / 2, (owner.top + owner.bottom - h) / 2, w, h,
                                       s_window, nullptr, GetModuleHandleW(nullptr), nullptr);
        dtr::theme::DarkTitleBar(s_keysWindow);
        s_parent = s_keysWindow;
        // A settings file from before the new default keys (as options.cpp): old defaults move on.
        const bool oldKeys = s_ini.Get("controls", 1) < dtr::keybinds::kControlsVersion;
        auto bound = [&](const std::string& key, const char* old, const char* fallback) {
            std::string v = s_ini.GetString(key, fallback);
            return oldKeys && v == old ? std::string(fallback) : v;
        };
        for (int i = 0; i < dtr::keybinds::kActionCount; i++)
        {
            int x = (i % 2) * 280 + 12, y = (i / 2) * 30 + 12;
            Make(L"STATIC", Wide(dtr::keybinds::kActions[i].label).c_str(), SS_LEFT, x, y + 3, 120, 18, 0);
            Make(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, x + 124, y, 136, 300, kKeyFirst + i);
            std::string key = std::string("key_") + dtr::keybinds::kActions[i].id;
            SelectKey(i, bound(key, dtr::keybinds::kOldKeys[i], dtr::keybinds::kActions[i].fallback));
        }
        int my = kRows * 30 + 18;
        Make(L"STATIC", L"Mouse buttons (each presses a controller button)", SS_LEFT, 12, my, 400, 18, 0);
        for (int b = 0; b < 5; b++)
        {
            int x = (b % 2) * 280 + 12, y = my + 24 + (b / 2) * 30;
            Make(L"STATIC", Wide(dtr::keybinds::kMouseButtons[b].label).c_str(), SS_LEFT, x, y + 3, 120, 18, 0);
            Make(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, x + 124, y, 136, 300, kMouseFirst + b);
            SelectMouse(b, bound(dtr::keybinds::kMouseButtons[b].id, dtr::keybinds::kOldMouse[b], dtr::keybinds::kMouseButtons[b].fallback));
        }
        int by = my + 24 + kMouseRows * 30 + 4;
        Make(L"BUTTON", L"Reset to defaults", BS_PUSHBUTTON | WS_TABSTOP, 12, by, 140, 28, kKeysReset);
        Make(L"BUTTON", L"OK", BS_DEFPUSHBUTTON | WS_TABSTOP, 338, by, 100, 28, kKeysOk);
        Make(L"BUTTON", L"Cancel", BS_PUSHBUTTON | WS_TABSTOP, 448, by, 100, 28, kKeysCancel);
        s_parent = s_window;
        EnableWindow(s_window, FALSE);
        ShowWindow(s_keysWindow, SW_SHOW);
    }

    // ---- The options, a section at a time (menu_ui.h draws them) ----
    struct Section { const wchar_t* name; const wchar_t* help; std::vector<HWND> rows; };
    std::vector<Section> s_sections;
    int s_section = 0;

    void AddSection(const wchar_t* name, const wchar_t* help)
    {
        dtr::ui::Make(s_window, dtr::ui::Kind::Tab, kTabFirst + int(s_sections.size()), name, 0, 0, 10, 10, help);
        s_sections.push_back({ name, help, {} });
    }
    HWND AddRow(dtr::ui::Kind kind, int id, const wchar_t* label, const wchar_t* help)
    {
        auto& rows = s_sections.back().rows;
        HWND h = dtr::ui::Make(s_window, kind, id, label, dtr::ui::kPanelX, dtr::ui::kPanelY + dtr::ui::kRowH * float(rows.size()), dtr::ui::kRowW, dtr::ui::kRowH, help);
        rows.push_back(h);
        return h;
    }
    // A section with more rows than the panel holds: they go closer together.
    void Tighten()
    {
        using namespace dtr::ui;
        const auto& rows = s_sections.back().rows;
        const float pitch = std::min(kRowH, kPanelH / float(rows.size()));
        for (size_t i = 0; i < rows.size(); i++)
        {
            const float y = kPanelY + pitch * float(i);
            SetWindowPos(rows[i], nullptr, K(kPanelX), K(y), K(kPanelX + kRowW) - K(kPanelX), K(y + pitch) - K(y), SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
    HWND Combo(int id, const wchar_t* label, std::initializer_list<const wchar_t*> items, int selected, const wchar_t* help)
    {
        HWND c = AddRow(dtr::ui::Kind::List, id, label, help);
        for (auto* item : items)
            SendMessageW(c, CB_ADDSTRING, 0, LPARAM(item));
        SendMessageW(c, CB_SETCURSEL, WPARAM(selected), 0);
        return c;
    }
    void Check(int id, const wchar_t* label, bool on, const wchar_t* help)
    {
        SendMessageW(AddRow(dtr::ui::Kind::Check, id, label, help), BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    void Slider(int id, const wchar_t* label, int lo, int hi, int value, const wchar_t* suffix, const wchar_t* help)
    {
        HWND t = AddRow(dtr::ui::Kind::Slider, id, label, help);
        dtr::ui::Data(t)->suffix = suffix;
        SendMessageW(t, TBM_SETRANGE, TRUE, MAKELPARAM(lo, hi));
        SendMessageW(t, TBM_SETPOS, TRUE, value);
    }
    void Button(int id, const wchar_t* label, const wchar_t* button, const wchar_t* help)
    {
        dtr::ui::Data(AddRow(dtr::ui::Kind::Button, id, label, help))->button = button;
    }

    // Opens a section: its options, and the list drawn for it.
    void ShowSection(int pick)
    {
        using namespace dtr::ui;
        const int count = int(s_sections.size());
        s_section = std::clamp(pick, 0, count - 1);
        s_sectionHelp = s_sections[size_t(s_section)].help;
        SendMessageW(s_window, WM_SETREDRAW, FALSE, 0);
        for (int i = 0; i < count; i++)
        {
            HWND tab = Item(kTabFirst + i);
            Data(tab)->on = i == s_section;
            // The list at the left (menu_ui.h kListY / kListPitch).
            SetWindowPos(tab, nullptr, K(ItemX(i)), K(ItemY(i) - kListPitch * 0.45f), K(kListW), K(kListPitch * 0.9f), SWP_NOZORDER | SWP_NOACTIVATE);
            for (HWND row : s_sections[size_t(i)].rows)
                ShowWindow(row, i == s_section ? SW_SHOWNA : SW_HIDE);
        }
        SendMessageW(s_window, WM_SETREDRAW, TRUE, 0);
        if (s_help)
            SetWindowTextW(s_help, s_sectionHelp.c_str());
        RedrawWindow(s_window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_ERASE);
    }

    // assets in the launcher's folder or one above it (as the game looks for it).
    fs::path FindGame()
    {
        std::error_code ec;
        for (fs::path dir = s_dir; !dir.empty(); dir = dir.parent_path())
        {
            if (fs::exists(dir / "assets" / "default.xex", ec))
                return dir / "assets";
            if (dir == dir.parent_path())
                break;
        }
        return {};
    }

    void PaintBackground()
    {
        dtr::ui::PaintPage(std::wstring(DTR_VERSION_SHOWN, DTR_VERSION_SHOWN + std::strlen(DTR_VERSION_SHOWN)));
    }

    std::wstring s_padGuide;   // what the controller's buttons do, while one is connected

    void UpdateStatus()
    {
        std::wstring text;
        if (!fs::exists(s_dir / "DTRRetribution.exe"))
            text = L"DTRRetribution.exe is missing - the launcher must be next to it.";
        else if (s_gameDir.empty())
            text = L"Game files not found: put your extracted disc in the assets folder (with default.xex).";
        else if (!s_padGuide.empty())
            text = s_padGuide;
        else
            text = L"Game files: " + s_gameDir.wstring();
        SetWindowTextW(Item(kStatus), text.c_str());
        EnableWindow(Item(kPlay), fs::exists(s_dir / "DTRRetribution.exe") && !s_gameDir.empty());
    }

    bool Checked(int id) { return SendMessageW(Item(id), BM_GETCHECK, 0, 0) == BST_CHECKED; }
    int Selected(int id) { return int(SendMessageW(Item(id), CB_GETCURSEL, 0, 0)); }
    int Pos(int id) { return int(SendMessageW(Item(id), TBM_GETPOS, 0, 0)); }

    std::string ChosenMonitor(int sel);

    void SaveSettings()
    {
        int fps = Selected(kFps);
        s_ini.Set("fps", s_fpsValues[fps < 0 ? 0 : size_t(fps)]);
        s_ini.Set("resolution_scale", Selected(kResolution) + 1);
        s_ini.Set("ultrawide", Selected(kUltrawide));
        s_ini.Set("ultrawide_scenes", Checked(kWideScenes));
        s_ini.Set("fullscreen", Checked(kFullscreen));
        s_ini.Set("show_fps", Checked(kShowFps));
        s_ini.Set("filter", Selected(kFilter));
        s_ini.Set("sharpness", Pos(kSharpness));
        s_ini.Set("antialiasing", Selected(kAntialiasing));
        s_ini.Set("vsync", Checked(kVsync));
        s_ini.Set("mouse_aim", Checked(kMouseAim));
        s_ini.Set("mouse_sensitivity", Pos(kSensitivity));
        s_ini.Set("brightness", Pos(kBrightness));
        s_ini.Set("contrast", Pos(kContrast));
        s_ini.Set("gamma", Pos(kGamma));
        s_ini.Set("saturation", Pos(kSaturation));
        s_ini.Set("screen_filter", kFilterIds[std::clamp(Selected(kScreenFilter), 0, int(std::size(kFilterIds)) - 1)]);
        s_ini.Set("screen_filter_strength", Pos(kFilterStrength));
        s_ini.Set("bloom", Pos(kBloom));
        s_ini.Set("motion_strength", Pos(kMotion));
        s_ini.Set("dof_strength", Pos(kDof));
        s_ini.Set("colour_strength", Pos(kColourFx));
        s_ini.Set("shake_strength", Pos(kShake));
        s_ini.Set("god_mode", Checked(kCheatGod));
        s_ini.Set("one_hit_kills", Checked(kCheatOneHit));
        s_ini.Set("infinite_ammo", Checked(kCheatAmmo));
        s_ini.Set("infinite_focus", Checked(kCheatFocus));
        s_ini.Set("aim_view", Pos(kAimView));
        s_ini.Set("field_of_view", Pos(kFov));
        s_ini.Set("button_prompts", Selected(kPrompts));
        s_ini.Set("mouse_invert_y", Checked(kInvertY));
        s_ini.Set("mouse_native", Checked(kMouseNative));
        s_ini.Set("vibration", Checked(kVibration));
        s_ini.Set("stick_deadzone_left", Pos(kDeadLeft));
        s_ini.Set("stick_deadzone_right", Pos(kDeadRight));
        s_ini.Set("video_mode", Checked(kVideoMode));
        s_ini.Set("achievement_popups", Checked(kPopups));
        s_ini.Set("skip_intro", Checked(kSkipIntro));
        s_ini.Set("anisotropic_filtering", Checked(kAniso));
        s_ini.Set("save_backups", Checked(kSaveBackups));
        s_ini.Set("async_shaders", Checked(kAsyncShaders));
        s_ini.Set("renderer", Selected(kRenderer));
        {
            static const int kLanguageIds[] = { 0, 1, 4, 5, 6 };
            int pick = Selected(kLanguage);
            s_ini.Set("language", kLanguageIds[pick >= 0 && pick < 5 ? pick : 0]);
        }
        s_ini.SetString("monitor", ChosenMonitor(Selected(kMonitor)));
        if (!s_ini.Save(s_iniPath))
            MessageBoxW(s_window, L"Could not save dtr.ini.", L"Dead to Rights Retribution Launcher", MB_ICONERROR);
    }

    void Play()
    {
        SaveSettings();
        std::wstring exe = (s_dir / "DTRRetribution.exe").wstring();
        std::wstring cmd = L"\"" + exe + L"\"";
        STARTUPINFOW si{ sizeof(si) };
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, s_dir.c_str(), &si, &pi))
        {
            MessageBoxW(s_window, L"Could not start DTRRetribution.exe.", L"Dead to Rights Retribution Launcher", MB_ICONERROR);
            return;
        }
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        DestroyWindow(s_window);
    }

    // ---- Saves: back up and import ----
    // (where each version keeps them, and how they are read: saves.h)
    fs::path PlayerFolder() { return dtr::saves::PlayerFolder(s_hddDir); }
    fs::path SaveFolder() { return dtr::saves::SaveFolder(s_hddDir); }

    // PowerShell's Compress-Archive / Expand-Archive, hidden; true when it worked.
    bool PowerShell(const std::wstring& script)
    {
        std::wstring cmd = L"powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command \"" + script + L"\"";
        STARTUPINFOW si{ sizeof(si) };
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, s_dir.c_str(), &si,
                            &pi))
            return false;
        WaitForSingleObject(pi.hProcess, 120000);
        DWORD code = 1;
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return code == 0;
    }

    std::wstring Stamp()
    {
        SYSTEMTIME t;
        GetLocalTime(&t);
        wchar_t text[32];
        std::swprintf(text, 32, L"%04d-%02d-%02d_%02d-%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
        return text;
    }

    // Zips the saves and achievements to `zip`.
    bool BackupTo(const fs::path& zip)
    {
        std::error_code ec;
        std::vector<std::wstring> parts;
        for (const fs::path& p : { PlayerFolder(), s_hddDir / L"achievements.bin" })
            if (fs::exists(p, ec))
                parts.push_back(L"'" + p.wstring() + L"'");
        if (parts.empty())
            return false;
        std::wstring list;
        for (auto& p : parts)
            list += (list.empty() ? L"" : L",") + p;
        fs::create_directories(zip.parent_path(), ec);
        return PowerShell(L"Compress-Archive -Force -Path " + list + L" -DestinationPath '" + zip.wstring() + L"'") &&
               fs::exists(zip, ec);
    }

    bool HaveSaves()
    {
        std::error_code ec;
        return fs::exists(SaveFolder(), ec) && !fs::is_empty(SaveFolder(), ec);
    }

    void BackupSaves()
    {
        if (!HaveSaves())
        {
            MessageBoxW(s_window, L"There are no saves yet.", L"Dead to Rights Retribution Launcher", MB_ICONINFORMATION);
            return;
        }
        wchar_t file[MAX_PATH] = {};
        std::wstring name = L"DTR-saves-" + Stamp() + L".zip";
        wcsncpy(file, name.c_str(), MAX_PATH - 1);
        wchar_t docs[MAX_PATH] = {};
        SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, docs);
        OPENFILENAMEW ofn{ sizeof(ofn) };
        ofn.hwndOwner = s_window;
        ofn.lpstrFilter = L"Zip files (*.zip)\0*.zip\0";
        ofn.lpstrFile = file;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrInitialDir = docs;
        ofn.lpstrDefExt = L"zip";
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        if (!GetSaveFileNameW(&ofn))
            return;
        if (BackupTo(file))
        {
            std::wstring select = L"/select,\"" + std::wstring(file) + L"\"";
            ShellExecuteW(s_window, L"open", L"explorer.exe", select.c_str(), nullptr, SW_SHOWNORMAL);
            MessageBoxW(s_window, (L"Saves and achievements backed up to\n" + std::wstring(file)).c_str(), L"Dead to Rights Retribution Launcher",
                        MB_ICONINFORMATION);
        }
        else
            MessageBoxW(s_window, L"Couldn't make the backup.", L"Dead to Rights Retribution Launcher", MB_ICONWARNING);
    }

    void ImportSaves(bool fromZip)
    {
        fs::path source;
        if (fromZip)
        {
            wchar_t file[MAX_PATH] = {};
            OPENFILENAMEW ofn{ sizeof(ofn) };
            ofn.hwndOwner = s_window;
            ofn.lpstrFilter = L"Save backups (*.zip)\0*.zip\0";
            ofn.lpstrFile = file;
            ofn.nMaxFile = MAX_PATH;
            ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
            if (!GetOpenFileNameW(&ofn))
                return;
            source = file;
        }
        else
        {
            IFileOpenDialog* dlg = nullptr;
            if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog,
                                        reinterpret_cast<void**>(&dlg))))
                return;
            DWORD opts = 0;
            dlg->GetOptions(&opts);
            dlg->SetOptions(opts | FOS_PICKFOLDERS);
            dlg->SetTitle(L"The folder with your Dead to Rights Retribution saves (a save folder, or one above it: the game\\hdd_tu1 folder of 0.2.1, or Xenia's content folder)");
            IShellItem* item = nullptr;
            if (SUCCEEDED(dlg->Show(s_window)) && SUCCEEDED(dlg->GetResult(&item)))
            {
                PWSTR path = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
                {
                    source = path;
                    CoTaskMemFree(path);
                }
                item->Release();
            }
            dlg->Release();
            if (source.empty())
                return;
        }

        std::error_code ec;
        fs::path temp;
        fs::path from = source;
        if (fromZip)
        {
            wchar_t tmp[MAX_PATH];
            GetTempPathW(MAX_PATH, tmp);
            temp = fs::path(tmp) / (L"dtr-save-import-" + Stamp());
            fs::remove_all(temp, ec);
            if (!PowerShell(L"Expand-Archive -Force -Path '" + source.wstring() + L"' -DestinationPath '" + temp.wstring() + L"'"))
            {
                MessageBoxW(s_window, L"Couldn't open that zip.", L"Dead to Rights Retribution Launcher", MB_ICONWARNING);
                return;
            }
            from = temp;
        }
        fs::path saves = dtr::saves::Find(from);
        if (saves.empty())
        {
            fs::remove_all(temp, ec);
            MessageBoxW(s_window,
                        L"No Dead to Rights Retribution saves found there (a 4E4D07F5\\00000001 folder).",
                        L"Dead to Rights Retribution Launcher", MB_ICONWARNING);
            return;
        }
        // Our own backup also has achievements.bin at its top, the earlier version's achievements.ini, which
        // is four folders above its saves in a game folder.
        fs::path achievements;
        for (const fs::path& p : { from / L"achievements.bin", from / L"achievements.ini",
                                   saves.parent_path().parent_path().parent_path() / L"achievements.ini" })
            if (achievements.empty() && fs::exists(p, ec))
                achievements = p;
        const bool withAchievements = !achievements.empty();
        if (MessageBoxW(s_window,
                        (L"Import the saves from\n" + saves.wstring() + L"?\n\nYour current saves" +
                         std::wstring(withAchievements ? L" and achievements" : L"") +
                         L" are replaced. They're backed up first to hdd\\save-backups. Close the game before "
                         L"importing.")
                            .c_str(),
                        L"Dead to Rights Retribution Launcher", MB_YESNO | MB_ICONQUESTION) != IDYES)
        {
            fs::remove_all(temp, ec);
            return;
        }
        if (HaveSaves() && !BackupTo(s_hddDir / L"save-backups" / (L"before-import-" + Stamp() + L".zip")))
        {
            fs::remove_all(temp, ec);
            MessageBoxW(s_window, L"Couldn't back up the current saves, so nothing was imported.", L"Dead to Rights Retribution Launcher",
                        MB_ICONWARNING);
            return;
        }
        fs::path target = SaveFolder();
        fs::remove_all(target, ec);
        fs::create_directories(target, ec);
        const bool ok = dtr::saves::CopySaves(saves, target) && (!withAchievements || dtr::saves::CopyAchievements(achievements, s_hddDir));
        const bool dlc = ok && dtr::saves::CopyDlc(saves, s_hddDir);
        fs::remove_all(temp, ec);
        MessageBoxW(s_window, ok ? dlc ? L"Saves and DLC imported." : L"Saves imported." : L"Some files couldn't be copied (is the game running?).",
                    L"Dead to Rights Retribution Launcher", ok ? MB_ICONINFORMATION : MB_ICONWARNING);
    }

    // ---- Free up space: what only building needed (launcher/maintenance.h) ----
    fs::path OldRepo();   // below

    void FreeSpace()
    {
        std::vector<dtr::maintenance::Part> parts{ dtr::maintenance::Leftovers(s_dir), dtr::maintenance::OldVersion(OldRepo()) };
        uint64_t total = 0;
        std::wstring list;
        for (auto& p : parts)
            if (p.bytes)
            {
                total += p.bytes;
                list += L"  \u2022 " + p.what + L": " + dtr::maintenance::Size(p.bytes) + L"\n";
            }
        if (!total)
        {
            MessageBoxW(s_window, L"Nothing to clean up.", L"Dead to Rights Retribution Launcher", MB_ICONINFORMATION);
            return;
        }
        if (MessageBoxW(s_window,
                        (L"Delete these?\n\n" + list + L"\nThat frees " + dtr::maintenance::Size(total) +
                         L". The game keeps working, and your saves and settings stay. The next update downloads the "
                         L"tools again and rebuilds from scratch, so it takes as long as the first install.")
                            .c_str(),
                        L"Dead to Rights Retribution Launcher - free up space", MB_YESNO | MB_ICONQUESTION) != IDYES)
            return;
        bool ok = true;
        for (auto& p : parts)
            ok &= dtr::maintenance::Delete(p);
        MessageBoxW(s_window, ok ? (L"Freed " + dtr::maintenance::Size(total) + L".").c_str()
                                 : L"Some files couldn't be deleted (is something using them?).",
                    L"Dead to Rights Retribution Launcher", ok ? MB_ICONINFORMATION : MB_ICONWARNING);
    }

    // A small menu under a button.
    int ButtonMenu(int buttonId, std::initializer_list<std::pair<int, const wchar_t*>> items)
    {
        std::vector<dtr::ui::MenuItem> list;
        for (auto& [id, text] : items)
            list.push_back({ id, text ? text : L"", false });
        return dtr::ui::PickFrom(s_window, list, dtr::ui::BelowValue(Item(buttonId)), TPM_LEFTALIGN);
    }

    // ---- DLC and the title update (extras.h) ----
    // DLC packages are unpacked for the game to find when it starts. The title update goes beside the
    // disc's files: the next start builds the game's code again with it.
    void AddDlc()
    {
        std::vector<wchar_t> buffer(32768, L'\0');
        OPENFILENAMEW ofn{ sizeof(ofn) };
        ofn.hwndOwner = s_window;
        ofn.lpstrFilter = L"DLC packages and the title update (all files)\0*.*\0";
        ofn.lpstrFile = buffer.data();
        ofn.nMaxFile = DWORD(buffer.size());
        ofn.lpstrTitle = L"Your Dead to Rights Retribution DLC packages or title update";
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_EXPLORER;
        if (!GetOpenFileNameW(&ofn))
            return;
        // One file: its full path. Several: the folder, then each name.
        std::vector<fs::path> files;
        fs::path first = buffer.data();
        for (const wchar_t* p = buffer.data() + wcslen(buffer.data()) + 1; *p; p += wcslen(p) + 1)
            files.push_back(first / p);
        if (files.empty())
            files.push_back(first);

        SetCursor(LoadCursorW(nullptr, IDC_WAIT));
        std::wstring added, problems;
        bool updated = false;
        // Title updates often come in a zip: what is in it, unpacked to a folder of our own.
        std::error_code ec;
        std::vector<fs::path> unpacked;
        for (size_t i = 0; i < files.size(); i++)
        {
            char head[4] = {};
            std::ifstream(files[i], std::ios::binary).read(head, 4);
            if (std::memcmp(head, "PK\3\4", 4))
                continue;
            wchar_t tmp[MAX_PATH];
            GetTempPathW(MAX_PATH, tmp);
            const fs::path to = fs::path(tmp) / (L"dtr-add-" + Stamp() + L"-" + std::to_wstring(i)), zip = to.wstring() + L".zip";
            fs::remove_all(to, ec);
            fs::copy_file(files[i], zip, fs::copy_options::overwrite_existing, ec);   // (any file name will do then)
            if (PowerShell(L"Expand-Archive -Force -Path '" + zip.wstring() + L"' -DestinationPath '" + to.wstring() + L"'"))
            {
                unpacked.push_back(to);
                files.erase(files.begin() + ptrdiff_t(i--));
                for (fs::recursive_directory_iterator it(to, ec), end; it != end && !ec; it.increment(ec))
                    if (it->is_regular_file(ec) && it->file_size(ec) > 0x1000)   // (not a readme)
                        files.push_back(it->path());
            }
            fs::remove(zip, ec);
        }
        for (const fs::path& path : files)
        {
            dtr::extras::File file = dtr::extras::Identify(path);
            if (file.kind == dtr::extras::Kind::Dlc && dtr::extras::AddDlc(file, s_hddDir))
            {
                added += L"  \u2022 " + file.name + L"\n";
                continue;
            }
            if (file.kind == dtr::extras::Kind::TitleUpdate && dtr::extras::AddTitleUpdate(file, s_gameDir))
            {
                added += L"  \u2022 " + file.name + L"\n";
                updated = true;
                continue;
            }
            problems += L"  \u2022 " + file.name + L": " + file.why + L"\n";
        }
        for (const fs::path& p : unpacked)
            fs::remove_all(p, ec);
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        std::wstring text;
        if (!added.empty())
            text += L"Added:\n" + added + L"\nStart the game (or restart it) to use it.";
        if (updated)
            text += L" With the title update the game prepares itself once more, which takes a minute or a few.";
        if (!added.empty() && !dtr::extras::HasTitleUpdate(s_gameDir))
            text += L"\n\nThe GAC Pack's two missions also need the game's title update: add your copy of it here too.";
        if (!problems.empty())
            text += std::wstring(text.empty() ? L"" : L"\n\n") + L"Not added:\n" + problems;
        if (!text.empty())
            MessageBoxW(s_window, text.c_str(), L"Dead to Rights Retribution Launcher - DLC", added.empty() ? MB_ICONWARNING : MB_ICONINFORMATION);
    }

    void OpenSaves()
    {
        std::error_code ec;
        fs::create_directories(s_hddDir, ec);
        ShellExecuteW(s_window, L"open", s_hddDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    void ClearShaders()
    {
        fs::path dir = s_dir / "cache";
        std::error_code ec;
        if (!fs::exists(dir, ec))
        {
            MessageBoxW(s_window, L"The shader cache is already empty.", L"Dead to Rights Retribution Launcher", MB_ICONINFORMATION);
            return;
        }
        if (MessageBoxW(s_window,
                        L"Delete the shader cache?\n\nIt is rebuilt as you play; effects stutter once more the "
                        L"first time they appear.",
                        L"Dead to Rights Retribution Launcher", MB_YESNO | MB_ICONQUESTION) != IDYES)
            return;
        fs::remove_all(dir, ec);
        MessageBoxW(s_window, ec ? L"Some files could not be deleted (is the game running?)." : L"Shader cache cleared.",
                    L"Dead to Rights Retribution Launcher", ec ? MB_ICONWARNING : MB_ICONINFORMATION);
    }

    // ---- Update check: the latest release on GitHub vs. this build ----
    constexpr UINT kUpdateResult = WM_APP + 1;   // lParam: new std::wstring*
    constexpr UINT kUpdateProgress = WM_APP + 21, kUpdateDownloaded = WM_APP + 22, kBackProgress = WM_APP + 23, kBackDone = WM_APP + 24;

    std::string HttpsGet(const wchar_t* host, const wchar_t* path,
                         const std::function<void(uint64_t, uint64_t)>& progress = {})
    {
        std::string body;
        HINTERNET session = WinHttpOpen(L"DTR-Launcher", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                        WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session)
            return body;
        WinHttpSetTimeouts(session, 5000, 5000, 5000, 5000);
        HINTERNET connect = WinHttpConnect(session, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
        HINTERNET request = connect ? WinHttpOpenRequest(connect, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                                         WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                                    : nullptr;
        if (request && WinHttpSendRequest(request, L"Accept: application/vnd.github+json\r\n", DWORD(-1), nullptr, 0,
                                          0, 0) &&
            WinHttpReceiveResponse(request, nullptr))
        {
            DWORD length = 0, lengthSize = sizeof(length), size = 0;
            WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &length, &lengthSize, nullptr);
            while (WinHttpQueryDataAvailable(request, &size) && size)
            {
                std::string chunk(size, '\0');
                DWORD read = 0;
                if (!WinHttpReadData(request, chunk.data(), size, &read) || !read)
                    break;
                body.append(chunk.data(), read);
                if (progress)
                    progress(body.size(), length);
            }
        }
        if (request)
            WinHttpCloseHandle(request);
        if (connect)
            WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return body;
    }

    // "0.1.0" -> {0, 1, 0}
    std::vector<int> VersionNumbers(const std::string& v)
    {
        std::vector<int> out;
        int n = -1;
        for (char c : v)
        {
            if (c >= '0' && c <= '9')
                n = (n < 0 ? 0 : n * 10) + (c - '0');
            else if (c == '.' && n >= 0)
            {
                out.push_back(n);
                n = -1;
            }
            else if (n >= 0 || !out.empty())
                break;
        }
        if (n >= 0)
            out.push_back(n);
        return out;
    }

    std::atomic<bool> s_updateAvailable{ false };

    // A release's file. Percentages go to the window, if there is one.
    bool Download(const std::wstring& path, const fs::path& to)
    {
        bool whole = false;
        const std::string body = HttpsGet(L"github.com", (L"/zonehammer/DeadToRightsR-Recomp/releases/" + path).c_str(),
                                          [shown = -1, &whole](uint64_t done, uint64_t total) mutable {
            whole = done == total;
            const int percent = total ? int(done * 100 / total) : 0;
            if (s_window && percent != shown)
                PostMessageW(s_window, kUpdateProgress, WPARAM(shown = percent), 0);
        });
        if (body.size() < 0x10000 || body.compare(0, 2, "MZ") || !whole)
            return false;
        std::ofstream out(to, std::ios::binary | std::ios::trunc);
        out.write(body.data(), std::streamsize(body.size()));
        out.close();
        return bool(out);
    }

    bool DownloadSetup(const fs::path& to) { return Download(L"latest/download/DTRSetup.exe", to); }

    fs::path DownloadedSetup()
    {
        wchar_t tmp[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        return fs::path(tmp) / L"DTRSetup-update.exe";
    }

    void UpdateNow()
    {
        if (MessageBoxW(s_window,
                        L"Update to the latest version?\n\nThis needs a rebuild: the first start afterwards prepares the game for this PC again, "
                        L"which takes a few minutes.\n\nThe new Setup is downloaded (about 110 MB) and puts the new version over "
                        L"this one, then the launcher opens again. Your saves and settings stay. Close the game first.",
                        L"Dead to Rights Retribution Launcher", MB_YESNO | MB_ICONQUESTION) != IDYES)
            return;
        SaveSettings();
        EnableWindow(Item(kCheckUpdates), FALSE);
        std::thread([] { PostMessageW(s_window, kUpdateDownloaded, DownloadSetup(DownloadedSetup()), 0); }).detach();
    }

    // Setup runs from the temporary folder and waits for this launcher to close.
    void RunDownloadedSetup(bool downloaded)
    {
        std::wstring folder = s_dir.wstring();
        if (folder.ends_with(L'\\'))   // "H:\" would swallow the closing quote
            folder += L'\\';
        std::wstring cmd = L"\"" + DownloadedSetup().wstring() + L"\" --update \"" + folder + L"\"";
        STARTUPINFOW si{ sizeof(si) };
        PROCESS_INFORMATION pi{};
        if (downloaded && CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr,
                                         DownloadedSetup().parent_path().c_str(), &si, &pi))
        {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            DestroyWindow(s_window);
            return;
        }
        EnableWindow(Item(kCheckUpdates), TRUE);
        SetWindowTextW(Item(kUpdateText), L"The download didn't work. Get DTRSetup.exe from the release page and run it on this folder.");
        ShellExecuteW(s_window, L"open", L"https://github.com/zonehammer/DeadToRightsR-Recomp/releases/latest", nullptr, nullptr,
                      SW_SHOWNORMAL);
    }

    void CheckForUpdates()
    {
        if (s_updateAvailable)
        {
            UpdateNow();
            return;
        }
        SetWindowTextW(Item(kUpdateText), L"Checking...");
        EnableWindow(Item(kCheckUpdates), FALSE);
        std::thread([] {
            std::string json = HttpsGet(L"api.github.com", L"/repos/zonehammer/DeadToRightsR-Recomp/releases/latest");
            std::wstring* text = new std::wstring;
            size_t at = json.find("\"tag_name\"");
            size_t q1 = at == std::string::npos ? at : json.find('"', json.find(':', at) + 1);
            size_t q2 = q1 == std::string::npos ? q1 : json.find('"', q1 + 1);
            if (q2 == std::string::npos)
                *text = json.find("\"Not Found\"") != std::string::npos ? L"No release published yet."
                                                                          : L"Couldn't reach GitHub (offline?).";
            else
            {
                std::string tag = json.substr(q1 + 1, q2 - q1 - 1);
                std::vector<int> latest = VersionNumbers(tag), mine = VersionNumbers(DTR_VERSION);
                std::wstring wtag(tag.begin(), tag.end());
                if (latest > mine)
                {
                    *text = L"Version " + wtag + L" is out: press Update now to get it.";
                    s_updateAvailable = true;
                }
                else
                    *text = L"Up to date (latest release " + wtag + L").";
            }
            PostMessageW(s_window, kUpdateResult, 0, LPARAM(text));
        }).detach();
    }

    // ---- Back to version 0.2.1 ----
    // Somebody who updated from it has it beside this one still (tools\build.py keeps its folder as
    // old-0.2.1). Otherwise its own Setup builds it from this game's files, in a folder beside this one.
    constexpr const wchar_t* kOldVersion = L"0.2.1";
    constexpr const char* kOldSetupSha256 = "f0e7efefafd9681cc41cb22b81300b1971bfc774a7d16c97a040aca098a48af0";
    HANDLE s_backJob = nullptr;   // 0.2.1's Setup and everything it starts
    std::atomic<bool> s_goingBack{ false };

    // The source folder this copy was installed into by an update from 0.2.1; empty for a Setup install.
    fs::path OldRepo()
    {
        std::error_code ec;
        const fs::path repo = s_dir.parent_path().parent_path();
        return fs::exists(repo / L"tools" / L"build.py", ec) && fs::exists(repo / L".git", ec) ? repo : fs::path();
    }

    // Where 0.2.1 gets built when there is none.
    fs::path OldRoot()
    {
        const fs::path repo = OldRepo();
        return (repo.empty() ? s_dir.parent_path() : repo.parent_path()) / (std::wstring(L"DTR-") + kOldVersion);
    }

    fs::path OldLauncher()
    {
        std::error_code ec;
        const fs::path repo = OldRepo(), built = OldRoot() / L"dtr-recomp";
        std::vector<fs::path> places;
        if (!repo.empty())
            for (const wchar_t* name : { L"old-0.2.1-tu1", L"old-0.2.1" })
                places.push_back(repo / name);
        for (const wchar_t* name : { L"build-tu1", L"build" })
            places.push_back(built / name);
        for (const fs::path& p : places)
            if (fs::exists(p / L"runtime" / L"DTRLauncher.exe", ec) && fs::exists(p / L"runtime" / L"DTRRecomp.exe", ec))
                return p / L"runtime" / L"DTRLauncher.exe";
        return {};
    }

    // The saves folder that launcher's game uses: the title update's build keeps its own.
    fs::path OldHdd(const fs::path& launcher)
    {
        const fs::path build = launcher.parent_path().parent_path();
        return build.parent_path() / L"game" / (build.filename().wstring().ends_with(L"-tu1") ? L"hdd_tu1" : L"hdd");
    }

    std::string Sha256(const fs::path& file)
    {
        std::ifstream in(file, std::ios::binary);
        std::string data((std::istreambuf_iterator<char>(in)), {}), out;
        UCHAR hash[32];
        if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, PUCHAR(data.data()), ULONG(data.size()), hash, sizeof hash))
            return {};
        char hex[3];
        for (UCHAR b : hash)
            out += (std::snprintf(hex, 3, "%02x", b), hex);
        return out;
    }

    void Tell(const std::wstring& text) { if (s_window) PostMessageW(s_window, kBackProgress, 0, LPARAM(new std::wstring(text))); }

    // The title update built into this version, unpacked to `to`: its default.xexp is what 0.2.1 needs of it.
    // Empty for the disc's version.
    fs::path UnpackTitleUpdate(const fs::path& to)
    {
        std::error_code ec;
        for (fs::directory_iterator it(s_gameDir, ec), end; it != end && !ec; it.increment(ec))
            if (it->path().filename().wstring().rfind(L"TU_", 0) == 0)
            {
                fs::remove_all(to, ec);
                dtr::stfs::Reader package(it->path());
                if (package.Ok() && package.ExtractTo(to) && fs::exists(to / L"default.xexp", ec))
                    return to / L"default.xexp";
                break;
            }
        return {};
    }

    // 0.2.1's Setup, without a window; its progress lines go to this one. Empty, or what went wrong. Without a window it
    // doesn't look at --extra, but builds with the title update that is in the source folder: that goes there
    // as soon as the source does.
    std::wstring RunOldSetup(const fs::path& setup, const fs::path& xexp);

    std::wstring BuildOld()
    {
        std::error_code ec;
        wchar_t tmp[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        fs::path setup = fs::path(tmp) / L"DTRSetup-0.2.1.exe";
        if (!fs::exists(setup, ec) || Sha256(setup) != kOldSetupSha256)
        {
            Tell(L"Downloading version 0.2.1's Setup");
            if (!Download(L"download/v0.2.1/DTRSetup.exe", setup) || Sha256(setup) != kOldSetupSha256)
                return L"Version 0.2.1's Setup couldn't be downloaded. Are you online?";
        }
        const fs::path root = OldRoot();
        fs::create_directories(root, ec);
        if (!fs::is_directory(root, ec))
            return L"The folder " + root.wstring() + L" can't be made.";
        const fs::path unpacked = root / L"title-update", xexp = UnpackTitleUpdate(unpacked);
        const auto built = [&] { return fs::exists(root / L"dtr-recomp" / (xexp.empty() ? L"build" : L"build-tu1") / L"runtime" / L"DTRRecomp.exe", ec); };
        std::wstring why = RunOldSetup(setup, xexp);
        if (why.empty() && !built())   // the title update came too late for that run
            why = RunOldSetup(setup, xexp);
        fs::remove_all(unpacked, ec);
        return !why.empty() || (built() && !OldLauncher().empty()) ? why
               : L"Version 0.2.1 couldn't be built. " + (root / L"setup.log").wstring() + L" says why.";
    }

    std::wstring RunOldSetup(const fs::path& setup, const fs::path& xexp)
    {
        std::error_code ec;
        const fs::path root = OldRoot(), repo = root / L"dtr-recomp";
        std::wstring cmd = L"\"" + setup.wstring() + L"\" --prepare \"--game=" + s_gameDir.wstring() + L"\" --out \"" + root.wstring() + L"\"";
        SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
        HANDLE readPipe, writePipe;
        if (!CreatePipe(&readPipe, &writePipe, &sa, 0))
            return L"Setup couldn't be started.";
        SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOW si{ sizeof(si) };
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = si.hStdError = writePipe;
        PROCESS_INFORMATION pi{};
        const BOOL started = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED, nullptr, root.c_str(), &si, &pi);
        CloseHandle(writePipe);
        if (!started)
        {
            CloseHandle(readPipe);
            return L"Setup couldn't be started.";
        }
        AssignProcessToJobObject(s_backJob, pi.hProcess);
        ResumeThread(pi.hThread);
        std::atomic<bool> running{ true };
        std::thread put([&] {
            std::error_code e;
            const fs::path to = repo / L"game" / L"title_update" / L"default.xexp", part = to.wstring() + L".part";
            while (running && !xexp.empty() && !fs::exists(to, e))
            {
                if (fs::exists(repo / L"tools" / L"title_update.py", e))
                {
                    fs::create_directories(to.parent_path(), e);
                    fs::copy_file(xexp, part, fs::copy_options::overwrite_existing, e);
                    fs::rename(part, to, e);
                }
                Sleep(50);
            }
        });
        std::string pending, last;
        char buf[4096];
        for (DWORD n; ReadFile(readPipe, buf, sizeof buf, &n, nullptr) && n;)
        {
            pending.append(buf, n);
            for (size_t p; (p = pending.find('\n')) != std::string::npos; pending.erase(0, p + 1))
            {
                last = pending.substr(0, p);
                double part = 0;
                int used = 0;
                if (std::sscanf(last.c_str(), "progress %lf %n", &part, &used) == 1 && used)
                    Tell(L"Rebuilding version 0.2.1: " + std::to_wstring(int(part * 100)) + L"%. " + Wide(Ini::Trim(last.substr(size_t(used)))));
            }
        }
        WaitForSingleObject(pi.hProcess, INFINITE);
        running = false;
        put.join();
        DWORD code = 1;
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        CloseHandle(readPipe);
        if (code)
            return L"Version 0.2.1 couldn't be built. " + (root / L"setup.log").wstring() + L" says why.";
        return {};
    }

    // Everything but the questions. The settings only go to a 0.2.1 that has none of its own.
    std::wstring GoBack()
    {
        std::error_code ec;
        if (OldLauncher().empty())
            if (const std::wstring why = BuildOld(); !why.empty())
                return why;
        const fs::path old = OldLauncher(), ini = old.parent_path() / L"dtr.ini";
        if (!fs::exists(ini, ec))
            fs::copy_file(s_iniPath, ini, ec);
        if (dtr::saves::ToOld(s_hddDir, OldHdd(old), Stamp()) == dtr::saves::Carried::Failed)
            return L"Your saves couldn't be copied to version 0.2.1. Is the game running? Nothing was lost: they are still in this version.";
        return {};
    }

    void PointShortcut(const fs::path& target)
    {
        wchar_t desktop[MAX_PATH];
        std::error_code ec;
        if (FAILED(SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, desktop)))
            return;
        const fs::path shortcut = fs::path(desktop) / L"Dead to Rights Retribution Recompiled.lnk";
        IShellLinkW* link = nullptr;
        if (!fs::exists(shortcut, ec) ||
            FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void**>(&link))))
            return;
        link->SetPath(target.c_str());
        link->SetWorkingDirectory(target.parent_path().c_str());
        link->SetDescription(L"Dead to Rights Retribution Recompiled");
        IPersistFile* file = nullptr;
        if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file))))
        {
            file->Save(shortcut.c_str(), TRUE);
            file->Release();
        }
        link->Release();
    }

    void AskGoBack()
    {
        const wchar_t* title = L"Dead to Rights Retribution Launcher";
        if (s_goingBack)
            return;
        if (s_gameDir.empty())
        {
            MessageBoxW(s_window, L"The game's files aren't here, so version 0.2.1 can't be made from them.", title, MB_ICONWARNING);
            return;
        }
        const bool kept = !OldLauncher().empty();
        const std::wstring text =
            std::wstring(L"Go back to version 0.2.1?\n\n") +
            (kept ? L"Version 0.2.1 is still on this PC, so this time it starts right away. Coming back here with its Update button "
                    L"needs a rebuild, which takes a few minutes."
                  : L"This needs a rebuild. Version 0.2.1 is built on this PC from your game's files: 10 to 30 minutes, longer if the "
                    L"build tools have to be downloaded, and about 15 GB of space. Keep this window open until it is done.") +
            L"\n\nYour saves, achievements and DLC come along, and this version stays installed. Close the game first.";
        if (MessageBoxW(s_window, text.c_str(), title, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
            return;
        SaveSettings();
        s_goingBack = true;
        EnableWindow(Item(kGoBack), FALSE);
        EnableWindow(Item(kCheckUpdates), FALSE);
        std::thread([] { PostMessageW(s_window, kBackDone, 0, LPARAM(new std::wstring(GoBack()))); }).detach();
    }

    void WentBack(const std::wstring& why)
    {
        s_goingBack = false;
        EnableWindow(Item(kGoBack), TRUE);
        EnableWindow(Item(kCheckUpdates), TRUE);
        SetWindowTextW(Item(kUpdateText), L"");
        if (!why.empty())
        {
            MessageBoxW(s_window, why.c_str(), L"Dead to Rights Retribution Launcher", MB_ICONWARNING);
            return;
        }
        const fs::path old = OldLauncher();
        PointShortcut(old);
        ShellExecuteW(s_window, L"open", old.c_str(), nullptr, old.parent_path().c_str(), SW_SHOWNORMAL);
        DestroyWindow(s_window);
    }

    // ---- Bug report: the log, dtr.ini and system info in a zip ----
    std::wstring RegString(const wchar_t* key, const wchar_t* value)
    {
        wchar_t buf[256] = {};
        DWORD size = sizeof(buf);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, key, value, RRF_RT_REG_SZ, nullptr, buf, &size) == ERROR_SUCCESS)
            return buf;
        return L"?";
    }

    void ReportBug()
    {
        std::error_code ec;
        fs::path dir = s_dir / L"bug-report";
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
        for (const wchar_t* name : { L"logs\\DTRRetribution.log", L"dtr.ini" })
            if (fs::exists(s_dir / name, ec))
                fs::copy_file(s_dir / name, dir / fs::path(name).filename(), fs::copy_options::overwrite_existing, ec);
        {
            std::wofstream info(dir / L"system.txt");
            info << L"Dead to Rights Retribution Recomp " << std::wstring(DTR_VERSION, DTR_VERSION + std::strlen(DTR_VERSION)) << L"\n";
            const wchar_t* nt = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
            info << L"Windows: " << RegString(nt, L"ProductName") << L" " << RegString(nt, L"DisplayVersion")
                 << L" build " << RegString(nt, L"CurrentBuild") << L"\n";
            info << L"CPU: " << RegString(L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString")
                 << L"\n";
            DISPLAY_DEVICEW dev{ sizeof(dev) };
            for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &dev, 0); i++)
                if (dev.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP)
                    info << L"GPU: " << dev.DeviceString << L"\n";
            MEMORYSTATUSEX mem{ sizeof(mem) };
            GlobalMemoryStatusEx(&mem);
            info << L"RAM: " << (mem.ullTotalPhys >> 20) << L" MB\n";
            info << L"Screen: " << GetSystemMetrics(SM_CXSCREEN) << L"x" << GetSystemMetrics(SM_CYSCREEN) << L"\n";
        }
        SYSTEMTIME t;
        GetLocalTime(&t);
        wchar_t name[64];
        std::swprintf(name, 64, L"DTR-bug-report-%04d%02d%02d-%02d%02d.zip", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
        fs::path zip = s_dir / name;
        std::wstring cmd = L"powershell -NoProfile -NonInteractive -Command \"Compress-Archive -Force -Path '" +
                           (dir / L"*").wstring() + L"' -DestinationPath '" + zip.wstring() + L"'\"";
        STARTUPINFOW si{ sizeof(si) };
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi{};
        bool ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                                 s_dir.c_str(), &si, &pi);
        if (ok)
        {
            WaitForSingleObject(pi.hProcess, 30000);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
        if (!ok || !fs::exists(zip, ec))
        {
            MessageBoxW(s_window, (L"Couldn't make the zip. The files are in:\n" + dir.wstring()).c_str(),
                        L"Dead to Rights Retribution Launcher", MB_ICONWARNING);
            ShellExecuteW(s_window, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return;
        }
        fs::remove_all(dir, ec);
        std::wstring select = L"/select,\"" + zip.wstring() + L"\"";
        ShellExecuteW(s_window, L"open", L"explorer.exe", select.c_str(), nullptr, SW_SHOWNORMAL);
        if (MessageBoxW(s_window,
                        (std::wstring(L"Saved ") + name +
                         L" (logs, settings and system info - nothing else).\n\nOpen the GitHub issue page to "
                         L"report the bug? Attach the zip and describe what happened.")
                            .c_str(),
                        L"Dead to Rights Retribution Launcher", MB_YESNO | MB_ICONINFORMATION) == IDYES)
            ShellExecuteW(s_window, L"open", L"https://github.com/zonehammer/DeadToRightsR-Recomp/issues/new", nullptr, nullptr,
                          SW_SHOWNORMAL);
    }

    // ---- Monitor choice (dtr.ini monitor = \\.\DISPLAYn; empty = the main display) ----
    std::vector<std::wstring> s_monitors;   // device names, in the combo's order after "Main display"

    void FillMonitors(HWND combo, const std::string& chosen)
    {
        struct Ctx { HWND combo; const std::string* chosen; int sel; };
        Ctx c{ combo, &chosen, 0 };
        SendMessageW(combo, CB_ADDSTRING, 0, LPARAM(L"Main display"));
        s_monitors.clear();
        EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT, LPARAM p) -> BOOL {
            auto* c = reinterpret_cast<Ctx*>(p);
            MONITORINFOEXW info{};
            info.cbSize = sizeof(info);
            if (!GetMonitorInfoW(m, &info)) return TRUE;
            DEVMODEW mode{};
            mode.dmSize = sizeof(mode);
            EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode);
            std::wstring name = info.szDevice;
            std::wstring shortName = name.substr(name.find_last_of(L'\\') + 1);   // DISPLAY2
            wchar_t text[160];
            std::swprintf(text, 160, L"%ls: %ldx%ld, %lu Hz%ls", shortName.c_str(), info.rcMonitor.right - info.rcMonitor.left,
                          info.rcMonitor.bottom - info.rcMonitor.top, mode.dmDisplayFrequency,
                          (info.dwFlags & MONITORINFOF_PRIMARY) ? L" (main)" : L"");
            SendMessageW(c->combo, CB_ADDSTRING, 0, LPARAM(text));
            s_monitors.push_back(name);
            std::wstring want(c->chosen->begin(), c->chosen->end());
            if (!want.empty() && _wcsicmp(want.c_str(), name.c_str()) == 0)
                c->sel = int(s_monitors.size());
            return TRUE;
        }, reinterpret_cast<LPARAM>(&c));
        SendMessageW(combo, CB_SETCURSEL, WPARAM(c.sel), 0);
    }

    std::string ChosenMonitor(int sel)
    {
        if (sel <= 0 || size_t(sel) > s_monitors.size()) return {};
        const std::wstring& w = s_monitors[size_t(sel) - 1];
        return std::string(w.begin(), w.end());   // \\.\DISPLAYn: ASCII
    }

    // ---- Small tool windows: achievements, controller test ----
    HWND s_toolWindow = nullptr;

    HWND OpenTool(const wchar_t* cls, const wchar_t* title, int w, int h)
    {
        if (s_toolWindow)
            DestroyWindow(s_toolWindow);
        RECT rc{ 0, 0, S(w), S(h) };
        DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
        AdjustWindowRect(&rc, style, FALSE);
        RECT owner;
        GetWindowRect(s_window, &owner);
        int ww = rc.right - rc.left, hh = rc.bottom - rc.top;
        s_toolWindow = CreateWindowExW(0, cls, title, style, (owner.left + owner.right - ww) / 2,
                                       (owner.top + owner.bottom - hh) / 2, ww, hh, s_window, nullptr,
                                       GetModuleHandleW(nullptr), nullptr);
        dtr::theme::DarkTitleBar(s_toolWindow);
        return s_toolWindow;
    }

    std::wstring FromUtf8(const std::string& s)
    {
        if (s.empty()) return {};
        int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
        std::wstring w(size_t(std::max(n, 0)), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
        return w;
    }

    // The game writes <hdd>/achievements_list.txt (tab-separated: id, gamerscore,
    // unlocked, unlock time, secret, name, description).
    void OpenAchievements()
    {
        std::ifstream in(s_hddDir / "achievements_list.txt");
        if (!in)
        {
            MessageBoxW(s_window, L"No achievements list yet: start the game once and it is written.", L"Dead to Rights Retribution Launcher",
                        MB_ICONINFORMATION);
            return;
        }
        struct Row { std::wstring name, desc, when; int points; bool unlocked; };
        std::vector<Row> rows;
        int got = 0, total = 0, pts = 0, totalPts = 0;
        std::string line;
        while (std::getline(in, line))
        {
            if (line.empty() || line[0] == '#') continue;
            std::vector<std::string> f;
            size_t a = 0;
            for (size_t b; (b = line.find('\t', a)) != std::string::npos; a = b + 1)
                f.push_back(line.substr(a, b - a));
            f.push_back(line.substr(a));
            if (f.size() < 7) continue;
            Row r;
            r.points = std::atoi(f[1].c_str());
            r.unlocked = f[2] == "1";
            r.name = FromUtf8(f[5]);
            r.desc = FromUtf8(f[6]);
            if (!f[6].empty() && f[6].back() == '\r') r.desc.pop_back();
            unsigned long long t = std::strtoull(f[3].c_str(), nullptr, 10);
            if (r.unlocked && t)
            {
                // A FILETIME (100 ns since 1601) or a Unix time.
                FILETIME ft;
                ULARGE_INTEGER u;
                u.QuadPart = t > 100000000000ull ? t : t * 10000000ull + 116444736000000000ull;
                ft.dwLowDateTime = u.LowPart;
                ft.dwHighDateTime = u.HighPart;
                SYSTEMTIME st, local;
                FileTimeToSystemTime(&ft, &st);
                SystemTimeToTzSpecificLocalTime(nullptr, &st, &local);
                wchar_t d[64];
                std::swprintf(d, 64, L"%04d-%02d-%02d", local.wYear, local.wMonth, local.wDay);
                r.when = d;
            }
            else if (r.unlocked)
                r.when = L"yes";
            total++;
            totalPts += r.points;
            if (r.unlocked) { got++; pts += r.points; }
            rows.push_back(std::move(r));
        }
        std::stable_sort(rows.begin(), rows.end(), [](const Row& x, const Row& y) { return x.unlocked > y.unlocked; });
        wchar_t title[128];
        std::swprintf(title, 128, L"Achievements: %d of %d, %d of %d G", got, total, pts, totalPts);
        HWND w = OpenTool(L"DTRLauncherTool", title, 640, 420);
        HWND list = CreateWindowExW(0, WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_NOSORTHEADER,
                                    S(8), S(8), S(624), S(404), w, nullptr, GetModuleHandleW(nullptr), nullptr);
        SendMessageW(list, WM_SETFONT, WPARAM(s_font), TRUE);
        ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT);
        dtr::theme::Style(list);
        const struct { const wchar_t* name; int width; } cols[] = {
            { L"Achievement", 170 }, { L"Description", 300 }, { L"G", 40 }, { L"Unlocked", 90 },
        };
        for (int i = 0; i < 4; i++)
        {
            LVCOLUMNW c{};
            c.mask = LVCF_TEXT | LVCF_WIDTH;
            c.pszText = const_cast<wchar_t*>(cols[i].name);
            c.cx = S(cols[i].width);
            ListView_InsertColumn(list, i, &c);
        }
        for (size_t i = 0; i < rows.size(); i++)
        {
            LVITEMW item{};
            item.mask = LVIF_TEXT;
            item.iItem = int(i);
            item.pszText = rows[i].name.data();
            ListView_InsertItem(list, &item);
            ListView_SetItemText(list, int(i), 1, rows[i].desc.data());
            std::wstring p = std::to_wstring(rows[i].points);
            ListView_SetItemText(list, int(i), 2, p.data());
            ListView_SetItemText(list, int(i), 3, rows[i].when.data());
        }
        ShowWindow(w, SW_SHOW);
    }

    // Controller test: XInput pads (Xbox and compatible) and other game
    // controllers (DirectInput / WinMM: PlayStation pads and the like), live.
    typedef DWORD(WINAPI* XInputGetStateFn)(DWORD, XINPUT_STATE*);
    XInputGetStateFn s_xinput = nullptr;
    constexpr UINT_PTR kPadTimer = 1;
    constexpr int kPadText = 900;

    std::wstring PadReport()
    {
        std::wstring out;
        bool any = false;
        if (s_xinput)
            for (DWORD i = 0; i < 4; i++)
            {
                XINPUT_STATE st{};
                if (s_xinput(i, &st) != ERROR_SUCCESS) continue;
                any = true;
                const XINPUT_GAMEPAD& g = st.Gamepad;
                static const struct { WORD bit; const wchar_t* name; } buttons[] = {
                    { XINPUT_GAMEPAD_A, L"A" }, { XINPUT_GAMEPAD_B, L"B" }, { XINPUT_GAMEPAD_X, L"X" },
                    { XINPUT_GAMEPAD_Y, L"Y" }, { XINPUT_GAMEPAD_LEFT_SHOULDER, L"LB" },
                    { XINPUT_GAMEPAD_RIGHT_SHOULDER, L"RB" }, { XINPUT_GAMEPAD_BACK, L"Back" },
                    { XINPUT_GAMEPAD_START, L"Start" }, { XINPUT_GAMEPAD_LEFT_THUMB, L"L-stick" },
                    { XINPUT_GAMEPAD_RIGHT_THUMB, L"R-stick" }, { XINPUT_GAMEPAD_DPAD_UP, L"Up" },
                    { XINPUT_GAMEPAD_DPAD_DOWN, L"Down" }, { XINPUT_GAMEPAD_DPAD_LEFT, L"Left" },
                    { XINPUT_GAMEPAD_DPAD_RIGHT, L"Right" },
                };
                std::wstring pressed;
                for (auto& b : buttons)
                    if (g.wButtons & b.bit) pressed += std::wstring(pressed.empty() ? L"" : L" ") + b.name;
                wchar_t line[400];
                std::swprintf(line, 400,
                              L"Controller %lu\r\n   Left stick %+5.2f %+5.2f    Right stick %+5.2f %+5.2f\r\n"
                              L"   Triggers  LT %3d%%  RT %3d%%\r\n   Buttons: %ls\r\n\r\n",
                              i + 1, g.sThumbLX / 32767.0, g.sThumbLY / 32767.0, g.sThumbRX / 32767.0,
                              g.sThumbRY / 32767.0, g.bLeftTrigger * 100 / 255, g.bRightTrigger * 100 / 255,
                              pressed.empty() ? L"-" : pressed.c_str());
                out += line;
            }
        // Other controllers (WinMM also lists XInput pads: skip ones with the XInput name).
        UINT n = joyGetNumDevs();
        for (UINT i = 0; i < n && i < 16; i++)
        {
            JOYINFOEX ji{ sizeof(ji) };
            ji.dwFlags = JOY_RETURNALL;
            if (joyGetPosEx(i, &ji) != JOYERR_NOERROR) continue;
            JOYCAPSW caps{};
            joyGetDevCapsW(i, &caps, sizeof(caps));
            std::wstring name = caps.szPname;
            if (name.find(L"XINPUT") != std::wstring::npos || name.find(L"Xbox") != std::wstring::npos) continue;
            any = true;
            std::wstring pressed;
            for (int b = 0; b < 32; b++)
                if (ji.dwButtons & (1u << b)) pressed += (pressed.empty() ? L"" : L" ") + std::to_wstring(b + 1);
            auto axis = [](DWORD v, UINT lo, UINT hi) { return hi > lo ? (int(v) - int(lo)) * 2.0 / (hi - lo) - 1.0 : 0.0; };
            wchar_t line[400];
            std::swprintf(line, 400,
                          L"%ls (game controller %u)\r\n   Axes X %+5.2f  Y %+5.2f  Z %+5.2f  R %+5.2f\r\n"
                          L"   Buttons: %ls\r\n\r\n",
                          name.empty() ? L"Controller" : name.c_str(), i + 1, axis(ji.dwXpos, caps.wXmin, caps.wXmax),
                          axis(ji.dwYpos, caps.wYmin, caps.wYmax), axis(ji.dwZpos, caps.wZmin, caps.wZmax),
                          axis(ji.dwRpos, caps.wRmin, caps.wRmax), pressed.empty() ? L"-" : pressed.c_str());
            out += line;
        }
        if (!any)
            out = L"No controller found. Connect one (USB or Bluetooth) - it shows up here within a second.";
        else
            out += L"The game reads PlayStation and other controllers through SDL, with the A B X Y layout.";
        return out;
    }

    LRESULT CALLBACK ToolProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg)
        {
        case WM_TIMER:
            if (wp == kPadTimer)
            {
                std::wstring text = PadReport();
                wchar_t old[2048] = {};
                GetDlgItemTextW(hwnd, kPadText, old, 2048);
                if (text != old)
                    SetDlgItemTextW(hwnd, kPadText, text.c_str());
            }
            return 0;
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
        case WM_CTLCOLORLISTBOX:
        case WM_CTLCOLOREDIT:
        {
            LRESULT r = 0;
            dtr::theme::CtlColor(msg, wp, lp, r);
            return r;
        }
        case WM_NOTIFY:
        {
            LRESULT r = 0;
            if (dtr::theme::Notify(lp, r))
                return r;
            break;
        }
        case WM_DESTROY:
            KillTimer(hwnd, kPadTimer);
            if (hwnd == s_toolWindow) s_toolWindow = nullptr;
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    void OpenPadTest()
    {
        if (!s_xinput)
            if (HMODULE x = LoadLibraryW(L"xinput1_4.dll"); x || (x = LoadLibraryW(L"xinput9_1_0.dll")))
                s_xinput = reinterpret_cast<XInputGetStateFn>(reinterpret_cast<void*>(GetProcAddress(x, "XInputGetState")));
        HWND w = OpenTool(L"DTRLauncherTool", L"Controller test", 460, 300);
        HWND t = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT, S(12), S(10), S(436), S(280), w,
                                 reinterpret_cast<HMENU>(intptr_t(kPadText)), GetModuleHandleW(nullptr), nullptr);
        HFONT mono = CreateFontW(-S(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY,
                                 FIXED_PITCH, L"Consolas");
        SendMessageW(t, WM_SETFONT, WPARAM(mono), TRUE);
        SetWindowTextW(t, PadReport().c_str());
        SetTimer(w, kPadTimer, 50, nullptr);
        ShowWindow(w, SW_SHOW);
    }

    void BuildControls()
    {
        const Ini& ini = s_ini;
        auto clampIni = [&](const char* key, int def, int lo, int hi) {
            return std::min(std::max(ini.Get(key, def), lo), hi);
        };
        using dtr::ui::Kind;
        AddSection(L"General", L"Language, button prompts and saves.");
        {
            static const int kLanguageIds[] = { 0, 1, 4, 5, 6 };
            int lang = ini.Get("language", 0), pick = 0;
            for (int i = 0; i < 5; i++)
                if (kLanguageIds[i] == lang)
                    pick = i;
            Combo(kLanguage, L"Language", { L"Automatic (Windows)", L"English", L"Français", L"Español", L"Italiano" }, pick,
                  L"Text in the menus and subtitles.");
            dtr::ui::Data(Item(kLanguage))->wraps = false;   // one stray Left on the first row made the game Italian
        }
        Combo(kPrompts, L"Button prompts", { L"Automatic", L"A B X Y", L"PlayStation", L"Keyboard / mouse" }, clampIni("button_prompts", 0, 0, 3),
              L"The buttons shown in the game, its tutorials and the F1 menu. Automatic follows what you play with.");
        Check(kShowFps, L"FPS counter", ini.Get("show_fps", 0) != 0, L"Shows the frame rate while you play.");
        Check(kSkipIntro, L"Skip the startup logos", ini.Get("skip_intro", 1) != 0, L"Straight to the title screen once the game has loaded.");
        Check(kPopups, L"Achievement pop-ups", ini.Get("achievement_popups", 1) != 0, L"Shows a pop-up when you unlock an achievement.");
        Check(kSaveBackups, L"Back up saves at start", ini.Get("save_backups", 1) != 0,
              L"Each start copies the saves and achievements to hdd\\save-backups; the last 10 are kept.");
        Button(kSaves, L"Saves", L"Manage", L"Open the saves folder, back your saves up, or import them from a backup, version 0.2.1, Xenia or another PC.");
        Button(kClearShaders, L"Clean up", L"Choose", L"Free up disk space, or clear the shader cache.");
        Button(kAddDlc, L"DLC and title update", L"Add", L"Your own DLC packages and title update. The GAC Pack's missions need the title update.");

        AddSection(L"Display", L"Window, resolution, field of view and V-Sync.");
        FillMonitors(AddRow(Kind::List, kMonitor, L"Monitor", L"The screen the game opens on."), ini.GetString("monitor", ""));
        Check(kFullscreen, L"Fullscreen", ini.Get("fullscreen", 0) != 0, L"Fills the screen. F11 does the same in the game.");
        Combo(kResolution, L"Resolution", { L"720p (original)", L"1440p", L"2160p (4K)" }, clampIni("resolution_scale", 1, 1, 3) - 1,
              L"The game renders at this resolution.");
        Combo(kUltrawide, L"Picture shape", { L"16:9 (original)", L"Automatic", L"21:9", L"32:9" }, clampIni("ultrawide", 1, 0, 3),
              L"Wider screens see more at the sides. Menus stay in the middle.");
        Check(kWideScenes, L"Wide story scenes", ini.Get("ultrawide_scenes", 1) != 0,
              L"Off: story scenes stay 16:9. The sets of a few end just outside the original picture.");
        // As options.h (kGameCameraFov, kMinCameraFov, kMaxCameraFov).
        Slider(kFov, L"Field of view", 60, 110, clampIni("field_of_view", 65, 60, 110), L"\u00B0",
               L"Horizontal, in degrees at 16:9. 65 is the game's own; cutscenes keep their framing.");
        Slider(kAimView, L"View while aiming", 80, 200, clampIni("aim_view", 100, 80, 200), L"%",
               L"100% is the game's own zoom. Higher zooms in less while you hold aim.");
        Check(kVsync, L"V-Sync", ini.Get("vsync", 0) != 0, L"No tearing. Turn off for G-Sync / FreeSync.");

        AddSection(L"Graphics", L"Anti-aliasing, scaling and the look of the picture.");
        Combo(kAntialiasing, L"Anti-aliasing", { L"Off", L"FXAA", L"FXAA (extreme)", L"SMAA (sharper)" }, clampIni("antialiasing", 0, 0, 3),
              L"Smooths jagged edges. SMAA keeps the picture sharpest.");
        Combo(kFilter, L"Scaling", { L"Bilinear", L"AMD CAS (sharpen)", L"AMD FSR (upscale)", L"NVIDIA NIS (upscale)" }, clampIni("filter", 0, 0, 3),
              L"How the image is scaled to the window or screen.");
        Slider(kSharpness, L"NIS sharpness", 0, 100, ini.Get("sharpness", 50), L"%", L"How much NVIDIA NIS sharpens the picture. Only used with that scaling.");
        Slider(kBrightness, L"Brightness", -50, 50, clampIni("brightness", 0, -50, 50), L"", L"0 is the game's own.");
        Slider(kContrast, L"Contrast", 50, 150, clampIni("contrast", 100, 50, 150), L"%", L"100% is the game's own.");
        Slider(kGamma, L"Gamma", 50, 150, clampIni("gamma", 100, 50, 150), L"%", L"100% is the game's own.");
        Slider(kSaturation, L"Colour", 0, 200, clampIni("saturation", 100, 0, 200), L"%", L"100% is the game's own. 0% is black and white.");
        Check(kAniso, L"16x texture filtering", ini.Get("anisotropic_filtering", 1) != 0, L"Sharper floors and walls seen at an angle; costs very little.");

        AddSection(L"Effects", L"The game's own blur, glow and shake, and looks laid over the picture.");
        Slider(kBloom, L"Glow", 0, 100, clampIni("bloom", 100, 0, 100), L"%", L"The glow round bright things. 100% is the game's own.");
        Slider(kMotion, L"Motion blur", 0, 100, clampIni("motion_strength", 50, 0, 100), L"%", L"How much a moving camera blurs the picture. 100% is the game's own.");
        Slider(kDof, L"Distance blur", 0, 100, clampIni("dof_strength", 50, 0, 100), L"%", L"How blurred things far away are. 100% is the game's own.");
        Slider(kColourFx, L"Colour effects", 0, 100, clampIni("colour_strength", 100, 0, 100), L"%",
               L"The colours of Shadow's eyes, focus mode and story moments. 100% is the game's own.");
        Slider(kShake, L"Camera shake", 0, 100, clampIni("shake_strength", 100, 0, 100), L"%", L"How much hits and explosions shake the camera. 100% is the game's own.");
        Combo(kScreenFilter, L"Screen filter", { L"Off", L"Film Grit (film grain)", L"Cold Front (drained, red kept)", L"Comic Ink", L"Arcade (CRT)",
                                                 L"Vivid (rich colour)" }, FilterIndex(clampIni("screen_filter", 0, 0, 9)),
              L"A look laid over the final picture.");
        Slider(kFilterStrength, L"Filter strength", 0, 100, clampIni("screen_filter_strength", 100, 0, 100), L"%", L"How strong the screen filter is.");

        AddSection(L"Performance", L"Frame rate and shader loading.");
        int fps = ini.Get("fps", 60), fpsIndex = -1;
        for (size_t i = 0; i < s_fpsValues.size(); i++)
            if (s_fpsValues[i] == fps)
                fpsIndex = int(i);
        HWND fpsCombo = Combo(kFps, L"Frame rate",
                              { L"30 (original)", L"40 (handheld)", L"60", L"120", L"144", L"165", L"240", L"360", L"Match monitor" }, 0,
                              L"30 is the game's own. The game keeps its right speed at any of them.");
        if (fpsIndex < 0)
        {
            // A custom rate from dtr.ini: keep it as its own choice.
            std::wstring text = std::to_wstring(fps) + L" (dtr.ini)";
            SendMessageW(fpsCombo, CB_ADDSTRING, 0, LPARAM(text.c_str()));
            s_fpsValues.push_back(fps);
            fpsIndex = int(s_fpsValues.size()) - 1;
        }
        SendMessageW(fpsCombo, CB_SETCURSEL, WPARAM(fpsIndex), 0);
        Check(kVideoMode, L"Videos at 30 FPS", ini.Get("video_mode", 0) != 0, L"Only while a full-screen video plays. Avoids flicker.");
        Check(kAsyncShaders, L"Don't wait for shaders", ini.Get("async_shaders", 1) != 0,
              L"Less stutter the first time something is drawn; an object may appear a moment late instead.");
        Combo(kRenderer, L"Renderer", { L"Automatic", L"Direct3D 12", L"Vulkan", L"Direct3D 11" }, clampIni("renderer", 0, 0, 3),
              L"How the picture is drawn. Automatic suits most PCs; try another if something looks wrong.");

        AddSection(L"Controls", L"Controller, mouse and keyboard.");
        Check(kVibration, L"Vibration", ini.Get("vibration", 1) != 0, L"Controller rumble.");
        Slider(kDeadLeft, L"Left stick dead zone", 0, 50, clampIni("stick_deadzone_left", 0, 0, 50), L"%", L"Turn it up if you drift without touching the stick. 0 is the game's own.");
        Slider(kDeadRight, L"Right stick dead zone", 0, 50, clampIni("stick_deadzone_right", 0, 0, 50), L"%", L"Turn it up if the camera turns by itself. 0 is the game's own.");
        Check(kMouseAim, L"Mouse aim", ini.Get("mouse_aim", 1) != 0, L"Play with WASD and the mouse: the mouse turns the camera and aims.");
        Slider(kSensitivity, L"Mouse sensitivity", 1, 200, ini.Get("mouse_sensitivity", 50), L"", L"How far the camera turns when the mouse moves.");
        Check(kInvertY, L"Invert mouse Y", ini.Get("mouse_invert_y", 0) != 0, L"Moving the mouse up looks down.");
        Check(kMouseNative, L"Native mouse look", ini.Get("mouse_native", 1) != 0,
              L"The mouse turns the camera directly by an angle. Off: the mouse acts as the right stick.");
        Button(kKeyboard, L"Key bindings", L"Change", L"Which key or mouse button does what.");
        Button(kPadTest, L"Controller test", L"Open", L"Shows what the game sees from your controllers.");

        // Cheats (dtr_cheats.cpp, as the F1 menu's Cheats page).
        AddSection(L"Cheats", L"All off unless you turn them on. They work at once, in the middle of a fight too.");
        Check(kCheatGod, L"God mode", ini.Get("god_mode", 0) != 0, L"Hits take no health off Jack or Shadow. Falling to your death still kills.");
        Check(kCheatOneHit, L"One-hit kills", ini.Get("one_hit_kills", 0) != 0, L"Any hit of yours kills an enemy. Turn it off if a boss fight gets stuck.");
        Check(kCheatAmmo, L"Endless ammo", ini.Get("infinite_ammo", 0) != 0, L"Your guns never run out or need reloading.");
        Check(kCheatFocus, L"Endless focus", ini.Get("infinite_focus", 0) != 0, L"Focus mode never runs out.");

        AddSection(L"Help", L"Updates, bug reports and your achievements.");
        Button(kCheckUpdates, L"Updates", L"Check", L"Looks for a new release on GitHub.");
        Button(kGoBack, L"Go back to version 0.2.1", L"Go back", L"The version before this one. Needs a rebuild; your saves come along.");
        Button(kReportBug, L"Report a bug", L"Open", L"Gathers the logs and opens the bug report page.");
        Button(kAchievements, L"Achievements", L"Show", L"What you have unlocked so far.");

        dtr::ui::Make(s_window, Kind::Help, kHelp, L"", dtr::ui::kHelpX, dtr::ui::kHelpY, dtr::ui::kHelpW, dtr::ui::kHelpH);
        dtr::ui::Make(s_window, Kind::Foot, kHandheld, L"Handheld preset", 60, 960, 330, 66,
                      L"For handheld PCs (Ryzen Z1 Extreme and similar): 720p upscaled with AMD FSR, FXAA, 40 FPS, V-Sync on.");
        dtr::ui::Make(s_window, Kind::Note, kUpdateText, L"", 560, 972, 900, 34);
        dtr::ui::Make(s_window, Kind::Note, kStatus, L"", 560, 1008, 900, 34);
        dtr::ui::Make(s_window, Kind::Play, kPlay, L"Play", 1500, 956, 360, 100, L"Saves your settings and starts Dead to Rights Retribution.");
        for (int i = int(s_sections.size()); i-- > 0;)   // the sections come first for Tab and the arrow keys
            SetWindowPos(Item(kTabFirst + i), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        ShowSection(0);
        UpdateStatus();
    }

    // The controller (pad.h): what this window does with the buttons.
    void StartPad()
    {
        launcher_pad::Host pad;
        pad.window = s_window;
        pad.testText = kPadText;
        pad.tabEnter = VK_RIGHT;
        pad.lit = [] { return dtr::ui::s_lit; };
        pad.tab = [] { return Item(kTabFirst + s_section); };
        pad.section = [](int by) {
            const int count = int(s_sections.size());
            ShowSection((s_section + by + count) % count);
            SetFocus(Item(kTabFirst + s_section));
        };
        pad.play = [] {
            if (IsWindowEnabled(Item(kPlay)))
                PostMessageW(s_window, WM_COMMAND, kPlay, 0);
        };
        pad.menuAt = [] {
            HWND row = GetFocus();
            const bool ours = row && GetParent(row) == s_window;
            dtr::ui::RowData* d = ours ? dtr::ui::Data(row) : nullptr;
            return d && d->kind == dtr::ui::Kind::List ? d->value : 0;
        };
        pad.changed = [](bool connected, bool playstation) {
            s_padGuide = launcher_pad::Guide(connected, playstation);
            UpdateStatus();
        };
        launcher_pad::Start(std::move(pad));
    }

    LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg)
        {
        case WM_COMMAND:
            switch (LOWORD(wp))
            {
            case kPlay: Play(); return 0;
            case kTabFirst ... kTabFirst + 15: ShowSection(LOWORD(wp) - kTabFirst); return 0;
            case kHandheld:
                // Handheld PCs (Ryzen Z1 Extreme class): 720p + FSR, FXAA, 40 FPS, shaders built first.
                SendMessageW(Item(kResolution), CB_SETCURSEL, 0, 0);
                SendMessageW(Item(kFilter), CB_SETCURSEL, 2, 0);
                SendMessageW(Item(kAntialiasing), CB_SETCURSEL, 1, 0);
                for (size_t i = 0; i < s_fpsValues.size(); i++)
                    if (s_fpsValues[i] == 40)
                        SendMessageW(Item(kFps), CB_SETCURSEL, WPARAM(i), 0);
                SendMessageW(Item(kAsyncShaders), BM_SETCHECK, BST_CHECKED, 0);
                SendMessageW(Item(kVsync), BM_SETCHECK, BST_CHECKED, 0);   // even frame pacing on 120 Hz screens
                SaveSettings();
                MessageBoxW(s_window, L"Handheld settings applied: 720p upscaled with AMD FSR, FXAA, 40 FPS, V-Sync on "
                                                  L"(even frame pacing on 120 Hz screens).",
                            L"Handheld preset", MB_OK | MB_ICONINFORMATION);
                return 0;
            case kSaves:
                switch (ButtonMenu(kSaves, { { kMenuOpenSaves, L"Open the saves folder" },
                                             { 0, nullptr },
                                             { kMenuBackup, L"Back up saves and achievements..." },
                                             { kMenuImportZip, L"Import saves from a backup (.zip)..." },
                                             { kMenuImportFolder, L"Import saves from a folder (0.2.1, Xenia, another PC)..." } }))
                {
                case kMenuOpenSaves: OpenSaves(); break;
                case kMenuBackup: BackupSaves(); break;
                case kMenuImportZip: ImportSaves(true); break;
                case kMenuImportFolder: ImportSaves(false); break;
                }
                return 0;
            case kClearShaders:
                switch (ButtonMenu(kClearShaders, { { kMenuFreeSpace, L"Free up disk space..." },
                                                    { kMenuClearShaders, L"Clear the shader cache..." } }))
                {
                case kMenuFreeSpace: FreeSpace(); break;
                case kMenuClearShaders: ClearShaders(); break;
                }
                return 0;
            case kAddDlc: AddDlc(); return 0;
            case kKeyboard: OpenKeys(); return 0;
            case kCheckUpdates: CheckForUpdates(); return 0;
            case kGoBack: AskGoBack(); return 0;
            case kReportBug: ReportBug(); return 0;
            case kPadTest: OpenPadTest(); return 0;
            case kAchievements: OpenAchievements(); return 0;
            case IDCANCEL: DestroyWindow(hwnd); return 0;
            }
            break;
        case WM_MEASUREITEM:
        case WM_DRAWITEM:
            if (dtr::ui::MenuMessage(msg, lp))
                return TRUE;
            break;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            if (dtr::ui::s_wall)
                BitBlt(dc, 0, 0, dtr::ui::s_wall->w, dtr::ui::s_wall->h, dtr::ui::s_wall->dc, 0, 0, SRCCOPY);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case kUpdateProgress:
            SetWindowTextW(Item(kUpdateText), (L"Downloading: " + std::to_wstring(wp) + L"%").c_str());
            return 0;
        case kBackProgress:
        case kBackDone:
        {
            std::unique_ptr<std::wstring> text(reinterpret_cast<std::wstring*>(lp));
            if (msg == kBackDone)
                WentBack(*text);
            else
                SetWindowTextW(Item(kUpdateText), text->c_str());
            return 0;
        }
        case kUpdateDownloaded:
            RunDownloadedSetup(wp != 0);
            return 0;
        case kUpdateResult:
        {
            std::unique_ptr<std::wstring> text(reinterpret_cast<std::wstring*>(lp));
            SetWindowTextW(Item(kUpdateText), text->c_str());
            EnableWindow(Item(kCheckUpdates), TRUE);
            if (s_updateAvailable)
                {
                dtr::ui::Data(Item(kCheckUpdates))->button = L"Update now";
                InvalidateRect(Item(kCheckUpdates), nullptr, FALSE);
            }
            return 0;
        }
        case WM_CLOSE:
            if (s_goingBack && MessageBoxW(hwnd, L"Version 0.2.1 is still being built. Stop it?", L"Dead to Rights Retribution Launcher",
                                           MB_YESNO | MB_ICONQUESTION) != IDYES)
                return 0;
            TerminateJobObject(s_backJob, 1);
            SaveSettings();   // keep changes even without playing
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show)
{
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_STANDARD_CLASSES | ICC_BAR_CLASSES | ICC_LISTVIEW_CLASSES };
    InitCommonControlsEx(&icc);
    s_backJob = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(s_backJob, JobObjectExtendedLimitInformation, &limits, sizeof limits);

    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    s_dir = fs::path(self).parent_path();
    s_iniPath = s_dir / "dtr.ini";
    s_gameDir = FindGame();
    dtr::gameart::Disc() = s_gameDir;   // the game's own letters
    s_hddDir = s_dir / "hdd";
    // --bring <folder of another version, or a DLC / title update file>: copied here without asking, for tests and
    // for putting a new copy together. Never over saves that are already here.
    {
        int argc = 0;
        wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (argv && argc == 3 && !wcscmp(argv[1], L"--get-setup"))   // (tests the update's download)
            return DownloadSetup(argv[2]) ? 0 : 1;
        if (argv && argc == 2 && !wcscmp(argv[1], L"--go-back"))   // (tests it, without questions)
        {
            const std::wstring why = GoBack();
            std::ofstream(s_dir / L"go-back.log") << fs::path(why.empty() ? OldLauncher().wstring() : why).string() << "\n";
            return why.empty() ? 0 : 1;
        }
        if (argv && argc == 3 && !wcscmp(argv[1], L"--bring"))
        {
            const fs::path from = argv[2];
            std::error_code ec;
            bool ok = false;
            if (fs::is_directory(from, ec))
            {
                const fs::path saves = dtr::saves::Find(from), ini = from / L"achievements.ini";
                ok = !saves.empty() && !HaveSaves() && (fs::create_directories(SaveFolder(), ec), dtr::saves::CopySaves(saves, SaveFolder())) &&
                     (!fs::exists(ini, ec) || dtr::saves::CopyAchievements(ini, s_hddDir));
                if (ok)
                    dtr::saves::CopyDlc(saves, s_hddDir);
            }
            else
            {
                dtr::extras::File file = dtr::extras::Identify(from);
                ok = file.kind == dtr::extras::Kind::Dlc ? dtr::extras::AddDlc(file, s_hddDir)
                     : file.kind == dtr::extras::Kind::TitleUpdate && dtr::extras::AddTitleUpdate(file, s_gameDir);
            }
            return ok ? 0 : 1;
        }
    }
    // First start (no dtr.ini yet): resolution and anti-aliasing to suit the
    // graphics card, rather than the same for every PC.
    std::wstring firstStartNote;
    if (!fs::exists(s_iniPath))
    {
        dtr::gpu_info::Info gpu = dtr::gpu_info::Query();
        dtr::gpu_info::Recommended r = dtr::gpu_info::Recommend(gpu);
        s_ini.Set("resolution_scale", r.scale);
        s_ini.Set("antialiasing", r.aa);
        s_ini.Set("filter", r.filter);
        if (gpu.found)
            firstStartNote = L"Settings picked for " + Wide(gpu.name) + L" (" + Wide(r.tier) +
                             L"); change them here any time.";
    }
    s_ini.Load(s_iniPath);

    // The smaller windows need up to 640 x 490 at 100%.
    const dtr::theme::Screen screen = dtr::theme::FitScreen(640, 490);
    s_scale = screen.fit;
    s_font = screen.font;

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = dtr::theme::BgBrush();
    wc.lpszClassName = L"DTRLauncher";
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    RegisterClassExW(&wc);
    WNDCLASSEXW kc = wc;
    kc.lpfnWndProc = KeysProc;
    kc.lpszClassName = L"DTRLauncherKeys";
    RegisterClassExW(&kc);
    WNDCLASSEXW tc = wc;
    tc.lpfnWndProc = ToolProc;
    tc.lpszClassName = L"DTRLauncherTool";
    RegisterClassExW(&tc);

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    dtr::ui::Register(instance);
    // 1080 x 608 at 100%; smaller on screens too short for it.
    dtr::ui::s_k = float(std::min({ 0.5625 * screen.scale, screen.h / 1080.0, screen.w / 1920.0 }));
    PaintBackground();
    RECT rc{ 0, 0, dtr::ui::K(1920), dtr::ui::K(1080) };
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    AdjustWindowRect(&rc, style, FALSE);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    std::wstring title = L"Dead to Rights Retribution Recompiled " + std::wstring(DTR_VERSION_SHOWN, DTR_VERSION_SHOWN + std::strlen(DTR_VERSION_SHOWN));
    s_window = CreateWindowExW(0, wc.lpszClassName, title.c_str(), style,
                               (GetSystemMetrics(SM_CXSCREEN) - w) / 2, (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h,
                               nullptr, nullptr, instance, nullptr);
    dtr::theme::DarkTitleBar(s_window);
    s_parent = s_window;
    BuildControls();
    if (!firstStartNote.empty())
        SetWindowTextW(Item(kUpdateText), firstStartNote.c_str());
    ShowWindow(s_window, show);
    SetFocus(Item(kPlay));

    // --snapshot <file.png>: save a picture of the window and exit (CI checks the look).
    {
        int argc = 0;
        wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        for (int i = 1; argv && i + 1 < argc; i++)
            if (!wcscmp(argv[i], L"--snapshot"))
            {
                if (i + 2 < argc)   // --snapshot <file.png> <section>
                    ShowSection(_wtoi(argv[i + 2]));
                if (i + 3 < argc && size_t(_wtoi(argv[i + 3])) < s_sections[size_t(s_section)].rows.size())   // ... <chosen row>
                    dtr::ui::Light(s_sections[size_t(s_section)].rows[size_t(_wtoi(argv[i + 3]))]);
                UpdateWindow(s_window);
                MSG pending;
                for (int n = 0; n < 50 && PeekMessageW(&pending, nullptr, 0, 0, PM_REMOVE); n++)
                {
                    TranslateMessage(&pending);
                    DispatchMessageW(&pending);
                }
                int code = dtr::theme::SaveSnapshot(s_window, argv[i + 1]) ? 0 : 1;
                LocalFree(argv);
                return code;
            }
        LocalFree(argv);
    }

    StartPad();
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0))
    {
        if (!(s_keysWindow && IsDialogMessageW(s_keysWindow, &msg)) && !IsDialogMessageW(s_window, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    launcher_pad::Stop();
    return 0;
}
