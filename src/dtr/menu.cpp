// The F1 menu, in the look of the game's own menus, and what else is drawn over the picture: the
// frame rate, achievement pop-ups, and the console's message box and on-screen keyboard.
#include "menu.h"

#include "deflate.h"
#include "dtr_prompt_icons.h"
#include "game.h"
#include "gameart.h"
#include "input.h"
#include "keybinds.h"
#include "menu_art.h"
#include "options.h"
#include "renderer.h"
#include "textentry.h"
#include "version.h"

#include "app/app.h"
#include "core/input.h"
#include "xam/achievements.h"
#include "xam/system_ui.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <atomic>
#include <chrono>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

// The achievements as the code below knows them: the title's own, kept by the runtime.
namespace dtr::achievements
{
    struct Achievement
    {
        uint32_t id = 0;
        std::string name, description, lockedDescription;
        uint32_t gamerscore = 0, imageId = 0;
        bool secret = false, unlocked = false;
        uint64_t unlockTime = 0;
    };
    static std::vector<Achievement> List()
    {
        std::vector<Achievement> out;
        for (const auto& a : xam::Achievements(app::BootLanguage()))
            out.push_back({ a.id, a.name, a.description, a.locked_description, a.gamerscore, a.image, a.secret, a.unlocked != 0, a.unlocked });
        return out;
    }
    static std::vector<uint16_t> s_new;
    static void WriteList();
    static bool HasPopup()
    {
        static bool s_listed = false;
        const auto fresh = xam::TakeUnlocked();
        s_new.insert(s_new.end(), fresh.begin(), fresh.end());
        if (!s_listed || !fresh.empty())
            WriteList();
        s_listed = true;
        return !s_new.empty();
    }
    // For the launcher: what there is and what is unlocked, in hdd/achievements_list.txt.
    static void WriteList()
    {
        std::ofstream out(std::filesystem::path(app::ExeDir()) / "hdd" / "achievements_list.txt", std::ios::binary);
        out << "# id, gamerscore, unlocked, time, secret, name, description\n";
        for (const auto& a : List())
        {
            std::string text = a.unlocked || a.lockedDescription.empty() ? a.description : a.lockedDescription;
            std::replace_if(text.begin(), text.end(), [](char c) { return c == '\t' || c == '\r' || c == '\n'; }, ' ');
            out << a.id << '\t' << a.gamerscore << '\t' << a.unlocked << '\t' << a.unlockTime << '\t' << a.secret << '\t' << a.name << '\t' << text << '\n';
        }
    }
    static bool PopPopup(Achievement& out)
    {
        while (HasPopup())
        {
            const uint16_t id = s_new.front();
            s_new.erase(s_new.begin());
            for (auto& a : List())
                if (a.id == id)
                {
                    out = a;
                    return true;
                }
        }
        return false;
    }
}

namespace
{
    void Say(const char* text) { dtr::Log("%s", text); }

    // The settings overlay's fonts: a real UI font rasterised large (Xenia's
    // own is a 10 px bitmap font, blurry when scaled up), regular + bold.
    constexpr float kOverlayFontPx = 32.0f;
    ImFont* s_fontRegular = nullptr;
    ImFont* s_fontBold = nullptr;
    ImFont* s_fontTitle = nullptr;   // names, in carved capitals as the game's title
    ImFont* s_fontTitleSmall = nullptr;   // the same for small sizes: shrunk that far, the large one loses its thin strokes
    // The game's menus are in a heavy narrow Helvetica: Arial Bold, narrowed (NarrowFonts) into
    // what Arial Narrow is, as not every Windows has that one.
    struct GameLetter { ImFont* font; int rect; const dtr::gameart::Glyph* from; };
    std::vector<GameLetter> s_letters;
    void LoadGameLetters(ImGuiIO& io);
    void LoadOverlayFonts(ImGuiIO& io)
    {
        static const char* kFiles[] = {
            "C:\\Windows\\Fonts\\arialbd.ttf", "C:\\Windows\\Fonts\\segoeuib.ttf", "C:\\Windows\\Fonts\\tahomabd.ttf",
            "/usr/share/fonts/liberation-sans/LiberationSans-Bold.ttf", "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
            "/usr/share/fonts/liberation/LiberationSans-Bold.ttf",
            "/usr/share/fonts/google-noto/NotoSans-Bold.ttf", "/usr/share/fonts/noto/NotoSans-Bold.ttf",
            "/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf", "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans-Bold.ttf",
            "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
        };
        static const ImWchar kRanges[] = { 0x0020, 0x00FF, 0x2013, 0x2026, 0x2190, 0x2193, 0 };
        auto load = [&](float detail) -> ImFont* {
            for (const char* file : kFiles)
                if (std::filesystem::exists(file))
                {
                    ImFontConfig cfg;
                    cfg.OversampleH = 2;
                    cfg.OversampleV = 1;
                    if (ImFont* f = io.Fonts->AddFontFromFileTTF(file, kOverlayFontPx * detail, &cfg, kRanges))
                    {
                        f->Scale = 1.0f / detail;   // the same size, sharper when drawn large
                        return f;
                    }
                }
            return nullptr;
        };
        s_fontRegular = s_fontBold = load(1);
        s_fontTitle = load(2);
        s_fontTitleSmall = load(0.6f);
        if (!s_fontTitle)
            s_fontTitle = s_fontBold;
        Say(s_fontRegular ? "Overlay: UI font loaded" : "Overlay: no UI font found - Xenia's bitmap font");
        LoadGameLetters(io);
    }
    // The game's own letters (gameart.h), in four sizes, over the font the
    // rest comes from. They are added to the fonts' picture as they are.
    std::vector<std::pair<float, ImFont*>> s_gameFonts;   // by size, smallest first
    void LoadGameLetters(ImGuiIO& io)
    {
        const auto& art = dtr::gameart::Get();
        const char* base = nullptr;
        for (const char* path : { "C:\\Windows\\Fonts\\arialbd.ttf", "C:\\Windows\\Fonts\\segoeuib.ttf", "/usr/share/fonts/liberation-sans/LiberationSans-Bold.ttf",
                                  "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf", "/usr/share/fonts/liberation/LiberationSans-Bold.ttf",
                                  "/usr/share/fonts/google-noto/NotoSans-Bold.ttf", "/usr/share/fonts/noto/NotoSans-Bold.ttf", "/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf",
                                  "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans-Bold.ttf", "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf" })
            if (std::error_code ec; !base && std::filesystem::exists(path, ec))
                base = path;
        if (art.faces.empty() || !base)
        {
            Say("Overlay: the game's own letters aren't there - the system's instead");
            return;
        }
        static const ImWchar kRest[] = { 0x0020, 0x0020, 0x2013, 0x2026, 0x2190, 0x2193, 0 };
        std::vector<GameLetter> letters;
        for (const auto& face : art.faces)
        {
            ImFont* font = io.Fonts->AddFontFromFileTTF(base, face.em, nullptr, kRest);
            if (!font)
                return;
            for (int c = 33; c < 256; c++)
                if (const auto& g = face.glyph[size_t(c)]; g.there && g.w)   // with an empty edge: ImGui packs these side by side
                    letters.push_back({ font, io.Fonts->AddCustomRectFontGlyph(font, ImWchar(c), g.w + 4, g.h + 4, g.step, ImVec2(float(g.left - 2), float(g.top - 2))), &g });
            s_gameFonts.push_back({ face.em, font });
        }
        s_letters = std::move(letters);
    }

    // Once the fonts' texture is made: the game's letters and the pictures into it.
    void FillLetters(ImGuiIO& io)
    {
        const auto& art = dtr::gameart::Get();
        const auto& letters = s_letters;
        if (letters.empty())
            return;
        unsigned char* pixels = nullptr;
        int wide = 0, high = 0;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &wide, &high);   // the renderers upload the same pixels
        for (const auto& l : letters)
        {
            const ImFontAtlasCustomRect* r = io.Fonts->GetCustomRectByIndex(l.rect);
            if (!pixels || !r->IsPacked())
                continue;
            for (int y = 0; y < l.from->h + 4; y++)
                for (int x = 0; x < l.from->w + 4; x++)
                {
                    uint8_t* to = pixels + (size_t(r->Y + y) * size_t(wide) + size_t(r->X + x)) * 4;
                    to[0] = to[1] = to[2] = 255, to[3] = 0;
                }
            for (int y = 0; y < l.from->h; y++)
                std::memcpy(pixels + (size_t(r->Y + y + 2) * size_t(wide) + r->X + 2) * 4, &art.letters.rgba[(size_t(l.from->y + y) * size_t(art.letters.w) + size_t(l.from->x)) * 4], size_t(l.from->w) * 4);
        }
        // Theirs are placed from the line they stand on, ImGui's from the top.
        for (size_t i = 0; i < s_gameFonts.size(); i++)
        {
            ImFont* font = s_gameFonts[i].second;
            for (ImFontGlyph& g : font->Glyphs)
                if (g.Codepoint > 32 && g.Codepoint < 256)
                    g.Y0 += font->Ascent, g.Y1 += font->Ascent;
                else if (g.Codepoint == 32)
                    g.AdvanceX = art.faces[i].glyph[32].step;
                else
                    g.X0 *= 0.82f, g.X1 *= 0.82f, g.AdvanceX *= 0.82f;
            font->BuildLookupTable();
        }
        Say("Overlay: the game's own letters loaded");
    }
    // Once the fonts are drawn: their letters narrower, the same pictures.
    void NarrowFonts()
    {
        static bool done = false;
        if (done || !s_fontRegular || s_fontRegular->Glyphs.empty())
            return;
        done = true;
        std::set<ImFont*> fonts{ s_fontRegular, s_fontBold, s_fontTitle, s_fontTitleSmall };
        for (ImFont* f : fonts)
            if (f)
            {
                for (ImFontGlyph& g : f->Glyphs)
                    g.X0 *= 0.82f, g.X1 *= 0.82f, g.AdvanceX *= 0.82f;
                f->BuildLookupTable();
            }
    }
    std::atomic<bool> s_overlayOpen{ false };

    // Achievement pop-ups and icons (UI thread only).
    constexpr double kPopupSeconds = 6.0;
    bool s_popupActive = false;
    dtr::achievements::Achievement s_popup;
    std::chrono::steady_clock::time_point s_popupStart;
    // A picture's corners in the fonts' texture, where all of them are (LoadPictures).
    struct Picture { ImVec2 a, b; float shape = 1; };
    ImTextureID Atlas() { return ImGui::GetIO().Fonts->TexID; }
    bool AchievementIcon(uint32_t imageId, Picture& out)
    {
        app::PictureCorners c;
        if (!app::AchievementPicture(imageId, c))
            return false;
        out = { ImVec2(c.left, c.top), ImVec2(c.right, c.bottom) };
        return true;
    }

    struct Made { int w = 0, h = 0, rect = 0; std::vector<uint8_t> rgba; Picture at; };
    std::map<std::string, Made> s_made;   // the menu's art by name, its buttons by name and height
    constexpr int kButtonSizes[] = { 17, 25, 33, 44, 66 };
    std::string ButtonId(const char* name, int high) { return std::string("button ") + name + " " + std::to_string(high); }

    bool DecodePng(const dtr::menu_art::File& file, Made& out)
    {
        using Microsoft::WRL::ComPtr;
        ComPtr<IWICImagingFactory> wic;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICBitmapSource> rgba;
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
        if (SUCCEEDED(hr)) hr = wic->CreateStream(&stream);
        if (SUCCEEDED(hr)) hr = stream->InitializeFromMemory(const_cast<BYTE*>(file.data), DWORD(file.size));
        if (SUCCEEDED(hr)) hr = wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, &decoder);
        if (SUCCEEDED(hr)) hr = decoder->GetFrame(0, &frame);
        if (SUCCEEDED(hr)) hr = WICConvertBitmapSource(GUID_WICPixelFormat32bppRGBA, frame.Get(), &rgba);
        UINT w = 0, h = 0;
        if (SUCCEEDED(hr)) hr = rgba->GetSize(&w, &h);
        if (FAILED(hr) || !w || !h)
            return false;
        out.w = int(w), out.h = int(h);
        out.rgba.resize(size_t(w) * h * 4);
        return SUCCEEDED(rgba->CopyPixels(nullptr, w * 4, UINT(out.rgba.size()), out.rgba.data()));
    }

    void LoadPictures(ImGuiIO& io)   // before the fonts' texture is made
    {
        for (const char* name : { "menu", "box", "bar", "stroke" })
            if (const dtr::menu_art::File* file = dtr::menu_art::Find(name))
                if (Made m; DecodePng(*file, m))
                    s_made[name] = std::move(m);
        for (const char* name : { "A", "B", "X", "O", "LB", "RB", "L1", "R1", "F1" })
            for (int high : kButtonSizes)
            {
                auto c = dtr::icons::ForMenu(name, high);
                s_made[ButtonId(name, high)] = { c.w, c.h, 0, std::move(c.px) };
            }
        for (auto& [name, m] : s_made)
            m.rect = io.Fonts->AddCustomRectRegular(m.w + 2, m.h + 2);
    }
    void FillPictures(ImGuiIO& io)   // after
    {
        unsigned char* pixels = nullptr;
        int wide = 0, high = 0;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &wide, &high);
        for (auto& [name, m] : s_made)
        {
            const ImFontAtlasCustomRect* r = io.Fonts->GetCustomRectByIndex(m.rect);
            if (!pixels || !r->IsPacked())
                {
                dtr::Log("Menu: no room for the picture %s", name.c_str());
                continue;
            }
            for (int y = 0; y < m.h + 2; y++)   // its edge once more round it, for smooth scaling
                for (int x = 0; x < m.w + 2; x++)
                    std::memcpy(pixels + (size_t(r->Y + y) * size_t(wide) + r->X + x) * 4,
                                &m.rgba[(size_t(std::clamp(y - 1, 0, m.h - 1)) * m.w + std::clamp(x - 1, 0, m.w - 1)) * 4], 4);
            m.at = { ImVec2((r->X + 1.0f) / wide, (r->Y + 1.0f) / high), ImVec2((r->X + 1.0f + m.w) / wide, (r->Y + 1.0f + m.h) / high), float(m.w) / m.h };
            m.rgba = {};
        }
    }
    const Picture* ArtPicture(const char* name)
    {
        const auto it = s_made.find(name);
        return it == s_made.end() || it->second.at.b.x == 0 ? nullptr : &it->second.at;
    }
    // A button picture for the menu's bottom line.
    const Picture* ButtonPicture(const char* name, int high, float& wide)
    {
        int size = kButtonSizes[0];
        for (int s : kButtonSizes)
            if (std::abs(s - high) < std::abs(size - high))
                size = s;
        const Picture* p = ArtPicture(ButtonId(name, size).c_str());
        wide = p ? p->shape : 1;
        return p;
    }

    bool PopupPending()
    {
        return s_popupActive || (dtr::options::AchievementPopups() && dtr::achievements::HasPopup());
    }

    class Overlay
    {
    public:
        void Draw(ImGuiIO& io, double fps)
        {
            // Readable at any window size (Xenia's font is 10 px).
            float scale = std::max(1.5f, io.DisplaySize.y / 540.0f);
            // Text the size Xenia's 10 px font had at this scale (a touch larger
            // for the UI font's shorter letters).
            io.FontGlobalScale = s_fontRegular ? scale * 11.0f / kOverlayFontPx : scale;
            NarrowFonts();
            if (s_fontRegular)
                io.FontDefault = s_fontRegular;

            fps_ = fps;
            if (dtr::options::ShowFps())
            {
                ImGui::SetNextWindowPos(ImVec2(8 * scale, 8 * scale));
                ImGui::SetNextWindowBgAlpha(0.45f);
                ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.05f, 0.05f, 0.06f, 0.45f));
                ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.59f, 0.03f, 0.04f, 0.9f));
                ImGui::Begin("##fps", nullptr,
                             ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                 ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing |
                                 ImGuiWindowFlags_NoNav);
                ImGui::TextColored(ImVec4(0.90f, 0.89f, 0.87f, 1.0f), "%.0f FPS", fps_);
                ImGui::End();
                ImGui::PopStyleColor(2);
            }


            DrawPopup(io, scale);

            if (dtr::textentry::Active())
            {
                FeedPad(io, false);
                dtr::textentry::Request r;
                if (dtr::textentry::Current(r) && !r.buttons.empty())
                    DrawMessageBox(io, scale, r);
                else
                    DrawTextEntry(io, scale);
            }
            else if (s_overlayOpen)
            {
                FeedPad(io);
                DrawSettings(io, scale);
            }
            else
            {
                s_settingsShown = false;
            }

        }

    private:
        // Controller navigation for the F1 menu: every connected controller drives it
        // (d-pad or left stick move; left / right change the lit option, as in the
        // game's menus; right or A goes from the ring to the options, B back to the
        // ring, then closes; down past the last one reaches the buttons at the foot;
        // LB / RB change section; right stick scrolls). Back +
        // Start opens and closes it (input.cpp).
        static inline int s_tabCurrent = 0, s_tabRequest = -1, s_tabCount = 1;
        static inline uint16_t s_padPrev = 0;
        static inline bool s_padFocus = false, s_settingsShown = false;
        static inline int s_rowStep = 0;            // left / right on the lit option, this frame
        static inline int s_focusRow = 0, s_focusSection = 0;   // frames left to move the cursor there
        static inline int s_sectionLit = -1;        // the ring's section under the cursor
        static inline bool s_inOptions = false;     // the cursor is in the options panel
        // The stops the controller makes going down: each option (and each line of the
        // key list), then the buttons at the foot. A stop can hold several items side by side.
        static inline int s_stopNow = -1, s_stopCount = 0;      // being drawn; last frame's number of them
        static inline int s_stopOn = -1, s_colOn = 0, s_colsOn = 1;   // where the cursor is
        static inline int s_stopWant = -1, s_colWant = 0;       // where it goes this frame
        static inline int s_pendingVert = 0;
        static inline bool s_footFromRing = false;
        static inline float s_padScroll = 0;

        static inline uint16_t s_entryPressed = 0;   // buttons just pressed, for the text entry screen
        static inline bool s_entryArmed = false;     // false until the button that opened it is let go

        // menu = false: the text entry screen, which has its own buttons.
        static void FeedPad(ImGuiIO& io, bool menu = true)
        {
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
            io.KeyRepeatDelay = 0.45f;   // a slow tap moves one row, not two
            input::Pad p;
            if (dtr::OverlayPadState(p))
                io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
            else
                io.BackendFlags &= ~ImGuiBackendFlags_HasGamepad;
            if (menu)
                s_entryArmed = false;
            else if (!s_entryArmed)
            {
                s_entryArmed = p.buttons == 0;
                p = {};
            }
            // Which way the d-pad or the left stick points: one axis at a time, so pushing
            // the stick down a little crooked doesn't also change an option.
            static int s_side = 0, s_vert = 0;
            static double s_sideNext = 0, s_vertNext = 0;
            const int reachX = s_side ? 11000 : 17000, reachY = s_vert ? 11000 : 17000;
            const bool mostlyX = std::abs(int(p.lx)) > std::abs(int(p.ly));
            int vert = (p.buttons & 0x0002) ? 1 : (p.buttons & 0x0001) ? -1
                       : !mostlyX && p.ly < -reachY ? 1 : !mostlyX && p.ly > reachY ? -1 : 0;
            int side = vert ? 0 : (p.buttons & 0x0004) ? -1 : (p.buttons & 0x0008) ? 1
                       : mostlyX && p.lx < -reachX ? -1 : mostlyX && p.lx > reachX ? 1 : 0;
            // One step when it is pressed, then repeats while held.
            const double time = ImGui::GetTime();
            auto step = [time](int now, int& before, double& next, double repeat) {
                bool fresh = now != before, go = now && (fresh || time >= next);
                if (go || fresh)
                    next = time + (fresh ? 0.4 : repeat);
                before = now;
                return go ? now : 0;
            };
            const bool sideFresh = side != s_side;
            const int goSide = step(side, s_side, s_sideNext, 0.09), goVert = step(vert, s_vert, s_vertNext, 0.12);

            // The menu has its own order: the ring, the options from top to bottom, the
            // buttons at the foot. ImGui picks whatever is nearest on the screen, which
            // jumped between them; it only moves inside an open list, a pop-up, a slider
            // being dragged and the text entry screen.
            const bool free = menu && !ImGui::IsAnyItemActive() && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
            s_rowStep = 0;
            if (free && (goSide || goVert || p.buttons))
            {
                ImGui::GetCurrentContext()->NavDisableHighlight = false;   // the controller's cursor, not the mouse's
                ImGui::GetCurrentContext()->NavDisableMouseHover = true;
            }
            if (free && s_focusRow > 0)
            {
                if (goVert)
                    s_pendingVert = goVert;   // still on its way into the options: move once there
            }
            else if (free)
            {
                const int down = goVert ? goVert : s_pendingVert, foot = s_stopCount - 1;
                s_pendingVert = 0;
                if (s_sectionLit >= 0 || s_focusSection > 0 || s_stopOn < 0)   // the ring (or nowhere: back to it)
                {
                    if (s_sectionLit < 0 && !s_focusSection)
                    {
                        if (down || goSide)
                            s_focusSection = 2;
                    }
                    else if (down > 0 && s_tabCurrent == s_tabCount - 1)
                    {
                        s_focusSection = 0;
                        s_stopWant = foot, s_colWant = 0, s_footFromRing = true;
                    }
                    else if (down && s_tabCurrent + down >= 0)
                    {
                        s_tabCurrent += down;
                        s_focusSection = 2;
                    }
                    else if (goSide > 0 && sideFresh)
                        s_focusRow = 2;
                }
                else if (down)
                {
                    if (down < 0 && s_stopOn == foot && (s_footFromRing || foot == 0))
                        s_focusSection = 2;
                    else if (s_stopOn + down >= 0 && s_stopOn + down <= foot)
                    {
                        s_stopWant = s_stopOn + down, s_colWant = s_stopOn == foot ? 0 : s_colOn;
                        s_footFromRing = false;
                    }
                }
                else if (goSide && s_rowFocusNext)
                    s_rowStep = goSide;
                else if (goSide)
                    s_stopWant = s_stopOn, s_colWant = std::clamp(s_colOn + goSide, 0, s_colsOn - 1);
            }
            const bool guided = menu && !free;
            io.AddKeyEvent(ImGuiKey_GamepadFaceDown, (p.buttons & 0x1000) != 0);
            io.AddKeyEvent(ImGuiKey_GamepadFaceRight, menu && (p.buttons & 0x2000) != 0);
            io.AddKeyEvent(ImGuiKey_GamepadDpadUp, (guided || !menu) && goVert < 0);
            io.AddKeyEvent(ImGuiKey_GamepadDpadDown, (guided || !menu) && goVert > 0);
            io.AddKeyEvent(ImGuiKey_GamepadDpadLeft, (guided || !menu) && goSide < 0);
            io.AddKeyEvent(ImGuiKey_GamepadDpadRight, (guided || !menu) && goSide > 0);
            // The right stick scrolls the options (a list that is open: as the mouse wheel).
            s_padScroll = free && std::abs(int(p.ry)) > 9000 ? -p.ry / 32767.0f * ImGui::GetFontSize() * 40 * io.DeltaTime : 0.0f;
            if (!free && std::abs(int(p.ry)) > 9000)
                io.AddMouseWheelEvent(0, p.ry / 32767.0f * 0.35f);

            uint16_t pressed = p.buttons & ~s_padPrev;
            s_padPrev = p.buttons;
            s_entryPressed = menu ? 0 : pressed;
            if (!menu)
                return;
            if (pressed & 0x0100)   // LB
                s_tabRequest = (s_tabCurrent + s_tabCount - 1) % s_tabCount;
            if (pressed & 0x0200)   // RB
                s_tabRequest = (s_tabCurrent + 1) % s_tabCount;
            if (pressed & 0x0300)
                s_focusSection = 2;
            // B with nothing open or being edited: back to the ring, or close the menu.
            if ((pressed & 0x2000) && free)
            {
                if (s_inOptions || s_stopOn >= 0)
                    s_focusSection = 2;
                else
                    dtr::renderer::ToggleOverlay();
            }
            if (pressed)
                s_padFocus = true;
        }

        void DrawPopup(ImGuiIO& io, float scale)
        {
            if (!s_popupActive)
            {
                if (!dtr::options::AchievementPopups())
                {
                    dtr::achievements::Achievement skip;
                    while (dtr::achievements::PopPopup(skip)) {}
                    return;
                }
                if (!dtr::achievements::PopPopup(s_popup))
                    return;
                s_popupActive = true;
                s_popupStart = std::chrono::steady_clock::now();
            }
            double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - s_popupStart).count();
            if (t >= kPopupSeconds)
            {
                s_popupActive = false;
                return;
            }
            float alpha = float(std::min({ t / 0.3, (kPopupSeconds - t) / 0.5, 1.0 }));
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8 * scale);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2 * scale);   // a teal edge (as the launcher)
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 0.48f, 0.32f, 0.9f));
            ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, 24 * scale), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
            ImGui::SetNextWindowBgAlpha(0.85f);
            ImGui::Begin("##achievement", nullptr,
                         ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                             ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
                             ImGuiWindowFlags_NoSavedSettings);
            if (Picture icon; AchievementIcon(s_popup.imageId, icon))
            {
                float size = 40 * scale;
                ImGui::Image(Atlas(), ImVec2(size, size), icon.a, icon.b);
                ImGui::SameLine();
            }
            ImGui::BeginGroup();
            ImGui::TextColored(ImVec4(1.0f, 0.48f, 0.32f, 1.0f), "Achievement unlocked - %uG", s_popup.gamerscore);
            ImGui::TextUnformatted(s_popup.name.c_str());
            if (!s_popup.description.empty())
                ImGui::TextDisabled("%s", s_popup.description.c_str());
            ImGui::EndGroup();
            ImGui::End();
            ImGui::PopStyleColor();
            ImGui::PopStyleVar(3);
        }

        void DrawAchievements(float scale)
        {
            auto list = dtr::achievements::List();
            if (list.empty())
            {
                ImGui::TextDisabled("No achievement data found in default.xex");
                return;
            }
            uint32_t unlocked = 0, score = 0, total = 0;
            for (auto& a : list)
            {
                total += a.gamerscore;
                if (a.unlocked)
                {
                    unlocked++;
                    score += a.gamerscore;
                }
            }
            BeginRows("achievements");
            char summary[64];
            std::snprintf(summary, sizeof(summary), "%u of %zu   %u / %uG", unlocked, list.size(), score, total);
            Row("Unlocked");
            {
                // A bar for the score under the count.
                ImVec2 at(s_valueX, s_rowAt.y - ImGui::GetFontSize() * 0.12f);
                ImDrawList* dl = ImGui::GetWindowDrawList();
                dl->AddText(ImVec2(s_valueX + ImGui::GetFontSize() * 1.4f, s_rowAt.y - ImGui::GetFontSize() * 1.48f),
                            kWhite, summary);
                if (total)
                    dl->AddLine(at, ImVec2(at.x + s_valueW * score / total, at.y), kIce, std::max(2.0f, ImGui::GetFontSize() * 0.15f));
            }
            bool popups = dtr::options::AchievementPopups();
            if (RowCheck("Pop-ups", &popups, "Shows a pop-up when you unlock an achievement."))
                dtr::options::SetAchievementPopups(popups);
            EndRows();
            ImGui::Spacing();
            ImGui::BeginChild("##achievements", ImVec2(0, 0), true, ImGuiWindowFlags_NoNav);
            Scroll();
            for (auto& a : list)
            {
                if (Picture icon; AchievementIcon(a.imageId, icon))
                {
                    ImVec4 tint = a.unlocked ? ImVec4(1, 1, 1, 1) : ImVec4(0.35f, 0.35f, 0.35f, 1);
                    ImGui::Image(Atlas(), ImVec2(28 * scale, 28 * scale), icon.a, icon.b, tint);
                    ImGui::SameLine();
                }
                ImGui::BeginGroup();
                bool hide = !a.unlocked && a.secret;
                if (a.unlocked)
                    ImGui::Text("%s  (%uG)", a.name.c_str(), a.gamerscore);
                else
                    ImGui::TextDisabled("%s  (%uG)", hide ? "Secret achievement" : a.name.c_str(), a.gamerscore);
                const std::string& text = a.unlocked ? a.description : a.lockedDescription;
                if (!hide && !text.empty())
                    ImGui::TextDisabled("%s", text.c_str());
                if (a.unlocked && a.unlockTime)
                {
                    std::time_t t = std::time_t(a.unlockTime);
                    char when[32] = {};
                    if (std::tm* tm = std::localtime(&t))
                        std::strftime(when, sizeof(when), "%d %b %Y %H:%M", tm);
                    ImGui::TextDisabled("Unlocked %s", when);
                }
                ImGui::EndGroup();
            }
            ImGui::EndChild();
        }

        static void Scroll()   // the right stick, in the window being drawn
        {
            if (s_padScroll != 0)
                ImGui::SetScrollY(std::clamp(ImGui::GetScrollY() + s_padScroll, 0.0f, ImGui::GetScrollMaxY()));
        }

        // Keyboard bindings: click an action, press a key. Right click clears it.
        static void DrawKeyboard()
        {
            namespace kb = dtr::keybinds;
            static int capture = -1;
            static bool held[kb::kKeyCount];
            const bool openKeys = ImGui::CollapsingHeader("Keyboard and mouse bindings");
            Stop();
            if (!openKeys)
            {
                capture = -1;
                return;
            }
            if (capture >= 0)
            {
                // The first key that goes down after the click (keys already held,
                // like the Enter that pressed the button, don't count).
                for (int k = 0; k < kb::kKeyCount; k++)
                {
                    bool down = (GetAsyncKeyState(kb::kKeys[k].vk) & 0x8000) != 0;
                    if (down && !held[k] && capture >= 0)
                    {
                        dtr::options::SetKeyBinding(capture, kb::kKeys[k].name);
                        capture = -1;
                    }
                    held[k] = down;
                }
            }
            if (ImGui::BeginTable("keys", 4, ImGuiTableFlags_SizingFixedFit))
            {
                for (int i = 0; i < kb::kActionCount; i++)
                {
                    if (i % 2 == 0)
                        ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(kb::kActions[i].label);
                    ImGui::TableNextColumn();
                    std::string keys = dtr::options::KeyBinding(i);
                    std::string text = capture == i ? "Press a key..." : keys.empty() ? "NONE" : keys;
                    text += "##key" + std::to_string(i);
                    if (ImGui::Button(text.c_str(), ImVec2(ImGui::GetFontSize() * 9, 0)))
                    {
                        capture = capture == i ? -1 : i;
                        for (int k = 0; k < kb::kKeyCount; k++)
                            held[k] = (GetAsyncKeyState(kb::kKeys[k].vk) & 0x8000) != 0;
                    }
                    Stop(i % 2);
                    if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
                    {
                        dtr::options::SetKeyBinding(i, "NONE");
                        capture = -1;
                    }
                }
                ImGui::EndTable();
            }
            // Mouse buttons: each presses a controller button.
            ImGui::Spacing();
            ImGui::TextDisabled("Mouse buttons");
            if (ImGui::BeginTable("mouse", 4, ImGuiTableFlags_SizingFixedFit))
            {
                for (int b = 0; b < 5; b++)
                {
                    if (b % 2 == 0)
                        ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted(kb::kMouseButtons[b].label);
                    ImGui::TableNextColumn();
                    std::string bound = dtr::options::MouseBinding(b);
                    int pick = 0;
                    for (int c = 0; c < kb::kPadChoiceCount; c++)
                        if (bound == kb::kPadChoices[c].name)
                            pick = c;
                    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
                    std::string id = "##mouse" + std::to_string(b);
                    const bool openList = ImGui::BeginCombo(id.c_str(), kb::kPadChoices[pick].label);
                    if (!openList)
                        Stop(b % 2);
                    else
                    {
                        if (b % 2 == 0)
                            s_stopNow++;   // counted, so the order doesn't shift while the list is open
                        for (int c = 0; c < kb::kPadChoiceCount; c++)
                            if (ImGui::Selectable(kb::kPadChoices[c].label, c == pick))
                                dtr::options::SetMouseBinding(b, kb::kPadChoices[c].name);
                        ImGui::EndCombo();
                    }
                }
                ImGui::EndTable();
            }
            if (ImGui::Button("Reset keyboard and mouse to defaults"))
            {
                for (int i = 0; i < kb::kActionCount; i++)
                    dtr::options::SetKeyBinding(i, kb::kActions[i].fallback);
                for (int b = 0; b < 5; b++)
                    dtr::options::SetMouseBinding(b, kb::kMouseButtons[b].fallback);
                capture = -1;
            }
            Stop();
            ImGui::SameLine();
            ImGui::TextDisabled("Click, then press a key; right click clears. Two keys: dtr.ini key_* = Q, F");
        }

        // ---- Settings window (F1) ----
        // Tabs of label / control rows; longer explanations are in (?) tooltips.

        // The overlay's look; sizes follow the font scale (the text is scaled
        // with FontGlobalScale, which leaves padding and rounding alone).
        static void ApplyStyle(float scale)
        {
            static float applied = 0;
            if (applied == scale)
                return;
            applied = scale;
            ImGuiStyle& st = ImGui::GetStyle();
            st = ImGuiStyle();
            // Square and thin-lined, as the game's own menus.
            st.WindowRounding = 0;
            st.ChildRounding = 0;
            st.FrameRounding = 0;
            st.PopupRounding = 0;
            st.GrabRounding = 0;
            st.TabRounding = 0;
            st.ScrollbarRounding = 0;
            st.ScrollbarSize = 8;
            st.PopupBorderSize = 1;
            st.WindowBorderSize = 0;
            st.FrameBorderSize = 0;
            st.WindowPadding = ImVec2(14, 12);
            st.FramePadding = ImVec2(8, 4);
            st.ItemSpacing = ImVec2(10, 6);
            st.ItemInnerSpacing = ImVec2(6, 4);
            st.WindowTitleAlign = ImVec2(0.5f, 0.5f);
            ImVec4* c = st.Colors;
            // Ink, paper and blood red (as launcher/theme.h).
            auto rgb = [](int r, int g, int b, float a = 1.0f) { return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a); };
            const ImVec4 bg = rgb(20, 18, 18, 0.97f), panel = rgb(44, 41, 41), panelHi = rgb(120, 9, 10),
                         accent = rgb(150, 8, 10), accentHi = rgb(226, 34, 28), text = rgb(222, 220, 216),
                         dim = rgb(166, 163, 160), deep = rgb(96, 6, 8);
            c[ImGuiCol_Text] = text;
            c[ImGuiCol_TextDisabled] = dim;
            c[ImGuiCol_WindowBg] = bg;
            c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
            c[ImGuiCol_PopupBg] = rgb(20, 18, 18, 0.98f);
            c[ImGuiCol_Border] = rgb(96, 92, 90, 0.6f);
            c[ImGuiCol_FrameBg] = panel;
            c[ImGuiCol_FrameBgHovered] = panelHi;
            c[ImGuiCol_FrameBgActive] = panelHi;
            c[ImGuiCol_TitleBg] = bg;
            c[ImGuiCol_TitleBgActive] = bg;
            c[ImGuiCol_TitleBgCollapsed] = bg;
            c[ImGuiCol_CheckMark] = accentHi;
            c[ImGuiCol_SliderGrab] = accent;
            c[ImGuiCol_SliderGrabActive] = accentHi;
            c[ImGuiCol_Button] = panel;
            c[ImGuiCol_ButtonHovered] = panelHi;
            c[ImGuiCol_ButtonActive] = deep;
            c[ImGuiCol_Header] = deep;
            c[ImGuiCol_HeaderHovered] = panelHi;
            c[ImGuiCol_HeaderActive] = deep;
            c[ImGuiCol_Separator] = rgb(96, 92, 90);
            c[ImGuiCol_Tab] = ImVec4(0, 0, 0, 0);
            c[ImGuiCol_TabHovered] = panelHi;
            c[ImGuiCol_TabActive] = deep;
            c[ImGuiCol_TabUnfocused] = ImVec4(0, 0, 0, 0);
            c[ImGuiCol_TabUnfocusedActive] = deep;
            c[ImGuiCol_PlotHistogram] = accent;
            c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
            c[ImGuiCol_ScrollbarGrab] = panel;
            c[ImGuiCol_ScrollbarGrabHovered] = panelHi;
            c[ImGuiCol_ScrollbarGrabActive] = accent;
            c[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.55f);
            c[ImGuiCol_NavHighlight] = accentHi;   // the controller's cursor
            st.ScaleAllSizes(scale / 1.5f);
        }

        // ---- Drawing in the style of the game's own menus ----
        // Torn black ink the game shows through, its own worn letters in off-white (gameart.h, from
        // the player's disc), the chosen one in red with an arrow before it, worn bars for sliders.
        // The pictures: tools/make_menu_art.py.
        static constexpr ImU32 kBlack = IM_COL32(0, 0, 0, 255), kSilver = IM_COL32(172, 170, 148, 255), kBone = IM_COL32(228, 226, 194, 255),
                               kWhite = IM_COL32(255, 255, 246, 255), kIce = IM_COL32(240, 34, 52, 255), kOff = IM_COL32(112, 110, 98, 255),
                               kBlood = IM_COL32(128, 12, 26, 255), kRed = IM_COL32(204, 22, 44, 255), kTrack = IM_COL32(84, 82, 74, 255),
                               kHelpInk = IM_COL32(214, 212, 196, 255), kInk = IM_COL32(34, 32, 31, 255);
        static ImU32 Fade(ImU32 c, float a)
        {
            return (c & ~IM_COL32_A_MASK) | (ImU32(((c >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(a, 0.0f, 1.0f)) << IM_COL32_A_SHIFT);
        }
        // Left to right / top to bottom.
        static void Across(ImDrawList* dl, ImVec2 lo, ImVec2 hi, ImU32 c0, ImU32 c1) { dl->AddRectFilledMultiColor(lo, hi, c0, c1, c1, c0); }
        static void Down(ImDrawList* dl, ImVec2 lo, ImVec2 hi, ImU32 c0, ImU32 c1) { dl->AddRectFilledMultiColor(lo, hi, c0, c0, c1, c1); }
        static float Line(float em) { return std::max(1.0f, std::floor(em / 16.0f)); }
        // One of the pictures over a space; the white ones take a colour.
        static void Art(ImDrawList* dl, const char* name, ImVec2 lo, ImVec2 hi, ImU32 col = IM_COL32_WHITE)
        {
            if (const Picture* p = ArtPicture(name))
                dl->AddImage(Atlas(), lo, hi, p->a, p->b, col);
            else
                dl->AddRectFilled(lo, hi, Fade(col, 0.6f));
        }
        // Behind a pop-up's name: one pull of the brush.
        static void Lit(ImDrawList* dl, ImVec2 lo, ImVec2 hi, float a = 1.0f) { Art(dl, "stroke", lo, hi, Fade(kRed, a)); }
        // Before the chosen item: the menus' arrow.
        static void Marker(ImDrawList* dl, ImVec2 c, float s, ImU32 col) { dl->AddTriangleFilled(ImVec2(c.x, c.y - s * 0.72f), ImVec2(c.x + s * 1.25f, c.y), ImVec2(c.x, c.y + s * 0.72f), col); }
        // The torn dark box the options are on, a little larger than its inside.
        static void Panel(ImDrawList* dl, ImVec2 lo, ImVec2 hi, float em, int alpha = 255)
        {
            Art(dl, "box", ImVec2(lo.x - em * 0.7f, lo.y - em * 0.7f), ImVec2(hi.x + em * 0.7f, hi.y + em * 0.7f), IM_COL32(255, 255, 255, alpha));
        }
        // A button: a pull of the brush in ink, red when chosen.
        static void Key(ImDrawList* dl, ImVec2 lo, ImVec2 hi, bool hot, bool onRow = false)
        {
            Art(dl, "stroke", lo, hi, hot ? kRed : onRow ? IM_COL32(58, 55, 52, 255) : kInk);
        }
        static ImFont* TitleFont(float size)
        {
            for (auto& [em, font] : s_gameFonts)
                if (em >= size * 0.85f)
                    return font;
            if (!s_gameFonts.empty())
                return s_gameFonts.back().second;
            return size < kOverlayFontPx * 0.8f && s_fontTitleSmall ? s_fontTitleSmall : s_fontTitle ? s_fontTitle : ImGui::GetFont();
        }
        static std::string Upper(const char* text)
        {
            std::string out(text);
            for (auto& c : out)
                if (c >= 'a' && c <= 'z')
                    c -= 32;
            return out;
        }
        static ImVec2 Measure(ImFont* font, float size, const char* text, float wrap = 0)
        {
            return font->CalcTextSizeA(size, FLT_MAX, wrap, text);
        }
        // Letter-spaced text; returns its width.
        static float Spaced(ImDrawList* dl, ImFont* font, float size, ImVec2 at, ImU32 col, const char* text, float gap)
        {
            float x = at.x;
            for (const char* p = text; *p; p++)
            {
                char ch[2] = { *p, 0 };
                dl->AddText(font, size, ImVec2(x, at.y), col, ch);
                x += Measure(font, size, ch).x + gap;
            }
            return x - at.x;
        }
        // Names as the game's own menus have them, over a dark edge. at.y is the
        // middle of the capitals. Returns the width; with no draw list it only measures. room:
        // the most it may take (smaller letters if it would take more).
        static float Lettered(ImDrawList* dl, float size, ImVec2 at, ImU32 col, const char* text, float room = 0) { return Letters(dl, size, at, col, text, room, false); }
        static float Letters(ImDrawList* dl, float size, ImVec2 at, ImU32 col, const char* text, float room, bool capitals)
        {
            if (room > 0)
                if (const float w = Letters(nullptr, size, at, col, text, 0, capitals); w > room)
                    size *= room / w;
            ImFont* font = TitleFont(size);
            const std::string caps = capitals ? Upper(text) : std::string(text);
            const float gap = capitals ? size * 0.02f : 0.0f, up = font->Ascent / font->FontSize;
            at.y -= (up - 0.36f) * size;
            auto draw = [&](float x, float y, ImU32 c) {
                const float from = x;
                for (size_t i = 0; i < caps.size();)
                {
                    size_t n = 1;   // one letter, whole (UTF-8)
                    while (i + n < caps.size() && (uint8_t(caps[i + n]) & 0xC0) == 0x80)
                        n++;
                    const std::string ch = caps.substr(i, n);
                    if (dl)
                        dl->AddText(font, size, ImVec2(x, y), c, ch.c_str());
                    x += Measure(font, size, ch.c_str()).x + gap;
                    i += n;
                }
                return x - from - gap;
            };
            if (!dl)
                return draw(at.x, at.y, col);
            const float drop = std::max(1.0f, size * 0.05f);
            for (int i = 0; i < 4; i++)
                    draw(at.x + (i & 1 ? drop : -drop * 0.5f), at.y + (i & 2 ? drop : -drop * 0.5f), Fade(IM_COL32(0, 0, 0, 130), ((col >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f));
            return draw(at.x, at.y, col);
        }
        // The arrow at either side of the lit row's value.
        static void Chevron(ImDrawList* dl, ImVec2 c, float s, int dir, ImU32 col)
        {
            const ImVec2 a(c.x - dir * s * 0.35f, c.y - s), b(c.x + dir * s * 0.45f, c.y), d(c.x - dir * s * 0.35f, c.y + s);
            const ImVec2 p[3] = { a, b, d };
            dl->AddPolyline(p, 3, IM_COL32(0, 0, 0, 190), 0, s * 0.62f);
            dl->AddPolyline(p, 3, col, 0, s * 0.34f);
        }

        // ---- Option rows: the name up to the middle, the value after it; the chosen row is lit ----
        static inline ImVec2 s_rowAt;            // the next row's top left
        static inline float s_rowWidth = 0, s_valueX = 0, s_valueW = 0;
        static inline bool s_rowLit = false;
        static inline ImGuiID s_rowId = 0, s_rowFocus = 0, s_rowFocusNext = 0, s_rowFirst = 0;
        static inline bool s_rowSeen = false;   // an option was drawn this frame
        static inline const char* s_rowLabel = "";      // the option being drawn
        static inline std::string s_cursorOn;           // the option under the cursor, for the trace
        static inline const char* s_hint = nullptr;   // the lit row's help, for the hint bar

        static bool BeginRows(const char* id)
        {
            ImGui::PushID(id);
            s_rowAt = ImGui::GetCursorScreenPos();
            s_rowWidth = ImGui::GetContentRegionAvail().x;
            return true;
        }
        static void EndRows()
        {
            ImGui::SetCursorScreenPos(s_rowAt);
            ImGui::Dummy(ImVec2(1, 1));
            ImGui::PopID();
        }

        // A row: the label, then the control drawn at the cursor this leaves.
        static void Row(const char* label, const char* help = nullptr)
        {
            float em = ImGui::GetFontSize(), h = em * 1.9f, u = std::max(1.0f, em / 16.0f);
            ImVec2 lo = s_rowAt, hi(lo.x + s_rowWidth, lo.y + h);
            s_rowId = ImGui::GetID(label);
            s_rowLabel = label;
            // One lit row: the controller's, or the mouse's once the mouse moves.
            s_rowLit = ImGui::GetCurrentContext()->NavDisableMouseHover
                           ? s_rowFocus == s_rowId
                           : ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(lo, hi);
            if (s_rowLit && help)
                s_hint = help;
            ImDrawList* dl = ImGui::GetWindowDrawList();
            float split = lo.x + s_rowWidth * 0.43f;
            if (s_rowLit)
                Marker(dl, ImVec2(lo.x + em * 0.15f, (lo.y + hi.y) * 0.5f), em * 0.42f, kIce);
            Lettered(dl, em * 1.08f, ImVec2(lo.x + em * 1.1f, (lo.y + hi.y) * 0.5f), s_rowLit ? kIce : kBone, label, split - lo.x - em * 1.3f);
            s_valueX = split + em * 0.35f;
            s_valueW = hi.x - s_valueX - em * 0.2f;
            ImGui::SetCursorScreenPos(ImVec2(s_valueX, lo.y + (h - ImGui::GetFrameHeight()) * 0.5f));
            s_rowAt.y = hi.y + u;
        }
        static void FocusItem()   // the controller's cursor to the item just drawn
        {
            ImGui::SetFocusID(ImGui::GetItemID(), ImGui::GetCurrentWindow());
            ImGui::GetCurrentContext()->NavDisableHighlight = false;
            ImGui::GetCurrentContext()->NavDisableMouseHover = true;
        }
        // After an item the controller can stop at; col > 0 is beside the one before.
        static void Stop(int col = 0)
        {
            if (col == 0)
                s_stopNow++;
            if (s_stopWant == s_stopNow && (col == 0 || col == s_colWant))
            {
                FocusItem();
                ImGui::ScrollToItem(ImGuiScrollFlags_KeepVisibleEdgeY);
            }
            if (ImGui::IsItemFocused())
                s_stopOn = s_stopNow, s_colOn = col, s_colsOn = col + 1;
            else if (s_stopOn == s_stopNow)
                s_colsOn = std::max(s_colsOn, col + 1);
        }
        static void RowItem()   // after a row's control: follow the controller's cursor
        {
            Stop();
            if (!s_rowSeen)
            {
                s_rowSeen = true;
                s_rowFirst = s_rowId;
                if (s_focusRow > 0)
                {
                    s_focusRow--;
                    FocusItem();
                }
            }
            if (ImGui::IsItemFocused())
            {
                s_rowFocusNext = s_rowId;
                s_cursorOn = s_rowLabel;
            }
        }
        static int RowStep() { return s_rowFocus == s_rowId ? s_rowStep : 0; }
        // lamp: -1 a list, 0 off, 1 on.
        static void RowValue(const char* text, bool dimmed = false, int lamp = -1)
        {
            float em = ImGui::GetFontSize();
            const float y = s_rowAt.y - em * 1.9f + em * 0.42f, arrow = em * 1.4f;
            const float room = s_valueW - arrow * 2;
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 lo(s_valueX + arrow, y - em * 0.4f);
            const float w = Lettered(dl, em * 1.08f, ImVec2(lo.x, y + em * 0.53f), s_rowLit ? kIce : dimmed ? kOff : kBone, text, room);
            // The arrows, on the lit row. On and Off have one, on the side the value can move to.
            if (s_rowLit && lamp != 0)
                Chevron(dl, ImVec2(s_valueX + arrow * 0.5f, y + em * 0.55f), em * 0.30f, -1, kIce);
            if (s_rowLit && lamp != 1)
                Chevron(dl, ImVec2(lamp >= 0 ? lo.x + w + arrow * 0.5f : s_valueX + s_valueW - arrow * 0.5f - em * 0.5f, y + em * 0.55f), em * 0.30f, 1, kIce);
        }

        static bool RowCheck(const char* label, bool* v, const char* help = nullptr)
        {
            Row(label, help);
            ImGui::PushID(label);
            bool changed = ImGui::InvisibleButton("##v", ImVec2(s_valueW, ImGui::GetFrameHeight()));
            RowItem();
            changed |= RowStep() != 0;
            if (changed)
                *v = !*v;
            RowValue(*v ? "On" : "Off", !*v, *v ? 1 : 0);
            ImGui::PopID();
            return changed;
        }

        // The arrows step through the choices; the value itself opens the list.
        static bool RowCombo(const char* label, int* index, const char* const* items, int count, const char* help = nullptr)
        {
            Row(label, help);
            ImGui::PushID(label);
            float arrow = ImGui::GetFontSize() * 1.4f, h = ImGui::GetFrameHeight();
            ImVec2 at = ImGui::GetCursorScreenPos();
            int pick = *index;
            ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
            if (ImGui::InvisibleButton("##prev", ImVec2(arrow, h)))
                pick = (pick + count - 1) % count;
            ImGui::SetCursorScreenPos(ImVec2(at.x + s_valueW - arrow, at.y));
            if (ImGui::InvisibleButton("##next", ImVec2(arrow, h)))
                pick = (pick + 1) % count;
            ImGui::PopItemFlag();
            ImGui::SetCursorScreenPos(ImVec2(at.x + arrow, at.y));
            ImGui::SetNextItemWidth(s_valueW - arrow * 2);
            for (int c : { ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive, ImGuiCol_NavHighlight })
                ImGui::PushStyleColor(c, ImVec4(0, 0, 0, 0));
            bool open = ImGui::BeginCombo("##v", "", ImGuiComboFlags_NoArrowButton | ImGuiComboFlags_HeightLarge);
            if (!open)
            {
                RowItem();
                if (int step = RowStep())
                    pick = (pick + count + step) % count;
            }
            else
            {
                s_rowFocusNext = s_rowId;
                s_stopOn = ++s_stopNow, s_colOn = 0, s_colsOn = 1;
            }
            ImGui::PopStyleColor(4);
            if (open)
            {
                for (int i = 0; i < count; i++)
                {
                    ImGui::PushID(i);
                    if (ImGui::Selectable(items[i], i == *index))
                        pick = i;
                    if (i == *index)
                        ImGui::SetItemDefaultFocus();
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
            bool changed = pick != *index;
            *index = pick;
            RowValue(items[std::clamp(pick, 0, count - 1)]);
            ImGui::PopID();
            return changed;
        }

        // A worn bar, light as far as the value, and the number at its right.
        static bool Slider(const char* id, int* v, int lo, int hi, const char* format = "%d")
        {
            float em = ImGui::GetFontSize(), side = em * 0.75f, w = s_valueW - em * 4.6f - side * 2;
            ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x + side, ImGui::GetCursorScreenPos().y));
            ImGui::SetNextItemWidth(w);
            for (int c : { ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive, ImGuiCol_NavHighlight,
                           ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive })
                ImGui::PushStyleColor(c, ImVec4(0, 0, 0, 0));
            bool changed = ImGui::SliderInt(id, v, lo, hi, "", ImGuiSliderFlags_NoInput);
            ImGui::PopStyleColor(6);
            RowItem();
            if (int step = RowStep())
            {
                *v = std::clamp(*v + step * std::max(1, (hi - lo) / 100), lo, hi);
                changed = true;
            }
            // Where the (hidden) grab is: as SliderBehavior places it.
            ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            float inner = b.x - a.x - 4, grab = std::min(std::max(inner / (hi - lo + 1), ImGui::GetStyle().GrabMinSize), inner);
            float x0 = a.x + 2 + grab * 0.5f, x1 = b.x - 2 - grab * 0.5f, y = (a.y + b.y) * 0.5f;
            const float t = float(*v - lo) / float(hi - lo), x = x0 + (x1 - x0) * t, half = em * 0.46f;
            ImDrawList* dl = ImGui::GetWindowDrawList();
            Art(dl, "bar", ImVec2(x0, y - half), ImVec2(x1, y + half), kTrack);
            dl->PushClipRect(ImVec2(x0, y - half * 2), ImVec2(x, y + half * 2), true);
            Art(dl, "bar", ImVec2(x0, y - half), ImVec2(x1, y + half), s_rowLit ? kRed : kBone);
            dl->PopClipRect();
            char text[32];
            std::snprintf(text, sizeof(text), format, *v);
            const float tw = Lettered(nullptr, em * 1.08f, a, 0, text);
            Lettered(dl, em * 1.08f, ImVec2(s_valueX + s_valueW - em * 0.75f - tw, y), s_rowLit ? kIce : kBone, text);
            return changed;
        }

        // onRow: beside an option.
        static bool CutButton(const char* label, bool onRow = false)
        {
            const float em = ImGui::GetFontSize(), size = em * 1.04f, h = em * 1.75f, tw = Lettered(nullptr, size, ImVec2(0, 0), 0, label);
            const ImVec2 lo = ImGui::GetCursorScreenPos(), sz(tw + em * 2.4f, h), hi(lo.x + sz.x, lo.y + h);
            const bool pressed = ImGui::InvisibleButton(label, sz);
            const bool hot = ImGui::IsItemHovered() || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            Key(dl, lo, hi, hot, onRow);
            Lettered(dl, size, ImVec2(lo.x + (sz.x - tw) * 0.5f, (lo.y + hi.y) * 0.5f), hot ? kWhite : kBone, label);
            return pressed;
        }
        static bool RowButton(const char* label, const char* button, const char* help = nullptr)
        {
            Row(label, help);
            ImGui::PushID(label);
            bool pressed = CutButton(button, true);
            RowItem();
            ImGui::PopID();
            return pressed;
        }

        static void Note(const char* text)
        {
            float em = ImGui::GetFontSize();
            ImGui::SetCursorScreenPos(ImVec2(s_rowAt.x + em * 0.4f, s_rowAt.y + em * 0.25f));
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(ImVec4(0.94f, 0.30f, 0.32f, 1.0f), "%s", text);   // red: needs attention
            ImGui::PopTextWrapPos();
            s_rowAt.y = ImGui::GetItemRectMax().y + em * 0.35f;
        }

        // A pop-up: the torn box behind what follows (its window draws no background).
        static void Brackets()
        {
            const ImVec2 a = ImGui::GetWindowPos(), s = ImGui::GetWindowSize();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float em = ImGui::GetFontSize();
            dl->PushClipRectFullScreen();
            for (int i = 0; i < 2; i++)
                Panel(dl, a, ImVec2(a.x + s.x, a.y + s.y), em);
            dl->PopClipRect();
        }
        // Its name, on a pull of the brush.
        static void Title(ImDrawList* dl, ImVec2 lo, ImVec2 hi, float em, const char* text)
        {
            const float size = em * 1.5f, room = hi.x - lo.x - em * 5.0f, w = std::min(Lettered(nullptr, size, lo, 0, text), room), y = lo.y + em * 1.7f;
            Lit(dl, ImVec2(lo.x + em * 0.4f, y - em * 1.2f), ImVec2(lo.x + w + em * 4.6f, y + em * 1.2f));
            Lettered(dl, size, ImVec2(lo.x + em * 1.7f, y), kWhite, text, room);
        }

        static std::string Utf8(const std::u16string& s)
        {
            std::string o;
            for (char16_t c : s)
            {
                char b[5] = {};
                ImTextCharToUtf8(b, c);
                o += b;
            }
            return o;
        }

        // The console's message box (XamShowMessageBoxUI): the game's own words and buttons.
        // Up / down (or left / right) and A, the arrow keys and Enter, or the mouse; B or Esc
        // backs out.
        static void DrawMessageBox(ImGuiIO& io, float scale, const dtr::textentry::Request& r)
        {
            static uint32_t s_serial = 0;
            static int s_lit = 0;
            const int count = int(r.buttons.size());
            int step = 0, chosen = -2;   // -2 = not yet, -1 = backed out
            if (s_serial != r.serial)
            {
                s_serial = r.serial;
                s_lit = std::clamp(r.focus, 0, count - 1);
                s_entryArmed = false;   // the press that opened it doesn't answer it
                s_entryPressed = 0;
                io.InputQueueCharacters.resize(0);
                Say("Message box on screen");
            }
            else
            {
                for (int key : { ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadDpadRight, ImGuiKey_DownArrow, ImGuiKey_RightArrow })
                    step += ImGui::IsKeyPressed(ImGuiKey(key), false);
                for (int key : { ImGuiKey_GamepadDpadUp, ImGuiKey_GamepadDpadLeft, ImGuiKey_UpArrow, ImGuiKey_LeftArrow })
                    step -= ImGui::IsKeyPressed(ImGuiKey(key), false);
                s_lit = std::clamp(s_lit + step, 0, count - 1);
                for (ImWchar c : io.InputQueueCharacters)
                    chosen = c == 13 ? s_lit : c == 27 ? -1 : chosen;
                if (s_entryPressed & 0x1010) chosen = s_lit;   // A or Start
                if (s_entryPressed & 0x2000) chosen = -1;      // B
            }

            ImGuiStyle saved = ImGui::GetStyle();
            ApplyStyle(scale);
            ImGui::GetStyle().WindowBorderSize = 0;
            const float em = ImGui::GetFontSize(), pad = em * 1.5f, width = em * 30, row = em * 2.2f;
            const std::string title = Utf8(r.title), text = Utf8(r.description);
            const float textH = Measure(ImGui::GetFont(), em, text.c_str(), width - pad * 2).y;
            const ImVec2 size(width, em * 2.9f + pad + textH + pad + count * row + pad * 0.5f);
            ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - size.x) * 0.5f, (io.DisplaySize.y - size.y) * 0.5f));
            ImGui::SetNextWindowSize(size);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
            ImGui::Begin("##messagebox", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
            ImGui::PopStyleVar();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 wp = ImGui::GetWindowPos(), we(wp.x + size.x, wp.y + size.y);
            Brackets();
            Title(dl, wp, we, em, title.empty() ? "Dead to Rights Retribution" : title.c_str());
            dl->AddText(ImGui::GetFont(), em, ImVec2(wp.x + pad, wp.y + em * 2.9f + pad), kWhite, text.c_str(), nullptr, width - pad * 2);
            ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);   // the lit button is kept here, not by ImGui
            for (int i = 0; i < count; i++)
            {
                const ImVec2 lo(wp.x + pad, wp.y + em * 2.9f + pad * 2 + textH + i * row), hi(we.x - pad, lo.y + row - em * 0.35f);
                ImGui::SetCursorScreenPos(lo);
                ImGui::PushID(i);
                if (ImGui::InvisibleButton("##button", ImVec2(hi.x - lo.x, hi.y - lo.y)))
                    chosen = i;
                if (ImGui::IsItemHovered() && (io.MouseDelta.x || io.MouseDelta.y))
                    s_lit = i;
                ImGui::PopID();
                const bool lit = i == s_lit;
                if (lit)
                    Lit(dl, lo, hi);
                const std::string name = Utf8(r.buttons[i]);
                const float nw = Lettered(nullptr, em * 1.08f, lo, 0, name.c_str());
                Lettered(dl, em * 1.08f, ImVec2((lo.x + hi.x - nw) * 0.5f, (lo.y + hi.y) * 0.5f), lit ? kWhite : kBone, name.c_str());
            }
            ImGui::PopItemFlag();
            ImGui::End();
            ImGui::GetStyle() = saved;
            if (chosen > -2)
                dtr::textentry::Choose(r.id, chosen);
        }

        // The console's keyboard (XamShowKeyboardUI), in the F1 menu's style: typed on a
        // real keyboard, or picked with a controller or the mouse.
        static void DrawTextEntry(ImGuiIO& io, float scale)
        {
            static uint32_t s_serial = 0;
            static std::u16string s_text;
            static bool s_shift = false;
            dtr::textentry::Request r;
            if (!dtr::textentry::Current(r))
                return;
            if (s_serial != r.serial)
            {
                s_serial = r.serial;
                s_entryArmed = false;
                s_text = r.text.substr(0, r.maxLength);
                s_shift = s_text.empty();
                s_focusRow = 3;
                s_entryPressed = 0;
                io.InputQueueCharacters.resize(0);
            }
            auto add = [&](char16_t c) {
                if (s_text.size() < r.maxLength)
                    s_text += c;
                if (s_shift && c != u' ')
                    s_shift = false;
            };
            auto erase = [&] { if (!s_text.empty()) s_text.pop_back(); };
            int finish = 0;   // 1 done, -1 cancelled
            for (ImWchar c : io.InputQueueCharacters)
            {
                if (c == 8) erase();
                else if (c == 13) finish = 1;
                else if (c == 27) finish = -1;
                else if (c >= 32 && c != 127) add(char16_t(c));
            }
            if (s_entryPressed & 0x4000) erase();          // X
            if (s_entryPressed & 0x8000) add(u' ');        // Y
            if (s_entryPressed & 0x0300) s_shift = !s_shift;   // LB / RB
            if (s_entryPressed & 0x0010) finish = 1;       // Start
            if (s_entryPressed & 0x2000) finish = -1;      // B

            ImGuiStyle saved = ImGui::GetStyle();
            ApplyStyle(scale);
            ImGui::GetStyle().WindowBorderSize = 0;
            const float em = ImGui::GetFontSize();
            const ImVec2 size(em * 33, em * 21.5f);
            ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - size.x) * 0.5f, (io.DisplaySize.y - size.y) * 0.5f));
            ImGui::SetNextWindowSize(size);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
            ImGui::Begin("##textentry", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
            ImGui::PopStyleVar();
            Brackets();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 wp = ImGui::GetWindowPos(), we(wp.x + size.x, wp.y + size.y);
            const std::string title = Utf8(r.title);
            Title(dl, wp, we, em, title.empty() ? "Enter text" : title.c_str());
            std::string description = Utf8(r.description);
            dl->AddText(ImGui::GetFont(), em * 0.95f, ImVec2(wp.x + em * 1.5f, wp.y + em * 3.5f), kSilver, description.c_str(), nullptr, em * 30);
            // What has been typed, and how much fits.
            ImVec2 a(wp.x + em * 1.5f, wp.y + em * 5.9f), b(we.x - em * 1.5f, wp.y + em * 8.0f);
            dl->AddRectFilled(a, b, IM_COL32(4, 4, 5, 255));
            dl->AddRect(a, b, Fade(kSilver, 0.7f), 0, 0, Line(em));
            std::string text = Utf8(s_text);
            dl->PushClipRect(a, b, true);
            float tw = Measure(ImGui::GetFont(), em * 1.25f, text.c_str()).x, room = b.x - a.x - em * 5;
            float tx = a.x + em * 0.6f - std::max(0.0f, tw - room);
            dl->AddText(ImGui::GetFont(), em * 1.25f, ImVec2(tx, a.y + em * 0.35f), kWhite, text.c_str());
            if (std::fmod(ImGui::GetTime(), 1.0) < 0.6)
                dl->AddRectFilled(ImVec2(tx + tw + em * 0.1f, a.y + em * 0.4f), ImVec2(tx + tw + em * 0.2f, b.y - em * 0.4f), kIce);
            dl->PopClipRect();
            char count[32];
            std::snprintf(count, sizeof(count), "%zu / %u", s_text.size(), r.maxLength);
            dl->AddText(ImGui::GetFont(), em * 0.85f, ImVec2(b.x - Measure(ImGui::GetFont(), em * 0.85f, count).x - em * 0.5f, a.y + em * 0.6f), kSilver, count);

            static const char* kRows[2][4] = { { "1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm,.'" },
                                               { "!@#$%&*()?", "QWERTYUIOP", "ASDFGHJKL_", "ZXCVBNM:;/" } };
            const float kw = (b.x - a.x - em * 0.35f * 9) / 10, kh = em * 1.75f;
            for (int row = 0; row < 4; row++)
                for (int col = 0; col < 10; col++)
                {
                    char key[2] = { kRows[s_shift][row][col], 0 };
                    ImGui::SetCursorScreenPos(ImVec2(a.x + col * (kw + em * 0.35f), b.y + em * 0.8f + row * (kh + em * 0.35f)));
                    ImGui::PushID(row * 10 + col);
                    ImVec2 lo = ImGui::GetCursorScreenPos(), hi(lo.x + kw, lo.y + kh);
                    bool hit = ImGui::InvisibleButton("key", ImVec2(kw, kh));
                    if (s_focusRow > 0 && row == 1 && col == 0)
                    {
                        s_focusRow--;
                        FocusItem();
                    }
                    bool hot = ImGui::IsItemHovered() || (ImGui::IsItemFocused() && io.NavVisible);
                    Key(dl, lo, hi, hot);
                    ImVec2 ks = Measure(TitleFont(em * 1.1f), em * 1.1f, key);
                    dl->AddText(TitleFont(em * 1.1f), em * 1.1f, ImVec2((lo.x + hi.x - ks.x) * 0.5f, (lo.y + hi.y - ks.y) * 0.5f), kWhite, key);
                    if (hit)
                        add(char16_t(key[0]));
                    ImGui::PopID();
                }
            ImGui::SetCursorScreenPos(ImVec2(a.x, b.y + em * 9.45f));
            if (CutButton("Shift")) s_shift = !s_shift;
            ImGui::SameLine(0, em * 0.5f);
            if (CutButton("Space")) add(u' ');
            ImGui::SameLine(0, em * 0.5f);
            if (CutButton("Delete")) erase();
            ImGui::SameLine(0, em * 0.5f);
            if (CutButton("Done")) finish = 1;
            ImGui::SameLine(0, em * 0.5f);
            if (CutButton("Cancel", true)) finish = -1;
            bool pad = false, ps = dtr::options::ButtonPrompts() == 2;
            for (auto& name : dtr::ConnectedControllers())
                if (!name.empty())
                {
                    pad = true;
                    if (dtr::options::ButtonPrompts() == 0 && (name.find("PS") != std::string::npos || name.find("Dual") != std::string::npos))
                        ps = true;
                }
            if (dtr::options::ButtonPrompts() == 0 && dtr::KeyboardInUse())
                pad = false;
            const char* hint = !pad ? "Type, then Enter for done or Esc to cancel"
                               : ps ? "Square Delete    Triangle Space    L1 Shift    Options Done    Circle Cancel"
                                    : "X Delete    Y Space    LB Shift    Start Done    B Cancel";
            dl->AddText(ImGui::GetFont(), em * 0.85f, ImVec2(a.x, we.y - em * 1.5f), kSilver, hint);
            ImGui::End();
            ImGui::GetStyle() = saved;
            if (finish)
                dtr::textentry::Finish(r.id, finish > 0, s_text);
        }


        void TabGeneral()
        {
            if (!BeginRows("general"))
                return;
            {
                static const int kIds[] = { 0, 1, 4, 5, 6 };
                static const char* kNames[] = { "Automatic (Windows)", "English", "Fran\xC3\xA7" "ais",
                                                "Espa\xC3\xB1" "ol", "Italiano" };
                int setting = dtr::options::LanguageSetting(), pick = 0;
                for (int i = 0; i < 5; i++)
                    if (kIds[i] == setting)
                        pick = i;
                if (RowCombo("Language", &pick, kNames, 5, "Text in the menus and subtitles. Takes effect at the next start."))
                    dtr::options::SetLanguageSetting(kIds[pick]);
            }
            {
                static const char* kNames[] = { "Automatic", "A B X Y", "PlayStation", "Keyboard / mouse" };
                int pick = dtr::options::ButtonPrompts();
                if (RowCombo("Button prompts", &pick, kNames, 4,
                             "Automatic: whatever you used last. Keyboard and mouse keys, PlayStation symbols for a "
                             "PlayStation controller, A B X Y for any other. Changes straight away."))
                    dtr::options::SetButtonPrompts(pick);
            }
            bool showFps = dtr::options::ShowFps();
            if (RowCheck("FPS counter", &showFps, "Shows the frame rate while you play."))
                dtr::options::SetShowFps(showFps);
            bool skip = dtr::options::SkipIntro();
            if (RowCheck("Skip the startup logos", &skip, "Straight to the title screen once the game has loaded."))
                dtr::options::SetSkipIntro(skip);
            bool backups = dtr::options::SaveBackups();
            if (RowCheck("Back up saves at start", &backups,
                         "Each start copies the saves and achievements to hdd\\save-backups; the last 10 are kept."))
                dtr::options::SetSaveBackups(backups);
            EndRows();
        }

        void TabDisplay()
        {
            if (!BeginRows("display"))
                return;
            bool fullscreen = dtr::options::Fullscreen();
            if (RowCheck("Fullscreen", &fullscreen, "Also F11."))
                dtr::renderer::SetFullscreen(fullscreen);
            {
                static const char* kNames[] = { "720p (original)", "1440p", "2160p (4K)" };
                int pick = dtr::options::ResolutionScale() - 1;
                if (RowCombo("Resolution", &pick, kNames, 3, "What the game itself draws at. It changes at once."))
                    dtr::options::SetResolutionScale(pick + 1);
            }
            {
                static const char* const kNames[] = { "16:9 (original)", "Automatic", "21:9", "32:9" };
                int pick = dtr::options::Ultrawide();
                if (RowCombo("Picture shape", &pick, kNames, 4, "Wider screens see more at the sides. Menus stay in the middle."))
                    dtr::options::SetUltrawide(pick);
                if (pick)
                {
                    bool scenes = dtr::options::UltrawideScenes();
                    if (RowCheck("Wide story scenes", &scenes, "Off: story scenes stay 16:9. The sets of a few end just outside the original picture."))
                        dtr::options::SetUltrawideScenes(scenes);
                }
            }
            {
                int fov = dtr::options::CameraFov(), pick = fov;
                Row("Field of view", "Horizontal, in degrees at 16:9. 65 is the game's own; cutscenes keep their framing.");
                Slider("##camfov", &pick, dtr::options::kMinCameraFov, dtr::options::kMaxCameraFov, "%d\xC2\xB0");
                if (pick != fov)
                    dtr::options::SetCameraFov(pick);
            }
            {
                int aim = dtr::options::AimView(), pick = aim;
                Row("View while aiming", "100% is the game's own zoom. Higher zooms in less when you hold aim.");
                Slider("##aimview", &pick, dtr::options::kMinAimView, dtr::options::kMaxAimView, "%d%%");
                if (pick != aim)
                    dtr::options::SetAimView(pick);
            }

            bool vsync = dtr::options::Vsync();
            if (RowCheck("V-Sync", &vsync, "No tearing. Turn off for G-Sync / FreeSync."))
                dtr::options::SetVsync(vsync);
            EndRows();
        }


        // The game's own effects (dtr_effects.cpp), and looks laid over the picture.
        void TabEffects()
        {
            if (!BeginRows("effects"))
                return;
            {
                using namespace dtr::options;
                const Effects was{ Bloom(), MotionStrength(), DofStrength(), ColourStrength(), ShakeStrength() };
                Effects e = was;
                Row("Glow", "The glow round bright things. 100% is the game's own.");
                Slider("##glow", &e.glow, 0, 100, "%d%%");
                Row("Motion blur", "How much a moving camera blurs the picture. 100% is the game's own.");
                Slider("##motion", &e.motion, 0, 100, "%d%%");
                Row("Distance blur", "How blurred things far away are. 100% is the game's own.");
                Slider("##distance", &e.distance, 0, 100, "%d%%");
                Row("Colour effects", "The colours of Shadow's eyes, focus mode and story moments. 100% is the game's own.");
                Slider("##coloureffects", &e.colour, 0, 100, "%d%%");
                Row("Camera shake", "How much hits and explosions shake the camera. 100% is the game's own.");
                Slider("##shake", &e.shake, 0, 100, "%d%%");
                if (std::memcmp(&was, &e, sizeof(e)))
                    SetEffects(e);
            }
            {
                int sf = dtr::options::ScreenFilter(), sfs = dtr::options::ScreenFilterStrength();
                int nsf = sf, nsfs = sfs;
                // Ids as in dtr_colour.h.
                static const int kFilterIds[] = { 0, 1, 2, 3, 5, 9 };
                static const char* kFilters[] = { "Off", "Film Grit (film grain)", "Cold Front (drained, red kept)",
                                                  "Comic Ink", "Arcade (CRT)", "Vivid (rich colour)" };
                int pickIndex = 0;
                for (int i = 0; i < 6; i++)
                    if (kFilterIds[i] == sf)
                        pickIndex = i;
                if (RowCombo("Screen filter", &pickIndex, kFilters, 6, "A look laid over the final picture. The menus here are not affected."))
                    nsf = kFilterIds[std::clamp(pickIndex, 0, 5)];
                if (nsf != 0)
                {
                    Row("Filter strength");
                    Slider("##filterstrength", &nsfs, 0, 100, "%d%%");
                }
                if (nsf != sf || nsfs != sfs)
                {
                    dtr::options::SetScreenFilter(nsf);
                    dtr::options::SetScreenFilterStrength(nsfs);
                }
            }
            EndRows();
        }

        void TabGraphics()
        {
            if (!BeginRows("graphics"))
                return;
            int aa = dtr::options::Antialiasing(), aaPick = aa;
            int filter = dtr::options::Filter(), filterPick = filter;
            int sharp = dtr::options::Sharpness(), sharpPick = sharp;
            {
                static const char* kNames[] = { "Off", "FXAA", "FXAA (extreme)", "SMAA (sharper)" };
                RowCombo("Anti-aliasing", &aaPick, kNames, 4, "Smooths jagged edges. SMAA keeps the picture sharpest.");
            }
            {
                static const char* kNames[] = { "Bilinear", "AMD CAS (sharpen)", "AMD FSR (upscale)", "NVIDIA NIS (upscale)" };
                RowCombo("Scaling", &filterPick, kNames, 4, "How the image is scaled to the window or screen.");
            }
            if (filterPick == 3)
            {
                Row("NIS sharpness");
                Slider("##nis", &sharpPick, 0, 100, "%d%%");
            }
            if (aaPick != aa || filterPick != filter || sharpPick != sharp)
            {
                dtr::options::SetAntialiasing(aaPick);
                dtr::options::SetFilter(filterPick);
                dtr::options::SetSharpness(sharpPick);
            }
            {
                int b = dtr::options::Brightness(), c = dtr::options::Contrast(), g = dtr::options::Gamma(),
                    sat = dtr::options::Saturation();
                int nb = b, nc = c, ng = g, ns = sat;
                Row("Brightness", "0 is the game's own.");
                Slider("##brightness", &nb, -50, 50, "%d");
                Row("Contrast", "100% is the game's own.");
                Slider("##contrast", &nc, 50, 150, "%d%%");
                Row("Gamma", "100% is the game's own.");
                Slider("##gamma", &ng, 50, 150, "%d%%");
                Row("Colour", "100% is the game's own. 0% is black and white.");
                Slider("##saturation", &ns, 0, 200, "%d%%");
                if (nb != b || nc != c || ng != g || ns != sat)
                {
                    dtr::options::SetColour(nb, nc, ng, ns);
                }
                if (nb != 0 || nc != 100 || ng != 100 || ns != 100)
                {
                    if (RowButton("Picture", "Reset", "Brightness, contrast, gamma and colour back to the game's own."))
                    {
                        dtr::options::SetColour(0, 100, 100, 100);
                    }
                }
            }
            bool aniso = dtr::options::AnisotropicFiltering();
            if (RowCheck("16x texture filtering", &aniso, "Sharper floors and walls seen at an angle; costs very little."))
            {
                dtr::options::SetAnisotropicFiltering(aniso);
            }
            EndRows();
        }

        void TabPerformance()
        {
            if (!BeginRows("performance"))
                return;
            {
                // Choices, then "Custom" with a slider for any other rate.
                static const int kRates[] = { 30, 40, 60, 120, 144, 165, 240, 360 };
                int fps = dtr::options::ConfiguredFps();
                char monitor[40];
                std::snprintf(monitor, sizeof(monitor), "Match monitor (%d Hz)", dtr::options::MonitorRefreshRate());
                const char* names[] = { monitor, "30 (original)", "40 (handheld)", "60", "120", "144", "165", "240", "360", "Custom" };
                static bool custom = false;
                int index = 9;
                if (fps == 0)
                    index = 0;
                for (int i = 0; i < 8; i++)
                    if (fps == kRates[i])
                        index = i + 1;
                if (custom)
                    index = 9;
                if (RowCombo("Frame rate", &index, names, 10, "30 is the game's own. The game keeps its right speed at any of them."))
                {
                    custom = index == 9;
                    if (index == 0)
                        dtr::options::SetFps(0);
                    else if (index <= 8)
                        dtr::options::SetFps(kRates[index - 1]);
                }
                if (index == 9)
                {
                    int rate = fps ? fps : dtr::options::MonitorRefreshRate(), pick = rate;
                    Row("Custom rate");
                    Slider("##rate", &pick, 30, 360, "%d FPS");
                    if (pick != rate)
                        dtr::options::SetFps(pick);
                }
                int running = dtr::options::Fps(), wanted = fps ? fps : dtr::options::MonitorRefreshRate();
                if (running != wanted)
                {
                    char text[80];
                    std::snprintf(text, sizeof(text), "A video or cutscene is playing: %d FPS until it ends.", running);
                    Note(text);
                }
                else if (dtr::options::UnevenPacing())
                {
                    char text[120];
                    std::snprintf(text, sizeof(text), "%d FPS doesn't divide into this %d Hz screen: with V-Sync on it won't be perfectly smooth.",
                                  running, dtr::options::MonitorRefreshRate());
                    Note(text);
                }
            }
            bool videoMode = dtr::options::VideoMode();
            if (RowCheck("Videos at 30 FPS", &videoMode, "Only while a full-screen video plays. Avoids flicker."))
                dtr::options::SetVideoMode(videoMode);
            bool asyncShaders = dtr::options::AsyncShaders();
            if (RowCheck("Don't wait for shaders", &asyncShaders,
                         "Less stutter the first time something is drawn; an object may appear a moment late instead."))
            {
                dtr::options::SetAsyncShaders(asyncShaders);
            }
            {
                static const char* kRenderers[] = { "Automatic", "Direct3D 12", "Vulkan", "Direct3D 11" };
                static const int s_running = dtr::options::Renderer();   // (read when the game starts)
                int pick = dtr::options::Renderer();
                if (RowCombo("Renderer", &pick, kRenderers, 4, "How the picture is drawn. Automatic suits most PCs; try another if something looks wrong."))
                    dtr::options::SetRenderer(pick);
                if (pick != s_running)
                    Note("The renderer changes the next time the game starts.");
            }
            EndRows();
        }

        void TabControls()
        {
            auto pads = dtr::ConnectedControllers();
            bool any = false;
            for (size_t i = 0; i < pads.size(); i++)
                if (!pads[i].empty())
                {
                    ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + ImGui::GetFontSize() * 0.6f, ImGui::GetCursorPosY() + ImGui::GetFontSize() * 0.4f));
                    ImGui::TextDisabled("Player %zu", i + 1);
                    ImGui::SameLine();
                    ImGui::TextUnformatted(pads[i].c_str());
                    any = true;
                }
            if (!any)
                ImGui::TextDisabled("No controller connected - keyboard and mouse");
            ImGui::Spacing();
            if (BeginRows("controls"))
            {
                bool vibration = dtr::options::Vibration();
                if (RowCheck("Vibration", &vibration, "Controller rumble."))
                    dtr::options::SetVibration(vibration);
                int dead = dtr::options::StickDeadzoneLeft(), deadPick = dead;
                Row("Left stick dead zone", "Turn it up if you drift without touching the stick. 0 is the game's own.");
                Slider("##deadl", &deadPick, 0, 50, "%d%%");
                if (deadPick != dead)
                    dtr::options::SetStickDeadzoneLeft(deadPick);
                dead = deadPick = dtr::options::StickDeadzoneRight();
                Row("Right stick dead zone", "Turn it up if the camera turns by itself. 0 is the game's own.");
                Slider("##deadr", &deadPick, 0, 50, "%d%%");
                if (deadPick != dead)
                    dtr::options::SetStickDeadzoneRight(deadPick);
                bool aim = dtr::options::MouseAim();
                if (RowCheck("Mouse aim", &aim, "The mouse turns the camera and aims. F1 or Alt+Tab frees the cursor."))
                    dtr::options::SetMouseAim(aim);
                int sens = dtr::options::MouseSensitivity(), pick = sens;
                Row("Mouse sensitivity", "How far the camera turns when the mouse moves.");
                Slider("##sens", &pick, 1, 200);
                if (pick != sens)
                    dtr::options::SetMouseSensitivity(pick);
                bool invert = dtr::options::MouseInvertY();
                if (RowCheck("Invert mouse Y", &invert, "Moving the mouse up looks down."))
                    dtr::options::SetMouseInvertY(invert);
                bool native = dtr::options::MouseNative();
                if (RowCheck("Native mouse look", &native,
                             "The mouse turns the camera directly by an angle (no stick dead zone, acceleration or "
                             "turn speed limit). Off: the mouse acts as the right stick."))
                    dtr::options::SetMouseNative(native);
                EndRows();
            }
            ImGui::Spacing();
            DrawKeyboard();
        }





        // Cheats (dtr_cheats.cpp): they work at once, in the middle of a fight too.
        void TabCheats()
        {
            if (!BeginRows("cheats"))
                return;
            static const struct { const char* label; const char* help; int (*get)(); void (*set)(int); } kRows[] = {
                { "God mode", "Hits take no health off Jack or Shadow. Falling to your death still kills.", dtr::options::GodMode, dtr::options::SetGodMode },
                { "One-hit kills", "Any hit of yours kills an enemy. Turn it off if a boss fight gets stuck.", dtr::options::OneHitKills, dtr::options::SetOneHitKills },
                { "Endless ammo", "Your guns never run out or need reloading.", dtr::options::InfiniteAmmo, dtr::options::SetInfiniteAmmo },
                { "Endless focus", "Focus mode never runs out.", dtr::options::InfiniteGauge, dtr::options::SetInfiniteGauge },
            };
            for (const auto& row : kRows)
            {
                bool on = row.get();
                if (RowCheck(row.label, &on, row.help))
                    row.set(on);
            }
            EndRows();
        }

        void DrawSettings(ImGuiIO& io, float scale)
        {
            // In the look of the game's own menus (Drawing, above): the open section's name, the
            // sections in a list at the left (the controller's "ring" in the code below), the
            // options in the torn box, a line of help and the buttons under it.
            ApplyStyle(scale);
            const float em = ImGui::GetFontSize(), u = std::max(1.0f, em / 16.0f);
            ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, 70));   // the game steps back
            ImVec2 size(std::min(em * 56, io.DisplaySize.x * 0.97f), std::min(em * 33, io.DisplaySize.y * 0.95f));
            // In the middle, on opening and whenever the screen (or the text) changes size.
            static ImVec4 placed;
            bool moved = placed.x != io.DisplaySize.x || placed.y != io.DisplaySize.y || placed.z != size.x || placed.w != size.y;
            placed = ImVec4(io.DisplaySize.x, io.DisplaySize.y, size.x, size.y);
            ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - size.x) * 0.5f, (io.DisplaySize.y - size.y) * 0.5f),
                                    moved ? ImGuiCond_Always : ImGuiCond_Appearing);
            ImGui::SetNextWindowSize(size);
            bool open = true;
            // Focus on opening, and after a controller press only if nothing has focus
            // (taking it every press closed an open drop-down list).
            if (!s_settingsShown || (s_padFocus && !ImGui::IsWindowFocused(ImGuiFocusedFlags_AnyWindow)))
                ImGui::SetNextWindowFocus();   // so the controller drives this window
            s_padFocus = false;
            if (!s_settingsShown)
            {
                s_focusRow = 0;
                s_focusSection = io.BackendFlags & ImGuiBackendFlags_HasGamepad ? 3 : 0;
            }
            s_settingsShown = true;
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
            bool visible = ImGui::Begin("Dead to Rights Retribution Recompiled###settings", &open,
                                        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoResize |
                                            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            ImGui::PopStyleVar();
            if (!visible)
            {
                ImGui::End();
                return;
            }

            struct Section { const char* name; const char* hint; std::function<void()> draw; };
            const Section sections[] = {
                { "General", "Language, button prompts and saves.", [&] { TabGeneral(); } },
                { "Display", "Window, resolution, field of view and V-Sync.", [&] { TabDisplay(); } },
                { "Graphics", "Anti-aliasing, scaling and the look of the picture.", [&] { TabGraphics(); } },
                { "Effects", "The game's own blur, glow and shake, and looks laid over the picture.", [&] { TabEffects(); } },
                { "Performance", "Frame rate and shader loading.", [&] { TabPerformance(); } },
                { "Controls", "Controller, mouse and keyboard.", [&] { TabControls(); } },
                { "Cheats", "All off unless you turn them on. They work at once.", [&] { TabCheats(); } },
                { "Achievements", "What you have unlocked so far.", [&] { DrawAchievements(scale); } },
            };
            constexpr int count = int(std::size(sections));
            s_tabCount = count;
            if (s_tabRequest >= 0)   // LB / RB
                s_tabCurrent = s_tabRequest;
            s_tabRequest = -1;
            s_tabCurrent = std::clamp(s_tabCurrent, 0, count - 1);
            s_hint = nullptr;
            s_rowFocus = s_rowFocusNext;
            s_rowFocusNext = 0;
            s_rowSeen = false;
            s_stopNow = -1;
            s_stopOn = -1;

            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 wp = ImGui::GetWindowPos(), we(wp.x + size.x, wp.y + size.y);
            // On a screen too small for it the page is squeezed; everything keeps its place on it.
            const float ex = size.x / 56, ey = size.y / 33;
            auto at = [&](float x, float y) { return ImVec2(wp.x + x * ex, wp.y + y * ey); };
            const ImVec2 bodyLo = at(17.6f, 6.0f), bodyHi = at(53.4f, 27.2f);

            // ---- The page and its heading ----
            Art(dl, "menu", wp, we);
            {
                Lettered(dl, em * 2.7f, at(17.4f, 3.6f), kWhite, sections[s_tabCurrent].name, 26 * ex);
                const float wide = Lettered(nullptr, em * 0.92f, wp, 0, "Recompiled for PC  " DTR_VERSION_SHOWN);
                Lettered(dl, em * 1.7f, at(3.2f, 3.0f), kBone, "Dead to Rights", 13 * ex);
                Lettered(dl, em * 1.02f, at(3.3f, 4.55f), kRed, "Retribution", 13 * ex);
                Lettered(dl, em * 0.92f, ImVec2(at(50.8f, 0).x - wide, at(0, 4.1f).y), kSilver, "Recompiled for PC  " DTR_VERSION_SHOWN);
                const float close = em * 1.6f;
                const ImVec2 x = at(52.6f, 3.6f);
                ImGui::SetCursorScreenPos(ImVec2(x.x - close * 0.5f, x.y - close * 0.5f));
                ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
                if (ImGui::InvisibleButton("##close", ImVec2(close, close)))
                    open = false;
                ImGui::PopItemFlag();
                const ImU32 col = ImGui::IsItemHovered() ? kIce : kWhite;
                const float d = em * 0.38f;
                dl->AddLine(ImVec2(x.x - d, x.y - d), ImVec2(x.x + d, x.y + d), col, 3 * u);
                dl->AddLine(ImVec2(x.x + d, x.y - d), ImVec2(x.x - d, x.y + d), col, 3 * u);
            }

            // ---- The sections; the chosen one in red, with the arrow ----
            const float pitch = 2.5f * ey;
            auto itemAt = [&](int i) { return at(4.2f, 7.6f + float(i) * 2.5f); };   // its middle, where its name starts
            const int litBefore = s_sectionLit;
            s_sectionLit = -1;
            for (int i = 0; i < count; i++)
            {
                const ImVec2 name = itemAt(i);
                ImGui::SetCursorScreenPos(ImVec2(name.x - em * 1.8f, name.y - pitch * 0.45f));
                ImGui::PushID(i);
                if (ImGui::InvisibleButton("section", ImVec2(em * 13.0f, pitch * 0.9f)))
                {
                    s_tabCurrent = i;
                    if (io.NavVisible)   // picked with a controller: on to its options
                        s_focusRow = 2;
                }
                if (s_focusSection > 0 && i == s_tabCurrent)
                {
                    s_focusSection--;
                    FocusItem();
                }
                if (ImGui::IsItemFocused() && io.NavVisible)
                {
                    // Moving along the ring shows each section; coming back to it from
                    // the options or the foot lands on the one that is showing.
                    s_sectionLit = i;
                    if (i != s_tabCurrent && !s_focusSection)
                    {
                        if (litBefore >= 0)
                            s_tabCurrent = i;
                        else
                            s_focusSection = 1;
                    }
                }
                ImGui::PopID();
                bool on = i == s_tabCurrent, focus = ImGui::IsItemFocused() && io.NavVisible, hot = ImGui::IsItemHovered() || focus;
                if (hot)
                    s_hint = sections[i].hint;
                if (on)
                    Marker(dl, ImVec2(name.x - em * 1.05f, name.y), em * 0.6f, hot ? kIce : kRed);
                Lettered(dl, em * 1.55f, name, on ? (hot ? kIce : kRed) : hot ? kWhite : kBone, sections[i].name, 12.0f * ex);
            }

            // ---- The options, in the dark panel ----
            Panel(dl, bodyLo, bodyHi, em, 150);
            ImGui::SetCursorScreenPos(ImVec2(bodyLo.x, bodyLo.y + em * 0.3f));
            ImGui::PushID(s_tabCurrent);   // each section keeps its own scroll position
            if (ImGui::BeginChild("options", ImVec2(bodyHi.x - bodyLo.x, bodyHi.y - bodyLo.y - em * 0.5f), false,
                                  ImGuiWindowFlags_NavFlattened))
            {
                Scroll();
                sections[s_tabCurrent].draw();
            }
            s_inOptions = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
            s_focusRow = s_rowSeen ? s_focusRow : 0;
            ImGui::EndChild();
            ImGui::PopID();

            // ---- The help line, under the panel ----
            {
                const char* hint = s_hint ? s_hint : sections[s_tabCurrent].hint;
                const float room = 36 * ex;
                ImFont* font = ImGui::GetFont();
                float ts = em * 1.0f;
                const float w = Measure(font, ts, hint).x;
                if (w > room)
                    ts *= room / w;
                dl->AddText(font, ts, ImVec2(at(17.6f, 0).x, at(0, 28.6f).y - ts * 0.55f), kHelpInk, hint);
            }

            // ---- The foot: what it can do, and the buttons ----
            const float footY = at(0, 30.7f).y;   // its middle
            ImGui::SetCursorScreenPos(ImVec2(at(2.4f, 0).x, footY - em * 0.87f));
            if (CutButton("Reset to defaults"))
                ImGui::OpenPopup("Reset all options?");
            Stop(0);
            ImGui::SameLine(0, em * 0.6f);
            if (CutButton("Handheld preset"))
                ImGui::OpenPopup("Use the handheld preset?");
            Stop(1);
            ImGui::SameLine(0, em * 0.6f);
            if (CutButton("Quit to desktop"))
                ImGui::OpenPopup("Quit Dead to Rights Retribution?");
            Stop(2);
            s_stopCount = s_stopNow + 1;
            s_stopWant = -1;
            {
                int prompts = dtr::options::ButtonPrompts();   // 0 automatic, 2 PlayStation
                bool pad = false, ps = prompts == 2;
                for (auto& name : dtr::ConnectedControllers())
                    if (!name.empty())
                    {
                        pad = true;
                        if (prompts == 0 && (name.find("PS") != std::string::npos || name.find("Dual") != std::string::npos))
                            ps = true;
                    }
                if (prompts == 3 || (prompts == 0 && dtr::KeyboardInUse()))
                    pad = false;
                float y = footY, x = at(53.8f, 0).x, ts = em * 1.0f;
                auto words = [&](const char* text) {   // right to left
                    x -= Lettered(nullptr, ts, wp, 0, text);
                    Lettered(dl, ts, ImVec2(x, y), kBone, text);
                    x -= em * 0.4f;
                };
                auto key = [&](const char* name) {   // the same buttons as in the game
                    float wide = 1;
                    const int high = std::clamp(int(em * 1.5f + 0.5f), 12, 256);
                    if (const Picture* picture = ButtonPicture(name, high, wide))
                    {
                        const float w = high * wide, left = std::floor(x - w), top = std::floor(y - high * 0.5f);
                        dl->AddImage(Atlas(), ImVec2(left, top), ImVec2(left + w, top + high), picture->a, picture->b);
                        x -= w + em * 0.2f;
                    }
                };
                if (pad)
                {
                    words("Back");
                    key(ps ? "O" : "B");
                    x -= em * 0.5f;
                    words("Select");
                    key(ps ? "X" : "A");
                    x -= em * 0.5f;
                    words("Section");
                    key(ps ? "R1" : "RB");
                    key(ps ? "L1" : "LB");
                }
                else
                {
                    words("Close");
                    key("F1");
                }
            }

            if (ImGui::BeginPopupModal("Reset all options?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoBackground))
            {
                Brackets();
                ImGui::TextUnformatted("Every option goes back to its default.");
                ImGui::TextDisabled("Kept: key bindings, window and display, resolution, anti-aliasing and filter.");
                ImGui::Spacing();
                if (CutButton("Reset"))
                {
                    dtr::options::ResetDefaults();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (CutButton("Cancel"))
                    ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
            if (ImGui::BeginPopupModal("Use the handheld preset?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoBackground))
            {
                Brackets();
                ImGui::TextUnformatted("For handheld PCs (Ryzen Z1 Extreme and similar):");
                ImGui::TextDisabled("720p upscaled with AMD FSR, FXAA, 40 FPS, V-Sync on.");
                ImGui::Spacing();
                if (CutButton("Apply"))
                {
                    dtr::options::ApplyHandheldPreset();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (CutButton("Cancel"))
                    ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
            if (ImGui::BeginPopupModal("Quit Dead to Rights Retribution?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoBackground))
            {
                Brackets();
                ImGui::TextUnformatted("Progress since the last checkpoint will be lost.");
                ImGui::Spacing();
                if (CutButton("Quit"))
                {
                    Say("Quit to desktop (settings)");
                    dtr::renderer::QuitGame();
                }
                ImGui::SameLine();
                if (CutButton("Cancel"))
                    ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
            // DTR_MENU_TRACE=1: log where the cursor is whenever it moves (tests).
            static const bool trace = std::getenv("DTR_MENU_TRACE") != nullptr;
            if (trace)
            {
                static std::string before;
                std::string now = std::string(sections[s_tabCurrent].name) + " / " +
                                  (s_rowFocusNext ? "option " + s_cursorOn : s_sectionLit >= 0 ? std::string("ring")
                                   : s_stopOn >= 0 && s_stopOn == s_stopCount - 1 ? "foot " + std::to_string(s_colOn)
                                   : s_stopOn >= 0 ? "line " + std::to_string(s_stopOn) + "." + std::to_string(s_colOn)
                                   : ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId) ? std::string("pop-up") : std::string("elsewhere"));
                if (now != before)
                    Say(("F1 cursor: " + now).c_str());
                before = now;
            }
            ImGui::End();
            if (!open)
                s_overlayOpen = false;
        }

        double fps_ = 0;
    public:
        void OpenAchievements() { s_tabRequest = 7; }
    };

    Overlay s_overlay;

    std::u16string Wide(const std::string& s)
    {
        std::wstring w(size_t(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0)), 0);
        MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), int(w.size()));
        return std::u16string(w.begin(), w.end());
    }
    uint32_t NextId() { static std::atomic<uint32_t> id{ 0 }; return ++id; }
}

namespace dtr::menu
{
    void Window(void*)
    {
        std::lock_guard lock(app::UiLock());
        ImGuiIO& io = ImGui::GetIO();
        gameart::Disc() = app::g_game_dir;
        LoadOverlayFonts(io);
        io.Fonts->TexDesiredWidth = 4096;   // (the panel is wider than the usual texture)
        LoadPictures(io);
        // (its own order for a controller: FeedPad. The cursor is ours: Message)
        io.ConfigFlags = (io.ConfigFlags & ~ImGuiConfigFlags_NavEnableKeyboard) | ImGuiConfigFlags_NavEnableGamepad | ImGuiConfigFlags_NoMouseCursorChange;
    }

    void Draw(double fps)
    {
        ImGuiIO& io = ImGui::GetIO();
        s_overlay.Draw(io, fps);
    }
    void TextureMade()
    {
        ImGuiIO& io = ImGui::GetIO();
        FillLetters(io);
        FillPictures(io);
        Say("Menu: its letters and pictures are in place");
    }

    bool ShowAchievements()
    {
        std::lock_guard lock(app::UiLock());
        s_overlay.OpenAchievements();
        if (!s_overlayOpen)
            renderer::ToggleOverlay();
        return true;
    }
    bool ShowMessageBox(const xam::Prompt& box)
    {
        if (textentry::Active())
            return false;
        textentry::Request r;
        r.id = NextId();
        r.title = Wide(box.title);
        r.description = Wide(box.text);
        for (auto& b : box.buttons)
            r.buttons.push_back(Wide(b));
        r.focus = int(box.focus);
        r.chosen = [box](int button) {
            Log("Message box: answered %d", button);
            xam::AnswerPrompt(box, button);
            xam::UiClosed();
        };
        Log("Message box: %s", box.text.c_str());
        xam::UiOpened();
        textentry::Open(std::move(r));
        return true;
    }
    bool ShowKeyboard(const xam::TextPrompt& ask)
    {
        if (textentry::Active())
            return false;
        textentry::Request r;
        r.id = NextId();
        r.title = Wide(ask.title);
        r.description = Wide(ask.text);
        r.text = std::u16string(ask.start.begin(), ask.start.end());
        r.maxLength = uint32_t(ask.most);
        r.done = [ask](bool ok, const std::u16string& text) {
            const std::wstring typed(text.begin(), text.end());
            xam::AnswerText(ask, ok ? &typed : nullptr);
            xam::UiClosed();
        };
        xam::UiOpened();
        textentry::Open(std::move(r));
        return true;
    }
}

namespace dtr::renderer
{
    bool OverlayOpen() { return s_overlayOpen || textentry::Active(); }
    void ToggleOverlay()
    {
        if (textentry::Active())
            return;
        s_overlayOpen = !s_overlayOpen;
        Log("F1 menu: %s", s_overlayOpen ? "open" : "closed");
    }
    void RefreshOverlay() {}
}
