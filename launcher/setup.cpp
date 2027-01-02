// Dead to Rights Retribution Setup: one window that installs the game from the player's own disc.
//
// Setup carries the programs (a zip made by tools, resource 100). Pick the disc image (or an
// already extracted disc folder) and a folder, press Install. Setup then
//   1. unpacks the programs to <folder>,
//   2. copies the disc's files to <folder>\assets,
//   3. puts the player's own title update beside them and unpacks their DLC (extras.h),
//   4. adds a desktop shortcut to the launcher.
// The game builds its code on the player's PC the first time it starts. Running Setup again on
// the same folder updates it: saves, settings and the disc's files stay.
// The launcher's Update button runs a newer Setup as: DTRSetup.exe --update <folder>
//
// Without a window, for scripted installs:
//   --prepare --game=<ISO or extracted folder> --out <folder> [--extra <file>]
//       the same install: prints "progress 0.42 Text" lines, exits 0 when it is done, else 1.
//       For an update from 0.2.1: --link (hard links to the extracted disc), --old-saves <its hdd folder>,
//       --old-settings <its dtr.ini>.
//   --play <folder> [arguments...]
//       starts the game there and returns its exit code; 3 if it isn't installed.
//
// Setup contains nothing from the game, so it can be shared; the finished folder can't.
#ifndef UNICODE
#define UNICODE
#endif
#define NOMINMAX
#include "dtr_version.h"
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "disc.h"
#include "extras.h"
#include "saves.h"
#include "theme.h"

#define DTR_WIDE2(x) L##x
#define DTR_WIDE(x) DTR_WIDE2(x)
#define DTR_VERSION_W DTR_WIDE(DTR_VERSION)

namespace fs = std::filesystem;

namespace
{
    constexpr wchar_t kFolder[] = L"Dead to Rights Retribution";
    constexpr wchar_t kTitle[] = L"Dead to Rights Retribution Recompiled Setup";

    enum
    {
        kIso = 100, kIsoBrowse, kDir, kDirBrowse, kInstall, kStatus, kProgress, kLog, kShortcut, kPlay,
        kFromIso, kFromFolder, kDeleteIso, kDetails, kSourceGroup, kSourceNote, kFree,
        kExtras, kExtrasAdd, kExtrasClear, kExtrasNote
    };

    HWND s_window;
    HFONT s_font, s_titleFont;
    std::vector<dtr::extras::File> s_extras;   // the player's title update and DLC files
    bool s_updateMode = false;          // --update: started by the launcher's Update button
    bool s_headless = false;            // --prepare: no window, progress lines on stdout
    HANDLE s_stdout = INVALID_HANDLE_VALUE;
    double s_stageBase = 0, s_stageSpan = 0, s_shown = -1;   // --prepare's progress (0-1)
    std::wstring s_stageText;
    bool s_showLog = false;
    std::thread s_worker;
    std::atomic<bool> s_busy{ false }, s_cancel{ false };
    HANDLE s_job;                       // the running tool (kill on cancel)
    std::mutex s_logLock;
    std::ofstream s_logFile;
    fs::path s_installed;               // the launcher, once built

    constexpr UINT WM_APP_LOG = WM_APP + 1, WM_APP_STATUS = WM_APP + 2, WM_APP_PROGRESS = WM_APP + 3,
                   WM_APP_DONE = WM_APP + 4;

    HWND Item(int id) { return GetDlgItem(s_window, id); }

    std::wstring Widen(const std::string& s)
    {
        if (s.empty()) return {};
        int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), nullptr, 0);
        if (n <= 0)   // not UTF-8 (console output in the ANSI code page)
        {
            n = MultiByteToWideChar(CP_ACP, 0, s.data(), int(s.size()), nullptr, 0);
            std::wstring w(n, L'\0');
            MultiByteToWideChar(CP_ACP, 0, s.data(), int(s.size()), w.data(), n);
            return w;
        }
        std::wstring w(n, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
        return w;
    }

    std::string Narrow(const std::wstring& w)
    {
        if (w.empty()) return {};
        int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
        std::string s(n, '\0');
        WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
        return s;
    }

    // ---- Messages to the window (from the worker) ----

    // --prepare: a line to stdout (UTF-8).
    void Print(const std::wstring& line)
    {
        if (s_stdout == INVALID_HANDLE_VALUE || !s_stdout)
            return;
        std::string text = Narrow(line) + "\n";
        DWORD written;
        WriteFile(s_stdout, text.data(), DWORD(text.size()), &written, nullptr);
    }

    // --prepare: "progress <0-1> <text>", never going backwards.
    void PrintProgress(double withinStage)
    {
        double p = std::clamp(s_stageBase + s_stageSpan * std::clamp(withinStage, 0.0, 1.0), 0.0, 1.0);
        if (p < s_shown + 0.005 && withinStage > 0)
            return;
        s_shown = std::max(s_shown, p);
        wchar_t text[32];
        std::swprintf(text, 32, L"progress %.3f ", s_shown);
        Print(text + s_stageText);
    }

    // --prepare: the part of the whole a stage covers.
    void Stage(double base, double span) { s_stageBase = base; s_stageSpan = span; }

    void Post(UINT msg, const std::wstring& text, WPARAM w = 0)
    {
        if (s_headless)
        {
            if (msg == WM_APP_LOG)
                Print(text);
            else if (msg == WM_APP_STATUS)
            {
                s_stageText = text;
                PrintProgress(0);
            }
            return;
        }
        PostMessageW(s_window, msg, w, reinterpret_cast<LPARAM>(new std::wstring(text)));
    }

    void Log(const std::wstring& line)
    {
        {
            std::lock_guard lock(s_logLock);
            if (s_logFile)
                s_logFile << Narrow(line) << "\n" << std::flush;
        }
        Post(WM_APP_LOG, line);
    }
    void Status(const std::wstring& s) { Log(L"== " + s); Post(WM_APP_STATUS, s); }
    void Progress(int percent)   // -1 = busy
    {
        if (s_headless)
        {
            if (percent >= 0)
                PrintProgress(percent / 100.0);
            return;
        }
        PostMessageW(s_window, WM_APP_PROGRESS, WPARAM(percent), 0);
    }

    struct Failed { std::wstring why; };
    [[noreturn]] void Fail(const std::wstring& why) { throw Failed{ why }; }
    void CheckCancel() { if (s_cancel) Fail(L"Cancelled."); }

    // ---- Running tools ----

    // Run a command line, each output line to the log (and to `onLine`).
    DWORD Run(const std::wstring& cmd, const fs::path& dir, const std::function<void(const std::string&)>& onLine = {})
    {
        Log(L"$ " + cmd);
        SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
        HANDLE readPipe, writePipe;
        if (!CreatePipe(&readPipe, &writePipe, &sa, 0))
            Fail(L"Couldn't create a pipe.");
        SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOW si{ sizeof(si) };
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdOutput = si.hStdError = writePipe;
        si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        PROCESS_INFORMATION pi{};
        std::wstring line = cmd;
        BOOL started = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
                                      nullptr, dir.empty() ? nullptr : dir.c_str(), &si, &pi);
        CloseHandle(writePipe);
        if (!started)
        {
            CloseHandle(readPipe);
            Fail(L"Couldn't start: " + cmd);
        }
        AssignProcessToJobObject(s_job, pi.hProcess);
        ResumeThread(pi.hThread);
        std::string pending;
        char buf[4096];
        DWORD n;
        while (ReadFile(readPipe, buf, sizeof(buf), &n, nullptr) && n)
        {
            pending.append(buf, n);
            size_t p;
            while ((p = pending.find_first_of("\r\n")) != std::string::npos)
            {
                std::string l = pending.substr(0, p);
                pending.erase(0, p + 1);
                if (l.empty()) continue;
                if (onLine) onLine(l);
                // Progress lines ("\r 42% ...") replace each other: only log whole lines.
                if (l.find('%') == std::string::npos || l.rfind("  ", 0) != 0)
                    Log(Widen(l));
            }
        }
        if (!pending.empty())
        {
            if (onLine) onLine(pending);
            Log(Widen(pending));
        }
        CloseHandle(readPipe);
        WaitForSingleObject(pi.hProcess, INFINITE);
        DWORD code = 1;
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        CheckCancel();
        return code;
    }

    std::wstring Quote(const fs::path& p) { return L"\"" + p.wstring() + L"\""; }

    // ---- Shortcut ----

    fs::path ShortcutPath()
    {
        wchar_t desktop[MAX_PATH];
        return FAILED(SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, desktop))
                   ? fs::path() : fs::path(desktop) / L"Dead to Rights Retribution Recompiled.lnk";
    }

    bool HasShortcut()
    {
        std::error_code ec;
        return fs::exists(ShortcutPath(), ec);
    }

    void MakeShortcut(const fs::path& target)
    {
        const fs::path shortcut = ShortcutPath();
        if (shortcut.empty())
            return;
        IShellLinkW* link = nullptr;
        if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                    reinterpret_cast<void**>(&link))))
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

    // ---- The install ----

    struct Choices
    {
        fs::path source;        // ISO or extracted folder (only the first time)
        fs::path root;
        bool shortcut = true, deleteIso = false;
        std::vector<dtr::extras::File> extras;
        // (tools\build.py, for somebody who updates from 0.2.1)
        fs::path oldHdd, oldSettings;   // its saves folder and dtr.ini, to carry over
        bool link = false;              // an extracted disc: hard links instead of copies
    };

    bool HaveGame(const fs::path& root)
    {
        std::error_code ec;
        return fs::exists(root / L"assets" / L"default.xex", ec);
    }

    std::wstring Size(uint64_t bytes)
    {
        wchar_t text[32];
        std::swprintf(text, 32, bytes >= (1ull << 30) ? L"%.1f GB" : L"%.0f MB", bytes >= (1ull << 30) ? bytes / double(1ull << 30) : bytes / double(1ull << 20));
        return text;
    }

    // Whether a program of this install runs: its files can't be replaced then.
    bool InUse(const fs::path& file)
    {
        std::error_code ec;
        if (!fs::exists(file, ec))
            return false;
        HANDLE f = CreateFileW(file.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (f == INVALID_HANDLE_VALUE)
            return true;
        CloseHandle(f);
        return false;
    }

    // The programs this Setup carries, unpacked over the ones in `root`.
    void Unpack(const fs::path& root)
    {
        HRSRC found = FindResourceW(nullptr, MAKEINTRESOURCEW(100), RT_RCDATA);
        HGLOBAL loaded = found ? LoadResource(nullptr, found) : nullptr;
        const char* data = loaded ? static_cast<const char*>(LockResource(loaded)) : nullptr;
        if (!data) Fail(L"This Setup has no programs in it: download it again.");
        const fs::path zip = root / L"setup-files.zip";
        std::error_code ec;
        {
            std::ofstream out(zip, std::ios::binary | std::ios::trunc);
            out.write(data, SizeofResource(nullptr, found));
            if (!out) Fail(L"Couldn't write to " + root.wstring() + L".");
        }
        wchar_t system[MAX_PATH];
        GetSystemDirectoryW(system, MAX_PATH);
        const DWORD code = Run(Quote(fs::path(system) / L"tar.exe") + L" -xf " + Quote(zip) + L" -C " + Quote(root), root);
        fs::remove(zip, ec);
        if (code != 0) Fail(L"The programs couldn't be unpacked. Is the drive full, or the game running?");
    }

    bool s_installOk = false;   // the last Install's result

    void Install(Choices c)
    {
        const fs::path& iso = c.source;
        const fs::path& root = c.root;
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        bool ok = false;
        std::wstring message;
        try
        {
            std::error_code ec;
            fs::create_directories(root, ec);
            if (!fs::is_directory(root, ec)) Fail(L"Couldn't create " + root.wstring());
            {
                std::lock_guard lock(s_logLock);
                s_logFile.open(root / "setup.log", std::ios::app);
            }
            Log(L"Dead to Rights Retribution Recompiled Setup " DTR_VERSION_W L", installing to " + root.wstring());
            const bool haveGame = HaveGame(root);
            if (!haveGame && (iso.empty() || !fs::exists(iso, ec)))
                Fail(L"Choose your Dead to Rights Retribution disc image (.iso) or extracted disc folder first.");
            for (int tries = 0; InUse(root / L"DTRRetribution.exe") || InUse(root / L"DTRLauncher.exe"); tries++)
            {
                if (tries == 20) Fail(L"The game or its launcher is running. Close it, then press Install again.");
                CheckCancel();
                Sleep(250);   // (the launcher that started an update is closing)
            }
            ULARGE_INTEGER freeBytes{};
            GetDiskFreeSpaceExW(root.c_str(), &freeBytes, nullptr, nullptr);
            const uint64_t need = (haveGame ? 2ull : 8ull) << 30;
            if (s_headless && freeBytes.QuadPart && freeBytes.QuadPart < need)
                Log(L"Only " + Size(freeBytes.QuadPart) + L" free on this drive; about " + Size(need) + L" is needed. Trying anyway.");
            else if (freeBytes.QuadPart && freeBytes.QuadPart < need &&
                MessageBoxW(s_window,
                            (L"The drive has " + Size(freeBytes.QuadPart) + L" free; about " + Size(need) +
                             L" is needed. Continue anyway?").c_str(),
                            kTitle, MB_YESNO | MB_ICONWARNING) != IDYES)
                Fail(L"Not enough disk space.");

            // 1. The programs
            Stage(0, 0.1);
            Progress(-1);
            Status(L"Unpacking the programs");
            Unpack(root);
            s_installed = root / L"DTRLauncher.exe";
            if (!fs::exists(s_installed, ec)) Fail(L"DTRLauncher.exe isn't there after unpacking.");

            // 2. The disc
            const fs::path assets = root / L"assets";
            if (!haveGame)
            {
                Stage(0.1, 0.85);
                Status(L"Copying the game's files from your disc");
                int shown = -1;
                // default.xex goes in place last: a stopped copy doesn't look like a finished one
                const fs::path copying = root / L"assets.part";
                const std::wstring why = dtr::disc::Copy(iso, copying, [&](uint64_t done, uint64_t total) {
                    CheckCancel();
                    const int percent = total ? int(done * 100 / total) : 100;
                    if (percent != shown) Progress(shown = percent);
                }, c.link);
                if (!why.empty()) Fail(why);
                if (const std::wstring wrong = dtr::disc::Check(copying); !wrong.empty())
                {
                    fs::remove_all(copying, ec);
                    Fail(wrong);
                }
                if (fs::exists(assets, ec) && fs::is_empty(assets, ec))
                    fs::remove(assets, ec);
                fs::rename(copying, assets, ec);
                if (ec) Fail(L"Couldn't name the assets folder. Is something open in it?");
            }

            // 3. Title update and DLC
            Stage(0.95, 0.05);
            std::wstring added;
            for (auto& f : c.extras)
            {
                const bool update = f.kind == dtr::extras::Kind::TitleUpdate;
                Status(L"Adding " + f.name);
                const bool done = update ? dtr::extras::AddTitleUpdate(f, assets) : dtr::extras::AddDlc(f, root / L"hdd");
                Log(done ? L"Added: " + f.name : L"Not added: " + f.name + L": " + f.why);
                added += done ? L"\n\nAdded: " + f.name + L"." : L"\n\nNot added: " + f.name + L" (" + f.why + L").";
            }

            // What the player has in 0.2.1
            if (!c.oldSettings.empty() && !fs::exists(root / L"dtr.ini", ec) && fs::copy_file(c.oldSettings, root / L"dtr.ini", ec))
                Log(L"Settings carried over from " + c.oldSettings.wstring());
            if (!c.oldHdd.empty())
            {
                Status(L"Carrying your saves over");
                SYSTEMTIME t;
                GetLocalTime(&t);
                wchar_t stamp[32];
                std::swprintf(stamp, 32, L"%04d-%02d-%02d_%02d-%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
                switch (dtr::saves::FromOld(c.oldHdd, root / L"hdd", stamp))
                {
                case dtr::saves::Carried::Nothing: Log(L"There were no saves to carry over."); break;
                case dtr::saves::Carried::Kept: Log(L"The saves here are the newer ones: they stay."); break;
                case dtr::saves::Carried::Copied: Log(L"Saves carried over from " + c.oldHdd.wstring()); break;
                case dtr::saves::Carried::Failed: Fail(L"Your saves couldn't be carried over from " + c.oldHdd.wstring() + L". They are still there.");
                }
            }

            // 4. Done
            if (s_headless) Print(L"progress 1 Installed");
            if (s_updateMode) c.shortcut = HasShortcut();
            if (c.shortcut) MakeShortcut(s_installed);
            message = s_headless ? std::wstring(L"Dead to Rights Retribution is installed.")
                                 : L"Done. Start the game with the launcher" +
                                       std::wstring(c.shortcut ? L" (\"Dead to Rights Retribution Recompiled\" on the desktop)." : L".") +
                                       L"\n\nThe first start prepares the game for this PC. That takes a minute or a few, then the game starts by itself." + added;
            if (c.deleteIso && !haveGame && fs::is_regular_file(iso, ec) && HaveGame(root))
            {
                fs::remove(iso, ec);
                Log(ec ? L"Couldn't delete the disc image " + iso.wstring() : L"Deleted the disc image " + iso.wstring());
                if (!ec)
                    message += L"\n\nThe disc image was deleted (the game's files are in the assets folder).";
            }
            ok = true;
        }
        catch (const Failed& f)
        {
            message = f.why;
        }
        catch (const std::exception& e)
        {
            message = L"Unexpected error: " + Widen(e.what());
        }
        Log(message);
        {
            std::lock_guard lock(s_logLock);
            s_logFile.close();
        }
        CoUninitialize();
        s_installOk = ok;
        Post(WM_APP_DONE, message, ok);
    }

    // ---- Window ----

    HWND Make(const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id, DWORD ex = 0)
    {
        if (!_wcsicmp(cls, L"BUTTON") && (style & BS_TYPEMASK) == BS_GROUPBOX)
        {
            // A section: a stone panel with an orange heading, painted by the window.
            dtr::theme::AddSection(s_window, RECT{ x, y, x + w, y + h }, text);
            return nullptr;
        }
        HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, s_window,
                                 reinterpret_cast<HMENU>(INT_PTR(id)), GetModuleHandleW(nullptr), nullptr);
        SendMessageW(c, WM_SETFONT, WPARAM(s_font), TRUE);
        dtr::theme::Style(c);
        return c;
    }

    std::wstring Text(int id)
    {
        std::wstring s(GetWindowTextLengthW(Item(id)) + 1, L'\0');
        s.resize(GetWindowTextW(Item(id), s.data(), int(s.size())));
        return s;
    }

    bool FromFolder() { return SendMessageW(Item(kFromFolder), BM_GETCHECK, 0, 0) == BST_CHECKED; }

    // A folder picker; empty if cancelled.
    fs::path PickFolder()
    {
        fs::path result;
        IFileOpenDialog* dlg = nullptr;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog,
                                    reinterpret_cast<void**>(&dlg))))
            return result;
        DWORD opts = 0;
        dlg->GetOptions(&opts);
        dlg->SetOptions(opts | FOS_PICKFOLDERS);
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->Show(s_window)) && SUCCEEDED(dlg->GetResult(&item)))
        {
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
            {
                result = path;
                CoTaskMemFree(path);
            }
            item->Release();
        }
        dlg->Release();
        return result;
    }

    void BrowseSource()
    {
        if (FromFolder())
        {
            fs::path dir = PickFolder();
            if (!dir.empty())
                SetWindowTextW(Item(kIso), dir.c_str());
            return;
        }
        wchar_t file[MAX_PATH] = {};
        OPENFILENAMEW ofn{ sizeof(ofn) };
        ofn.hwndOwner = s_window;
        ofn.lpstrFilter = L"Disc images (*.iso)\0*.iso\0All files\0*.*\0";
        ofn.lpstrFile = file;
        ofn.nMaxFile = MAX_PATH;
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
        if (GetOpenFileNameW(&ofn))
            SetWindowTextW(Item(kIso), file);
    }

    void BrowseDir()
    {
        fs::path dir = PickFolder();
        std::error_code ec;
        if (!dir.empty())
            SetWindowTextW(Item(kDir), (HaveGame(dir) || (fs::exists(dir, ec) && fs::is_empty(dir, ec)) ? dir : dir / kFolder).c_str());
    }

    // The source choice: ISO or folder (the "delete the disc image" option only
    // makes sense for an ISO).
    void UpdateSourceChoice()
    {
        bool folder = FromFolder();
        SetWindowTextW(Item(kSourceNote), folder
                           ? L"The folder with default.xex (from extract-xiso, Xenia, etc.). It's copied."
                           : L"A dump of your own disc of Dead to Rights: Retribution (2010).");
        EnableWindow(Item(kDeleteIso), !folder && !s_busy);
        if (folder)
            SendMessageW(Item(kDeleteIso), BM_SETCHECK, BST_UNCHECKED, 0);
    }

    // The Title Update and DLC box: what was added, or what it's for.
    void UpdateExtras()
    {
        std::wstring list;
        for (const auto& f : s_extras)
            list += (list.empty() ? L"" : L", ") + f.name;
        SetWindowTextW(Item(kExtras), list.empty() ? L"None" : list.c_str());
        std::error_code ec;
        const bool have = dtr::extras::HasTitleUpdate(fs::path(Text(kDir)) / L"assets");
        SetWindowTextW(Item(kExtrasNote), have
                           ? L"The title update is already in this install. You can add DLC package files here."
                           : L"Optional: your own package files. The GAC Pack's missions need the title update. You can add them later too.");
        EnableWindow(Item(kExtrasClear), !s_busy && !s_extras.empty());
    }

    void AddExtra(const fs::path& path, std::wstring& problems)
    {
        dtr::extras::File f = dtr::extras::Identify(path);
        if (f.kind == dtr::extras::Kind::Unusable)
        {
            problems += L"  \u2022 " + f.name + L": " + f.why + L"\n";
            return;
        }
        // One title update; a file only once.
        std::erase_if(s_extras, [&](const dtr::extras::File& old) {
            return old.path == f.path || (f.kind == dtr::extras::Kind::TitleUpdate && old.kind == f.kind);
        });
        s_extras.push_back(f);
    }

    void BrowseExtras()
    {
        std::vector<wchar_t> buffer(32768, L'\0');
        OPENFILENAMEW ofn{ sizeof(ofn) };
        ofn.hwndOwner = s_window;
        ofn.lpstrFilter = L"Title Update and DLC packages (all files)\0*.*\0";
        ofn.lpstrFile = buffer.data();
        ofn.nMaxFile = DWORD(buffer.size());
        ofn.lpstrTitle = L"Your Dead to Rights Retribution Title Update and DLC package files";
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&ofn))
            return;
        // One file: its full path. Several: the folder, then each name.
        std::wstring problems;
        fs::path first = buffer.data();
        const wchar_t* p = buffer.data() + wcslen(buffer.data()) + 1;
        if (!*p)
            AddExtra(first, problems);
        for (; *p; p += wcslen(p) + 1)
            AddExtra(first / p, problems);
        UpdateExtras();
        if (!problems.empty())
            MessageBoxW(s_window, (L"Not added:\n" + problems).c_str(), kTitle, MB_ICONWARNING);
    }

    // Free space on the install folder's drive.
    void UpdateFreeSpace()
    {
        fs::path dir = Text(kDir);
        std::error_code ec;
        while (!dir.empty() && !fs::exists(dir, ec) && dir.has_parent_path() && dir.parent_path() != dir)
            dir = dir.parent_path();
        ULARGE_INTEGER freeBytes{};
        std::wstring text;
        if (!dir.empty() && GetDiskFreeSpaceExW(dir.c_str(), &freeBytes, nullptr, nullptr))
            text = Size(freeBytes.QuadPart) + L" free on that drive; about 8 GB is needed.";
        SetWindowTextW(Item(kFree), text.c_str());
    }

    void SetBusy(bool busy)
    {
        s_busy = busy;
        for (int id : { kIso, kIsoBrowse, kDir, kDirBrowse, kShortcut, kFromIso, kFromFolder, kExtrasAdd })
            EnableWindow(Item(id), !busy);
        UpdateExtras();
        EnableWindow(Item(kDeleteIso), !busy && !FromFolder());
        SetWindowTextW(Item(kInstall), busy ? L"Cancel" : L"Install");
    }

    // The window, with or without the detailed log.
    void Layout()
    {
        RECT r{ 0, 0, 640, s_showLog ? 722 : 484 };
        AdjustWindowRect(&r, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);
        SetWindowPos(s_window, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
        ShowWindow(Item(kLog), s_showLog ? SW_SHOW : SW_HIDE);
        SetWindowTextW(Item(kDetails), s_showLog ? L"Hide details" : L"Show details");
    }

    void SetProgress(int percent)
    {
        HWND bar = Item(kProgress);
        LONG_PTR style = GetWindowLongPtrW(bar, GWL_STYLE);
        if (percent < 0)
        {
            if (!(style & PBS_MARQUEE))
            {
                SetWindowLongPtrW(bar, GWL_STYLE, style | PBS_MARQUEE);
                SendMessageW(bar, PBM_SETMARQUEE, TRUE, 30);
            }
        }
        else
        {
            if (style & PBS_MARQUEE)
            {
                SendMessageW(bar, PBM_SETMARQUEE, FALSE, 0);
                SetWindowLongPtrW(bar, GWL_STYLE, style & ~PBS_MARQUEE);
            }
            SendMessageW(bar, PBM_SETPOS, std::min(percent, 100), 0);
        }
    }

    void StartOrCancel()
    {
        if (s_busy)
        {
            s_cancel = true;
            TerminateJobObject(s_job, 1);
            SetWindowTextW(Item(kStatus), L"Cancelling...");
            return;
        }
        if (s_worker.joinable()) s_worker.join();
        Choices c;
        c.source = Text(kIso);
        c.root = Text(kDir);
        const fs::path& dir = c.root;
        if (dir.empty())
        {
            MessageBoxW(s_window, L"Choose a folder to install to.", kTitle, MB_ICONINFORMATION);
            return;
        }
        if (!dir.is_absolute())
        {
            MessageBoxW(s_window, L"Choose a full folder path, such as D:\\Games\\Dead to Rights Retribution.", kTitle, MB_ICONINFORMATION);
            return;
        }
        auto checked = [](int id) { return SendMessageW(Item(id), BM_GETCHECK, 0, 0) == BST_CHECKED; };
        c.extras = s_extras;
        c.shortcut = checked(kShortcut);
        c.deleteIso = checked(kDeleteIso) && !FromFolder();
        std::error_code ec;
        if (FromFolder() && !c.source.empty() && !fs::is_directory(c.source, ec))
        {
            MessageBoxW(s_window, L"That isn't a folder. Choose the folder of your extracted disc.", kTitle, MB_ICONINFORMATION);
            return;
        }
        if (c.deleteIso && !s_updateMode &&
            MessageBoxW(s_window,
                        (L"Delete the disc image when it's been extracted?\n\n" + c.source.wstring() +
                         L"\n\nThe game only needs the extracted files; you'd need the disc image again only to "
                         L"install somewhere else.").c_str(),
                        kTitle, MB_YESNO | MB_ICONQUESTION) != IDYES)
            return;
        s_cancel = false;
        ShowWindow(Item(kPlay), SW_HIDE);
        SetBusy(true);
        s_worker = std::thread(Install, c);
    }

    void Play()
    {
        STARTUPINFOW si{ sizeof(si) };
        PROCESS_INFORMATION pi{};
        std::wstring cmd = Quote(s_installed);
        if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr,
                           s_installed.parent_path().c_str(), &si, &pi))
        {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            PostMessageW(s_window, WM_CLOSE, 0, 0);
        }
    }

    void AppendLog(const std::wstring& line)
    {
        HWND log = Item(kLog);
        int len = GetWindowTextLengthW(log);
        if (len > 400000)   // keep the box responsive; setup.log has everything
        {
            SendMessageW(log, EM_SETSEL, 0, 100000);
            SendMessageW(log, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(L""));
            len = GetWindowTextLengthW(log);
        }
        SendMessageW(log, EM_SETSEL, len, len);
        SendMessageW(log, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>((line + L"\r\n").c_str()));
    }

    LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg)
        {
        case WM_COMMAND:
            switch (LOWORD(wp))
            {
            case kIsoBrowse: BrowseSource(); return 0;
            case kDirBrowse: BrowseDir(); UpdateFreeSpace(); UpdateExtras(); return 0;
            case kExtrasAdd: BrowseExtras(); return 0;
            case kExtrasClear: s_extras.clear(); UpdateExtras(); return 0;
            case kFromIso:
            case kFromFolder: SetWindowTextW(Item(kIso), L""); UpdateSourceChoice(); return 0;
            case kDetails: s_showLog = !s_showLog; Layout(); return 0;
            case kDir:
                if (HIWORD(wp) == EN_KILLFOCUS) UpdateFreeSpace(), UpdateExtras();
                return 0;
            case kInstall: StartOrCancel(); return 0;
            case kPlay: Play(); return 0;
            }
            break;
        case WM_APP_LOG:
        case WM_APP_STATUS:
        case WM_APP_DONE:
        {
            std::unique_ptr<std::wstring> text(reinterpret_cast<std::wstring*>(lp));
            if (msg == WM_APP_LOG)
                AppendLog(*text);
            else
                SetWindowTextW(Item(kStatus), text->c_str());
            if (msg == WM_APP_DONE)
            {
                SetBusy(false);
                SetProgress(wp ? 100 : 0);
                if (wp)
                {
                    SetWindowTextW(Item(kInstall), L"Update");
                    ShowWindow(Item(kPlay), SW_SHOW);
                    if (s_updateMode)
                    {
                        // Started by the launcher's Update button: back to the launcher.
                        Play();
                        return 0;
                    }
                }
                else if (!s_showLog)
                {
                    s_showLog = true;   // show what went wrong
                    Layout();
                }
                MessageBoxW(hwnd, text->c_str(), kTitle, wp ? MB_ICONINFORMATION : MB_ICONWARNING);
            }
            return 0;
        }
        case WM_APP_PROGRESS:
            SetProgress(int(wp));
            return 0;
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX:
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
        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            dtr::theme::PaintSections(hwnd, dc, s_font, 1.0);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_CLOSE:
            if (s_busy && MessageBoxW(hwnd, L"Setup is still running. Stop it?", kTitle, MB_YESNO | MB_ICONQUESTION) != IDYES)
                return 0;
            s_cancel = true;
            TerminateJobObject(s_job, 1);
            if (s_worker.joinable()) s_worker.join();
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    fs::path DefaultFolder()
    {
        // The folder Setup is in if the game is there; otherwise one in Games on the system drive, where no
        // rights are needed to write.
        wchar_t self[MAX_PATH];
        GetModuleFileNameW(nullptr, self, MAX_PATH);
        fs::path here = fs::path(self).parent_path();
        if (HaveGame(here)) return here;
        wchar_t drive[8] = L"C:";
        GetEnvironmentVariableW(L"SystemDrive", drive, 8);
        return fs::path(std::wstring(drive) + L"\\Games") / kFolder;
    }
}

// ---- Without a window (game launchers) ----
namespace
{
    // stdout for the progress lines: the pipe a launcher gives, or the console
    // Setup was started from.
    void OpenStdout()
    {
        s_stdout = GetStdHandle(STD_OUTPUT_HANDLE);
        if ((!s_stdout || s_stdout == INVALID_HANDLE_VALUE) && AttachConsole(ATTACH_PARENT_PROCESS))
            s_stdout = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    }

    fs::path BuiltGame(const fs::path& root) { return root / L"DTRRetribution.exe"; }

    // --prepare --game=<copy> --out <folder>
    int PrepareHeadless(const fs::path& game, const fs::path& root, Choices c)
    {
        s_headless = true;
        OpenStdout();
        if (root.empty())
        {
            Print(L"Setup needs --out <folder>: where to install the game.");
            return 1;
        }
        c.source = game;
        c.root = root;
        c.shortcut = false;
        c.extras = s_extras;
        Install(c);
        return s_installOk ? 0 : 1;
    }

    // --play <folder> [arguments...]: the built game, from its own folder.
    int PlayHeadless(const fs::path& root, const std::vector<std::wstring>& args)
    {
        fs::path exe = BuiltGame(root);
        std::error_code ec;
        if (!fs::exists(exe, ec))
            return 3;
        std::wstring cmd = L"\"" + exe.wstring() + L"\"";
        for (const auto& a : args)
        {
            // Quoted as CommandLineToArgvW reads it back.
            std::wstring q = L"\"";
            size_t slashes = 0;
            for (wchar_t ch : a)
            {
                if (ch == L'\\') { slashes++; continue; }
                q.append(ch == L'"' ? slashes * 2 + 1 : slashes, L'\\');
                slashes = 0;
                q += ch;
            }
            q.append(slashes * 2, L'\\');
            cmd += L" " + q + L"\"";
        }
        STARTUPINFOW si{ sizeof(si) };
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, exe.parent_path().c_str(), &si,
                            &pi))
            return 3;
        WaitForSingleObject(pi.hProcess, INFINITE);
        DWORD code = 1;
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return int(code);
    }
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show)
{
    {
        // --play / --prepare: without a window.
        int argc = 0;
        LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        std::vector<std::wstring> args(argv + 1, argv + argc);
        LocalFree(argv);
        if (!args.empty() && args[0] == L"--play")
            return PlayHeadless(args.size() > 1 ? fs::path(args[1]) : fs::path(),
                                std::vector<std::wstring>(args.begin() + std::min<size_t>(2, args.size()), args.end()));
        bool prepare = false;
        Choices old;
        fs::path game, out;
        for (size_t i = 0; i < args.size(); i++)
        {
            if (args[i] == L"--prepare") prepare = true;
            else if (args[i].rfind(L"--game=", 0) == 0) game = args[i].substr(7);
            else if (args[i] == L"--game" && i + 1 < args.size()) game = args[++i];
            else if (args[i] == L"--out" && i + 1 < args.size()) out = args[++i];
            else if (args[i] == L"--old-saves" && i + 1 < args.size()) old.oldHdd = args[++i];
            else if (args[i] == L"--old-settings" && i + 1 < args.size()) old.oldSettings = args[++i];
            else if (args[i] == L"--link") old.link = true;
            else if (args[i] == L"--extra" && i + 1 < args.size())
            {
                std::wstring problems;
                AddExtra(args[++i], problems);
            }
        }
        if (prepare)
        {
            CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            s_job = CreateJobObjectW(nullptr, nullptr);
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
            limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            SetInformationJobObject(s_job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
            return PrepareHeadless(game, out, old);
        }
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);
    s_job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(s_job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));

    NONCLIENTMETRICSW ncm{ sizeof(ncm) };
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
    s_font = CreateFontIndirectW(&ncm.lfMessageFont);

    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = dtr::theme::BgBrush();
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.lpszClassName = L"DTRSetup";
    RegisterClassW(&wc);
    // --update <folder>: the launcher's Update button (then back to the launcher).
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    fs::path updateRoot;
    for (int i = 1; i + 1 < argc; i++)
        if (std::wstring(argv[i]) == L"--update")
            updateRoot = argv[i + 1];
        else if (std::wstring(argv[i]) == L"--extra")
        {
            std::wstring problems;
            AddExtra(argv[i + 1], problems);
        }
    LocalFree(argv);
    s_updateMode = !updateRoot.empty();

    s_window = CreateWindowW(L"DTRSetup", kTitle,
                             WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN, CW_USEDEFAULT,
                             CW_USEDEFAULT, 100, 100, nullptr, nullptr, instance, nullptr);
    dtr::theme::DarkTitleBar(s_window);
    LOGFONTW title = ncm.lfMessageFont;
    title.lfHeight = title.lfHeight * 3 / 2;
    title.lfWeight = FW_BOLD;
    s_titleFont = CreateFontIndirectW(&title);

    // Header: the icon, the name and what Setup does.
    HWND icon = Make(L"STATIC", L"", SS_ICON, 16, 12, 48, 48, 0);
    SendMessageW(icon, STM_SETICON,
                 WPARAM(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, 48, 48, LR_DEFAULTCOLOR)), 0);
    HWND name = Make(L"STATIC", L"Dead to Rights Retribution Recompiled Setup", 0, 76, 14, 540, 26, 0);
    SendMessageW(name, WM_SETFONT, WPARAM(s_titleFont), TRUE);
    dtr::theme::SetAccent(name);
    Make(L"STATIC",
         L"Installs the game from your own copy of Dead to Rights Retribution. Nothing is downloaded, and nothing from the "
         L"game comes with Setup.",
         0, 76, 40, 548, 32, 0);

    // 1. The game
    Make(L"BUTTON", L"Your copy of Dead to Rights Retribution", BS_GROUPBOX, 12, 78, 616, 96, kSourceGroup);
    HWND fromIso = Make(L"BUTTON", L"Disc image (.iso)", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 28, 98, 150, 20, kFromIso);
    Make(L"BUTTON", L"Extracted disc folder", BS_AUTORADIOBUTTON, 190, 98, 190, 20, kFromFolder);
    SendMessageW(fromIso, BM_SETCHECK, BST_CHECKED, 0);
    Make(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP | WS_GROUP, 28, 122, 488, 23, kIso);
    Make(L"BUTTON", L"Browse...", WS_TABSTOP, 524, 121, 88, 25, kIsoBrowse);
    dtr::theme::SetDim(Make(L"STATIC", L"", 0, 28, 150, 588, 18, kSourceNote));

    // The title update and DLC
    Make(L"BUTTON", L"Title update and DLC", BS_GROUPBOX, 12, 182, 616, 74, 0);
    Make(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | ES_READONLY, 28, 204, 390, 23, kExtras);
    Make(L"BUTTON", L"Add...", WS_TABSTOP, 426, 203, 90, 25, kExtrasAdd);
    Make(L"BUTTON", L"Clear", WS_TABSTOP, 524, 203, 88, 25, kExtrasClear);
    dtr::theme::SetDim(Make(L"STATIC", L"", 0, 28, 232, 588, 18, kExtrasNote));

    // 2. Where
    Make(L"BUTTON", L"Install folder", BS_GROUPBOX, 12, 264, 616, 74, 0);
    Make(L"EDIT", (s_updateMode ? updateRoot : DefaultFolder()).c_str(), WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, 28,
         286, 488, 23, kDir);
    Make(L"BUTTON", L"Browse...", WS_TABSTOP, 524, 285, 88, 25, kDirBrowse);
    dtr::theme::SetDim(Make(L"STATIC", L"", 0, 28, 314, 588, 18, kFree));

    // 3. Options
    Make(L"BUTTON", L"When it's done", BS_GROUPBOX, 12, 346, 616, 66, 0);
    HWND sc = Make(L"BUTTON", L"Add a desktop shortcut to the launcher", BS_AUTOCHECKBOX | WS_TABSTOP, 28, 366, 580, 20, kShortcut);
    SendMessageW(sc, BM_SETCHECK, BST_CHECKED, 0);
    Make(L"BUTTON", L"Delete the disc image once it's extracted (the game doesn't need it)",
         BS_AUTOCHECKBOX | WS_TABSTOP, 28, 386, 580, 20, kDeleteIso);

    // Progress and buttons
    Make(L"STATIC", L"Ready.", SS_LEFTNOWORDWRAP | SS_ENDELLIPSIS, 12, 426, 410, 20, kStatus);
    Make(L"BUTTON", L"Play", WS_TABSTOP, 434, 421, 90, 28, kPlay);
    ShowWindow(Item(kPlay), SW_HIDE);
    dtr::theme::SetPrimary(Make(L"BUTTON", L"Install", BS_DEFPUSHBUTTON | WS_TABSTOP, 530, 421, 98, 28, kInstall));
    Make(PROGRESS_CLASSW, L"", 0, 12, 456, 504, 16, kProgress);
    Make(L"BUTTON", L"Show details", WS_TABSTOP, 524, 452, 104, 24, kDetails);
    Make(L"EDIT", L"", WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 12, 484, 616, 228, kLog);
    SendMessageW(Item(kLog), EM_SETLIMITTEXT, 0, 0);
    UpdateSourceChoice();
    UpdateFreeSpace();
    UpdateExtras();
    Layout();
    RECT wr;
    GetWindowRect(s_window, &wr);
    SetWindowPos(s_window, nullptr, (GetSystemMetrics(SM_CXSCREEN) - (wr.right - wr.left)) / 2,
                 (GetSystemMetrics(SM_CYSCREEN) - (wr.bottom - wr.top)) / 3, 0, 0, SWP_NOSIZE | SWP_NOZORDER);

    // Already installed there: offer an update (no disc needed).
    if (HaveGame(Text(kDir)))
    {
        SetWindowTextW(Item(kInstall), L"Update");
        SetWindowTextW(Item(kStatus), L"Already installed here: Update puts this version over it. Saves and settings stay.");
        for (int id : { kFromIso, kFromFolder, kIso, kIsoBrowse, kDeleteIso })
            EnableWindow(Item(id), FALSE);
        SetWindowTextW(Item(kSourceNote), L"Not needed: the game's files are already in this install.");
    }

    ShowWindow(s_window, show);
    // --snapshot <file.png>: save a picture of the window and exit (CI checks the look).
    {
        int n = 0;
        LPWSTR* args = CommandLineToArgvW(GetCommandLineW(), &n);
        for (int i = 1; args && i + 1 < n; i++)
            if (std::wstring(args[i]) == L"--snapshot")
            {
                UpdateWindow(s_window);
                MSG pending;
                for (int k = 0; k < 50 && PeekMessageW(&pending, nullptr, 0, 0, PM_REMOVE); k++)
                {
                    TranslateMessage(&pending);
                    DispatchMessageW(&pending);
                }
                CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
                int code = dtr::theme::SaveSnapshot(s_window, args[i + 1]) ? 0 : 1;
                LocalFree(args);
                return code;
            }
        LocalFree(args);
    }
    if (s_updateMode)
        PostMessageW(s_window, WM_COMMAND, kInstall, 0);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0))
    {
        if (IsDialogMessageW(s_window, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CloseHandle(s_job);
    CoUninitialize();
    return 0;
}
