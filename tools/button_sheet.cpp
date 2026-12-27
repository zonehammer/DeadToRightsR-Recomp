// Draws every button picture on one sheet, without the game (a raw RGBA file):
//   clang++ -std=c++20 -O2 -I runtime/src tools/button_sheet.cpp -o button_sheet && button_sheet out.rgba
#include "dtr_prompt_icons.h"

using namespace dtr::icons;

int main(int argc, char** argv)
{
    static const struct { uint64_t hash; uint32_t w, h; } kAll[] = {
        { 0x758D16BCF27AEBD7ull, 64, 64 },  { 0xE907E7B2220CA146ull, 64, 64 },  { 0x7A2F3D5B7EA05DEBull, 64, 64 },  { 0x9BCF40E783552CFDull, 64, 64 },
        { 0x9CD007B6C830DF6Bull, 64, 64 },  { 0x147970DC9EEEE00Eull, 128, 64 }, { 0xC1B8D0621EF82983ull, 64, 128 }, { 0xE0136A39BD5482C0ull, 64, 128 },
    };
    constexpr int W = 2000, H = 1360, kScale = 3;
    std::vector<uint8_t> out(size_t(W) * H * 4);
    auto put = [&](const Canvas& c, int x0, int y0) {
        for (int y = 0; y < c.h && y0 + y < H; y++)
            for (int x = 0; x < c.w && x0 + x < W; x++)
                std::memcpy(&out[(size_t(y0 + y) * W + x0 + x) * 4], &c.px[(size_t(y) * c.w + x) * 4], 4);
    };
    auto keys = [](const char* pad, Label& l) {
        static const struct { const char *pad, *text; int mouse; } k[] = {
            { "A", "SPC", 0 }, { "B", "E", 0 }, { "X", nullptr, 0 }, { "Y", nullptr, 1 }, { "DPAD_DOWN", "v", 0 }, { "LB", "SHFT", 0 }, { "LT", "Q", 0 }, { "RT", nullptr, 2 } };
        for (auto& e : k)
            if (!std::strcmp(e.pad, pad))
            {
                l.kind = e.text ? Label::Kind::Text : Label::Kind::Mouse;
                l.text = e.text ? e.text : "";
                l.mouseButton = e.mouse;
                return true;
            }
        return false;
    };
    for (int st = 0; st < 3; st++)
    {
        int x = 0;
        for (auto& b : kAll)
        {
            put(Draw(*Find(b.w, b.h, b.hash), Style(st), kScale, keys), x, st * 400);
            x += b.w * kScale + 8;
        }
    }
    int x = 0;
    for (const char* n : { "A", "B", "X", "O", "LB", "RB", "L1", "R1", "F1", "ESC" })
        for (int h : { 28, 56 })
        {
            const Canvas c = ForMenu(n, h);
            put(c, x, 1230);
            x += c.w + 8;
        }
    FILE* f = std::fopen(argc > 1 ? argv[1] : "sheet.rgba", "wb");
    std::fwrite(out.data(), 1, out.size(), f);
    std::fclose(f);
}
