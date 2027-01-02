// The game's button pictures in the style of what is played with: A B X Y, PlayStation symbols or the bound keys
// (dtr_prompt_icons.h draws them). The renderer asks for them in place of the disc's own.
#include "prompts.h"

#include "dtr_player.h"
#include "dtr_prompt_icons.h"
#include "dtr_words.h"
#include "game.h"
#include "input.h"
#include "keybinds.h"
#include "options.h"
#include "renderer.h"

#include "gpu/texturedumper.h"
#include "kernel/kernel.h"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

namespace dtr
{
namespace
{
    enum class Art { Xbox, PlayStation, Keyboard };

    // Decided as each picture is made; they are made again when it changes (OnFrame).
    Art WantedArt()
    {
        switch (dtr::options::ButtonPrompts())
        {
        case 1: return Art::Xbox;
        case 2: return Art::PlayStation;
        case 3: return Art::Keyboard;
        default:
        {
            bool any = false;
            for (auto& name : dtr::ConnectedControllers())
                any |= !name.empty();
            if (!any || dtr::KeyboardInUse())
                return Art::Keyboard;
            return dtr::PlayStationControllerConnected() ? Art::PlayStation : Art::Xbox;
        }
        }
    }

    // The first key bound to a keybinds action ("" if none).
    std::string FirstKey(const char* action)
    {
        for (int i = 0; i < dtr::keybinds::kActionCount; i++)
        {
            if (std::strcmp(action, dtr::keybinds::kActions[i].id))
                continue;
            std::string keys = dtr::options::KeyBinding(i);
            std::string first = keys.substr(0, keys.find(','));
            size_t a = first.find_first_not_of(" \t"), z = first.find_last_not_of(" \t");
            first = a == std::string::npos ? std::string() : first.substr(a, z - a + 1);
            return first == "NONE" ? std::string() : first;
        }
        return {};
    }

    // Whether a mouse button's binding presses this pad button. ATTACK and AIM go by what the
    // player is doing (input.cpp); as Shadow they are other buttons than as Jack.
    bool Presses(const std::string& binding, const std::string& pad)
    {
        const bool dog = dtr::player::AsDog();
        if (binding == "ATTACK")
            return dog ? pad == "A" : pad == "Y" || pad == "RT";
        if (binding == "AIM")
            return dog ? pad == "LT" : pad == "LT" || pad == "B";
        return binding == pad;
    }

    // What a pad button is bound to on the keyboard / mouse: a mouse button
    // (with mouse aim on) first, otherwise the first key. False if neither.
    bool KeyboardLabel(dtr::prompt_art::Symbol sym, dtr::prompt_art::Label& label)
    {
        using dtr::prompt_art::Symbol;
        const char* pad = nullptr;
        switch (sym)
        {
        case Symbol::Cross: pad = "A"; break;
        case Symbol::Circle: pad = "B"; break;
        case Symbol::Square: pad = "X"; break;
        case Symbol::Triangle: pad = "Y"; break;
        case Symbol::L1: pad = "LB"; break;
        case Symbol::R1: pad = "RB"; break;
        case Symbol::L2: pad = "LT"; break;
        case Symbol::R2: pad = "RT"; break;
        case Symbol::Start: pad = "START"; break;
        case Symbol::Back: pad = "BACK"; break;
        case Symbol::LPress: pad = "LTHUMB"; break;
        case Symbol::RPress: pad = "RTHUMB"; break;
        case Symbol::Up: pad = "DPAD_UP"; break;
        case Symbol::Down: pad = "DPAD_DOWN"; break;
        case Symbol::Left: pad = "DPAD_LEFT"; break;
        case Symbol::Right: pad = "DPAD_RIGHT"; break;
        case Symbol::LStick:   // moving: the movement keys
            label.kind = dtr::prompt_art::Label::Kind::Text;
            label.text = dtr::prompt_art::ShortKeyName(FirstKey("move_up")) + dtr::prompt_art::ShortKeyName(FirstKey("move_left")) +
                         dtr::prompt_art::ShortKeyName(FirstKey("move_down")) + dtr::prompt_art::ShortKeyName(FirstKey("move_right"));
            if (label.text.size() > 4)
                label.text = "MOVE";
            return true;
        case Symbol::RStick:   // looking: the mouse
            if (!dtr::options::MouseAim())
                return false;
            label.kind = dtr::prompt_art::Label::Kind::Mouse;
            label.mouseButton = -1;
            return true;
        default: return false;
        }
        if (dtr::options::MouseAim())
            for (int b = 0; b < 5; b++)
                if (Presses(dtr::options::MouseBinding(b), std::strncmp(pad, "DPAD_", 5) == 0 ? pad + 5 : pad))
                {
                    if (b < 3)
                    {
                        label.kind = dtr::prompt_art::Label::Kind::Mouse;
                        label.mouseButton = b;
                    }
                    else
                    {
                        label.kind = dtr::prompt_art::Label::Kind::Text;
                        label.text = b == 3 ? "M4" : "M5";
                    }
                    return true;
                }
        std::string id = pad;
        for (auto& c : id)
            c = char(std::tolower(static_cast<unsigned char>(c)));
        std::string first = FirstKey(id.c_str());
        if (first.empty())
            return false;
        label.kind = dtr::prompt_art::Label::Kind::Text;
        label.text = dtr::prompt_art::ShortKeyName(first);
        return true;
    }

    uint64_t Hash(const uint8_t* p, size_t n)
    {
        uint64_t h = 0xcbf29ce484222325ull;
        for (size_t i = 0; i < n; i++)
            h = (h ^ p[i]) * 1099511628211ull;
        return h;
    }

    // What a pad button is on the keyboard / mouse.
    bool IconKey(const char* id, dtr::prompt_art::Label& label)
    {
        using dtr::prompt_art::Symbol;
        static const struct { const char* id; Symbol sym; } kPad[] = {
            { "A", Symbol::Cross }, { "B", Symbol::Circle }, { "X", Symbol::Square }, { "Y", Symbol::Triangle },
            { "LB", Symbol::L1 }, { "RB", Symbol::R1 }, { "LT", Symbol::L2 }, { "RT", Symbol::R2 },
            { "LTHUMB", Symbol::LPress }, { "RTHUMB", Symbol::RPress },
            { "START", Symbol::Start }, { "BACK", Symbol::Back }, { "DPAD_UP", Symbol::Up }, { "DPAD_DOWN", Symbol::Down },
            { "DPAD_LEFT", Symbol::Left }, { "DPAD_RIGHT", Symbol::Right }, { "MOVE", Symbol::LStick }, { "LOOK", Symbol::RStick },
        };
        for (auto& p : kPad)
            if (!std::strcmp(p.id, id))
                return KeyboardLabel(p.sym, label);
        if (!std::strncmp(id, "MOVE_", 5))   // one way only
        {
            std::string action = id;
            for (auto& c : action)
                c = char(std::tolower(static_cast<unsigned char>(c)));
            label.kind = dtr::prompt_art::Label::Kind::Text;
            label.text = dtr::prompt_art::ShortKeyName(FirstKey(action.c_str()));
            return !label.text.empty();
        }
        return false;
    }

    // What Start is called ("Press START").
    std::string StartName()
    {
        const Art art = WantedArt();
        if (art != Art::Keyboard)
            return art == Art::PlayStation ? "OPTIONS" : "START";
        dtr::prompt_art::Label l;
        if (!IconKey("START", l))
            return "START";
        if (l.kind == dtr::prompt_art::Label::Kind::Mouse)
            return "MOUSE " + std::to_string(l.mouseButton + 1);
        // The pictures' short names in full.
        static const struct { const char *shown, *full; } kFull[] = {
            { "ENT", "ENTER" }, { "SPC", "SPACE" }, { "SHFT", "SHIFT" }, { "BKSP", "BACKSPACE" }, { "DEL", "DELETE" }, { "INS", "INSERT" },
            { "CAPS", "CAPS LOCK" }, { "PGUP", "PAGE UP" }, { "PGDN", "PAGE DOWN" }, { "ESCA", "ESC" }, { "<", "LEFT" }, { ">", "RIGHT" }, { "^", "UP" }, { "v", "DOWN" },
        };
        for (auto& f : kFull)
            if (l.text == f.shown)
                return f.full;
        return l.text;
    }

    std::string KeyboardSignature()
    {
        std::string sig = std::to_string(dtr::options::KeyBindingsVersion()) + (dtr::options::MouseAim() ? "m" : "-");
        sig += dtr::player::AsDog() ? "d" : "j";
        for (int b = 0; b < 5; b++)
            sig += "," + dtr::options::MouseBinding(b);
        return sig;
    }

    constexpr uint32_t kDxt3 = 19;
    bool Covers(const xenos::TextureFetch& t)
    {
        return uint32_t(t.format) == kDxt3 && t.width >= 32 && t.width <= 128 && t.height >= 32 && t.height <= 128 && t.depth == 1 &&
               t.dimension == xenos::Dimension::D2;
    }
    uint64_t Key(const xenos::TextureFetch& t, const gpu::texturedumper::Level& top)
    {
        const size_t row = size_t(t.width / 4) * 16, rows = t.height / 4;
        if (top.pitch < row || top.px.size() < top.pitch * (rows - 1) + row)
            return 0;
        std::vector<uint8_t> blocks;
        for (size_t y = 0; y < rows; y++)
            blocks.insert(blocks.end(), top.px.begin() + y * top.pitch, top.px.begin() + y * top.pitch + row);
        const uint64_t hash = Hash(blocks.data(), blocks.size());
        static const bool s_show = std::getenv("DTRX_ICONS") != nullptr;
        if (s_show)
            Log("Picture: %ux%u %016llX %s", t.width, t.height, (unsigned long long)hash, icons::Find(t.width, t.height, hash) ? "a button" : "");
        return icons::Find(t.width, t.height, hash) ? hash : 0;
    }
    bool Take(uint64_t key, gpu::texturedumper::Image& out)
    {
        const icons::Button* button = nullptr;
        for (auto& b : icons::kButtons)
            if (b.hash == key)
                button = &b;
        if (!button)
            return false;
        const Art art = WantedArt();
        const auto style = art == Art::Xbox ? icons::Style::Xbox : art == Art::PlayStation ? icons::Style::PlayStation : icons::Style::Keyboard;
        icons::Canvas c = icons::Draw(*button, style, 4, IconKey);
        if (c.px.empty())
            return false;
        out.format = DXGI_FORMAT_R8G8B8A8_UNORM;
        out.width = uint32_t(c.w), out.height = uint32_t(c.h);
        out.levels.assign(1, { std::move(c.px), uint32_t(c.w) * 4 });
        for (uint32_t w = out.width, h = out.height; w > 8 && h > 8; w /= 2, h /= 2)   // smaller ones, for a smaller picture
        {
            const auto& from = out.levels.back().px;
            std::vector<uint8_t> px(size_t(w / 2) * (h / 2) * 4);
            for (uint32_t y = 0; y < h / 2; y++)
                for (uint32_t x = 0; x < w / 2; x++)
                {
                    uint32_t sum[4] = {}, weight = 0;
                    for (uint32_t k = 0; k < 4; k++)
                    {
                        const uint8_t* p = &from[(size_t(y * 2 + k / 2) * w + x * 2 + k % 2) * 4];
                        for (int i = 0; i < 3; i++)
                            sum[i] += p[i] * p[3];
                        weight += p[3];
                    }
                    uint8_t* to = &px[(size_t(y) * (w / 2) + x) * 4];
                    for (int i = 0; i < 3; i++)
                        to[i] = weight ? uint8_t(sum[i] / weight) : from[(size_t(y * 2) * w + x * 2) * 4 + i];
                    to[3] = uint8_t(weight / 4);
                }
            out.levels.push_back({ std::move(px), w / 2 * 4 });
        }
        static const char* kArt[] = { "A B X Y", "PlayStation", "keyboard / mouse" };
        Log("Prompts: %s - %s", button->pad, kArt[int(art)]);
        return true;
    }
}

namespace prompts
{
    void Init()
    {
        if (!std::getenv("DTR_NO_PROMPTS"))
            gpu::texturedumper::g_own = { Covers, Key, Take };
    }

    // Each frame: twice a second, whether the pictures should change - the option, the controller plugged in or a key
    // binding. They change at once.
    void OnFrame()
    {
        static int s_frames = 0;
        if (++s_frames % 30)
            return;
        static std::string s_was;
        const Art art = WantedArt();
        const std::string now = std::to_string(int(art)) + (art == Art::Keyboard ? KeyboardSignature() : "");
        if (s_was == now)
            return;
        if (!s_was.empty())
            renderer::RecheckTextures();
        s_was = now;
        words::SetStart(kernel::g_base, StartName());
    }
}

namespace renderer { void RecheckTextures() { gpu::texturedumper::g_own_revision++; } }
}
