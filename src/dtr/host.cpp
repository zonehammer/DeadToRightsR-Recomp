#include "host.h"

#include "game.h"
#include "input.h"
#include "keybinds.h"
#include "menu.h"
#include "options.h"
#include "prompts.h"
#include "render.h"
#include "renderer.h"
#include "common/test_tools.h"

#include "app/app.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace dtr
{
    void Log(const char* format, ...)
    {
        char text[2048];
        va_list args;
        va_start(args, format);
        std::vsnprintf(text, sizeof(text), format, args);
        va_end(args);
        LOGR("%s", text);
    }

    namespace
    {
        std::atomic<bool> s_cursorHidden{ false };
        std::atomic<int> s_shot{ 0 };   // frames until the picture is taken, the menus left out
        int64_t NowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
        std::string Stamp()
        {
            char name[64];
            const std::time_t t = std::time(nullptr);
            std::strftime(name, sizeof(name), "%Y-%m-%d_%H-%M-%S", std::localtime(&t));
            return name;
        }

        // ---- A copy of the saves at each start, unless nothing changed; the last ten are kept ----
        using Files = std::map<std::string, std::string>;   // where under the folder -> what is in it
        Files Collect(const fs::path& root)
        {
            Files out;
            std::error_code ec;
            for (fs::recursive_directory_iterator it(root, ec), end; it != end && !ec; it.increment(ec))
            {
                const std::string name = it->path().filename().string();
                if (it->is_directory(ec))
                {
                    // the add-on content, copies of a disc, the copies themselves
                    if (name == "00000002" || name == "save-backups" || name == "cache")
                        it.disable_recursion_pending();
                }
                else if (it->is_regular_file(ec) && it->file_size(ec) < (64u << 20))
                {
                    std::ifstream in(it->path(), std::ios::binary);
                    out[fs::relative(it->path(), root, ec).generic_string()].assign(std::istreambuf_iterator<char>(in), {});
                }
            }
            return out;
        }
        void BackUpSaves()
        {
            const fs::path hdd = app::ExeDir() / "hdd", root = hdd / "save-backups";
            const Files now = Collect(hdd);
            if (now.empty())
                return;
            std::error_code ec;
            std::vector<fs::path> kept;
            for (fs::directory_iterator it(root, ec), end; it != end && !ec; it.increment(ec))
                if (it->is_directory(ec) && it->path().filename().string().rfind("auto-", 0) == 0)
                    kept.push_back(it->path());
            std::sort(kept.begin(), kept.end());
            if (!kept.empty() && Collect(kept.back()) == now)
                return Log("Saves: unchanged since the last backup");
            const fs::path to = root / ("auto-" + Stamp());
            for (auto& [name, data] : now)
            {
                fs::create_directories((to / name).parent_path(), ec);
                std::ofstream(to / name, std::ios::binary) << data;
            }
            if (Collect(to) != now)
                return Log("Saves: the backup to %s didn't work", to.string().c_str());
            kept.push_back(to);
            for (; kept.size() > 10; kept.erase(kept.begin()))
                fs::remove_all(kept.front(), ec);
            Log("Saves: %zu files backed up to %s (%zu kept)", now.size(), to.filename().string().c_str(), kept.size());
        }

        // ---- Screenshots: what the window shows ----
        bool WritePng(const fs::path& path, int w, int h, std::vector<uint8_t>& bgra)
        {
            using Microsoft::WRL::ComPtr;
            ComPtr<IWICImagingFactory> wic;
            ComPtr<IWICStream> stream;
            ComPtr<IWICBitmapEncoder> encoder;
            ComPtr<IWICBitmapFrameEncode> frame;
            WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGR;
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
            if (SUCCEEDED(hr)) hr = wic->CreateStream(&stream);
            if (SUCCEEDED(hr)) hr = stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE);
            if (SUCCEEDED(hr)) hr = wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
            if (SUCCEEDED(hr)) hr = encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
            if (SUCCEEDED(hr)) hr = encoder->CreateNewFrame(&frame, nullptr);
            if (SUCCEEDED(hr)) hr = frame->Initialize(nullptr);
            if (SUCCEEDED(hr)) hr = frame->SetSize(UINT(w), UINT(h));
            if (SUCCEEDED(hr)) hr = frame->SetPixelFormat(&format);
            if (FAILED(hr))
                return false;
            ComPtr<IWICBitmap> bitmap;
            hr = wic->CreateBitmapFromMemory(UINT(w), UINT(h), GUID_WICPixelFormat32bppBGR, UINT(w) * 4, UINT(bgra.size()), bgra.data(), &bitmap);
            ComPtr<IWICBitmapSource> source;
            if (SUCCEEDED(hr)) hr = WICConvertBitmapSource(format, bitmap.Get(), &source);
            if (SUCCEEDED(hr)) hr = frame->WriteSource(source.Get(), nullptr);
            if (SUCCEEDED(hr)) hr = frame->Commit();
            if (SUCCEEDED(hr)) hr = encoder->Commit();
            return SUCCEEDED(hr);
        }
        void TakeShot()
        {
            HWND window = static_cast<HWND>(app::Window());
            RECT r{};
            GetClientRect(window, &r);
            const int w = r.right, h = r.bottom;
            if (w <= 0 || h <= 0)
                return;
            HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
            BITMAPINFO info{};
            info.bmiHeader = { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0 };
            void* bits = nullptr;
            HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
            HGDIOBJ before = SelectObject(dc, bitmap);
            const bool drawn = PrintWindow(window, dc, PW_CLIENTONLY | 2 /* PW_RENDERFULLCONTENT */);
            GdiFlush();
            std::vector<uint8_t> px(size_t(w) * h * 4);
            if (bits)
                std::memcpy(px.data(), bits, px.size());
            SelectObject(dc, before);
            DeleteObject(bitmap);
            DeleteDC(dc);
            ReleaseDC(nullptr, screen);
            std::error_code ec;
            const fs::path folder = app::ExeDir() / "screenshots";
            fs::create_directories(folder, ec);
            static std::atomic<int> s_count{ 0 };
            const fs::path path = folder / ("DTR_" + Stamp() + "_" + std::to_string(++s_count) + ".png");
            Log(drawn && WritePng(path, w, h, px) ? "Screenshot: %s" : "Screenshot: couldn't save %s", path.string().c_str());
        }

        // ---- Ultrawide: the shape of the picture ----
        std::atomic<int64_t> s_gameplayAt{ 0 };
        std::atomic<bool> s_story{ false };
        constexpr float kOwnShape = 16.0f / 9;
        float WantedShape()
        {
            switch (options::Ultrawide())
            {
            case 0: return kOwnShape;
            case 2: return 64.0f / 27;
            case 3: return 32.0f / 9;
            default: break;
            }
            RECT r{};
            HWND window = static_cast<HWND>(app::Window());
            if (!window || !GetClientRect(window, &r) || r.bottom <= 0)
                return kOwnShape;
            return std::clamp(float(r.right) / float(r.bottom), kOwnShape, 4.0f);
        }
    }

    namespace host
    {
        void Init()
        {
            options::Load();
            render::Init();
            prompts::Init();
            if (options::SaveBackups())
                BackUpSaves();
        }

        void Window(void* hwnd)
        {
            menu::Window(hwnd);
            app::g_atlas_made = menu::TextureMade;
        }

        bool Message(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result)
        {
            *result = 0;
            switch (msg)
            {
            case WM_SETCURSOR:
                if (LOWORD(lp) != HTCLIENT)
                    return false;
                SetCursor(s_cursorHidden ? nullptr : LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)));
                *result = TRUE;
                return true;
            case WM_KEYDOWN:
            case WM_SYSKEYDOWN:
                if (!(HIWORD(lp) & KF_REPEAT) && !test::Scripted())
                {
                    bool bound = false;   // (F12 can be given to the game)
                    for (int i = 0; wp == VK_F12 && i < keybinds::kActionCount; i++)
                        for (int vk : keybinds::Parse(options::KeyBinding(i)))
                            bound |= vk == VK_F12;
                    if (!bound)
                        InputKeyDown(uint32_t(wp));
                }
                // F2 to F5 are the game's; F10 and Alt alone don't stop it for a menu it hasn't got.
                return (wp >= VK_F1 && wp <= VK_F12 && !(wp == VK_F4 && msg == WM_SYSKEYDOWN)) || wp == VK_MENU;
            case WM_SYSKEYUP:
                return wp == VK_F10 || wp == VK_MENU;
            case WM_CLOSE:
                Log("Window: closed");
                return false;
            default:
                return false;
            }
        }

        void Draw(double fps)
        {
            test::Tick();
            prompts::OnFrame();
            if (const int left = s_shot; left > 0)
            {
                s_shot = left - 1;
                if (left == 1)
                    std::thread(TakeShot).detach();
                if (!test::Scripted())   // (a test wants the menus in it)
                    return;
            }
            menu::Draw(fps);
        }

        float FrameAspect() { return kOwnShape * renderer::PictureWide(); }
    }

    namespace renderer
    {
        void OptionsChanged()
        {
            static std::mutex s_lock;
            std::lock_guard lock(s_lock);
            static bool s_first = true;
            app::Settings& s = app::Get();
            const app::Settings was = s;
            s.monitor = options::Monitor();
            s.display_mode = options::Fullscreen() ? app::DisplayMode::Borderless : app::DisplayMode::Windowed;
            s.width = s.height = 0;
            if (!options::Fullscreen())   // the largest 16:9 (or wider) window with room round it
            {
                const app::Mode desktop = app::Desktop();
                const float shape = options::Ultrawide() == 2 ? 64.0f / 27 : options::Ultrawide() == 3 ? 32.0f / 9 : kOwnShape;
                const float h = std::min(desktop.height * 0.8f, desktop.width * 0.9f / shape);
                s.width = uint32_t(h * shape) & ~1u, s.height = uint32_t(h) & ~1u;
            }
            s.vsync = options::Vsync();
            s.aniso = options::AnisotropicFiltering() ? 16 : 0;
            s.async_shaders = options::AsyncShaders();
            s.language = uint32_t(options::LanguageSetting());
            s.fps_cap = 0;            // (g_pace_rate holds it)
            s.msaa = 0;
            s.hdr_output = false;
            s.pause_on_focus_loss = false;
            s.fps_counter = false;
            app::g_render_height = uint32_t(720 * options::ResolutionScale());
            if (s_first)
                switch (options::Renderer())
                {
                case 1: s.renderer = app::Renderer::D3D12; break;
                case 2: s.renderer = app::Renderer::Vulkan; break;
                case 3: s.renderer = app::Renderer::D3D11; break;
                default: s.renderer = app::DefaultRenderer(); break;
                }
            const bool moved = was.monitor != s.monitor || was.display_mode != s.display_mode || was.width != s.width || was.height != s.height;
            if (!s_first && moved && app::Window())
                app::ApplyDisplay();
            s_first = false;
        }

        void SetCursorHidden(bool hidden)
        {
            if (s_cursorHidden.exchange(hidden) != hidden)
                PostMessageW(static_cast<HWND>(app::Window()), WM_SETCURSOR, WPARAM(app::Window()), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
        }
        void SetFullscreen(bool on) { options::SetFullscreen(on); }
        void ToggleFullscreen() { options::SetFullscreen(!options::Fullscreen()); }
        void SaveScreenshot() { s_shot = 3; }
        void QuitGame()
        {
            Log("Quit to desktop");
            PostMessageW(static_cast<HWND>(app::Window()), WM_CLOSE, 0, 0);
        }

        void NoteGameplayView() { s_gameplayAt = NowMs(); }
        void NoteStoryScene(bool shown) { s_story = shown; }
        float PictureWide()
        {
            if (NowMs() - s_gameplayAt > 300 || (s_story && !options::UltrawideScenes()))
                return 1;
            const float wide = WantedShape() / kOwnShape;
            return wide > 1.01f ? wide : 1;
        }
    }
}
