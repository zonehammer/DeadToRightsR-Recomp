// The editor: a page of the launcher (Customise > DTR and his sword) that shows DTR, young DTR
// and the sword in 3D, to colour, paint on and put pictures on. wardrobe.h says what there is and
// saves it, easel.h paints and draws, gamefile.h reads the game's files. The page is that of our
// Blades of Time recomp.
#pragma once

#include "menu_ui.h"
#include "pad.h"
#include "wardrobe.h"

#include <commdlg.h>
#include <wincodec.h>

namespace dtr::customise
{
    using namespace dtr::custom;
    using ui::Data;
    using ui::K;
    using ui::Kind;

    // The controls' ids, clear of the launcher's own.
    enum : int { kThing = 700, kPart, kTint, kStrength, kBright, kTool, kPaint, kSize, kBoth, kUndo, kPicture, kBack, kAgain, kRemove, kSave, kView };
    enum Tool { kBrush, kRub, kThrow };

    struct State
    {
        HWND window = nullptr, view = nullptr;
        fs::path disc;                           // the extracted disc
        std::function<void()> closed;
        std::vector<HWND> hidden, rows;
        Wardrobe wardrobe;
        Disc files;
        int thing = 0, part = 0;
        std::vector<std::string> keys, textures; // of the thing's parts and sheets
        Easel easel;
        bool loaded = false, dirty = false;
        Colour colour{ 170, 30, 24 };
        Picture picture;                         // to put on
        // The view.
        Picture drawn;
        int more = 1;                            // drawn this many times larger
        bool stale = true, painting = false, turning = false, inside = false;
        POINT last{};
        Vec home;                                // the camera's middle at no zoom
        WPARAM padEnter = 0;
    };
    inline State s;
    inline bool IsOpen() { return s.view != nullptr; }
    inline HWND Item(int id) { return GetDlgItem(s.window, id); }
    inline int Value(int id) { return Data(Item(id))->value; }
    inline void SetValue(int id, int v)
    {
        Data(Item(id))->value = v;
        InvalidateRect(Item(id), nullptr, FALSE);
    }
    inline int Say(const std::wstring& text, UINT type) { return MessageBoxW(s.window, text.c_str(), L"DTR and his sword", type); }
    inline Look& LookNow() { return s.easel.looks[size_t(s.part)]; }

    // ---- Keeping the page up to date ----
    inline void Redraw()
    {
        s.stale = true;
        InvalidateRect(s.view, nullptr, FALSE);
    }
    inline COLORREF Ref(Colour c) { return RGB(c.r, c.g, c.b); }
    inline void ShowState()
    {
        if (s.loaded)
        {
            Data(Item(kTint))->swatch = long(Ref(LookNow().tint));
            SetValue(kStrength, LookNow().strength);
            SetValue(kBright, LookNow().brightness);
        }
        Data(Item(kPaint))->swatch = long(Ref(s.colour));
        for (int id : { kTint, kPaint })
            InvalidateRect(Item(id), nullptr, FALSE);
        EnableWindow(Item(kUndo), s.easel.CanUndo());
        EnableWindow(Item(kSave), s.loaded);
    }
    inline void Changed()
    {
        s.dirty = true;
        s.easel.Refresh();
        ShowState();
        Redraw();
    }
    // What is on the easel goes to the wardrobe: other things may wear the same hair.
    inline void Keep()
    {
        if (!s.loaded)
            return;
        for (size_t i = 0; i < s.keys.size(); i++)
            s.wardrobe.looks[s.keys[i]] = s.easel.looks[i];
        for (size_t i = 0; i < s.textures.size(); i++)
            if (!s.textures[i].empty())
                s.wardrobe.paint[s.textures[i]] = s.easel.sheets[i].paint;
    }
    inline bool MayLeave()
    {
        return !s.dirty || Say(L"There are changes you haven't saved.\n\nLeave without saving?", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES;
    }
    inline void Show(int pick)
    {
        const Thing& t = Things()[size_t(s.thing = std::clamp(pick, 0, int(Things().size()) - 1))];
        SetCursor(LoadCursorW(nullptr, IDC_WAIT));
        s.part = 0;
        s.keys.clear();
        std::vector<Part> parts;
        std::vector<Sheet> sheets;
        std::vector<Look> looks;
        for (const Choice& c : t.parts)
            s.keys.push_back(c.key), looks.push_back(s.wardrobe.looks[c.key]);
        s.loaded = LoadThing(s.files, s.thing, s.wardrobe, s.keys, looks, parts, sheets, s.textures);
        if (s.loaded)
        {
            s.easel.looks = std::move(looks);
            s.easel.camera = {};
            if (t.weapon)
                s.easel.camera.yaw = -0.2f;
            s.easel.Show(std::move(parts), std::move(sheets), !t.weapon);
            s.home = s.easel.camera.centre;
        }
        else
            s.textures.clear();
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        SetValue(kThing, s.thing);
        auto& names = Data(Item(kPart))->items;
        names.clear();
        for (const Choice& c : t.parts)
            names.push_back(c.name);
        SetValue(kPart, 0);
        ShowState();
        Redraw();
    }

    // ---- Choosing ----
    inline bool PickColour(int row, Colour& c)
    {
        static const struct { const wchar_t* name; Colour c; } kColours[] = {
            { L"Blood red", { 170, 20, 18 } }, { L"Orange", { 236, 110, 20 } }, { L"Gold", { 226, 172, 44 } }, { L"Blonde", { 236, 206, 140 } },
            { L"Brown", { 110, 68, 38 } }, { L"Black", { 24, 22, 24 } }, { L"Grey", { 124, 124, 128 } }, { L"White", { 248, 248, 248 } },
            { L"Green", { 60, 150, 60 } }, { L"Jade", { 40, 170, 140 } }, { L"Ice blue", { 130, 206, 240 } }, { L"Blue", { 38, 84, 214 } },
            { L"Purple", { 118, 48, 176 } }, { L"Pink", { 240, 104, 168 } },
        };
        std::vector<ui::MenuItem> items;
        int id = 1;
        for (auto& k : kColours)
            items.push_back({ id++, k.name, k.c.r == c.r && k.c.g == c.g && k.c.b == c.b });
        items.push_back({ 0, L"", false });
        items.push_back({ 100, L"Any colour...", false });
        const int pick = ui::PickFrom(s.window, items, ui::BelowValue(Item(row)), TPM_LEFTALIGN);
        if (pick >= 1 && pick < id)
        {
            c = kColours[pick - 1].c;
            return true;
        }
        if (pick != 100)
            return false;
        static COLORREF own[16] = {};
        CHOOSECOLORW cc{};
        cc.lStructSize = sizeof(cc);
        cc.hwndOwner = s.window;
        cc.rgbResult = Ref(c);
        cc.lpCustColors = own;
        cc.Flags = CC_FULLOPEN | CC_RGBINIT;
        if (!ChooseColorW(&cc))
            return false;
        c = { GetRValue(cc.rgbResult), GetGValue(cc.rgbResult), GetBValue(cc.rgbResult) };
        return true;
    }
    // Any picture Windows can read, at most 1024 pixels a side.
    inline Picture LoadPicture(const wchar_t* file)
    {
        Picture out;
        IWICImagingFactory* wic = nullptr;
        IWICBitmapDecoder* decoder = nullptr;
        IWICBitmapFrameDecode* frame = nullptr;
        IWICBitmapScaler* scaler = nullptr;
        IWICFormatConverter* rgba = nullptr;
        UINT w = 0, h = 0;
        if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) &&
            SUCCEEDED(wic->CreateDecoderFromFilename(file, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) &&
            SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(frame->GetSize(&w, &h)) && w && h)
        {
            const double k = std::min(1.0, 1024.0 / std::max(w, h));
            const UINT tw = std::max(1u, UINT(w * k)), th = std::max(1u, UINT(h * k));
            if (SUCCEEDED(wic->CreateFormatConverter(&rgba)) &&
                SUCCEEDED(rgba->Initialize(frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) &&
                SUCCEEDED(wic->CreateBitmapScaler(&scaler)) && SUCCEEDED(scaler->Initialize(rgba, tw, th, WICBitmapInterpolationModeFant)))
            {
                Picture p{ int(tw), int(th) };
                if (SUCCEEDED(scaler->CopyPixels(nullptr, tw * 4, UINT(p.rgba.size()), p.rgba.data())))
                    out = std::move(p);
                WICPixelFormatGUID is{};   // the scaler may turn it into blue, green, red
                if (SUCCEEDED(scaler->GetPixelFormat(&is)) && is != GUID_WICPixelFormat32bppRGBA)
                    for (size_t i = 0; i + 3 < out.rgba.size(); i += 4)
                        std::swap(out.rgba[i], out.rgba[i + 2]);
            }
        }
        for (IUnknown* u : std::initializer_list<IUnknown*>{ scaler, rgba, frame, decoder, wic })
            if (u)
                u->Release();
        return out;
    }
    inline bool ChoosePicture()
    {
        wchar_t file[MAX_PATH] = {};
        OPENFILENAMEW ofn{ sizeof(ofn) };
        ofn.hwndOwner = s.window;
        ofn.lpstrFilter = L"Pictures (*.png, *.jpg, *.bmp, *.gif)\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.webp\0All files\0*.*\0";
        ofn.lpstrFile = file;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrTitle = L"A picture to put on (a PNG with a see-through background works best)";
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&ofn))
            return false;
        Picture p = LoadPicture(file);
        if (!p)
        {
            Say(L"That picture couldn't be opened.", MB_ICONWARNING);
            return false;
        }
        s.picture = std::move(p);
        SetValue(kTool, kThrow);
        Redraw();
        return true;
    }

    // ---- Saving ----
    inline void Save()
    {
        if (!s.loaded)
            return;
        Keep();
        SetCursor(LoadCursorW(nullptr, IDC_WAIT));
        const std::string wrong = s.wardrobe.Save(s.files, [](int done, int all) {
            SetWindowTextW(ui::s_help, (L"Saving... " + std::to_wstring(done * 100 / std::max(1, all)) + L"%").c_str());
            UpdateWindow(ui::s_help);
        });
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        SetWindowTextW(ui::s_help, ui::s_sectionHelp.c_str());
        if (!wrong.empty())
        {
            Say(L"It couldn't all be saved: " + std::wstring(wrong.begin(), wrong.end()) + L". Is the disk full, or the game running?", MB_ICONWARNING);
            return;
        }
        s.dirty = false;
        Say(L"Saved.\n\nStart the game (or restart it) to see it.", MB_ICONINFORMATION);
    }
    inline void StartOver()   // only what is shown
    {
        if (!s.loaded || Say(L"Take all colours and paint off what is shown here?", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
            return;
        s.easel.Begin();
        s.easel.ClearPaint();
        for (Look& l : s.easel.looks)
            l = {};
        Changed();
    }
    inline void Remove()
    {
        if (Say(L"Put everything back as it is in the game?\n\nAll your colours and paint, for DTR, young DTR and the sword, are deleted.", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
            return;
        s.wardrobe.Remove();
        s.dirty = false;
        Show(s.thing);
    }

    // ---- The view ----
    inline float Radius() { return (0.002f + 0.0014f * float(Value(kSize))) / s.easel.camera.zoom; }   // of the brush, in the model's size: finer the closer you look
    inline float PictureWide() { return Radius() * 5 * s.easel.camera.size * s.easel.camera.Scale(); }   // in drawn pixels
    inline float Clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
    inline void PaintView(HWND h, HDC dc)
    {
        RECT r;
        GetClientRect(h, &r);
        ui::Canvas c(r.right, r.bottom);
        RECT at = r;
        MapWindowPoints(h, s.window, reinterpret_cast<POINT*>(&at), 2);
        if (ui::s_wall)
            c.Copy(*ui::s_wall, at.left, at.top);
        c.Rect(0, 0, float(c.w), float(c.h), ui::kBlack, 0.45f);
        if (!s.loaded)
        {
            ui::Text(c, { 28 }, c.w * 0.5f, c.h * 0.5f - 20 * ui::s_k, c.w - 20 * ui::s_k, ui::kBone, L"The game's files for this aren't there.", TA_CENTER);
            ui::Text(c, { 24 }, c.w * 0.5f, c.h * 0.5f + 20 * ui::s_k, c.w - 20 * ui::s_k, ui::kSilver, L"Set the game up first.", TA_CENTER);
            c.Finish();
            BitBlt(dc, 0, 0, c.w, c.h, c.dc, 0, 0, SRCCOPY);
            return;
        }
        if (s.stale)
        {
            // Twice the size for smooth edges, but not while it moves.
            s.more = s.painting || s.turning ? 1 : 2;
            s.easel.camera.w = c.w * s.more, s.easel.camera.h = c.h * s.more;
            s.easel.Draw(s.drawn);
            s.stale = false;
        }
        c.Finish();
        const int more = s.more;
        for (int y = 0; y < c.h; y++)
            for (int x = 0; x < c.w; x++)
            {
                int sum[4] = {};
                for (int j = 0; j < more; j++)
                    for (int i = 0; i < more; i++)
                    {
                        const uint8_t* p = s.drawn.At(x * more + i, y * more + j);
                        if (p[3])
                            sum[0] += p[0], sum[1] += p[1], sum[2] += p[2], sum[3]++;
                    }
                // Close up it is larger than the view: it fades at the edges.
                const float edge = std::min(1.0f, float(std::min({ x, y, c.w - 1 - x, c.h - 1 - y }) + 1) / (24 * ui::s_k));
                if (sum[3])
                    c.Blend(x, y, RGB(sum[0] / sum[3], sum[1] / sum[3], sum[2] / sum[3]), edge * float(sum[3]) / float(more * more));
            }
        // Where the paint will go.
        if (s.inside && !s.turning)
        {
            const int tool = Value(kTool);
            if (tool == kThrow && s.picture)
            {
                const float wide = PictureWide() / float(more), tall = wide * float(s.picture.h) / float(s.picture.w);
                const float x0 = float(s.last.x) - wide / 2, y0 = float(s.last.y) - tall / 2;
                for (int y = std::max(0, int(y0)); y < std::min(c.h, int(y0 + tall)); y++)
                    for (int x = std::max(0, int(x0)); x < std::min(c.w, int(x0 + wide)); x++)
                    {
                        const int u = std::clamp(int((float(x) + 0.5f - x0) / wide * float(s.picture.w)), 0, s.picture.w - 1);
                        const int v = std::clamp(int((float(y) + 0.5f - y0) / tall * float(s.picture.h)), 0, s.picture.h - 1);
                        const uint8_t* p = s.picture.At(u, v);
                        c.Blend(x, y, RGB(p[0], p[1], p[2]), p[3] / 255.0f * 0.65f);
                    }
            }
            else if (tool != kThrow)
            {
                const float ring = std::max(2.0f, Radius() * s.easel.camera.size * s.easel.camera.Scale() / float(more));
                const COLORREF ink = tool == kRub ? RGB(255, 255, 255) : Ref(s.colour);
                for (int y = int(float(s.last.y) - ring - 3); y <= int(float(s.last.y) + ring + 3); y++)
                    for (int x = int(float(s.last.x) - ring - 3); x <= int(float(s.last.x) + ring + 3); x++)
                    {
                        const float d = std::abs(std::hypot(float(x - s.last.x), float(y - s.last.y)) - ring);
                        c.Blend(x, y, RGB(0, 0, 0), Clamp01(2.4f - d) * 0.8f);
                        c.Blend(x, y, ink, Clamp01(1.4f - d));
                    }
            }
        }
        BitBlt(dc, 0, 0, c.w, c.h, c.dc, 0, 0, SRCCOPY);
    }
    inline void Turn(float yaw, float pitch)
    {
        s.easel.camera.yaw += yaw;
        s.easel.camera.pitch = std::clamp(s.easel.camera.pitch + pitch, -1.4f, 1.4f);
        Redraw();
    }
    inline void Wheel(int delta, POINT screen)   // closer to what is under the mouse
    {
        if (!s.loaded || s.painting)
            return;
        ScreenToClient(s.view, &screen);
        RECT r;
        GetClientRect(s.view, &r);
        if (!PtInRect(&r, screen))
            screen = { r.right / 2, r.bottom / 2 };
        Camera& cam = s.easel.camera;
        const Vec at{ float(screen.x * s.more), float(screen.y * s.more), 0 }, before = cam.Unproject(at);
        cam.zoom = std::clamp(cam.zoom * std::pow(1.2f, float(delta) / 120.0f), 1.0f, 14.0f);
        const Vec after = cam.Unproject(at);
        if (cam.zoom <= 1.001f)
            cam.zoom = 1, cam.centre = s.home;
        else
            cam.centre = { cam.centre.x + before.x - after.x, cam.centre.y + before.y - after.y, cam.centre.z + before.z - after.z };
        Redraw();
    }
    inline LRESULT CALLBACK ViewProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
    {
        const POINT at{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        auto colours = [&] {
            s.dirty = true;
            s.easel.RefreshPainted();
            Redraw();
        };
        switch (msg)
        {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            PaintView(h, dc);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_GETDLGCODE: return DLGC_WANTARROWS | DLGC_WANTCHARS;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDOWN:
        {
            SetFocus(h);
            s.last = at, s.inside = true;
            if (!s.loaded || s.painting || s.turning)
                return 0;
            Vec hit;
            const float x = (float(at.x) + 0.5f) * float(s.more), y = (float(at.y) + 0.5f) * float(s.more);
            if (msg == WM_RBUTTONDOWN || !s.easel.Hit(x, y, hit))
                s.turning = true;
            else if (Value(kTool) == kThrow)
            {
                if (!s.picture && !ChoosePicture())
                    return 0;
                s.easel.Begin();
                s.easel.Throw(s.picture, x, y, PictureWide(), Value(kBoth) != 0);
                colours();
                ShowState();
                return 0;
            }
            else
            {
                s.painting = true;
                s.easel.Begin();
                s.easel.Dab(hit, Radius(), s.colour, Value(kTool) == kRub, Value(kBoth) != 0);
                colours();
            }
            SetCapture(h);
            return 0;
        }
        case WM_MOUSEMOVE:
        {
            if (!s.inside)
            {
                TRACKMOUSEEVENT t{ sizeof(t), TME_LEAVE, h, 0 };
                TrackMouseEvent(&t);
                s.inside = true;
            }
            const POINT before = s.last;
            s.last = at;
            if (s.painting)
            {
                const float m = float(s.more);
                s.easel.Stroke((float(before.x) + 0.5f) * m, (float(before.y) + 0.5f) * m, (float(at.x) + 0.5f) * m, (float(at.y) + 0.5f) * m, Radius(), s.colour,
                               Value(kTool) == kRub, Value(kBoth) != 0);
                colours();
            }
            else if (s.turning)
                Turn(float(at.x - before.x) * 0.010f, float(at.y - before.y) * 0.008f);
            else
                InvalidateRect(h, nullptr, FALSE);   // only the ring moves
            UpdateWindow(h);
            return 0;
        }
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
            if (s.painting || s.turning)
                ReleaseCapture();
            return 0;
        case WM_CAPTURECHANGED:
            if (s.painting || s.turning)
            {
                s.painting = s.turning = false;
                ShowState();
                Redraw();
            }
            return 0;
        case WM_MOUSELEAVE:
            s.inside = false;
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_KEYDOWN:
            if (wp == VK_LEFT || wp == VK_RIGHT)
                Turn(wp == VK_LEFT ? -0.15f : 0.15f, 0);
            else if (wp == VK_UP || wp == VK_DOWN)
                Turn(0, wp == VK_UP ? -0.12f : 0.12f);
            else if (wp == 'Z' && GetKeyState(VK_CONTROL) < 0 && !s.painting)
                PostMessageW(s.window, WM_COMMAND, kUndo, 0);
            return 0;
        }
        return DefWindowProcW(h, msg, wp, lp);
    }

    // ---- The page ----
    inline void Close()
    {
        if (!IsOpen())
            return;
        ui::Light(nullptr);
        launcher_pad::s_host.tabEnter = s.padEnter;
        for (HWND h : s.rows)
            DestroyWindow(h);
        for (HWND h : s.hidden)
            ShowWindow(h, SW_SHOW);
        const std::function<void()> closed = s.closed;
        s = {};
        if (closed)
            closed();
    }
    // disc: the extracted disc, or empty; hdd: where what the player makes is kept.
    // closed: puts the launcher's own page back.
    inline void Open(HWND window, const fs::path& disc, const fs::path& hdd, std::function<void()> closed, int thing = 0)
    {
        if (IsOpen())
            return;
        const HINSTANCE instance = GetModuleHandleW(nullptr);
        static bool registered = false;
        if (!registered)
        {
            WNDCLASSEXW wc{ sizeof(wc) };
            wc.style = CS_DBLCLKS;
            wc.lpfnWndProc = ViewProc;
            wc.hInstance = instance;
            wc.hCursor = LoadCursorW(nullptr, IDC_CROSS);
            wc.lpszClassName = L"DTRCustomiseView";
            RegisterClassExW(&wc);
            registered = true;
        }
        s = {};
        s.window = window, s.disc = disc, s.closed = std::move(closed);
        s.wardrobe = Wardrobe(hdd / "customise");
        s.wardrobe.Load();
        s.files = Disc(disc);
        for (HWND h = GetWindow(window, GW_CHILD); h; h = GetWindow(h, GW_HWNDNEXT))
            if (h != ui::s_help && (GetWindowLongW(h, GWL_STYLE) & WS_VISIBLE))
                s.hidden.push_back(h);
        for (HWND h : s.hidden)
            ShowWindow(h, SW_HIDE);
        ui::PaintSection(L"Customise", L"");   // no lettering behind the model
        s.view = CreateWindowExW(0, L"DTRCustomiseView", L"", WS_CHILD | WS_VISIBLE, K(40), K(212), K(724), K(740), window,
                                 reinterpret_cast<HMENU>(intptr_t(kView)), instance, nullptr);
        s.rows.push_back(s.view);

        constexpr float kPitch = ui::kPanelH / 11, kX = ui::kPanelX, kW = ui::kRowW;   // in the box, beside the view
        float y = ui::kPanelY;
        auto row = [&](Kind kind, int id, const wchar_t* label, const wchar_t* help) {
            HWND h = ui::Make(window, kind, id, label, kX, y, kW, kPitch, help);
            y += kPitch;
            s.rows.push_back(h);
            return Data(h);
        };
        auto slider = [&](int id, const wchar_t* label, int lo, int hi, int v, const wchar_t* help) {
            ui::RowData* d = row(Kind::Slider, id, label, help);
            d->lo = lo, d->hi = hi, d->value = v, d->suffix = L"%";
            return d;
        };
        ui::RowData* what = row(Kind::List, kThing, L"Change", L"What to change. Young DTR is the one in the school chapters; the outer hair is the same for both.");
        for (const Thing& t : Things())
            what->items.push_back(t.name);
        what->changed = [] {
            Keep();
            Show(Value(kThing));
        };
        row(Kind::List, kPart, L"Part to colour", L"What the three rows below are for. The brush paints on everything.")->changed = [] {
            s.part = std::clamp(Value(kPart), 0, int(s.keys.size()) - 1);
            ShowState();
        };
        row(Kind::Button, kTint, L"Its colour", L"Dyes the whole part. Its folds and shadows stay.");
        slider(kStrength, L"Colour strength", 0, 100, 0, L"How much of the colour is used. 0% is as it is in the game.")->changed = [] {
            if (s.loaded)
                LookNow().strength = Value(kStrength), Changed();
        };
        slider(kBright, L"Brightness", 30, 200, 100, L"Makes the whole part darker or lighter.")->changed = [] {
            if (s.loaded)
                LookNow().brightness = Value(kBright), Changed();
        };
        ui::RowData* tool = row(Kind::List, kTool, L"Tool", L"Drag on the model to use it. His arms, legs and locks of hair share pictures in the game: they are painted together.");
        tool->items = { L"Paint", L"Rub paint out", L"Put on a picture" };
        tool->changed = [] {
            if (Value(kTool) == kThrow && !s.picture && !ChoosePicture())
                SetValue(kTool, kBrush);
            Redraw();
        };
        row(Kind::Button, kPaint, L"Paint colour", L"The colour of the brush.");
        slider(kSize, L"Brush / picture size", 1, 100, 22, L"How big the brush is, or the picture you put on.")->changed = [] { Redraw(); };
        row(Kind::Check, kBoth, L"Both sides at once", L"What you paint on one half also goes on the other.");
        row(Kind::Button, kPicture, L"Picture", L"A picture of yours to put on: a crest, a tattoo. A PNG with a see-through background works best.")->button = L"Choose";
        row(Kind::Button, kUndo, L"Undo", L"Takes back the last stroke or picture (Ctrl+Z).")->button = L"Take back";
        s.rows.push_back(ui::Make(window, Kind::Foot, kBack, L"Back", 60, 982, 240, 66, L"Back to the launcher's options."));
        s.rows.push_back(ui::Make(window, Kind::Foot, kAgain, L"Start over", 330, 982, 280, 66, L"Takes the colours and the paint off what is shown."));
        s.rows.push_back(ui::Make(window, Kind::Foot, kRemove, L"Original game", 640, 982, 320, 66, L"Deletes all your colours and paint: everything is as the game has it."));
        s.rows.push_back(ui::Make(window, Kind::Play, kSave, L"Save", 1500, 964, 380, 100, L"Puts your colours and paint in the game."));

        s.padEnter = launcher_pad::s_host.tabEnter;
        launcher_pad::s_host.tabEnter = VK_RETURN;   // A opens the first row, too
        ui::s_sectionHelp = L"Drag on the model to paint. Drag beside it, or with the right button, to turn it. The wheel zooms.";
        ui::s_lit = nullptr;
        SetWindowTextW(ui::s_help, ui::s_sectionHelp.c_str());
        Show(thing);
        SetFocus(Item(kThing));
        RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_ERASE);
    }
    // The window's WM_COMMAND: true if it was for this page.
    inline bool Command(int id)
    {
        if (!IsOpen())
            return false;
        switch (id)
        {
        case kTint:
            if (s.loaded && PickColour(kTint, LookNow().tint))
            {
                if (!LookNow().strength)
                    LookNow().strength = 80;   // or nothing would be seen
                Changed();
            }
            break;
        case kPaint:
            if (PickColour(kPaint, s.colour))
            {
                if (Value(kTool) != kBrush)
                    SetValue(kTool, kBrush);
                ShowState();
                Redraw();
            }
            break;
        case kPicture: ChoosePicture(); break;
        case kUndo:
            if (!s.painting && s.easel.CanUndo())
            {
                s.easel.Undo();
                s.dirty = true;
                ShowState();
                Redraw();
            }
            break;
        case kAgain: StartOver(); break;
        case kRemove: Remove(); break;
        case kSave: Save(); break;
        case kBack:
        case IDCANCEL:
            if (MayLeave())
                Close();
            break;
        }
        return true;   // the launcher's own rows are hidden
    }
}
