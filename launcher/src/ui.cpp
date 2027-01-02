#include "ui.h"
#include "music.h"
#include "res.h"
#include "update.h"

#include <objidl.h>
#include <gdiplus.h>
#include <commctrl.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <dwmapi.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(lib, "dwmapi.lib")

using namespace Gdiplus;

namespace {

// ---------------------------------------------------------------------------
// palette
// ---------------------------------------------------------------------------

const uint32_t kText   = 0xEFF3F7;
const uint32_t kText2  = 0xB9C3CE;
const uint32_t kText3  = 0x8491A0;
const uint32_t kGold   = 0xE8B964;
const uint32_t kOrange = 0xFF7B2E;
const uint32_t kOk     = 0x66D896;
const uint32_t kWarn   = 0xEAC15C;
const uint32_t kErr    = 0xF07C70;

const float kCapH    = 34.0f;    // custom caption bar height (logical)
const float kMargin  = 36.0f;
const float kPanelW  = 304.0f;
const float kContentX = 370.0f;  // kMargin + kPanelW + 30

enum {
    ID_NONE = 0,
    ID_TAB_BASE = 100,          // 100 Jogar, 101 Mods/Dublagem, 102 Configuracoes, 103 Graficos, 104 Atualizacoes
    ID_PLAY = 120,
    ID_EXIT,
    ID_MIN,
    ID_MAX,
    ID_CLOSE,
    ID_MUSIC,
    ID_LOG_OPEN_DIR = 130,
    ID_OPEN_GAMEDIR,
    ID_CHOOSE_GAMEDIR,
    ID_AUTO_GAMEDIR,
    ID_CHOOSE_ELF,
    ID_CLEAR_ELF,
    ID_CHOOSE_KEYS,
    ID_CLEAR_KEYS,
    ID_RES_BASE = 140,          // 140..143
    ID_STEP_DECRYPT = 150,
    ID_STEP_LIFT,
    ID_STEP_BUILD,
    ID_STEP_ALL,
    ID_CANCEL_WORKER,
    ID_GO_TOOLS,
    ID_GO_CONFIG,
    ID_GO_GRAPHICS,
    ID_GO_HOME,
    ID_REFRESH,
    ID_UPDATE_CHECK = 160,
    ID_UPDATE_INSTALL,
    ID_UPDATE_OPEN_RELEASE,
    ID_UPDATE_TOGGLE_AUTO,
    ID_SHADER_OPT = 170,
    ID_SHADER_CLEAR,
    ID_SHADER_TOGGLE_CACHE,
    ID_SHADER_OPEN_DIR,
    ID_SHADER_TIME,
    ID_SHADER_TOGGLE_PRECOMPILE,
    ID_FPS_BASE = 180,          // 180..187 (kFpsPresets)
    ID_PATCH_DOF = 190,
    ID_PATCH_MLAA,
    ID_PATCH_MB,
    ID_VIS_CULL_OFF,
    ID_VIS_CULL_FLIP,
    ID_VIS_FORCE_RGBA8,
    ID_LOG_BOX = 200,
};

enum class BtnStyle { Primary, Secondary, Ghost, Danger, OptionOn, OptionOff };

enum IconKind {
    IcoNone = 0, IcoPlay, IcoGear, IcoWrench, IcoMonitor, IcoPower, IcoPerson,
    IcoFolder, IcoKey, IcoCheck, IcoSync, IcoArrow, IcoDot, IcoMin, IcoMax, IcoRestore, IcoX, IcoMusic,
    IcoDownload
};

struct Hit { int id; RECT r; };

struct UiState {
    AppState* app = nullptr;
    HWND hwnd = nullptr;
    int section = 0;            // 0 Jogar, 1 Mods/Dublagem, 2 Configuracoes, 3 Graficos, 4 Atualizacoes
    int hover = 0;
    int press = 0;
    bool tracking = false;
    bool was_active = false;
    bool maximized = false;
    bool game_minimized = false; // launcher minimized itself to show the game window
    bool game_focused = false;   // already brought the runtime window to the foreground
    float s = 1.0f;
    int log_max_scroll = 0;     // log viewer (Mods/Dublagem output box)
    Bitmap* hero = nullptr;     // optional user-supplied background art
    bool hero_checked = false;
    Bitmap* bg_cache = nullptr; // cached background for the client size
    int bg_w = 0, bg_h = 0;
    float bg_s = 0.0f;
    std::wstring music_path;    // background track found at startup / on toggle
    std::vector<Hit> hits;
};

UiState* g_ui = nullptr;
RECT g_music_hit = { 0, 0, 0, 0 };   // client rect of the caption music toggle (updated on paint)

inline Color Col(uint32_t rgb, BYTE a = 255)
{
    return Color(a, (BYTE)((rgb >> 16) & 0xFF), (BYTE)((rgb >> 8) & 0xFF), (BYTE)(rgb & 0xFF));
}

// ---------------------------------------------------------------------------
// small helpers
// ---------------------------------------------------------------------------

std::vector<std::wstring> SplitLines(const std::wstring& text)
{
    std::vector<std::wstring> lines;
    std::wstring cur;
    for (wchar_t ch : text) {
        if (ch == L'\n') {
            if (!cur.empty() && cur.back() == L'\r') cur.pop_back();
            lines.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(ch);
        }
    }
    if (!cur.empty()) {
        if (cur.back() == L'\r') cur.pop_back();
        lines.push_back(cur);
    }
    return lines;
}

uint32_t LineColor(const std::wstring& l)
{
    if (l.find(L"ERRO") != std::wstring::npos || l.find(L"error") != std::wstring::npos ||
        l.find(L"FAIL") != std::wstring::npos || l.find(L"falhou") != std::wstring::npos)
        return 0xF2A8A0;
    if (l.find(L"AVISO") != std::wstring::npos || l.find(L"warning") != std::wstring::npos ||
        l.find(L"WARN") != std::wstring::npos)
        return 0xEBD79D;
    if (l.find(L"==>") != std::wstring::npos) return 0xEBCB8C;
    return 0x9FAEBC;
}

UINT GetDpiForHwndFallback(HWND hwnd)
{
    using Fn = UINT(WINAPI*)(HWND);
    static Fn fn = (Fn)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    if (fn) { UINT d = fn(hwnd); if (d) return d; }
    HDC dc = GetDC(hwnd);
    UINT d = dc ? (UINT)GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(hwnd, dc);
    return d ? d : 96;
}

UINT GetSystemDpiFallback()
{
    using Fn = UINT(WINAPI*)();
    static Fn fn = (Fn)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForSystem");
    if (fn) { UINT d = fn(); if (d) return d; }
    HDC dc = GetDC(nullptr);
    UINT d = dc ? (UINT)GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(nullptr, dc);
    return d ? d : 96;
}

struct FindGameWindowCtx { DWORD pid; HWND fallback; HWND match; };

BOOL CALLBACK FindGameWindowProc(HWND h, LPARAM lp)
{
    FindGameWindowCtx* c = reinterpret_cast<FindGameWindowCtx*>(lp);
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != c->pid) return TRUE;
    wchar_t cls[64] = {};
    GetClassNameW(h, cls, 64);
    if (wcscmp(cls, L"ps3recomp_d3d12") == 0) { c->match = h; return FALSE; }
    if (!c->fallback && IsWindowVisible(h) && GetWindow(h, GW_OWNER) == nullptr) c->fallback = h;
    return TRUE;
}

// Finds the runtime's top-level window (the D3D12 game window) for a PID.
HWND FindGameWindow(DWORD pid)
{
    if (!pid) return nullptr;
    FindGameWindowCtx c{ pid, nullptr, nullptr };
    EnumWindows(FindGameWindowProc, reinterpret_cast<LPARAM>(&c));
    return c.match ? c.match : c.fallback;
}

std::wstring FindHeroArt(const AppState& a)
{
    static const wchar_t* kNames[] = {
        L"kratos.png", L"kratos.jpg", L"kratos.jpeg", L"kratos.bmp",
        L"hero.png", L"hero.jpg", L"hero.jpeg", L"hero.bmp",
        L"background.png", L"background.jpg", L"background.jpeg", L"background.bmp",
    };
    std::wstring dirs[3] = {
        util::ExeDir(),
        util::Join(util::ExeDir(), L"assets"),
        util::Join(util::Join(a.root, L"launcher"), L"assets"),
    };
    for (const auto& d : dirs) {
        for (const wchar_t* n : kNames) {
            std::wstring p = util::Join(d, n);
            if (util::FileExists(p)) return p;
        }
    }
    return {};
}

// Embedded hero art (RCDATA 102): used when no local kratos/hero/background file exists.
Bitmap* LoadEmbeddedHero()
{
    const void* data = nullptr;
    size_t size = 0;
    if (!res::Find(res::kHeroId, &data, &size) || size == 0 || size > 0xFFFFFFFFull) return nullptr;
    IStream* st = SHCreateMemStream((const BYTE*)data, (UINT)size);
    if (!st) return nullptr;
    Bitmap* bmp = new Bitmap(st, FALSE);
    st->Release();
    if (bmp->GetLastStatus() == Ok && bmp->GetWidth() > 0) return bmp;
    delete bmp;
    return nullptr;
}

// ---------------------------------------------------------------------------
// Canvas: GDI+ drawing in 96-DPI logical units, scaled by `s`
// ---------------------------------------------------------------------------

struct Canvas {
    Graphics& g;
    AppState& app;
    UiState& ui;
    float s;
    float W, H;   // physical client size

    Canvas(Graphics& gr, AppState& a, UiState& u, float scale, int w, int h)
        : g(gr), app(a), ui(u), s(scale), W((float)w), H((float)h) {}

    float LW() const { return W / s; }
    float LH() const { return H / s; }
    RectF R(float x, float y, float w, float h) const { return RectF(x * s, y * s, w * s, h * s); }

    void Reg(int id, float x, float y, float w, float h)
    {
        RECT rc{ (LONG)floorf(x * s), (LONG)floorf(y * s), (LONG)ceilf((x + w) * s), (LONG)ceilf((y + h) * s) };
        ui.hits.push_back({ id, rc });
    }

    static void RoundPath(GraphicsPath& p, const RectF& r, float rad)
    {
        p.Reset();
        float d = rad * 2.0f;
        if (d > r.Width) d = r.Width;
        if (d > r.Height) d = r.Height;
        if (d <= 0.0f) { p.AddRectangle(r); return; }
        p.AddArc(r.X, r.Y, d, d, 180.0f, 90.0f);
        p.AddArc(r.X + r.Width - d, r.Y, d, d, 270.0f, 90.0f);
        p.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0.0f, 90.0f);
        p.AddArc(r.X, r.Y + r.Height - d, d, d, 90.0f, 90.0f);
        p.CloseFigure();
    }

    void Fill(float x, float y, float w, float h, uint32_t rgb, BYTE a = 255)
    {
        SolidBrush b(Col(rgb, a));
        g.FillRectangle(&b, R(x, y, w, h));
    }

    void FillRound(float x, float y, float w, float h, float rad, uint32_t rgb, BYTE a = 255)
    {
        if (w <= 0.0f || h <= 0.0f) return;
        GraphicsPath p;
        RoundPath(p, R(x, y, w, h), rad * s);
        SolidBrush b(Col(rgb, a));
        g.FillPath(&b, &p);
    }

    void StrokeRound(float x, float y, float w, float h, float rad, uint32_t rgb, BYTE a = 255, float lw = 1.0f)
    {
        if (w <= 0.0f || h <= 0.0f) return;
        GraphicsPath p;
        RoundPath(p, R(x, y, w, h), rad * s);
        Pen pen(Col(rgb, a), lw * s);
        g.DrawPath(&pen, &p);
    }

    void Round(float x, float y, float w, float h, float rad, uint32_t rgb, BYTE a = 255)
    {
        FillRound(x, y, w, h, rad, rgb, a);
    }

    void RoundFillStroke(float x, float y, float w, float h, float rad, uint32_t fill, BYTE fa,
                         uint32_t border, BYTE ba, float lw = 1.0f)
    {
        FillRound(x, y, w, h, rad, fill, fa);
        StrokeRound(x, y, w, h, rad, border, ba, lw);
    }

    // Frosted dark panel used by the menu, cards and overlays.
    void Glass(float x, float y, float w, float h, float rad, BYTE fillA = 214, uint32_t rgb = 0x11151B)
    {
        FillRound(x - 2, y + 4, w + 4, h + 4, rad + 2, 0x000000, 70);
        FillRound(x, y + 2, w, h, rad, 0x000000, 80);
        FillRound(x, y, w, h, rad, rgb, fillA);
        // subtle top sheen
        LinearGradientBrush sh(RectF(x * s, y * s, w * s, h * 0.5f * s), Col(0xFFFFFF, 16), Col(0xFFFFFF, 0), LinearGradientModeVertical);
        GraphicsPath p;
        RoundPath(p, R(x, y, w, h), rad * s);
        g.SetClip(&p, CombineModeIntersect);
        g.FillRectangle(&sh, R(x, y, w, h * 0.5f));
        g.ResetClip();
        StrokeRound(x, y, w, h, rad, 0xFFFFFF, 46, 1.0f);
    }

    // Same frosted panel, but fading from dark on the left to clear on the
    // right so the background hero art reads through the right side.
    void GlassH(float x, float y, float w, float h, float rad, BYTE aLeft, BYTE aRight, uint32_t rgb = 0x11151B)
    {
        FillRound(x - 2, y + 4, w + 4, h + 4, rad + 2, 0x000000, 70);
        FillRound(x, y + 2, w, h, rad, 0x000000, 80);
        GraphicsPath p;
        RoundPath(p, R(x, y, w, h), rad * s);
        LinearGradientBrush br(R(x, y, w, h), Col(rgb, aLeft), Col(rgb, aRight), LinearGradientModeHorizontal);
        g.FillPath(&br, &p);
        LinearGradientBrush sh(RectF(x * s, y * s, w * s, h * 0.5f * s), Col(0xFFFFFF, 14), Col(0xFFFFFF, 0), LinearGradientModeVertical);
        g.SetClip(&p, CombineModeIntersect);
        g.FillRectangle(&sh, R(x, y, w, h * 0.5f));
        g.ResetClip();
        StrokeRound(x, y, w, h, rad, 0xFFFFFF, 44, 1.0f);
    }

    void Line(float x1, float y1, float x2, float y2, uint32_t rgb, BYTE a = 255, float lw = 1.0f)
    {
        Pen p(Col(rgb, a), lw * s);
        g.DrawLine(&p, x1 * s, y1 * s, x2 * s, y2 * s);
    }

    void Dot(float cx, float cy, float d, uint32_t rgb, BYTE a = 255)
    {
        SolidBrush b(Col(rgb, a));
        g.FillEllipse(&b, (cx - d / 2.0f) * s, (cy - d / 2.0f) * s, d * s, d * s);
    }

    void Ring(float cx, float cy, float d, uint32_t rgb, BYTE a = 255, float lw = 1.0f)
    {
        Pen p(Col(rgb, a), lw * s);
        g.DrawEllipse(&p, (cx - d / 2.0f) * s, (cy - d / 2.0f) * s, d * s, d * s);
    }

    void VGrad(float x, float y, float w, float h, uint32_t top, BYTE ta, uint32_t bot, BYTE ba)
    {
        LinearGradientBrush br(R(x, y, w, h), Col(top, ta), Col(bot, ba), LinearGradientModeVertical);
        g.FillRectangle(&br, R(x, y, w, h));
    }

    void HGrad(float x, float y, float w, float h, uint32_t left, BYTE la, uint32_t right, BYTE ra)
    {
        LinearGradientBrush br(R(x, y, w, h), Col(left, la), Col(right, ra), LinearGradientModeHorizontal);
        g.FillRectangle(&br, R(x, y, w, h));
    }

    // ------------------------------------------------------------------ fonts

    static Font MakeFont(float px, float s, const wchar_t* fam, int weight, bool mono)
    {
        const wchar_t* family = fam;
        FontStyle style = FontStyleRegular;
        if (family) {
            if (weight == 2) style = FontStyleBold;
        } else if (mono) {
            family = L"Consolas";
        } else if (weight == 2) {
            family = L"Segoe UI";
            style = FontStyleBold;
        } else if (weight == 1) {
            family = L"Segoe UI Semibold";
        } else {
            family = L"Segoe UI";
        }
        return Font(family, px * s, style, UnitPixel);
    }

    float TextW(const std::wstring& text, float px, int weight = 0, bool mono = false, const wchar_t* fam = nullptr) const
    {
        if (text.empty()) return 0.0f;
        Font f = MakeFont(px, s, fam, weight, mono);
        RectF out;
        StringFormat fmt(StringFormat::GenericTypographic());
        fmt.SetFormatFlags(fmt.GetFormatFlags() | StringFormatFlagsMeasureTrailingSpaces);
        g.MeasureString(text.c_str(), (INT)text.size(), &f, PointF(0, 0), &fmt, &out);
        return out.Width / s;
    }

    float WrapH(const std::wstring& text, float px, float widthLogical, int weight = 0) const
    {
        if (text.empty()) return 0.0f;
        Font f = MakeFont(px, s, nullptr, weight, false);
        RectF layout(0, 0, widthLogical * s, 3000.0f * s);
        StringFormat fmt;
        fmt.SetFormatFlags(StringFormatFlagsLineLimit);
        fmt.SetTrimming(StringTrimmingNone);
        RectF out;
        g.MeasureString(text.c_str(), (INT)text.size(), &f, layout, &fmt, &out);
        return out.Height / s;
    }

    // align: 0 near, 1 center, 2 far; valign: 0 near, 1 center, 2 far
    void TextA(const std::wstring& text, float px, int weight, uint32_t rgb, BYTE a, float x, float y, float w, float h,
               int align = 0, int valign = 0, bool wrap = false, bool ellipsis = true, bool mono = false,
               const wchar_t* fam = nullptr, int trimMode = 0)
    {
        if (text.empty() || w <= 0.0f) return;
        Font f = MakeFont(px, s, fam, weight, mono);
        SolidBrush br(Col(rgb, a));
        RectF r = R(x, y, w, h);
        StringFormat fmt;
        fmt.SetAlignment(align == 0 ? StringAlignmentNear : (align == 1 ? StringAlignmentCenter : StringAlignmentFar));
        fmt.SetLineAlignment(valign == 0 ? StringAlignmentNear : (valign == 1 ? StringAlignmentCenter : StringAlignmentFar));
        if (!wrap) {
            fmt.SetFormatFlags(StringFormatFlagsNoWrap);
            if (trimMode != 0) fmt.SetTrimming((StringTrimming)trimMode);
            else fmt.SetTrimming(ellipsis ? StringTrimmingEllipsisCharacter : StringTrimmingNone);
        } else {
            fmt.SetFormatFlags(StringFormatFlagsLineLimit);
            fmt.SetTrimming(ellipsis ? StringTrimmingEllipsisWord : StringTrimmingNone);
        }
        g.DrawString(text.c_str(), (INT)text.size(), &f, r, &fmt, &br);
    }

    void Text(const std::wstring& text, float px, int weight, uint32_t rgb, float x, float y, float w, float h,
              int align = 0, int valign = 0, bool wrap = false, bool ellipsis = true, bool mono = false,
              const wchar_t* fam = nullptr, int trimMode = 0)
    {
        TextA(text, px, weight, rgb, 255, x, y, w, h, align, valign, wrap, ellipsis, mono, fam, trimMode);
    }

    float Chip(float x, float y, const std::wstring& label, BYTE fillA, uint32_t fillCol, BYTE borderA,
               uint32_t borderCol, uint32_t textCol, float h = 24.0f, float px = 11.0f)
    {
        float tw = TextW(label, px, 1);
        float w = tw + 22.0f;
        RoundFillStroke(x, y, w, h, 6.0f, fillCol, fillA, borderCol, borderA, 1.0f);
        Text(label, px, 1, textCol, x, y - 0.5f, w, h, 1, 1, false, false);
        return w;
    }

    // -------------------------------------------------------------- tracked type

    float FontLineH(float px, const wchar_t* fam, bool bold) const
    {
        Font f(fam, px * s, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
        StringFormat typo(StringFormat::GenericTypographic());
        RectF o;
        g.MeasureString(L"\u00C1g", 2, &f, PointF(0, 0), &typo, &o);
        return o.Height / s;
    }

    float CharAdv(wchar_t ch, float px, const wchar_t* fam, bool bold) const
    {
        if (ch == L' ') return px * 0.30f;
        Font f(fam, px * s, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
        StringFormat typo(StringFormat::GenericTypographic());
        typo.SetFormatFlags(typo.GetFormatFlags() | StringFormatFlagsMeasureTrailingSpaces);
        wchar_t one[2] = { ch, 0 };
        RectF o;
        g.MeasureString(one, 1, &f, PointF(0, 0), &typo, &o);
        return o.Width / s;
    }

    float TrackedW(const std::wstring& text, float px, const wchar_t* fam, bool bold, float tracking) const
    {
        if (text.empty()) return 0.0f;
        float total = 0.0f;
        for (wchar_t ch : text) total += CharAdv(ch, px, fam, bold) + tracking;
        return total - tracking;
    }

    // Draws each glyph at the baseline box top `ty` (logical) with tracking.
    void TrackedAt(const std::wstring& text, float px, const wchar_t* fam, bool bold, float tracking,
                   const Brush& br, float x, float ty) const
    {
        Font f(fam, px * s, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
        StringFormat typo(StringFormat::GenericTypographic());
        typo.SetFormatFlags(typo.GetFormatFlags() | StringFormatFlagsMeasureTrailingSpaces | StringFormatFlagsNoWrap);
        float cx = x;
        for (wchar_t ch : text) {
            float adv = CharAdv(ch, px, fam, bold);
            if (ch != L' ') {
                wchar_t one[2] = { ch, 0 };
                g.DrawString(one, 1, &f, RectF(cx * s, ty * s, (adv + px * 2.0f) * s, px * 2.4f * s), &typo, &br);
            }
            cx += adv + tracking;
        }
    }

    void Tracked(const std::wstring& text, float px, const wchar_t* fam, bool bold, float tracking,
                 uint32_t rgb, BYTE a, float x, float y, float h, int valign = 1)
    {
        float lineH = FontLineH(px, fam, bold);
        float ty = y + (valign == 1 ? (h - lineH) / 2.0f : (valign == 2 ? h - lineH : 0.0f));
        SolidBrush br(Col(rgb, a));
        TrackedAt(text, px, fam, bold, tracking, br, x, ty);
    }

    // Gradient-filled tracked text with a soft drop shadow. Returns the logical width.
    float TrackedGrad(const std::wstring& text, float px, const wchar_t* fam, bool bold, float tracking,
                      const uint32_t* cols, int nCols, float x, float y, float h, int valign = 1,
                      bool shadow = true, float shDx = 1.4f, float shDy = 2.0f, BYTE shA = 175)
    {
        float tw = TrackedW(text, px, fam, bold, tracking);
        float lineH = FontLineH(px, fam, bold);
        float ty = y + (valign == 1 ? (h - lineH) / 2.0f : (valign == 2 ? h - lineH : 0.0f));
        if (shadow) {
            SolidBrush sh(Col(0x000000, shA));
            TrackedAt(text, px, fam, bold, tracking, sh, x + shDx, ty + shDy);
        }
        Color cl[6];
        REAL pos[6];
        int n = std::min(nCols, 6);
        for (int i = 0; i < n; ++i) { cl[i] = Col(cols[i]); pos[i] = (REAL)i / (REAL)(n - 1); }
        RectF box(x * s, (ty - px * 0.06f) * s, std::max(1.0f, tw) * s, std::max(1.0f, lineH + px * 0.10f) * s);
        LinearGradientBrush br(box, cl[0], cl[n - 1], LinearGradientModeVertical);
        if (n > 2) br.SetInterpolationColors(cl, pos, n);
        TrackedAt(text, px, fam, bold, tracking, br, x, ty);
        return tw;
    }

    // -------------------------------------------------------------------- icons

    void Icon(int kind, float cx, float cy, float size, uint32_t rgb, BYTE a = 255) const
    {
        if (kind == IcoNone) return;
        const float k = (size / 18.0f) * s;
        const float X = cx * s, Y = cy * s;
        SolidBrush br(Col(rgb, a));
        Pen pen(Col(rgb, a), 1.8f * k);
        pen.SetStartCap(LineCapRound);
        pen.SetEndCap(LineCapRound);
        pen.SetLineJoin(LineJoinRound);
        switch (kind) {
            case IcoPlay: {
                PointF pts[3] = { PointF(X - 4.6f * k, Y - 6.2f * k), PointF(X + 6.8f * k, Y), PointF(X - 4.6f * k, Y + 6.2f * k) };
                g.FillPolygon(&br, pts, 3);
                break;
            }
            case IcoGear: {
                Pen ring(Col(rgb, a), 2.2f * k);
                g.DrawEllipse(&ring, X - 3.6f * k, Y - 3.6f * k, 7.2f * k, 7.2f * k);
                Pen tooth(Col(rgb, a), 2.6f * k);
                tooth.SetStartCap(LineCapRound); tooth.SetEndCap(LineCapRound);
                for (int i = 0; i < 8; ++i) {
                    float ang = (float)i * 3.14159265f / 4.0f;
                    float c = cosf(ang), sn = sinf(ang);
                    g.DrawLine(&tooth, X + c * 5.0f * k, Y + sn * 5.0f * k, X + c * 7.4f * k, Y + sn * 7.4f * k);
                }
                break;
            }
            case IcoWrench: {
                Pen p(Col(rgb, a), 3.0f * k);
                p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
                g.DrawLine(&p, X - 5.4f * k, Y + 5.4f * k, X + 1.6f * k, Y - 1.6f * k);
                Pen h(Col(rgb, a), 2.6f * k);
                h.SetStartCap(LineCapRound); h.SetEndCap(LineCapRound);
                g.DrawArc(&h, X + 0.9f * k, Y - 7.5f * k, 6.6f * k, 6.6f * k, 345.0f, 300.0f);
                break;
            }
            case IcoMonitor: {
                GraphicsPath p;
                RoundPath(p, RectF(X - 7.2f * k, Y - 5.8f * k, 14.4f * k, 9.8f * k), 1.6f * k);
                g.DrawPath(&pen, &p);
                g.DrawLine(&pen, X, Y + 4.0f * k, X, Y + 6.8f * k);
                g.DrawLine(&pen, X - 4.2f * k, Y + 7.3f * k, X + 4.2f * k, Y + 7.3f * k);
                break;
            }
            case IcoPower: {
                Pen p(Col(rgb, a), 2.2f * k);
                p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
                g.DrawArc(&p, X - 5.2f * k, Y - 4.4f * k, 10.4f * k, 10.4f * k, 305.0f, 290.0f);
                g.DrawLine(&p, X, Y - 6.6f * k, X, Y - 0.6f * k);
                break;
            }
            case IcoPerson: {
                g.FillEllipse(&br, X - 2.9f * k, Y - 6.6f * k, 5.8f * k, 5.8f * k);
                GraphicsPath p;
                p.AddArc(X - 6.2f * k, Y + 0.6f * k, 12.4f * k, 10.6f * k, 180.0f, 180.0f);
                p.CloseFigure();
                g.FillPath(&br, &p);
                break;
            }
            case IcoFolder: {
                GraphicsPath p;
                p.AddLine(X - 7.0f * k, Y - 5.0f * k, X - 2.0f * k, Y - 5.0f * k);
                p.AddLine(X - 2.0f * k, Y - 5.0f * k, X - 0.4f * k, Y - 3.0f * k);
                p.AddLine(X - 0.4f * k, Y - 3.0f * k, X + 7.0f * k, Y - 3.0f * k);
                p.AddLine(X + 7.0f * k, Y - 3.0f * k, X + 7.0f * k, Y + 5.6f * k);
                p.AddLine(X + 7.0f * k, Y + 5.6f * k, X - 7.0f * k, Y + 5.6f * k);
                p.CloseFigure();
                g.DrawPath(&pen, &p);
                break;
            }
            case IcoKey: {
                Pen p(Col(rgb, a), 1.9f * k);
                p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
                g.DrawEllipse(&p, X - 7.2f * k, Y - 3.0f * k, 6.0f * k, 6.0f * k);
                g.DrawLine(&p, X - 1.3f * k, Y, X + 7.0f * k, Y);
                g.DrawLine(&p, X + 3.2f * k, Y, X + 3.2f * k, Y + 3.2f * k);
                g.DrawLine(&p, X + 6.2f * k, Y, X + 6.2f * k, Y + 3.2f * k);
                break;
            }
            case IcoCheck: {
                Pen p(Col(rgb, a), 2.4f * k);
                p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound); p.SetLineJoin(LineJoinRound);
                PointF pts[3] = { PointF(X - 5.2f * k, Y + 0.4f * k), PointF(X - 1.4f * k, Y + 4.2f * k), PointF(X + 5.6f * k, Y - 4.2f * k) };
                g.DrawLines(&p, pts, 3);
                break;
            }
            case IcoSync: {
                Pen p(Col(rgb, a), 1.7f * k);
                p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
                g.DrawArc(&p, X - 5.6f * k, Y - 5.6f * k, 11.2f * k, 11.2f * k, 200.0f, 140.0f);
                g.DrawArc(&p, X - 5.6f * k, Y - 5.6f * k, 11.2f * k, 11.2f * k, 20.0f, 140.0f);
                SolidBrush b(Col(rgb, a));
                PointF a1[3] = { PointF(X - 6.4f * k, Y - 2.6f * k), PointF(X - 2.0f * k, Y - 3.2f * k), PointF(X - 4.6f * k, Y - 6.4f * k) };
                PointF a2[3] = { PointF(X + 6.4f * k, Y + 2.6f * k), PointF(X + 2.0f * k, Y + 3.2f * k), PointF(X + 4.6f * k, Y + 6.4f * k) };
                g.FillPolygon(&b, a1, 3);
                g.FillPolygon(&b, a2, 3);
                break;
            }
            case IcoArrow: {
                Pen p(Col(rgb, a), 2.0f * k);
                p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound); p.SetLineJoin(LineJoinRound);
                PointF pts[3] = { PointF(X - 2.4f * k, Y - 4.6f * k), PointF(X + 2.6f * k, Y), PointF(X - 2.4f * k, Y + 4.6f * k) };
                g.DrawLines(&p, pts, 3);
                break;
            }
            case IcoDot: {
                g.FillEllipse(&br, X - 3.0f * k, Y - 3.0f * k, 6.0f * k, 6.0f * k);
                break;
            }
            case IcoMin: {
                Pen p(Col(rgb, a), 1.2f * k);
                g.DrawLine(&p, X - 5.5f * k, Y, X + 5.5f * k, Y);
                break;
            }
            case IcoMax: {
                Pen p(Col(rgb, a), 1.2f * k);
                g.DrawRectangle(&p, X - 4.6f * k, Y - 4.6f * k, 9.2f * k, 9.2f * k);
                break;
            }
            case IcoRestore: {
                Pen p(Col(rgb, a), 1.2f * k);
                g.DrawRectangle(&p, X - 5.4f * k, Y - 3.0f * k, 8.0f * k, 8.0f * k);
                g.DrawRectangle(&p, X - 2.6f * k, Y - 5.4f * k, 8.0f * k, 8.0f * k);
                break;
            }
            case IcoX: {
                Pen p(Col(rgb, a), 1.3f * k);
                g.DrawLine(&p, X - 4.8f * k, Y - 4.8f * k, X + 4.8f * k, Y + 4.8f * k);
                g.DrawLine(&p, X + 4.8f * k, Y - 4.8f * k, X - 4.8f * k, Y + 4.8f * k);
                break;
            }
            case IcoMusic: {
                Pen p(Col(rgb, a), 1.7f * k);
                p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
                g.FillEllipse(&br, X - 6.4f * k, Y + 1.2f * k, 4.6f * k, 3.6f * k);
                g.FillEllipse(&br, X + 0.6f * k, Y - 0.2f * k, 4.6f * k, 3.6f * k);
                g.DrawLine(&p, X - 2.1f * k, Y + 2.8f * k, X - 2.1f * k, Y - 5.8f * k);
                g.DrawLine(&p, X + 4.9f * k, Y + 1.4f * k, X + 4.9f * k, Y - 7.2f * k);
                g.DrawLine(&p, X - 2.1f * k, Y - 5.8f * k, X + 4.9f * k, Y - 7.2f * k);
                break;
            }
            case IcoDownload: {
                Pen p(Col(rgb, a), 1.9f * k);
                p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
                g.DrawLine(&p, X, Y - 6.6f * k, X, Y + 1.0f * k);
                PointF head[3] = { PointF(X - 3.6f * k, Y - 1.6f * k), PointF(X + 3.6f * k, Y - 1.6f * k), PointF(X, Y + 3.4f * k) };
                g.FillPolygon(&br, head, 3);
                g.DrawLine(&p, X - 6.0f * k, Y + 6.2f * k, X + 6.0f * k, Y + 6.2f * k);
                break;
            }
            default: break;
        }
    }

    // ------------------------------------------------------------------ buttons

    // Generic dark button with optional icon (used by panels).
    void Button(int id, float x, float y, float w, float h, const std::wstring& label, BtnStyle style,
                bool enabled = true, int icon = IcoNone, float px = 12.0f)
    {
        if (enabled) Reg(id, x, y, w, h);
        bool hover = enabled && ui.hover == id;
        bool down = enabled && ui.press == id && hover;
        bool hasIcon = icon != IcoNone;
        float iconSize = 15.0f;
        float fpx = px;
        float tw = TextW(label, fpx, 1);
        float contentW = (hasIcon ? iconSize + 7.0f : 0.0f) + tw;
        while (contentW > w - 14.0f && fpx > 9.0f) {
            fpx -= 0.5f;
            tw = TextW(label, fpx, 1);
            contentW = (hasIcon ? iconSize + 7.0f : 0.0f) + tw;
        }
        float tx = x + (w - contentW) / 2.0f;
        float cy = y + h / 2.0f;

        uint32_t fill, border, text; BYTE fa = 255, ba = 255;
        switch (style) {
            case BtnStyle::Primary:
                fill = !enabled ? 0x4C3A30 : (down ? 0xB63C12 : (enabled && hover ? 0xFF8F3E : 0xEE6A25));
                fa = enabled ? 235 : 170; border = enabled ? 0xFFC28E : 0x6A5A50; ba = enabled ? 210 : 90;
                text = enabled ? 0xFFFFFF : 0x9C938C;
                break;
            case BtnStyle::Danger:
                fill = !enabled ? 0x2A2626 : (down ? 0x3E1B18 : (hover ? 0x57261F : 0x43201C));
                fa = 225; border = enabled ? 0xB3544A : 0x3A3636; ba = 190;
                text = enabled ? 0xF8CEC7 : 0x7A7272;
                break;
            case BtnStyle::OptionOn:
                fill = down ? 0x54301C : (hover ? 0x64381F : 0x4C2C1B);
                fa = 230; border = 0xFF9A52; ba = 235; text = 0xFFE2C6;
                break;
            case BtnStyle::OptionOff:
                fill = down ? 0x161B21 : (hover ? 0x252C35 : 0x1B2129);
                fa = 215; border = hover ? 0x5A6675 : 0x3A4450; ba = 200; text = 0xD3DBE4;
                break;
            case BtnStyle::Ghost:
                fill = down ? 0x1B222B : (hover ? 0x232B35 : 0x151A21);
                fa = 150; border = 0xFFFFFF; ba = hover ? 42 : 22; text = enabled ? kText2 : 0x5E6874;
                break;
            default: // Secondary
                fill = !enabled ? 0x181D24 : (down ? 0x161C23 : (hover ? 0x343C47 : 0x262D36));
                fa = 225; border = enabled ? (hover ? 0x8B99A9 : 0x55616F) : 0x333B44; ba = 190;
                text = enabled ? 0xE9EEF4 : 0x636D79;
                break;
        }
        RoundFillStroke(x, y, w, h, 8.0f, fill, fa, border, ba, 1.0f);
        if (style == BtnStyle::Primary && enabled) {
            // inner top sheen for the orange buttons
            LinearGradientBrush gl(R(x + 2, y + 1.5f, w - 4, h * 0.48f), Col(0xFFFFFF, 46), Col(0xFFFFFF, 0), LinearGradientModeVertical);
            GraphicsPath p;
            RoundPath(p, R(x + 1, y + 1, w - 2, h - 2), 7.0f * s);
            g.SetClip(&p, CombineModeIntersect);
            g.FillRectangle(&gl, R(x + 2, y + 1.5f, w - 4, h * 0.48f));
            g.ResetClip();
        }
        if (hasIcon) Icon(icon, tx + iconSize / 2.0f, cy, iconSize, text, 255);
        if (label.size()) TextA(label, fpx, 1, text, 255, tx + (hasIcon ? iconSize + 7.0f : 0.0f), y, tw + 8.0f, h, 0, 1, false, false);
    }
};

// ---------------------------------------------------------------------------
// shell helpers
// ---------------------------------------------------------------------------

bool PickFolder(HWND owner, const wchar_t* title, const std::wstring& initial, std::wstring& out)
{
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dlg)))) return false;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    dlg->SetTitle(title);
    if (!initial.empty()) {
        IShellItem* folder = nullptr;
        std::wstring start = util::DirExists(initial) ? initial : util::Parent(initial);
        if (!start.empty() && util::DirExists(start) &&
            SUCCEEDED(SHCreateItemFromParsingName(start.c_str(), nullptr, IID_PPV_ARGS(&folder)))) {
            dlg->SetFolder(folder);
            folder->Release();
        }
    }
    bool ok = false;
    if (SUCCEEDED(dlg->Show(owner))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item))) {
            PWSTR p = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p)) && p) {
                out = p;
                CoTaskMemFree(p);
                ok = true;
            }
            item->Release();
        }
    }
    dlg->Release();
    return ok;
}

bool PickFile(HWND owner, const wchar_t* title, const COMDLG_FILTERSPEC* filters, UINT filterCount,
              const std::wstring& initialPath, std::wstring& out)
{
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dlg)))) return false;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST);
    dlg->SetTitle(title);
    if (filters && filterCount > 0) dlg->SetFileTypes(filterCount, filters);
    if (!initialPath.empty()) {
        std::wstring start = util::DirExists(initialPath) ? initialPath : util::Parent(initialPath);
        if (!start.empty() && util::DirExists(start)) {
            IShellItem* folder = nullptr;
            if (SUCCEEDED(SHCreateItemFromParsingName(start.c_str(), nullptr, IID_PPV_ARGS(&folder)))) {
                dlg->SetFolder(folder);
                folder->Release();
            }
        }
    }
    bool ok = false;
    if (SUCCEEDED(dlg->Show(owner))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item))) {
            PWSTR p = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p)) && p) {
                out = p;
                CoTaskMemFree(p);
                ok = true;
            }
            item->Release();
        }
    }
    dlg->Release();
    return ok;
}

void OpenFolder(HWND hwnd, const std::wstring& dir)
{
    if (dir.empty() || !util::DirExists(dir)) {
        MessageBoxW(hwnd, L"Pasta n\u00e3o encontrada.", L"gow3-recomp", MB_ICONINFORMATION | MB_OK);
        return;
    }
    ShellExecuteW(hwnd, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// ---------------------------------------------------------------------------
// background art (procedural; optional hero.png overrides it)
// ---------------------------------------------------------------------------

struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed ? seed : 1u) {}
    float next01()
    {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return (float)(s & 0xFFFFFFu) / (float)0x1000000u;
    }
    float range(float a, float b) { return a + (b - a) * next01(); }
};

void Glow(Graphics& g, float cx, float cy, float rx, float ry, uint32_t rgb, BYTE a)
{
    if (rx <= 0.0f || ry <= 0.0f) return;
    GraphicsPath p;
    p.AddEllipse(cx - rx, cy - ry, rx * 2.0f, ry * 2.0f);
    PathGradientBrush br(&p);
    Color center = Col(rgb, a), edge = Col(rgb, 0);
    br.SetCenterColor(center);
    int cnt = 1;
    br.SetSurroundColors(&edge, &cnt);
    g.FillPath(&br, &p);
}

void Bolt(Graphics& g, float x0, float y0, float x1, float y1, float amp, uint32_t seed, int seg, BYTE a)
{
    if (seg < 2) return;
    Rng r(seed);
    std::vector<PointF> pts;
    pts.reserve((size_t)seg + 1);
    for (int i = 0; i <= seg; ++i) {
        float t = (float)i / (float)seg;
        float jitter = (i == 0 || i == seg) ? 0.0f : r.range(-amp, amp);
        pts.push_back(PointF(x0 + (x1 - x0) * t + jitter, y0 + (y1 - y0) * t));
    }
    Pen wide(Col(0x9CC4FF, (BYTE)(a / 6)), 8.0f);
    wide.SetLineJoin(LineJoinRound);
    g.DrawLines(&wide, pts.data(), (INT)pts.size());
    Pen mid(Col(0xCFE2FF, (BYTE)(a / 2)), 2.6f);
    mid.SetLineJoin(LineJoinRound);
    g.DrawLines(&mid, pts.data(), (INT)pts.size());
    Pen core(Col(0xF4F8FF, a), 1.2f);
    core.SetLineJoin(LineJoinRound);
    g.DrawLines(&core, pts.data(), (INT)pts.size());
    // one or two branches
    for (int b = 0; b < 2; ++b) {
        int idx = (int)(r.next01() * (float)(seg - 2)) + 1;
        PointF from = pts[(size_t)idx];
        float dir = r.next01() < 0.5f ? -1.0f : 1.0f;
        float len = (y1 - y0) * r.range(0.14f, 0.26f);
        std::vector<PointF> br;
        br.push_back(from);
        PointF cur = from;
        for (int k = 0; k < 4; ++k) {
            cur = PointF(cur.X + dir * r.range(6.0f, 26.0f) + r.range(-6.0f, 6.0f), cur.Y + len * 0.25f);
            br.push_back(cur);
        }
        Pen bc(Col(0xDCEBFF, (BYTE)(a * 3 / 4)), 1.0f);
        bc.SetLineJoin(LineJoinRound);
        g.DrawLines(&bc, br.data(), (INT)br.size());
    }
}

void Temple(Graphics& g, float cx, float baseY, float w, float h)
{
    SolidBrush dark(Col(0x070A10, 248));
    float step = h * 0.055f;
    g.FillRectangle(&dark, cx - w * 0.55f, baseY - step * 1.5f, w * 1.10f, step * 1.5f);
    g.FillRectangle(&dark, cx - w * 0.51f, baseY - step * 2.4f, w * 1.02f, step * 0.95f);
    float bodyTop = baseY - h * 0.70f;
    float bodyBot = baseY - step * 2.4f;
    g.FillRectangle(&dark, cx - w * 0.44f, bodyTop + h * 0.07f, w * 0.88f, bodyBot - bodyTop - h * 0.07f);
    PointF tri[3] = { PointF(cx - w * 0.50f, bodyTop + h * 0.17f), PointF(cx, bodyTop - h * 0.05f),
                      PointF(cx + w * 0.50f, bodyTop + h * 0.17f) };
    g.FillPolygon(&dark, tri, 3);
    g.FillRectangle(&dark, cx - w * 0.48f, bodyTop + h * 0.12f, w * 0.96f, h * 0.075f);
    g.FillRectangle(&dark, cx - w * 0.46f, bodyTop + h * 0.10f, w * 0.92f, h * 0.025f);
    const int n = 6;
    float colW = w * 0.075f;
    float span = w * 0.80f;
    for (int i = 0; i < n; ++i) {
        float t = (float)i / (float)(n - 1);
        float x = cx - span * 0.5f + span * t;
        float top = bodyTop + h * 0.195f;
        float bot = bodyBot - h * 0.02f;
        g.FillRectangle(&dark, x - colW * 0.5f, top, colW, bot - top);
        g.FillRectangle(&dark, x - colW * 0.74f, top, colW * 1.48f, h * 0.028f);
        g.FillRectangle(&dark, x - colW * 0.68f, bot - h * 0.022f, colW * 1.36f, h * 0.022f);
        Pen rim(Col(0xF09A52, 125), 1.0f);
        g.DrawLine(&rim, x - colW * 0.5f, top + h * 0.03f, x - colW * 0.5f, bot - h * 0.025f);
    }
    Pen rim(Col(0xFFAE62, 175), 1.3f);
    g.DrawLine(&rim, cx - w * 0.50f, bodyTop + h * 0.17f, cx, bodyTop - h * 0.05f);
    g.DrawLine(&rim, cx - w * 0.48f, bodyTop + h * 0.12f, cx + w * 0.48f, bodyTop + h * 0.12f);
    Pen rim2(Col(0xE08744, 115), 1.0f);
    g.DrawLine(&rim2, cx - w * 0.55f, baseY - step * 1.5f, cx + w * 0.55f, baseY - step * 1.5f);
    g.DrawLine(&rim2, cx - w * 0.51f, baseY - step * 2.4f, cx + w * 0.51f, baseY - step * 2.4f);
}

// ---------------------------------------------------------------------------
// Kratos hero art (original stylised illustration drawn with GDI+)
// ---------------------------------------------------------------------------

void Flame(Graphics& g, float bx, float by, float tx, float ty, float w, uint32_t col, BYTE a, float bend = 0.25f)
{
    float dx = tx - bx, dy = ty - by;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.01f || w <= 0.0f) return;
    float ux = dx / len, uy = dy / len;
    float nx = -uy, ny = ux;
    float m1x = bx + dx * 0.40f + nx * w * bend;
    float m1y = by + dy * 0.40f + ny * w * bend;
    float m2x = bx + dx * 0.76f + nx * w * bend * 0.45f;
    float m2y = by + dy * 0.76f + ny * w * bend * 0.45f;
    GraphicsPath p;
    p.AddBezier(PointF(bx - nx * w, by - ny * w),
                PointF(bx - nx * w + ux * len * 0.22f, by - ny * w + uy * len * 0.22f),
                PointF(m1x - nx * w * 0.90f, m1y - ny * w * 0.90f),
                PointF(tx, ty));
    p.AddBezier(PointF(tx, ty),
                PointF(m2x + nx * w * 0.62f, m2y + ny * w * 0.62f),
                PointF(bx + nx * w + ux * len * 0.16f, by + ny * w + uy * len * 0.16f),
                PointF(bx + nx * w, by + ny * w));
    p.CloseFigure();
    SolidBrush b(Col(col, a));
    g.FillPath(&b, &p);
}

void KratosBlades(Graphics& g, float cx, float cy, float R)
{
    auto P = [&](float x, float y) { return PointF(cx + x * R, cy + y * R); };

    // warm aura behind the blades
    Glow(g, cx - 2.30f * R, cy - 0.30f * R, 1.55f * R, 1.95f * R, 0xFF6A28, 95);
    Glow(g, cx + 2.35f * R, cy - 0.20f * R, 1.55f * R, 1.95f * R, 0xFF6A28, 105);

    for (int side = -1; side <= 1; side += 2) {
        float s = (float)side;
        float lift = side < 0 ? 0.0f : 0.16f;
        auto B = [&](float x, float y) { return P(s * x, y + lift); };

        Glow(g, cx + s * 2.20f * R, cy + (-0.25f + lift) * R, 1.15f * R, 1.55f * R, 0xFF7A2E, 80);

        // flames licking up along the cutting edge (behind the steel)
        struct KF { float x, y, out, up, w; };
        const KF kfs[7] = {
            { 2.72f, -1.30f, 0.22f, 0.62f, 0.17f },
            { 2.56f, -0.62f, 0.34f, 0.95f, 0.22f },
            { 2.34f, -0.06f, 0.40f, 1.05f, 0.24f },
            { 2.04f,  0.40f, 0.40f, 1.00f, 0.24f },
            { 1.68f,  0.98f, 0.36f, 0.90f, 0.22f },
            { 1.34f,  1.46f, 0.30f, 0.78f, 0.20f },
            { 1.04f,  1.86f, 0.24f, 0.62f, 0.18f },
        };
        for (int pass = 0; pass < 3; ++pass) {
            for (int i = 0; i < 7; ++i) {
                const KF& f = kfs[i];
                float k = pass == 0 ? 1.0f : (pass == 1 ? 0.72f : 0.44f);
                float bx = s * f.x, by = f.y + lift;
                float tx = s * (f.x + f.out * (0.55f + 0.25f * (float)((i + pass) % 2)));
                float ty = by - f.up * k * 1.10f;
                uint32_t col = pass == 0 ? 0xE2461A : (pass == 1 ? 0xFF8A2E : 0xFFD070);
                BYTE a = pass == 0 ? 110 : (pass == 1 ? 160 : 185);
                float fw = f.w * (pass == 0 ? 1.55f : (pass == 1 ? 1.20f : 0.68f));
                float bend = (i % 2) ? 0.35f : -0.30f;
                Flame(g, cx + bx * R, cy + by * R, cx + tx * R, cy + ty * R, fw * R, col, a, bend);
            }
        }

        // blade body
        GraphicsPath blade;
        blade.AddBezier(B(0.66f, 2.30f), B(1.02f, 1.88f), B(1.86f, 1.36f), B(2.38f, 0.68f));
        blade.AddBezier(B(2.38f, 0.68f), B(2.74f, 0.30f), B(2.94f, -0.16f), B(2.98f, -1.00f));
        blade.AddBezier(B(2.98f, -1.00f), B(2.99f, -1.30f), B(2.95f, -1.54f), B(2.86f, -1.72f));
        blade.AddBezier(B(2.86f, -1.72f), B(2.74f, -1.36f), B(2.68f, -1.14f), B(2.62f, -0.90f));
        blade.AddBezier(B(2.62f, -0.90f), B(2.52f, -0.44f), B(2.34f, -0.06f), B(2.04f, 0.40f));
        blade.AddBezier(B(2.04f, 0.40f), B(1.72f, 0.90f), B(1.36f, 1.48f), B(1.02f, 1.94f));
        blade.AddBezier(B(1.02f, 1.94f), B(0.96f, 2.04f), B(0.92f, 2.12f), B(0.88f, 2.20f));
        blade.AddLine(B(0.88f, 2.20f), B(0.66f, 2.30f));
        blade.CloseFigure();
        {
            PointF gDark = P(s * 2.10f, 2.05f + lift);
            PointF gLight = P(s * 2.48f, -0.40f + lift);
            LinearGradientBrush steel(gDark, gLight, Col(0x13171E), Col(0x8E8880));
            g.FillPath(&steel, &blade);
        }
        // darker inner fuller and runes
        {
            GraphicsPath fuller;
            fuller.AddLine(B(0.98f, 2.02f), B(2.80f, -1.32f));
            Pen fp(Col(0x04060A, 150), std::max(1.5f, 0.075f * R));
            fp.SetStartCap(LineCapRound); fp.SetEndCap(LineCapRound);
            g.DrawPath(&fp, &fuller);
            Pen fh(Col(0xAAB6C4, 55), std::max(1.0f, 0.022f * R));
            g.DrawLine(&fh, P(s * 1.02f, 1.92f + lift), P(s * 2.76f, -1.28f + lift));
            for (int k = 0; k < 7; ++k) {
                float t = 0.14f + 0.11f * (float)k;
                float ax = 0.96f + (2.78f - 0.96f) * t;
                float ay = 2.02f + (-1.30f - 2.02f) * t;
                float sz = 0.085f;
                Pen rp(Col(0x04060A, 170), std::max(1.0f, 0.030f * R));
                rp.SetStartCap(LineCapRound); rp.SetEndCap(LineCapRound);
                g.DrawLine(&rp, B(ax + 0.88f * sz, ay + 0.48f * sz), B(ax - 0.88f * sz, ay - 0.48f * sz));
                g.DrawLine(&rp, B(ax, ay), B(ax + 0.55f * sz, ay - 0.22f * sz));
            }
        }
        // cutting edge glow
        {
            GraphicsPath edge;
            edge.AddBezier(B(2.86f, -1.72f), B(2.74f, -1.36f), B(2.68f, -1.14f), B(2.62f, -0.90f));
            edge.AddBezier(B(2.62f, -0.90f), B(2.52f, -0.44f), B(2.34f, -0.06f), B(2.04f, 0.40f));
            edge.AddBezier(B(2.04f, 0.40f), B(1.72f, 0.90f), B(1.36f, 1.48f), B(1.02f, 1.94f));
            Pen glow(Col(0xFF7B2E, 85), std::max(5.0f, 0.26f * R));
            glow.SetStartCap(LineCapRound); glow.SetEndCap(LineCapRound);
            g.DrawPath(&glow, &edge);
            Pen hot(Col(0xFFB45C, 230), std::max(2.0f, 0.062f * R));
            hot.SetStartCap(LineCapRound); hot.SetEndCap(LineCapRound);
            g.DrawPath(&hot, &edge);
            Pen core(Col(0xFFF0D0, 205), std::max(1.0f, 0.022f * R));
            core.SetStartCap(LineCapRound); core.SetEndCap(LineCapRound);
            g.DrawPath(&core, &edge);
        }
        // back edge outline
        {
            GraphicsPath back;
            back.AddBezier(B(0.66f, 2.30f), B(1.02f, 1.88f), B(1.86f, 1.36f), B(2.38f, 0.68f));
            back.AddBezier(B(2.38f, 0.68f), B(2.74f, 0.30f), B(2.94f, -0.16f), B(2.98f, -1.00f));
            back.AddBezier(B(2.98f, -1.00f), B(2.99f, -1.30f), B(2.95f, -1.54f), B(2.86f, -1.72f));
            Pen bp(Col(0x0A0E14, 220), std::max(1.5f, 0.038f * R));
            g.DrawPath(&bp, &back);
            Pen bh(Col(0xC8D2DE, 95), std::max(1.0f, 0.022f * R));
            g.DrawPath(&bh, &back);
        }
        // a few thin flames in front of the steel
        Flame(g, cx + s * 2.20f * R, cy + (0.05f + lift) * R, cx + s * 1.98f * R, cy + (-0.78f + lift) * R, 0.085f * R, 0xFFC460, 185, 0.25f);
        Flame(g, cx + s * 1.58f * R, cy + (1.12f + lift) * R, cx + s * 1.32f * R, cy + (0.34f + lift) * R, 0.085f * R, 0xFFB050, 175, -0.25f);
        Flame(g, cx + s * 2.60f * R, cy + (-0.72f + lift) * R, cx + s * 2.48f * R, cy + (-1.42f + lift) * R, 0.070f * R, 0xFFD884, 170, 0.20f);
    }
}

void KratosBody(Graphics& g, float cx, float cy, float R)
{
    auto P = [&](float x, float y) { return PointF(cx + x * R, cy + y * R); };
    auto px = [&](float v) { return cx + v * R; };
    auto py = [&](float v) { return cy + v * R; };
    const float u = R / 100.0f;

    // torso: broad shoulders, grey skin fading into the dark
    GraphicsPath torso;
    torso.AddBezier(P(-1.92f, 1.74f), P(-1.30f, 1.58f), P(-0.66f, 1.86f), P(0.0f, 2.02f));
    torso.AddBezier(P(0.0f, 2.02f), P(0.66f, 1.86f), P(1.30f, 1.58f), P(1.92f, 1.74f));
    torso.AddBezier(P(1.92f, 1.74f), P(2.36f, 2.12f), P(2.60f, 2.82f), P(2.64f, 3.55f));
    torso.AddBezier(P(2.64f, 3.55f), P(2.66f, 4.10f), P(2.58f, 4.55f), P(2.46f, 4.95f));
    torso.AddLine(P(2.46f, 4.95f), P(-2.46f, 4.95f));
    torso.AddBezier(P(-2.46f, 4.95f), P(-2.58f, 4.55f), P(-2.66f, 4.10f), P(-2.64f, 3.55f));
    torso.AddBezier(P(-2.64f, 3.55f), P(-2.60f, 2.82f), P(-2.36f, 2.12f), P(-1.92f, 1.74f));
    torso.CloseFigure();
    LinearGradientBrush tb(RectF(px(-2.7f), py(1.5f), 5.4f * R, 3.5f * R),
                           Col(0x6A717A), Col(0x11151B), LinearGradientModeVertical);
    g.FillPath(&tb, &torso);
    // shadow in the centre of the chest
    Glow(g, px(0.0f), py(3.0f), 0.55f * R, 1.1f * R, 0x05070A, 150);

    // pectoral light planes (soft volumes, no hard shapes)
    for (int side = -1; side <= 1; side += 2) {
        float s = (float)side;
        Glow(g, px(s * 1.02f), py(2.80f), 0.86f * R, 0.56f * R, 0x9AA4B0, 52);
        Glow(g, px(s * 1.55f), py(2.35f), 0.52f * R, 0.30f * R, 0xAAB4C0, 40);
    }

    // sternum line and collarbones
    {
        Pen st(Col(0x05070A, 150), std::max(1.5f, 0.09f * R));
        st.SetStartCap(LineCapRound); st.SetEndCap(LineCapRound);
        g.DrawLine(&st, px(0.0f), py(2.35f), px(0.0f), py(4.55f));
    }
    for (int side = -1; side <= 1; side += 2) {
        float s = (float)side;
        GraphicsPath cb;
        cb.AddBezier(P(s * 0.14f, 2.14f), P(s * 0.52f, 2.02f), P(s * 1.05f, 1.94f), P(s * 1.52f, 2.02f));
        Pen p(Col(0xC9CED6, 70), std::max(1.0f, 0.045f * R));
        p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
        g.DrawPath(&p, &cb);
    }

    // neck
    GraphicsPath neck;
    neck.AddBezier(P(-0.66f, 0.55f), P(-0.64f, 1.02f), P(-0.80f, 1.38f), P(-1.26f, 1.62f));
    neck.AddBezier(P(-1.26f, 1.62f), P(-0.74f, 1.90f), P(-0.30f, 2.02f), P(0.0f, 2.00f));
    neck.AddBezier(P(0.0f, 2.00f), P(0.30f, 2.02f), P(0.74f, 1.90f), P(1.26f, 1.62f));
    neck.AddBezier(P(1.26f, 1.62f), P(0.80f, 1.38f), P(0.64f, 1.02f), P(0.66f, 0.55f));
    neck.CloseFigure();
    LinearGradientBrush nb(RectF(px(-1.3f), py(0.55f), 2.6f * R, 1.5f * R),
                           Col(0x2E343C), Col(0x7C838C), LinearGradientModeVertical);
    g.FillPath(&nb, &neck);
    // neck muscles
    for (int side = -1; side <= 1; side += 2) {
        float s = (float)side;
        GraphicsPath mc;
        mc.AddBezier(P(s * 0.10f, 1.92f), P(s * 0.30f, 1.55f), P(s * 0.52f, 1.10f), P(s * 0.62f, 0.72f));
        Pen p(Col(0xB8BEC6, s > 0 ? 65 : 40), std::max(2.0f, 0.14f * R));
        p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
        g.DrawPath(&p, &mc);
    }
    // tattoo wrapping down the right side of the neck (image right)
    {
        GraphicsPath tt;
        tt.AddBezier(P(0.56f, 0.66f), P(0.60f, 1.05f), P(0.78f, 1.38f), P(1.16f, 1.62f));
        tt.AddBezier(P(1.16f, 1.62f), P(1.06f, 1.80f), P(0.86f, 1.92f), P(0.66f, 1.98f));
        tt.AddBezier(P(0.66f, 1.98f), P(0.56f, 1.58f), P(0.36f, 1.15f), P(0.30f, 0.72f));
        tt.CloseFigure();
        LinearGradientBrush tgb(RectF(px(0.3f), py(0.6f), 0.95f * R, 1.4f * R),
                                Col(0x9E1F1F, 205), Col(0x6A1212, 180), LinearGradientModeVertical);
        g.FillPath(&tgb, &tt);
    }
    // shadow cast by the jaw
    Glow(g, px(0.0f), py(1.02f), 0.78f * R, 0.26f * R, 0x020305, 170);

    // leather strap with rivets on the left shoulder (image left)
    {
        GraphicsPath strap;
        strap.AddBezier(P(-2.36f, 2.38f), P(-2.00f, 2.52f), P(-1.62f, 2.92f), P(-1.40f, 3.40f));
        Pen p(Col(0x2A1C12, 235), std::max(4.0f, 0.26f * R));
        p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
        g.DrawPath(&p, &strap);
        Pen e(Col(0xD89A54, 120), std::max(1.0f, 0.035f * R));
        g.DrawPath(&e, &strap);
        const float rx[5] = { -2.30f, -2.10f, -1.88f, -1.68f, -1.50f };
        const float ry[5] = { 2.46f, 2.64f, 2.90f, 3.12f, 3.32f };
        SolidBrush rb(Col(0xE6C084, 210));
        for (int i = 0; i < 5; ++i)
            g.FillEllipse(&rb, px(rx[i]) - 0.045f * R, py(ry[i]) - 0.045f * R, 0.09f * R, 0.09f * R);
    }

    // Golden Fleece on the right shoulder (image right)
    {
        GraphicsPath fl;
        fl.AddBezier(P(1.14f, 1.72f), P(1.62f, 1.52f), P(2.34f, 1.66f), P(2.62f, 2.12f));
        fl.AddBezier(P(2.62f, 2.12f), P(2.84f, 2.52f), P(2.72f, 2.98f), P(2.36f, 3.20f));
        fl.AddBezier(P(2.36f, 3.20f), P(2.04f, 3.08f), P(1.88f, 2.76f), P(1.84f, 2.42f));
        fl.AddBezier(P(1.84f, 2.42f), P(1.76f, 2.12f), P(1.48f, 1.98f), P(1.10f, 2.06f));
        fl.CloseFigure();
        LinearGradientBrush gb(RectF(px(1.1f), py(1.55f), 1.75f * R, 1.7f * R),
                               Col(0xFFE39A), Col(0x5A3810), LinearGradientModeForwardDiagonal);
        g.FillPath(&gb, &fl);
        // layered fleece curls
        Pen darkL(Col(0x4A2C0A, 150), std::max(1.5f, 0.055f * R));
        Pen liteL(Col(0xFFE9B0, 160), std::max(1.0f, 0.038f * R));
        darkL.SetStartCap(LineCapRound); darkL.SetEndCap(LineCapRound);
        liteL.SetStartCap(LineCapRound); liteL.SetEndCap(LineCapRound);
        GraphicsPath c1, c2, c3, c4;
        c1.AddBezier(P(1.28f, 1.90f), P(1.72f, 1.78f), P(2.18f, 1.88f), P(2.42f, 2.20f));
        c2.AddBezier(P(1.52f, 2.14f), P(1.92f, 2.04f), P(2.30f, 2.16f), P(2.48f, 2.44f));
        c3.AddBezier(P(1.80f, 2.42f), P(2.06f, 2.34f), P(2.32f, 2.46f), P(2.44f, 2.70f));
        c4.AddBezier(P(1.98f, 2.70f), P(2.14f, 2.70f), P(2.28f, 2.80f), P(2.34f, 2.96f));
        g.DrawPath(&darkL, &c1); g.DrawPath(&liteL, &c2);
        g.DrawPath(&darkL, &c3); g.DrawPath(&liteL, &c4);
        // rim highlight
        Pen rim(Col(0xFFF3C8, 200), std::max(1.5f, 0.050f * R));
        rim.SetStartCap(LineCapRound); rim.SetEndCap(LineCapRound);
        g.DrawBezier(&rim, P(1.18f, 1.74f), P(1.62f, 1.58f), P(2.30f, 1.70f), P(2.58f, 2.10f));
        Pen outline(Col(0x2A1806, 200), std::max(1.0f, 0.035f * R));
        g.DrawPath(&outline, &fl);
    }

    // tattoo on the arm below the fleece (image right)
    {
        GraphicsPath at;
        at.AddBezier(P(1.64f, 3.02f), P(1.92f, 3.10f), P(2.20f, 3.30f), P(2.34f, 3.66f));
        at.AddBezier(P(2.34f, 3.66f), P(2.38f, 4.10f), P(2.30f, 4.50f), P(2.18f, 4.86f));
        at.AddBezier(P(2.18f, 4.86f), P(2.00f, 4.72f), P(1.84f, 4.40f), P(1.76f, 4.02f));
        at.AddBezier(P(1.76f, 4.02f), P(1.68f, 3.72f), P(1.58f, 3.40f), P(1.64f, 3.02f));
        at.CloseFigure();
        SolidBrush ab(Col(0xA01F1F, 190));
        g.FillPath(&ab, &at);
    }

    // shoulder rim light
    {
        Pen rim(Col(0xFFA45A, 125), std::max(1.5f, 0.055f * R));
        rim.SetStartCap(LineCapRound); rim.SetEndCap(LineCapRound);
        g.DrawBezier(&rim, P(-2.36f, 2.06f), P(-2.58f, 2.50f), P(-2.66f, 3.00f), P(-2.64f, 3.55f));
        Pen rimL(Col(0x9AA8BA, 70), std::max(1.0f, 0.035f * R));
        g.DrawBezier(&rimL, P(2.36f, 2.06f), P(2.58f, 2.50f), P(2.66f, 3.00f), P(2.64f, 3.55f));
    }
    (void)u;
}

void KratosHead(Graphics& g, float cx, float cy, float R)
{
    auto P = [&](float x, float y) { return PointF(cx + x * R, cy + y * R); };
    auto px = [&](float v) { return cx + v * R; };
    auto py = [&](float v) { return cy + v * R; };

    // ears (behind the skull)
    for (int side = -1; side <= 1; side += 2) {
        float s = (float)side;
        GraphicsPath ear;
        ear.AddBezier(P(s * 0.80f, -0.28f), P(s * 0.93f, -0.31f), P(s * 0.97f, -0.10f), P(s * 0.93f, 0.08f));
        ear.AddBezier(P(s * 0.93f, 0.08f), P(s * 0.90f, 0.22f), P(s * 0.84f, 0.26f), P(s * 0.80f, 0.18f));
        ear.CloseFigure();
        SolidBrush eb(Col(s > 0 ? 0x6A4A44 : 0x4C525B));
        g.FillPath(&eb, &ear);
        GraphicsPath inner;
        inner.AddBezier(P(s * 0.84f, -0.18f), P(s * 0.92f, -0.19f), P(s * 0.93f, -0.02f), P(s * 0.90f, 0.11f));
        Pen ip(Col(0x1A1516, 170), std::max(1.0f, 0.045f * R));
        ip.SetStartCap(LineCapRound); ip.SetEndCap(LineCapRound);
        g.DrawPath(&ip, &inner);
    }

    // skull / face
    GraphicsPath skull;
    skull.AddBezier(P(0.0f, -1.20f), P(0.36f, -1.20f), P(0.72f, -0.96f), P(0.82f, -0.50f));
    skull.AddBezier(P(0.82f, -0.50f), P(0.88f, -0.18f), P(0.86f, 0.10f), P(0.80f, 0.34f));
    skull.AddBezier(P(0.80f, 0.34f), P(0.78f, 0.60f), P(0.64f, 0.86f), P(0.42f, 1.00f));
    skull.AddBezier(P(0.42f, 1.00f), P(0.28f, 1.08f), P(0.10f, 1.10f), P(0.0f, 1.10f));
    skull.AddBezier(P(0.0f, 1.10f), P(-0.10f, 1.10f), P(-0.28f, 1.08f), P(-0.42f, 1.00f));
    skull.AddBezier(P(-0.42f, 1.00f), P(-0.64f, 0.86f), P(-0.78f, 0.60f), P(-0.80f, 0.34f));
    skull.AddBezier(P(-0.80f, 0.34f), P(-0.86f, 0.10f), P(-0.88f, -0.18f), P(-0.82f, -0.50f));
    skull.AddBezier(P(-0.82f, -0.50f), P(-0.72f, -0.96f), P(-0.36f, -1.20f), P(0.0f, -1.20f));
    skull.CloseFigure();
    {
        LinearGradientBrush skin(RectF(px(-0.9f), py(-1.2f), 1.8f * R, 2.3f * R),
                                 Col(0xB4B8BE), Col(0x40464F), LinearGradientModeForwardDiagonal);
        g.FillPath(&skin, &skull);
    }
    // volume: temples, forehead and cheekbones
    Glow(g, px(-0.78f), py(0.02f), 0.28f * R, 0.62f * R, 0x0A0D12, 55);
    Glow(g, px(0.80f), py(0.05f), 0.26f * R, 0.60f * R, 0x0A0D12, 70);
    Glow(g, px(-0.10f), py(-0.64f), 0.48f * R, 0.30f * R, 0xE2E6EB, 40);
    Glow(g, px(-0.44f), py(0.10f), 0.28f * R, 0.22f * R, 0xE2E6EB, 32);
    Glow(g, px(0.48f), py(0.12f), 0.26f * R, 0.20f * R, 0xE2E6EB, 22);

    // red tattoo: orbital mask, forehead sweep, temple link and cheek stripe
    {
        LinearGradientBrush tb(RectF(px(0.0f), py(-1.0f), 0.95f * R, 1.9f * R),
                               Col(0xC22A28, 230), Col(0x8E1A1A, 212), LinearGradientModeVertical);
        GraphicsPath mask;
        mask.SetFillMode(FillModeAlternate);
        mask.AddEllipse(px(0.37f - 0.44f), py(-0.09f - 0.42f), 0.88f * R, 0.84f * R);
        mask.AddEllipse(px(0.37f - 0.25f), py(-0.09f - 0.155f), 0.50f * R, 0.31f * R);
        g.FillPath(&tb, &mask);

        GraphicsPath fh;
        fh.AddBezier(P(0.08f, -0.80f), P(0.20f, -1.00f), P(0.46f, -1.02f), P(0.64f, -0.84f));
        fh.AddBezier(P(0.64f, -0.84f), P(0.70f, -0.70f), P(0.66f, -0.56f), P(0.52f, -0.48f));
        fh.AddBezier(P(0.52f, -0.48f), P(0.40f, -0.54f), P(0.30f, -0.62f), P(0.16f, -0.62f));
        fh.AddBezier(P(0.16f, -0.62f), P(0.06f, -0.68f), P(0.02f, -0.72f), P(0.08f, -0.80f));
        fh.CloseFigure();
        g.FillPath(&tb, &fh);

        GraphicsPath tmp;
        tmp.AddBezier(P(0.58f, -0.78f), P(0.76f, -0.66f), P(0.86f, -0.46f), P(0.86f, -0.20f));
        tmp.AddBezier(P(0.86f, -0.20f), P(0.82f, -0.04f), P(0.74f, 0.02f), P(0.68f, -0.04f));
        tmp.AddBezier(P(0.68f, -0.04f), P(0.72f, -0.26f), P(0.68f, -0.44f), P(0.52f, -0.58f));
        tmp.CloseFigure();
        g.FillPath(&tb, &tmp);

        GraphicsPath ck;
        ck.AddBezier(P(0.48f, 0.12f), P(0.66f, 0.06f), P(0.80f, 0.12f), P(0.82f, 0.28f));
        ck.AddBezier(P(0.82f, 0.28f), P(0.82f, 0.48f), P(0.72f, 0.66f), P(0.56f, 0.78f));
        ck.AddBezier(P(0.56f, 0.78f), P(0.46f, 0.72f), P(0.44f, 0.58f), P(0.46f, 0.44f));
        ck.AddBezier(P(0.46f, 0.44f), P(0.42f, 0.32f), P(0.38f, 0.20f), P(0.48f, 0.12f));
        ck.CloseFigure();
        g.FillPath(&tb, &ck);

        // darker and lighter strokes to suggest ink worked into the skin
        Pen dark(Col(0x6E1212, 95), std::max(1.0f, 0.035f * R));
        dark.SetStartCap(LineCapRound); dark.SetEndCap(LineCapRound);
        g.DrawBezier(&dark, P(0.52f, -0.92f), P(0.58f, -0.82f), P(0.54f, -0.74f), P(0.44f, -0.66f));
        g.DrawBezier(&dark, P(0.66f, 0.16f), P(0.70f, 0.32f), P(0.64f, 0.50f), P(0.56f, 0.66f));
        g.DrawBezier(&dark, P(0.74f, -0.50f), P(0.80f, -0.34f), P(0.78f, -0.20f), P(0.72f, -0.10f));
        Pen hi(Col(0xE25444, 85), std::max(1.0f, 0.030f * R));
        hi.SetStartCap(LineCapRound); hi.SetEndCap(LineCapRound);
        g.DrawBezier(&hi, P(0.26f, -0.86f), P(0.42f, -0.92f), P(0.56f, -0.84f), P(0.62f, -0.68f));
        g.DrawBezier(&hi, P(0.56f, 0.22f), P(0.66f, 0.18f), P(0.74f, 0.24f), P(0.76f, 0.38f));
    }

    // eye sockets
    for (int side = -1; side <= 1; side += 2) {
        float s = (float)side;
        Glow(g, px(s * 0.37f), py(-0.105f), 0.30f * R, 0.19f * R, 0x0B0E13, 175);
    }

    // eyes: amber irises with a hot glow
    for (int side = -1; side <= 1; side += 2) {
        float s = (float)side;
        GraphicsPath eye;
        eye.AddBezier(P(s * 0.245f, -0.070f), P(s * 0.305f, -0.120f), P(s * 0.445f, -0.126f), P(s * 0.510f, -0.082f));
        eye.AddBezier(P(s * 0.510f, -0.082f), P(s * 0.445f, -0.040f), P(s * 0.305f, -0.040f), P(s * 0.245f, -0.065f));
        eye.CloseFigure();
        {
            float ex = s > 0 ? 0.24f : -0.51f;
            LinearGradientBrush wb(RectF(px(ex), py(-0.130f), 0.27f * R, 0.11f * R),
                                   Col(0xC7B497, 235), Col(0x6E5E4A, 230), LinearGradientModeVertical);
            g.FillPath(&wb, &eye);
        }
        float ix = px(s * 0.372f), iy = py(-0.080f);
        float ir = 0.048f * R;
        Glow(g, ix, iy, ir * 1.9f, ir * 1.9f, 0xFF8A2E, 75);
        SolidBrush iris(Col(0xC9822C));
        g.FillEllipse(&iris, ix - ir, iy - ir, ir * 2.0f, ir * 2.0f);
        SolidBrush irisIn(Col(0x6E3A0E, 190));
        g.FillEllipse(&irisIn, ix - ir * 0.70f, iy - ir * 0.70f, ir * 1.40f, ir * 1.40f);
        SolidBrush pupil(Col(0x040507));
        g.FillEllipse(&pupil, ix - ir * 0.42f, iy - ir * 0.42f, ir * 0.84f, ir * 0.84f);
        SolidBrush spec(Col(0xFFF6E0, 230));
        g.FillEllipse(&spec, ix - ir * 0.50f, iy - ir * 0.55f, ir * 0.38f, ir * 0.30f);
        GraphicsPath lid;
        lid.AddBezier(P(s * 0.235f, -0.065f), P(s * 0.305f, -0.124f), P(s * 0.445f, -0.130f), P(s * 0.520f, -0.078f));
        Pen lp(Col(0x0A0808, 245), std::max(1.4f, 0.050f * R));
        lp.SetStartCap(LineCapRound); lp.SetEndCap(LineCapRound);
        g.DrawPath(&lp, &lid);
        GraphicsPath low;
        low.AddBezier(P(s * 0.27f, -0.052f), P(s * 0.34f, -0.028f), P(s * 0.44f, -0.028f), P(s * 0.50f, -0.058f));
        Pen ll(Col(0x16100E, 140), std::max(1.0f, 0.022f * R));
        g.DrawPath(&ll, &low);
    }

    // heavy scowling brows
    for (int side = -1; side <= 1; side += 2) {
        float s = (float)side;
        GraphicsPath brow;
        brow.AddBezier(P(s * 0.66f, -0.26f), P(s * 0.50f, -0.38f), P(s * 0.28f, -0.36f), P(s * 0.10f, -0.20f));
        brow.AddBezier(P(s * 0.10f, -0.20f), P(s * 0.08f, -0.16f), P(s * 0.10f, -0.12f), P(s * 0.14f, -0.115f));
        brow.AddBezier(P(s * 0.14f, -0.115f), P(s * 0.32f, -0.235f), P(s * 0.50f, -0.215f), P(s * 0.66f, -0.17f));
        brow.CloseFigure();
        SolidBrush bb(Col(0x111316, 245));
        g.FillPath(&bb, &brow);
        Pen hp(Col(0x4A4038, 80), std::max(1.0f, 0.022f * R));
        for (int k = 0; k < 4; ++k) {
            float t = 0.15f + 0.2f * (float)k;
            float ax = s * (0.62f - 0.42f * t), ay = -0.30f + 0.11f * t;
            g.DrawLine(&hp, px(ax), py(ay), px(ax - s * 0.06f), py(ay + 0.06f));
        }
    }

    // scar across the right eye (image left)
    {
        Pen scar(Col(0x2A1B1B, 140), std::max(1.5f, 0.05f * R));
        scar.SetStartCap(LineCapRound); scar.SetEndCap(LineCapRound);
        g.DrawBezier(&scar, P(-0.46f, -0.44f), P(-0.49f, -0.32f), P(-0.49f, -0.20f), P(-0.50f, -0.08f));
        Pen scarHi(Col(0xE0C6BE, 150), std::max(1.0f, 0.022f * R));
        scarHi.SetStartCap(LineCapRound); scarHi.SetEndCap(LineCapRound);
        g.DrawBezier(&scarHi, P(-0.475f, -0.43f), P(-0.505f, -0.32f), P(-0.505f, -0.20f), P(-0.515f, -0.08f));
        Pen scar2(Col(0xC9A9A4, 120), std::max(1.0f, 0.028f * R));
        scar2.SetStartCap(LineCapRound); scar2.SetEndCap(LineCapRound);
        g.DrawBezier(&scar2, P(-0.47f, 0.0f), P(-0.48f, 0.08f), P(-0.46f, 0.16f), P(-0.43f, 0.24f));
    }

    // nose
    {
        GraphicsPath ns;
        ns.AddBezier(P(0.06f, -0.20f), P(0.14f, -0.04f), P(0.18f, 0.14f), P(0.22f, 0.28f));
        ns.AddBezier(P(0.22f, 0.28f), P(0.20f, 0.36f), P(0.12f, 0.38f), P(0.06f, 0.32f));
        ns.AddBezier(P(0.06f, 0.32f), P(0.07f, 0.14f), P(0.04f, 0.00f), P(0.02f, -0.16f));
        ns.CloseFigure();
        SolidBrush nb(Col(0x14181E, 165));
        g.FillPath(&nb, &ns);

        GraphicsPath bh;
        bh.AddBezier(P(-0.055f, -0.18f), P(-0.03f, -0.20f), P(0.01f, -0.20f), P(0.03f, -0.16f));
        bh.AddBezier(P(0.03f, -0.16f), P(0.05f, 0.00f), P(0.055f, 0.16f), P(0.045f, 0.26f));
        bh.AddBezier(P(0.045f, 0.26f), P(0.00f, 0.30f), P(-0.045f, 0.28f), P(-0.05f, 0.22f));
        bh.AddBezier(P(-0.05f, 0.22f), P(-0.04f, 0.08f), P(-0.045f, -0.06f), P(-0.055f, -0.18f));
        bh.CloseFigure();
        SolidBrush hb(Col(0xEFF1F4, 135));
        g.FillPath(&hb, &bh);

        Glow(g, px(0.0f), py(0.285f), 0.12f * R, 0.09f * R, 0xF0F2F4, 88);
        SolidBrush hole(Col(0x08090C, 225));
        g.FillEllipse(&hole, px(-0.165f), py(0.325f), 0.105f * R, 0.050f * R);
        g.FillEllipse(&hole, px(0.060f), py(0.325f), 0.105f * R, 0.050f * R);
        Pen wing(Col(0x14171C, 140), std::max(1.0f, 0.03f * R));
        wing.SetStartCap(LineCapRound); wing.SetEndCap(LineCapRound);
        g.DrawBezier(&wing, P(-0.205f, 0.22f), P(-0.235f, 0.28f), P(-0.225f, 0.34f), P(-0.18f, 0.365f));
        g.DrawBezier(&wing, P(0.205f, 0.22f), P(0.235f, 0.28f), P(0.225f, 0.34f), P(0.18f, 0.365f));
        Pen under(Col(0x0C0E12, 175), std::max(1.0f, 0.040f * R));
        under.SetStartCap(LineCapRound); under.SetEndCap(LineCapRound);
        g.DrawBezier(&under, P(-0.10f, 0.385f), P(-0.04f, 0.405f), P(0.04f, 0.405f), P(0.10f, 0.385f));
    }
    // nasolabial folds
    for (int side = -1; side <= 1; side += 2) {
        float s = (float)side;
        Pen nl(Col(0x15181D, 90), std::max(1.0f, 0.03f * R));
        nl.SetStartCap(LineCapRound); nl.SetEndCap(LineCapRound);
        g.DrawBezier(&nl, P(s * 0.225f, 0.235f), P(s * 0.30f, 0.32f), P(s * 0.36f, 0.40f), P(s * 0.40f, 0.52f));
    }

    // full beard wrapping the jaw
    {
        GraphicsPath beard;
        beard.AddBezier(P(-0.80f, -0.06f), P(-0.88f, 0.20f), P(-0.86f, 0.50f), P(-0.72f, 0.78f));
        beard.AddBezier(P(-0.72f, 0.78f), P(-0.58f, 1.06f), P(-0.34f, 1.24f), P(-0.12f, 1.30f));
        beard.AddBezier(P(-0.12f, 1.30f), P(-0.04f, 1.33f), P(0.04f, 1.33f), P(0.12f, 1.30f));
        beard.AddBezier(P(0.12f, 1.30f), P(0.34f, 1.24f), P(0.58f, 1.06f), P(0.72f, 0.78f));
        beard.AddBezier(P(0.72f, 0.78f), P(0.86f, 0.50f), P(0.88f, 0.20f), P(0.80f, -0.06f));
        beard.AddBezier(P(0.80f, -0.06f), P(0.74f, 0.08f), P(0.72f, 0.24f), P(0.66f, 0.36f));
        beard.AddBezier(P(0.66f, 0.36f), P(0.58f, 0.46f), P(0.48f, 0.46f), P(0.40f, 0.44f));
        beard.AddBezier(P(0.40f, 0.44f), P(0.26f, 0.41f), P(0.12f, 0.40f), P(0.0f, 0.405f));
        beard.AddBezier(P(0.0f, 0.405f), P(-0.12f, 0.40f), P(-0.26f, 0.41f), P(-0.40f, 0.44f));
        beard.AddBezier(P(-0.40f, 0.44f), P(-0.48f, 0.46f), P(-0.58f, 0.46f), P(-0.66f, 0.36f));
        beard.AddBezier(P(-0.66f, 0.36f), P(-0.72f, 0.24f), P(-0.74f, 0.08f), P(-0.80f, -0.06f));
        beard.CloseFigure();
        LinearGradientBrush bb(RectF(px(-0.9f), py(-0.1f), 1.8f * R, 1.45f * R),
                               Col(0x2E241E), Col(0x0A0807), LinearGradientModeVertical);
        g.FillPath(&bb, &beard);

        // hair strands
        Rng br(0xBE4ADu);
        for (int i = 0; i < 90; ++i) {
            float x = br.range(-0.70f, 0.70f);
            float y0 = br.range(0.30f, 1.05f);
            if (fabsf(x) < 0.37f && y0 > 0.40f && y0 < 0.77f) continue;
            float len = br.range(0.07f, 0.20f);
            float dx = x * br.range(0.10f, 0.35f);
            BYTE a = (BYTE)br.range(45.0f, 115.0f);
            uint32_t c = br.next01() < 0.35f ? 0x8A7058 : 0x5A4738;
            float lw = std::max(1.0f, br.range(0.012f, 0.028f) * R);
            Pen p(Col(c, a), lw);
            p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
            g.DrawBezier(&p, P(x, y0), P(x + dx * 0.3f, y0 + len * 0.35f), P(x + dx * 0.7f, y0 + len * 0.7f), P(x + dx, y0 + len));
        }
        // ragged fringe along the bottom
        for (int i = 0; i < 30; ++i) {
            float x = br.range(-0.62f, 0.62f);
            float yb = 1.30f - 0.44f * x * x;
            float len = br.range(0.05f, 0.15f);
            uint32_t c = br.next01() < 0.4f ? 0x3A2E26 : 0x120E0C;
            Pen p(Col(c, 220), std::max(1.0f, 0.020f * R));
            p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
            g.DrawLine(&p, px(x), py(yb - 0.06f), px(x + x * 0.08f + br.range(-0.04f, 0.04f)), py(yb + len));
        }
        // subtle light on the beard
        Glow(g, px(-0.52f), py(0.50f), 0.30f * R, 0.42f * R, 0x8A96A4, 34);
        Glow(g, px(0.55f), py(0.55f), 0.30f * R, 0.42f * R, 0xFF8A3C, 44);
    }

    // mouth opening carved out of the beard
    {
        GraphicsPath mo;
        mo.AddBezier(P(-0.27f, 0.56f), P(-0.29f, 0.49f), P(-0.16f, 0.47f), P(0.0f, 0.48f));
        mo.AddBezier(P(0.0f, 0.48f), P(0.16f, 0.47f), P(0.29f, 0.49f), P(0.27f, 0.56f));
        mo.AddBezier(P(0.27f, 0.56f), P(0.25f, 0.65f), P(0.13f, 0.71f), P(0.0f, 0.71f));
        mo.AddBezier(P(0.0f, 0.71f), P(-0.13f, 0.71f), P(-0.25f, 0.65f), P(-0.27f, 0.56f));
        mo.CloseFigure();
        LinearGradientBrush mb(RectF(px(-0.30f), py(0.45f), 0.60f * R, 0.28f * R),
                               Col(0x3E383C), Col(0x1A171A), LinearGradientModeVertical);
        g.FillPath(&mb, &mo);
    }
    // lips, set in a hard scowl
    {
        GraphicsPath ul;
        ul.AddBezier(P(-0.235f, 0.565f), P(-0.12f, 0.535f), P(-0.05f, 0.52f), P(0.0f, 0.535f));
        ul.AddBezier(P(0.0f, 0.535f), P(0.05f, 0.52f), P(0.12f, 0.535f), P(0.235f, 0.565f));
        ul.AddBezier(P(0.235f, 0.565f), P(0.12f, 0.575f), P(0.05f, 0.58f), P(0.0f, 0.578f));
        ul.AddBezier(P(0.0f, 0.578f), P(-0.05f, 0.58f), P(-0.12f, 0.575f), P(-0.235f, 0.565f));
        ul.CloseFigure();
        SolidBrush ub(Col(0x3A2725, 240));
        g.FillPath(&ub, &ul);

        GraphicsPath ll;
        ll.AddBezier(P(-0.205f, 0.585f), P(-0.10f, 0.585f), P(0.10f, 0.585f), P(0.205f, 0.585f));
        ll.AddBezier(P(0.205f, 0.585f), P(0.18f, 0.645f), P(0.08f, 0.66f), P(0.0f, 0.66f));
        ll.AddBezier(P(0.0f, 0.66f), P(-0.08f, 0.66f), P(-0.18f, 0.645f), P(-0.205f, 0.585f));
        ll.CloseFigure();
        SolidBrush lb(Col(0x4E3632, 235));
        g.FillPath(&lb, &ll);
        Glow(g, px(-0.02f), py(0.620f), 0.09f * R, 0.018f * R, 0x8A5E54, 55);

        GraphicsPath ml;
        ml.AddBezier(P(-0.26f, 0.572f), P(-0.16f, 0.560f), P(-0.05f, 0.552f), P(0.0f, 0.562f));
        ml.AddBezier(P(0.0f, 0.562f), P(0.05f, 0.552f), P(0.16f, 0.560f), P(0.26f, 0.572f));
        Pen mp(Col(0x070606, 245), std::max(1.5f, 0.05f * R));
        mp.SetStartCap(LineCapRound); mp.SetEndCap(LineCapRound);
        g.DrawPath(&mp, &ml);
        Glow(g, px(-0.30f), py(0.575f), 0.05f * R, 0.035f * R, 0x050506, 150);
        Glow(g, px(0.30f), py(0.575f), 0.05f * R, 0.035f * R, 0x050506, 150);
        Pen ch(Col(0x0E0F12, 140), std::max(1.0f, 0.035f * R));
        ch.SetStartCap(LineCapRound); ch.SetEndCap(LineCapRound);
        g.DrawBezier(&ch, P(-0.13f, 0.70f), P(-0.05f, 0.725f), P(0.05f, 0.725f), P(0.13f, 0.70f));
    }
    // moustache
    for (int side = -1; side <= 1; side += 2) {
        float s = (float)side;
        GraphicsPath st;
        st.AddBezier(P(s * 0.015f, 0.425f), P(s * 0.16f, 0.435f), P(s * 0.32f, 0.49f), P(s * 0.40f, 0.60f));
        st.AddBezier(P(s * 0.40f, 0.60f), P(s * 0.42f, 0.64f), P(s * 0.40f, 0.66f), P(s * 0.36f, 0.64f));
        st.AddBezier(P(s * 0.36f, 0.64f), P(s * 0.28f, 0.565f), P(s * 0.17f, 0.52f), P(s * 0.015f, 0.505f));
        st.CloseFigure();
        SolidBrush sb(Col(0x15110F, 245));
        g.FillPath(&sb, &st);
        Pen sh(Col(0x6E5846, 90), std::max(1.0f, 0.022f * R));
        sh.SetStartCap(LineCapRound); sh.SetEndCap(LineCapRound);
        g.DrawBezier(&sh, P(s * 0.10f, 0.46f), P(s * 0.20f, 0.49f), P(s * 0.28f, 0.54f), P(s * 0.34f, 0.60f));
    }

    // warm rim light from the fire on the right edge, faint cool light on the left
    {
        Pen rim(Col(0xFF9A52, 150), std::max(1.5f, 0.055f * R));
        rim.SetStartCap(LineCapRound); rim.SetEndCap(LineCapRound);
        g.DrawBezier(&rim, P(0.42f, -1.12f), P(0.66f, -1.02f), P(0.82f, -0.74f), P(0.86f, -0.42f));
        g.DrawBezier(&rim, P(0.86f, -0.30f), P(0.90f, -0.04f), P(0.88f, 0.18f), P(0.82f, 0.36f));
        Pen rim2(Col(0xFFB066, 90), std::max(1.0f, 0.035f * R));
        rim2.SetStartCap(LineCapRound); rim2.SetEndCap(LineCapRound);
        g.DrawBezier(&rim2, P(-0.42f, -1.12f), P(-0.66f, -1.02f), P(-0.80f, -0.76f), P(-0.84f, -0.48f));
        Pen rim3(Col(0xFFA45A, 110), std::max(1.0f, 0.040f * R));
        rim3.SetStartCap(LineCapRound); rim3.SetEndCap(LineCapRound);
        g.DrawBezier(&rim3, P(0.82f, 0.44f), P(0.76f, 0.64f), P(0.66f, 0.86f), P(0.54f, 1.04f));
    }
}

void Kratos(Graphics& g, float cx, float cy, float R)
{
    KratosBlades(g, cx, cy, R);
    KratosBody(g, cx, cy, R);
    KratosHead(g, cx, cy, R);
}



void RenderArt(Graphics& g, float LW, float LH)
{
    // stormy sky
    {
        Color cols[5] = { Col(0x040710), Col(0x0E1D34), Col(0x232331), Col(0x5A3019), Col(0x160D0A) };
        REAL pos[5] = { 0.0f, 0.30f, 0.55f, 0.78f, 1.0f };
        LinearGradientBrush sky(RectF(0, 0, LW, LH), cols[0], cols[4], LinearGradientModeVertical);
        sky.SetInterpolationColors(cols, pos, 5);
        g.FillRectangle(&sky, 0.0f, 0.0f, LW, LH);
    }
    // fire glow on the horizon
    Glow(g, LW * 0.67f, LH * 0.69f, LW * 0.64f, LH * 0.40f, 0xFF6A28, 160);
    Glow(g, LW * 0.67f, LH * 0.71f, LW * 0.30f, LH * 0.17f, 0xFFB45C, 160);

    // soft storm clouds
    {
        Rng r(0xC10D5u);
        for (int i = 0; i < 34; ++i) {
            float cx = r.range(-0.08f, 1.08f) * LW;
            float cy = r.range(-0.06f, 0.42f) * LH;
            float rx = r.range(0.12f, 0.30f) * LW;
            float ry = rx * r.range(0.20f, 0.34f);
            bool underlit = cy > 0.27f * LH && r.next01() < 0.55f;
            for (int k = 0; k < 3; ++k) {
                float f = 1.0f - 0.26f * (float)k;
                uint32_t col = underlit ? 0x8A4A20 : 0x02050A;
                BYTE a = underlit ? (BYTE)(34 - 9 * k) : (BYTE)(40 - 11 * k);
                SolidBrush b(Col(col, a));
                g.FillEllipse(&b, cx - rx * f, cy - ry * f, rx * 2.0f * f, ry * 2.0f * f);
            }
        }
    }
    // lightning strikes
    Bolt(g, LW * 0.615f, 0.0f, LW * 0.560f, LH * 0.48f, LW * 0.03f, 0x51A7u, 16, 205);
    Bolt(g, LW * 0.885f, 0.0f, LW * 0.920f, LH * 0.40f, LW * 0.020f, 0x9E31u, 13, 150);
    Bolt(g, LW * 0.455f, 0.0f, LW * 0.500f, LH * 0.28f, LW * 0.014f, 0x2C0Du, 8, 105);

    // distant Greek temple on the right horizon
    Temple(g, LW * 0.925f, LH * 0.695f, LW * 0.185f, LH * 0.195f);

    // rocky ridge behind the hero
    {
        PointF farPts[] = {
            PointF(LW * 0.50f, LH), PointF(LW * 0.55f, LH * 0.86f), PointF(LW * 0.62f, LH * 0.81f), PointF(LW * 0.67f, LH * 0.85f),
            PointF(LW * 0.73f, LH * 0.80f), PointF(LW * 0.78f, LH * 0.84f), PointF(LW * 0.84f, LH * 0.81f), PointF(LW * 0.90f, LH * 0.86f),
            PointF(LW * 0.95f, LH * 0.82f), PointF(LW, LH * 0.85f), PointF(LW, LH)
        };
        SolidBrush farB(Col(0x04060A, 250));
        g.FillPolygon(&farB, farPts, (INT)(sizeof(farPts) / sizeof(farPts[0])));
        Pen ridge(Col(0xF0954E, 90), 1.2f);
        g.DrawLines(&ridge, farPts + 1, 9);
        PointF nearR[] = {
            PointF(0, LH), PointF(0, LH * 0.90f), PointF(LW * 0.10f, LH * 0.87f), PointF(LW * 0.21f, LH * 0.90f), PointF(LW * 0.33f, LH * 0.86f),
            PointF(LW * 0.45f, LH * 0.89f), PointF(LW * 0.57f, LH * 0.85f), PointF(LW * 0.68f, LH * 0.90f), PointF(LW * 0.80f, LH * 0.87f),
            PointF(LW * 0.91f, LH * 0.90f), PointF(LW, LH * 0.88f), PointF(LW, LH)
        };
        LinearGradientBrush nearG(RectF(0, LH * 0.84f, LW, LH * 0.16f), Color(1, 0x0C, 0x10, 0x17), Color(1, 0x02, 0x03, 0x05), LinearGradientModeVertical);
        g.FillPolygon(&nearG, nearR, (INT)(sizeof(nearR) / sizeof(nearR[0])));
    }

    // Kratos (original stylised hero illustration)
    float R = std::min(LW, LH) * 0.140f;
    Kratos(g, LW * 0.705f, LH * 0.440f, R);

    // embers drifting through the frame
    {
        Rng r(0xE3B3Au);
        for (int i = 0; i < 150; ++i) {
            float t = r.next01();
            float x = LW * (0.34f + 0.68f * t);
            float y = LH * r.range(0.16f, 0.96f);
            float sz = 1.2f + 3.4f * r.next01() * r.next01() * r.next01() + 1.0f;
            BYTE a = (BYTE)(70 + 170 * r.next01());
            uint32_t col = r.next01() < 0.35f ? 0xFFE6B6 : (r.next01() < 0.6f ? 0xFFB05A : 0xFF7B2E);
            if (sz > 2.4f) Glow(g, x, y, sz * 5.0f, sz * 5.0f, 0xFF7B2E, (BYTE)(a / 2));
            SolidBrush b(Col(col, a));
            g.FillEllipse(&b, x - sz * 0.5f, y - sz * 0.5f, sz, sz);
        }
        Pen streak(Col(0xFFA45A, 95), 1.2f);
        for (int i = 0; i < 24; ++i) {
            float x = LW * r.range(0.36f, 1.0f);
            float y = LH * r.range(0.25f, 0.9f);
            float len = r.range(6.0f, 24.0f);
            g.DrawLine(&streak, x, y, x + len * 0.35f, y - len);
        }
    }
}

void RenderOverlays(Graphics& g, float LW, float LH)
{
    // darken the left side (menu panel / text legibility)
    {
        Color cols[3] = { Col(0x04060A, 195), Col(0x04060A, 105), Col(0x04060A, 0) };
        REAL pos[3] = { 0.0f, 0.30f, 0.60f };
        LinearGradientBrush br(RectF(0, 0, LW, LH), cols[0], cols[2], LinearGradientModeHorizontal);
        br.SetInterpolationColors(cols, pos, 3);
        g.FillRectangle(&br, 0.0f, 0.0f, LW, LH);
    }
    // top strip and bottom strip
    {
        LinearGradientBrush top(RectF(0, 0, LW, 110.0f), Col(0x030406, 150), Col(0x030406, 0), LinearGradientModeVertical);
        g.FillRectangle(&top, 0.0f, 0.0f, LW, 110.0f);
        LinearGradientBrush bot(RectF(0, LH - 170.0f, LW, 170.0f), Col(0x030406, 0), Col(0x030406, 195), LinearGradientModeVertical);
        g.FillRectangle(&bot, 0.0f, LH - 170.0f, LW, 170.0f);
    }
    // vignette
    {
        GraphicsPath p;
        p.AddRectangle(RectF(0, 0, LW, LH));
        PathGradientBrush pg(&p);
        pg.SetCenterPoint(PointF(LW * 0.60f, LH * 0.50f));
        pg.SetCenterColor(Color(0, 0, 0, 0));
        Color edge(88, 0, 0, 0);
        int cnt = 1;
        pg.SetSurroundColors(&edge, &cnt);
        g.FillPath(&pg, &p);
    }
}

void RenderBackground(Graphics& g, int W, int H, float s, Bitmap* hero, float LW, float LH)
{
    g.ScaleTransform(s, s);
    if (hero) {
        float iw = (float)hero->GetWidth(), ih = (float)hero->GetHeight();
        if (iw > 0.0f && ih > 0.0f) {
            float sc = std::max(LW / iw, LH / ih);
            float dw = iw * sc, dh = ih * sc;
            g.DrawImage(hero, RectF((LW - dw) * 0.5f, (LH - dh) * 0.5f, dw, dh));
        }
    } else {
        RenderArt(g, LW, LH);
    }
    RenderOverlays(g, LW, LH);
}

// ---------------------------------------------------------------------------
// shared UI bits
// ---------------------------------------------------------------------------

struct Readiness {
    std::wstring pill;
    std::wstring head;
    uint32_t col = kText2;
};

Readiness GetReadiness(const AppState& a)
{
    Readiness r;
    if (a.RuntimeActive() && a.optimizing) { r.pill = L"OTIMIZANDO SHADERS\u2026"; r.head = L"Otimizando shaders\u2026"; r.col = kGold; }
    else if (a.RuntimeActive())   { r.pill = L"EM EXECU\u00c7\u00c3O";      r.head = L"Em execu\u00e7\u00e3o";                r.col = kOk; }
    else if (a.WorkerActive())    { r.pill = L"PREPARANDO\u2026";           r.head = L"Preparando\u2026";                  r.col = kWarn; }
    else if (a.CanPlay(nullptr))  { r.pill = L"PRONTO PARA JOGAR";        r.head = L"Pronto para jogar";                r.col = kOk; }
    else if (a.loc.ok)            { r.pill = L"FALTA PREPARAR";           r.head = L"Jogo localizado \u2014 falta preparar"; r.col = kGold; }
    else if (a.loc.needs_decrypt) { r.pill = L"PREPARA\u00c7\u00c3O NECESS\u00c1RIA"; r.head = L"Execut\u00e1vel requer prepara\u00e7\u00e3o"; r.col = kWarn; }
    else                          { r.pill = L"N\u00c3O LOCALIZADO";      r.head = L"Jogo n\u00e3o localizado";         r.col = kErr; }
    return r;
}

float StatusPill(Canvas& c, float x, float y, const std::wstring& text, uint32_t col, float h = 26.0f)
{
    float tw = c.TextW(text, 10.0f, 1);
    float w = 30.0f + tw + 14.0f;
    c.RoundFillStroke(x, y, w, h, h / 2.0f, 0x0B1017, 215, col, 115, 1.0f);
    c.Ring(x + 14.0f, y + h / 2.0f, 12.0f, col, 70, 1.0f);
    c.Dot(x + 14.0f, y + h / 2.0f, 6.5f, col);
    c.Text(text, 10.0f, 1, col, x + 24.0f, y - 0.5f, tw + 8.0f, h, 0, 1, false, false);
    return w;
}

// Page header shared by the five content pages. Body content starts at y = 136.
float PaintPageHeader(Canvas& c, const std::wstring& kicker, const std::wstring& title, const std::wstring& sub)
{
    const float x = kContentX;
    const float w = c.LW() - kContentX - kMargin;
    float y = kCapH + 17.0f;
    if (c.ui.section != 0) {
        const float bw = 92.0f, bh = 26.0f;
        const float bx = c.LW() - kMargin - bw;
        const float by = kCapH + 17.0f;
        bool hover = c.ui.hover == ID_GO_HOME;
        bool down = hover && c.ui.press == ID_GO_HOME;
        c.RoundFillStroke(bx, by, bw, bh, 8.0f, 0x0E1218, hover ? 205 : 150, 0xFFFFFF, hover ? 75 : 34, 1.0f);
        if (down) c.FillRound(bx + 1.0f, by + 1.0f, bw - 2.0f, bh - 2.0f, 7.0f, 0xFFFFFF, 16);
        c.Text(L"\u2190  IN\u00cdCIO", 10.5f, 1, hover ? 0xFFFFFF : 0xC9D3DE, bx, by - 0.5f, bw, bh, 1, 1, false, false);
        c.Reg(ID_GO_HOME, bx, by, bw, bh);
    }
    c.Tracked(kicker, 10.0f, L"Segoe UI", true, 1.9f, kGold, 255, x, y, 13.0f, 0);
    y += 16.0f;
    // soft shadow + serif title
    c.Text(title, 26.0f, 2, 0x000000, x + 1.5f, y + 2.0f, w, 34.0f, 0, 0, false, true, false, L"Georgia");
    c.TextA(title, 26.0f, 2, kText, 255, x, y, w, 34.0f, 0, 0, false, true, false, L"Georgia");
    y += 37.0f;
    if (!sub.empty()) c.Text(sub, 11.5f, 0, 0xA9B6C4, x, y, w, 18.0f, 0, 0, false, true);
    return 136.0f;
}

// ---------------------------------------------------------------------------
// caption bar (frameless window chrome)
// ---------------------------------------------------------------------------

float WindowButtonW() { return 46.0f; }
int WindowButtonCount() { return 3; }

void PaintCaption(Canvas& c)
{
    AppState& a = c.app;
    UiState& ui = c.ui;
    const float W = c.LW();
    c.VGrad(0, 0, W, kCapH, 0x05070C, 215, 0x05070C, 105);
    c.Line(0, kCapH, W, kCapH, 0xFFFFFF, 24, 1.0f);

    // serif gold logo + RECOMP badge
    static const uint32_t kLogo[] = { 0xFFF4D8, 0xEBC172, 0xAD6F2A };
    float tw = c.TrackedGrad(L"GOD OF WAR III", 19.0f, L"Georgia", true, 1.5f, kLogo, 3, kMargin, 0, kCapH, 1);
    float bx = kMargin + tw + 12.0f;
    float bw = c.TextW(L"RECOMP", 9.0f, 1) + 16.0f;
    float by = (kCapH - 18.0f) / 2.0f;
    c.RoundFillStroke(bx, by, bw, 18.0f, 5.0f, 0x2A1A12, 220, 0xFF9A52, 150, 1.0f);
    c.Text(L"RECOMP", 9.0f, 1, 0xFFC98A, bx, by - 0.5f, bw, 18.0f, 1, 1, false, false);

    // window buttons
    const float btw = WindowButtonW();
    const int n = WindowButtonCount();
    const int ids[3] = { ID_MIN, ID_MAX, ID_CLOSE };
    const int icons[3] = { IcoMin, ui.maximized ? IcoRestore : IcoMax, IcoX };
    for (int i = 0; i < n; ++i) {
        float x = W - btw * (float)(n - i);
        bool hover = ui.hover == ids[i];
        bool down = hover && ui.press == ids[i];
        if (hover) {
            if (ids[i] == ID_CLOSE) c.Fill(x, 0, btw, kCapH, 0xC42B1C, down ? 255 : 232);
            else c.Fill(x, 0, btw, kCapH, 0xFFFFFF, down ? 40 : 22);
        }
        uint32_t icol = (hover && ids[i] == ID_CLOSE) ? 0xFFFFFF : 0xD6DEE8;
        c.Icon(icons[i], x + btw * 0.5f, kCapH * 0.5f, 15.0f, icol);
        c.Reg(ids[i], x, 0, btw, kCapH);
    }

    // ONLINE pill (the launcher itself is local; the pill mirrors the runtime/worker socket-free status)
    float onlinePx = 0.0f;
    {
        const std::wstring label = L"ONLINE";
        float lw = c.TrackedW(label, 10.0f, L"Segoe UI", true, 1.4f);
        float pw = lw + 38.0f, ph = 22.0f;
        float px = W - btw * (float)n - 14.0f - pw;
        float py = (kCapH - ph) / 2.0f;
        onlinePx = px;
        c.RoundFillStroke(px, py, pw, ph, ph / 2.0f, 0x08110C, 195, kOk, 70, 1.0f);
        c.Ring(px + 14.0f, py + ph / 2.0f, 11.0f, kOk, 70, 1.0f);
        c.Dot(px + 14.0f, py + ph / 2.0f, 6.0f, kOk);
        c.Tracked(label, 10.0f, L"Segoe UI", true, 1.4f, 0x9FE8BC, 255, px + 23.0f, py, ph, 1);
    }

    // background music toggle: lit while a track is loaded and playing
    {
        const std::wstring label = L"M\u00daSICA";
        float tw = c.TrackedW(label, 10.0f, L"Segoe UI", true, 1.4f);
        float ph = 22.0f;
        float mw = 15.0f + 6.0f + tw + 14.0f;
        float mx = onlinePx - 8.0f - mw;
        float my = (kCapH - ph) / 2.0f;
        bool on = a.settings.music != 0 && music::Active();
        bool hover = ui.hover == ID_MUSIC;
        uint32_t accent = on ? kOk : 0x8E9AA8;
        c.RoundFillStroke(mx, my, mw, ph, ph / 2.0f, on ? 0x08110C : 0x0B0F15, 195,
                          hover ? (on ? kOk : 0xFFFFFF) : accent, hover ? 150 : (on ? 70 : 45), 1.0f);
        c.Icon(IcoMusic, mx + 15.0f, my + ph * 0.5f, 13.0f, accent);
        c.Tracked(label, 10.0f, L"Segoe UI", true, 1.4f, on ? 0x9FE8BC : 0x8E9AA8, 255, mx + 24.0f, my, ph, 1);
        c.Reg(ID_MUSIC, mx, my, mw, ph);
        g_music_hit.left = (LONG)(mx * c.s);
        g_music_hit.top = (LONG)(my * c.s);
        g_music_hit.right = (LONG)((mx + mw) * c.s);
        g_music_hit.bottom = (LONG)((my + ph) * c.s);
    }
    (void)a;
}

// ---------------------------------------------------------------------------
// left sidebar: JOGAR + navigation + game summary + play stats
// ---------------------------------------------------------------------------

void PaintSidebar(Canvas& c)
{
    AppState& a = c.app;
    UiState& ui = c.ui;
    const float x = kMargin;
    const float y = kCapH + 16.0f;
    const float w = kPanelW;
    const float h = c.LH() - y - 58.0f;
    const float pad = 16.0f;
    const float ix = x + pad;
    const float iw = w - 2.0f * pad;

    c.Glass(x, y, w, h, 14.0f, 204);

    // JOGAR
    bool canPlay = a.CanPlay(nullptr);
    std::wstring playLabel = a.RuntimeActive() ? (a.optimizing ? L"OTIMIZANDO" : L"EM EXECU\u00c7\u00c3O") : L"JOGAR";
    float jy = y + pad;
    c.Button(ID_PLAY, ix, jy, iw, 58.0f, playLabel, BtnStyle::Primary, canPlay, IcoPlay, 15.0f);

    // status pill
    Readiness rd = GetReadiness(a);
    float py = jy + 58.0f + 11.0f;
    StatusPill(c, ix, py, rd.pill, rd.col);

    // navigation
    struct Nav { const wchar_t* label; int icon; int id; int section; bool danger; };
    const Nav nav[] = {
        { L"CONFIGURA\u00c7\u00d5ES", IcoGear,     ID_TAB_BASE + 2, 2, false },
        { L"ATUALIZA\u00c7\u00d5ES",  IcoDownload, ID_TAB_BASE + 4, 4, false },
        { L"MODS / DUBLAGEM",        IcoWrench,   ID_TAB_BASE + 1, 1, false },
        { L"GR\u00c1FICOS",          IcoMonitor,  ID_TAB_BASE + 3, 3, false },
        { L"SAIR",                   IcoPower,    ID_EXIT,         -1, true },
    };
    float my = py + 26.0f + 15.0f;
    for (const Nav& n : nav) {
        bool active = n.section >= 0 && ui.section == n.section;
        bool hover = ui.hover == n.id;
        bool down = hover && ui.press == n.id;
        uint32_t fill = 0, border = 0, textCol = 0xD6DEE7, iconCol = 0xA9B6C4;
        BYTE fa = 0, ba = 0;
        if (active) {
            fill = 0x3B2213; fa = 228; border = 0xFF9A52; ba = 140; textCol = 0xFFE9D6; iconCol = kOrange;
        } else if (n.danger && hover) {
            fill = 0x6E241C; fa = down ? 235 : 195; border = 0xE06A5C; ba = 140; textCol = 0xFFDAD4; iconCol = 0xFF9C90;
        } else if (hover) {
            fill = 0xFFFFFF; fa = down ? 28 : 15; border = 0xFFFFFF; ba = 28; textCol = 0xFFFFFF; iconCol = 0xE6EDF4;
        }
        if (fa > 0) c.RoundFillStroke(ix, my, iw, 42.0f, 9.0f, fill, fa, border, ba, 1.0f);
        if (active) c.FillRound(ix + 1.5f, my + 10.0f, 3.0f, 22.0f, 1.5f, kOrange);
        c.Icon(n.icon, ix + 24.0f, my + 21.0f, 16.0f, iconCol);
        bool showBadge = n.section == 4 && a.UpdateAvailable();
        c.Text(n.label, 12.5f, 1, textCol, ix + 44.0f, my, iw - 52.0f - (showBadge ? 46.0f : 0.0f), 42.0f, 0, 1, false, false);
        if (showBadge) {
            float bw = c.TextW(L"NOVA", 8.5f, 1) + 16.0f;
            float bx = ix + iw - bw - 8.0f;
            c.RoundFillStroke(bx, my + 11.0f, bw, 20.0f, 10.0f, 0x4C2C1B, 235, 0xFF9A52, 190, 1.0f);
            c.Text(L"NOVA", 8.5f, 1, 0xFFE2C6, bx, my + 11.0f, bw, 20.0f, 1, 1, false, false);
        }
        c.Reg(n.id, ix, my, iw, 42.0f);
        my += 46.0f;
    }
    my -= 6.0f;

    // game summary
    float dy = my + 12.0f;
    c.Line(ix, dy, ix + iw, dy, 0xFFFFFF, 22, 1.0f);
    c.Tracked(L"JOGO", 9.5f, L"Segoe UI", true, 1.6f, 0x8491A0, 255, ix, dy + 13.0f, 12.0f, 0);
    std::wstring title = a.loc.title.empty() ? L"God of War III" : a.loc.title;
    c.Text(title, 19.0f, 2, 0xF2F5F9, ix, dy + 29.0f, iw, 26.0f, 0, 0, false, true, false, L"Georgia");

    float chy = dy + 62.0f;
    float chx = ix;
    auto placeChip = [&](const std::wstring& label, BYTE fa, uint32_t fc, BYTE ba, uint32_t bc, uint32_t tc) {
        float cw = c.TextW(label, 10.5f, 1) + 22.0f;
        if (chx + cw > ix + iw && chx > ix) { chx = ix; chy += 28.0f; }
        c.Chip(chx, chy, label, fa, fc, ba, bc, tc, 22.0f, 10.5f);
        chx += cw + 6.0f;
    };
    placeChip(L"PC", 228, 0x4A2915, 230, 0xFF9A52, 0xFFE2C8);
    if (a.loc.pc_layout) placeChip(L"data\\ + saves\\", 210, 0x141C25, 190, 0x3A4857, 0xC9D3DE);
    if (a.loc.sfo.valid && !a.loc.sfo.app_ver.empty()) placeChip(L"v" + a.loc.sfo.app_ver, 210, 0x141C25, 190, 0x3A4857, 0xC9D3DE);

    // stats block is anchored to the bottom of the panel
    const float statsY = y + h - pad - 62.0f;

    // folder / executable summary (drawn only when there is room above the stats)
    float infoY = chy + 22.0f + 12.0f;
    if (infoY + 64.0f < statsY - 14.0f) {
        auto infoRow = [&](float ry, const wchar_t* label, const std::wstring& value, uint32_t vcol) {
            c.Tracked(label, 9.0f, L"Segoe UI", true, 1.5f, 0x7E8B9A, 255, ix, ry, 11.0f, 0);
            c.Text(value, 11.0f, 0, vcol, ix, ry + 13.0f, iw, 17.0f, 0, 0, false, true, true, nullptr, 5);
        };
        bool locatedAny = a.loc.ok || a.loc.needs_decrypt;
        std::wstring folder = locatedAny ? a.loc.vfs_root : a.settings.game_dir;
        infoRow(infoY, L"PASTA DO JOGO", folder.empty() ? L"(\u2014)" : folder, locatedAny ? 0xC9D3DE : 0x9FAEBC);
        std::wstring exe;
        uint32_t exeCol = 0xC9D3DE;
        if (a.loc.ok) exe = util::FileName(a.loc.elf_path);
        else if (!a.loc.bin_path.empty()) {
            exe = util::FileName(a.loc.bin_path) + (a.loc.needs_decrypt ? L"  \u00b7 protegido" : L"");
            exeCol = a.loc.needs_decrypt ? kWarn : 0xC9D3DE;
        } else exe = L"\u2014";
        infoRow(infoY + 36.0f, L"EXECUT\u00c1VEL", exe, exeCol);
    }

    // play stats
    c.Line(ix, statsY - 12.0f, ix + iw, statsY - 12.0f, 0xFFFFFF, 22, 1.0f);
    uint64_t played = a.settings.played_seconds;
    if (a.RuntimeActive()) played += a.ElapsedSeconds(a.runtime_start_tick);
    std::wstring lastTxt = util::FormatLastAccess(a.settings.last_play_utc, util::UnixNow());
    const float colW = (iw - 14.0f) / 2.0f;
    c.Tracked(L"TEMPO JOGADO", 9.0f, L"Segoe UI", true, 1.4f, 0x8491A0, 255, ix, statsY + 2.0f, 12.0f, 0);
    c.Text(util::FormatPlaytime(played), 17.0f, 1, 0xF3F6FA, ix, statsY + 18.0f, colW, 24.0f, 0, 0, false, false);
    c.Tracked(L"\u00daLTIMO ACESSO", 9.0f, L"Segoe UI", true, 1.4f, 0x8491A0, 255, ix + colW + 14.0f, statsY + 2.0f, 12.0f, 0);
    c.Text(lastTxt, 17.0f, 1, 0xF3F6FA, ix + colW + 14.0f, statsY + 18.0f, colW, 24.0f, 0, 0, false, true);
}

// ---------------------------------------------------------------------------
// footer + toast
// ---------------------------------------------------------------------------

void PaintFooter(Canvas& c)
{
    const float LH = c.LH();
    c.VGrad(0, LH - 46.0f, c.LW(), 46.0f, 0x030406, 120, 0x030406, 215);
    c.Line(kMargin, LH - 46.0f, c.LW() - kMargin, LH - 46.0f, 0xFFFFFF, 22, 1.0f);
    std::wstring left = std::wstring(L"GOW3-RECOMP ") + upd::CurrentVersion();
    float lw = c.TrackedW(left, 9.5f, L"Segoe UI", true, 1.5f);
    c.Tracked(left, 9.5f, L"Segoe UI", true, 1.5f, 0xD3A45E, 255, kMargin, LH - 46.0f, 46.0f, 1);
    c.Text(L"  \u00b7  launcher C++ nativo (Win32/GDI+)  \u00b7  runtime ps3recomp v0.20.0", 10.5f, 0, 0x8491A0,
           kMargin + lw, LH - 46.0f, 520.0f, 46.0f, 0, 1, false, true);
    c.Text(L"F5 atualizar  \u00b7  Ctrl+Tab trocar de p\u00e1gina  \u00b7  Enter jogar", 10.5f, 0, 0x6F7C8B,
           c.LW() - kMargin - 380.0f, LH - 46.0f, 380.0f, 46.0f, 2, 1, false, false);
}

void PaintToast(Canvas& c)
{
    std::wstring toast = c.app.ActiveToast();
    if (toast.empty()) return;
    float tw = c.TextW(toast, 12.0f, 1);
    float w = std::min(tw + 52.0f, c.LW() - 80.0f);
    float x = (c.LW() - w) / 2.0f;
    float y = c.LH() - 98.0f;
    c.FillRound(x - 2, y + 5, w + 4, 40, 12, 0x000000, 90);
    c.RoundFillStroke(x, y, w, 38.0f, 11.0f, 0x1A2029, 242, kGold, 185, 1.0f);
    c.Dot(x + 18.0f, y + 19.0f, 7.0f, kGold);
    c.Text(toast, 12.0f, 1, 0xF1F5F9, x + 28.0f, y, w - 40.0f, 38.0f, 0, 1, false, true);
}

// ---------------------------------------------------------------------------
// section 0: JOGAR (overview + next steps + recent output)
// ---------------------------------------------------------------------------

void PaintHome(Canvas& c)
{
    AppState& a = c.app;
    const float x0 = kContentX;
    const float cw = c.LW() - kContentX - kMargin;
    const float bottom = c.LH() - 58.0f;
    float y = PaintPageHeader(c, L"IN\u00cdCIO", L"God of War III",
        L"Recompila\u00e7\u00e3o est\u00e1tica para PC \u00b7 launcher nativo em C++ \u00b7 runtime ps3recomp v0.20.0");

    const Readiness rd = GetReadiness(a);
    const float sh = 136.0f;
    c.GlassH(x0, y, cw, sh, 12.0f, 210, 100);

    // headline
    const float rightW = 236.0f;
    const float rx = x0 + cw - 16.0f - rightW;
    c.Ring(x0 + 27.0f, y + 34.0f, 20.0f, rd.col, 75, 1.0f);
    c.Dot(x0 + 27.0f, y + 34.0f, 11.0f, rd.col);
    c.Text(rd.head, 21.0f, 2, rd.col, x0 + 46.0f, y + 16.0f, rx - x0 - 46.0f - 14.0f, 34.0f,
           0, 1, false, true, false, L"Georgia");

    // message line
    std::wstring why;
    bool canPlay = a.CanPlay(&why);
    bool hasProblem = !a.loc.ok && !a.loc.problem.empty();
    bool hasWarning = !a.loc.warning.empty();
    std::wstring sub;
    uint32_t subCol = 0xC3CDD8;
    if (a.RuntimeActive() && a.optimizing) {
        sub = util::Format(L"Otimizando shaders e pipelines (PID %lu, %lu s / %d s) \u2014 o runtime fecha sozinho ao terminar; log: %s",
                           (unsigned long)a.runtime_pid, (unsigned long)a.ElapsedSeconds(a.runtime_start_tick),
                           a.optimize_seconds, util::FileName(a.runtime_log).c_str());
        subCol = 0xEEDDB0;
    } else if (a.RuntimeActive()) {
        sub = util::Format(L"Runtime em execu\u00e7\u00e3o (PID %lu, %lu s) \u2014 log: %s", (unsigned long)a.runtime_pid,
                           (unsigned long)a.ElapsedSeconds(a.runtime_start_tick), util::FileName(a.runtime_log).c_str());
    } else if (a.WorkerActive()) {
        sub = util::Format(L"Executando: %s \u00b7 PID %lu \u00b7 %lu s \u2014 acompanhe em Mods / Dublagem.",
                           a.worker_title.c_str(), (unsigned long)a.worker_pid, (unsigned long)a.ElapsedSeconds(a.worker_start_tick));
        subCol = 0xEEDDB0;
    } else if (canPlay) {
        sub = L"Tudo pronto \u2014 clique em JOGAR no painel esquerdo para iniciar o runtime.";
    } else if (hasProblem) {
        sub = a.loc.problem; subCol = 0xF2C6C0;
    } else if (hasWarning) {
        sub = a.loc.warning; subCol = 0xEAD9AE;
    } else if (!why.empty()) {
        sub = why; subCol = 0xE3D5B5;
    }
    c.Text(sub, 11.5f, 0, subCol, x0 + 24.0f, y + 53.0f, rx - x0 - 24.0f - 18.0f, 38.0f, 0, 0, true, true);

    // meta line
    bool locatedAny = a.loc.ok || a.loc.needs_decrypt;
    std::wstring meta;
    if (a.loc.ok) {
        meta = a.loc.vfs_root + L"   \u00b7   " + util::FileName(a.loc.elf_path);
        if (!a.loc.sha256.empty()) meta += L"   \u00b7   SHA-256 " + a.loc.sha256.substr(0, 12) + L"\u2026";
    } else if (a.loc.needs_decrypt) {
        meta = a.loc.bin_path + L"   \u00b7   protegido";
    } else {
        meta = a.settings.game_dir.empty() ? L"Nenhuma pasta selecionada." : a.settings.game_dir;
    }
    c.Text(meta, 10.5f, 0, 0x8491A0, x0 + 24.0f, y + sh - 25.0f, cw - 48.0f, 16.0f, 0, 0, false, true, true);

    // right block: folder buttons + chips
    c.Button(ID_CHOOSE_GAMEDIR, rx, y + 18.0f, 140.0f, 32.0f, L"Alterar pasta\u2026", BtnStyle::Secondary, true, IcoFolder, 11.0f);
    std::wstring folderForOpen = locatedAny ? a.loc.vfs_root : a.settings.game_dir;
    c.Button(ID_OPEN_GAMEDIR, rx + 148.0f, y + 18.0f, 88.0f, 32.0f, L"Abrir", BtnStyle::Secondary, util::DirExists(folderForOpen), IcoArrow, 11.0f);

    float cx = rx, cy = y + 62.0f;
    cx += c.Chip(cx, cy, L"PC", 228, 0x4A2915, 230, 0xFF9A52, 0xFFE2C8, 22.0f, 10.5f) + 6.0f;
    if (a.loc.pc_layout)
        cx += c.Chip(cx, cy, L"data\\ + saves\\", 210, 0x141C25, 190, 0x3A4857, 0xC9D3DE, 22.0f, 10.5f) + 6.0f;
    else if (locatedAny)
        cx += c.Chip(cx, cy, L"layout alternativo", 210, 0x33280F, 200, 0xC79A3E, 0xF0D48A, 22.0f, 10.5f) + 6.0f;
    else
        cx += c.Chip(cx, cy, L"sem jogo", 200, 0x1B2129, 170, 0x46525F, 0xB9C3CE, 22.0f, 10.5f) + 6.0f;
    if (a.loc.sfo.valid && !a.loc.sfo.app_ver.empty() && cx + 62.0f < rx + rightW)
        c.Chip(cx, cy, L"v" + a.loc.sfo.app_ver, 210, 0x141C25, 190, 0x3A4857, 0xC9D3DE, 22.0f, 10.5f);

    // ---- next steps card
    y += sh + 12.0f;
    const float headerH = 50.0f, rowH = 28.0f;
    const float stripH = a.WorkerActive() ? 42.0f : 0.0f;
    const float cardH = headerH + 4.0f * rowH + 6.0f + stripH;
    c.GlassH(x0, y, cw, cardH, 12.0f, 210, 100);
    c.Tracked(L"PR\u00d3XIMOS PASSOS", 10.0f, L"Segoe UI", true, 1.8f, kGold, 255, x0 + 20.0f, y + 14.0f, 14.0f, 0);
    bool busy = a.WorkerActive();
    bool canPrepareAll = a.loc.ok && !busy && !a.RuntimeActive();
    c.Button(ID_STEP_ALL, x0 + cw - 16.0f - 156.0f, y + 10.0f, 156.0f, 30.0f, L"Preparar tudo", BtnStyle::Primary, canPrepareAll, IcoSync, 11.5f);

    struct Row {
        std::wstring label, detail;
        std::wstring btn; int btnId = 0; float btnW = 0.0f; bool btnOn = false;
        int state = 2;   // 0 done, 1 next, 2 pending, 3 problem
    };
    std::vector<Row> rows;
    {
        Row r;
        r.label = L"Localizar o jogo";
        if (locatedAny) {
            r.state = 0;
            r.detail = a.loc.ok ? (a.loc.pc_layout ? L"EBOOT.ELF encontrado em data\\" : L"EBOOT.ELF encontrado")
                                : L"EBOOT.BIN encontrado (protegido)";
        } else {
            r.state = 1; r.detail = L"selecione a pasta do jogo";
            r.btn = L"Escolher pasta\u2026"; r.btnId = ID_CHOOSE_GAMEDIR; r.btnW = 124.0f; r.btnOn = !busy;
        }
        rows.push_back(r);
    }
    {
        Row r;
        r.label = L"Decriptar EBOOT.BIN";
        if (a.loc.ok) { r.state = 0; r.detail = L"n\u00e3o \u00e9 necess\u00e1rio"; }
        else if (a.loc.needs_decrypt) {
            r.state = 3; r.detail = L"pendente \u2014 use o seu arquivo de chaves";
            bool haveKeys = !a.settings.keys_path.empty() && util::FileExists(a.settings.keys_path);
            r.btn = L"Decriptar\u2026"; r.btnId = ID_STEP_DECRYPT; r.btnW = 96.0f; r.btnOn = haveKeys && !busy;
        } else { r.state = 2; r.detail = L"nenhum EBOOT.BIN encontrado"; }
        rows.push_back(r);
    }
    bool liftOk = a.status.lift_header && !(a.status.lift.present && !a.status.lift_matches);
    {
        Row r;
        r.label = L"Lift PPU + SPU";
        if (liftOk) {
            r.state = 0;
            r.detail = a.status.lift.present
                ? (std::to_wstring(a.status.lift.ppu_chunks) + L" arquivo(s) PPU \u00b7 " + std::to_wstring(a.status.lift.spu_images) + L" imagem(ns) SPU")
                : L"ppu_recomp.h presente";
        } else {
            r.state = (a.status.lift_header && !a.status.lift_matches) ? 3 : 2;
            r.detail = (r.state == 3) ? L"hash do lift n\u00e3o confere \u2014 refa\u00e7a" : L"pendente";
            r.btn = L"Liftar"; r.btnId = ID_STEP_LIFT; r.btnW = 96.0f; r.btnOn = a.loc.ok && !busy;
        }
        rows.push_back(r);
    }
    {
        Row r;
        r.label = L"Compilar o runtime";
        if (a.status.runtime_exe) {
            r.state = 0; r.detail = L"Gow3Recomp.exe compilado";
            if (liftOk && !busy) { r.btn = L"Recompilar"; r.btnId = ID_STEP_BUILD; r.btnW = 96.0f; r.btnOn = true; }
        } else {
            r.state = 2; r.detail = L"pendente";
            r.btn = L"Compilar"; r.btnId = ID_STEP_BUILD; r.btnW = 96.0f; r.btnOn = a.status.lift_header && !busy;
        }
        rows.push_back(r);
    }
    // highlight the first not-done action
    bool nextMarked = false;
    for (auto& r : rows) {
        if (r.state == 0) { nextMarked = true; continue; }
        if (!nextMarked && r.state == 2) { r.state = 1; nextMarked = true; }
    }

    const float rx0 = x0 + 20.0f, rw = cw - 40.0f;
    float ry0 = y + headerH;
    for (size_t i = 0; i < rows.size(); ++i) {
        const Row& r = rows[i];
        float rowY = ry0 + (float)i * rowH;
        uint32_t dcol = r.state == 0 ? kOk : (r.state == 1 ? kGold : (r.state == 3 ? kWarn : 0x5A6673));
        if (r.state == 1) c.Ring(rx0 + 6.0f, rowY + 14.0f, 16.0f, dcol, 80, 1.0f);
        c.Dot(rx0 + 6.0f, rowY + 14.0f, 8.0f, dcol);
        c.Text(r.label, 12.0f, 1, r.state == 0 ? 0xE9EEF4 : 0xF3F6FA, rx0 + 20.0f, rowY, 168.0f, rowH, 0, 1, false, false);
        float detW = rw - 190.0f - (r.btnW > 0.0f ? r.btnW + 10.0f : 0.0f);
        c.Text(r.detail, 11.0f, 0, r.state == 0 ? 0xA9B6C4 : (r.state == 1 ? 0xEBD9B4 : (r.state == 3 ? 0xEAD9AE : 0x8491A0)),
               rx0 + 190.0f, rowY, detW, rowH, 0, 1, false, true);
        if (r.btnW > 0.0f) {
            BtnStyle bs = r.state == 1 ? BtnStyle::Primary : BtnStyle::Secondary;
            c.Button(r.btnId, rx0 + rw - r.btnW, rowY + 2.0f, r.btnW, 24.0f, r.btn, bs, r.btnOn, IcoNone, 11.0f);
        }
    }
    if (a.WorkerActive()) {
        float sy = y + headerH + 4.0f * rowH + 2.0f;
        c.Line(x0 + 20.0f, sy, x0 + cw - 20.0f, sy, 0xFFFFFF, 20, 1.0f);
        c.Dot(x0 + 26.0f, sy + 20.0f, 8.0f, kWarn);
        std::wstring ptxt = util::Format(L"Executando: %s \u00b7 PID %lu \u00b7 %lu s \u2014 saída detalhada abaixo.",
                                         a.worker_title.c_str(), (unsigned long)a.worker_pid,
                                         (unsigned long)a.ElapsedSeconds(a.worker_start_tick));
        c.Text(ptxt, 11.5f, 1, 0xEEDDB0, x0 + 40.0f, sy, cw - 40.0f - 20.0f - 112.0f, 40.0f, 0, 1, false, true);
        c.Button(ID_CANCEL_WORKER, x0 + cw - 16.0f - 104.0f, sy + 5.0f, 104.0f, 30.0f, L"Cancelar", BtnStyle::Danger, true, IcoNone, 11.5f);
    }

    // ---- recent output card
    y += cardH + 12.0f;
    float lh = bottom - y;
    if (lh < 72.0f) return;
    c.GlassH(x0, y, cw, lh, 12.0f, 210, 100);
    c.Reg(ID_GO_TOOLS, x0, y, cw, lh);
    c.Tracked(L"SA\u00cdDA RECENTE", 10.0f, L"Segoe UI", true, 1.8f, kGold, 255, x0 + 20.0f, y + 14.0f, 14.0f, 0);
    std::wstring lp = a.CurrentLogPath();
    c.Button(ID_LOG_OPEN_DIR, x0 + cw - 16.0f - 106.0f, y + 8.0f, 106.0f, 26.0f, L"Abrir pasta", BtnStyle::Ghost, util::DirExists(a.logs_dir), IcoFolder, 10.5f);
    c.Text(lp.empty() ? L"work\\logs" : util::FileName(lp), 10.5f, 0, 0x8491A0,
           x0 + cw - 132.0f - 220.0f, y + 12.0f, 220.0f, 16.0f, 2, 0, false, true, true);

    float ty = y + 40.0f;
    float maxY = y + lh - 12.0f;
    const float lineH = 15.5f;
    std::vector<std::wstring> lines = SplitLines(a.ReadLogTail(40, 24u * 1024u));
    if (lines.empty()) {
        c.Text(L"Sem sa\u00edda ainda. Use Mods / Dublagem para preparar o jogo ou clique neste cart\u00e3o para abrir a p\u00e1gina.",
               11.5f, 0, 0x8491A0, x0 + 20.0f, ty, cw - 40.0f, 40.0f, 0, 0, true, true);
    } else {
        int fit = std::max(1, (int)((maxY - ty) / lineH));
        int first = std::max(0, (int)lines.size() - fit);
        for (int i = first; i < (int)lines.size(); ++i) {
            c.Text(lines[i], 10.5f, 0, LineColor(lines[i]), x0 + 20.0f, ty, cw - 40.0f, lineH, 0, 0, false, true, true);
            ty += lineH;
        }
    }
}

// ---------------------------------------------------------------------------
// section 1: MODS / DUBLAGEM (preparation pipeline + full output)
// ---------------------------------------------------------------------------

void PaintTools(Canvas& c)
{
    AppState& a = c.app;
    UiState& ui = c.ui;
    const float x0 = kContentX;
    const float cw = c.LW() - kContentX - kMargin;
    const float bottom = c.LH() - 58.0f;
    float y = PaintPageHeader(c, L"FERRAMENTAS", L"Mods / Dublagem",
        L"Ferramentas de prepara\u00e7\u00e3o do jogo. Mods e troca de dublagem ainda n\u00e3o s\u00e3o aplicados nesta vers\u00e3o.");
    const bool busy = a.WorkerActive() || a.RuntimeActive();

    struct Step {
        const wchar_t* num;
        std::wstring title, desc, status;
        uint32_t scol = kText3;
        std::wstring btn, extra;
        int btnId = 0, extraId = 0;
        bool btnOn = false, extraOn = false;
        BtnStyle style = BtnStyle::Secondary;
    };
    std::vector<Step> steps(4);

    // 1) decrypt
    {
        Step& s = steps[0];
        s.num = L"1"; s.title = L"Decriptar EBOOT.BIN (opcional)";
        s.desc = L"Arquivo protegido \u2192 ELF leg\u00edvel usando o seu arquivo de chaves (scetool).";
        bool haveKeys = !a.settings.keys_path.empty() && util::FileExists(a.settings.keys_path);
        if (a.loc.ok) {
            s.status = L"EBOOT.ELF pronto \u2014 decripta\u00e7\u00e3o n\u00e3o \u00e9 necess\u00e1ria."; s.scol = kOk;
        } else if (a.loc.needs_decrypt) {
            s.status = haveKeys ? L"EBOOT.BIN protegido encontrado. Chaves: " + util::FileName(a.settings.keys_path)
                                : L"EBOOT.BIN protegido encontrado. Selecione o seu arquivo de chaves (\"Chaves\u2026\").";
            s.scol = kWarn; s.btnOn = haveKeys && !busy;
        } else if (!a.loc.bin_path.empty()) {
            s.status = L"EBOOT.BIN encontrado, mas n\u00e3o est\u00e1 no formato protegido reconhecido."; s.scol = kText2;
        } else {
            s.status = L"Nenhum EBOOT.BIN encontrado (s\u00f3 \u00e9 necess\u00e1rio se o execut\u00e1vel vier protegido).";
        }
        s.btn = L"Decriptar\u2026"; s.btnId = ID_STEP_DECRYPT;
        s.extra = L"Chaves\u2026"; s.extraId = ID_CHOOSE_KEYS; s.extraOn = a.loc.needs_decrypt && !busy;
    }
    // 2) lift
    {
        Step& s = steps[1];
        s.num = L"2"; s.title = L"Lift PPU + SPU";
        s.desc = L"ppu_loader \u2192 ppu_lifter \u2192 gen_hle_nids; ELFs SPU embutidos em work\\spu\\lifted.";
        if (a.status.lift_header && !(a.status.lift.present && !a.status.lift_matches)) {
            if (a.status.lift.present) {
                s.status = L"Conclu\u00eddo: " + std::to_wstring(a.status.lift.ppu_chunks) + L" arquivo(s) PPU \u00b7 " +
                           std::to_wstring(a.status.lift.spu_images) + L" imagem(ns) SPU \u00b7 " +
                           std::to_wstring(a.status.lift.elapsed_seconds) + L" s \u00b7 " + a.status.lift.finished_utc;
                if (a.status.lift.patches) s.status += L" \u00b7 patches 1.03";
            } else {
                s.status = L"work\\recomp\\ppu_recomp.h presente (sem lift-state.ini para conferir o hash).";
            }
            s.scol = kOk;
        } else if (a.status.lift_header) {
            s.status = L"O lift existente foi gerado de outro EBOOT.ELF (hash diferente) \u2014 refa\u00e7a o lift."; s.scol = kWarn;
        } else if (!a.loc.ok) {
            s.status = L"Localize o EBOOT.ELF primeiro.";
        } else {
            s.status = L"Ainda n\u00e3o feito: gera work\\recomp (C++) e work\\spu (imagens SPU).";
        }
        s.btn = L"Liftar"; s.btnId = ID_STEP_LIFT; s.btnOn = a.loc.ok && !busy;
    }
    // 3) runtime build
    {
        Step& s = steps[2];
        s.num = L"3"; s.title = L"Compilar runtime";
        s.desc = L"clang-cl + Ninja (CMake) ligam runtime\\ (Gow3Recomp) \u00e0 biblioteca ps3recomp_runtime do SDK.";
        if (a.status.runtime_exe) {
            wchar_t mb[32];
            swprintf_s(mb, L"%.1f", a.status.runtime_exe_size / (1024.0 * 1024.0));
            s.status = L"Compilado em " + a.status.runtime_exe_time + L" \u00b7 " + mb + L" MB \u00b7 Gow3Recomp.exe"; s.scol = kOk;
        } else if (!a.status.lift_header) {
            s.status = L"Fa\u00e7a o lift primeiro (work\\recomp\\ppu_recomp.h ausente).";
        } else {
            s.status = L"Ainda n\u00e3o compilado: gera build\\runtime\\Gow3Recomp.exe.";
        }
        s.btn = L"Compilar"; s.btnId = ID_STEP_BUILD; s.btnOn = a.status.lift_header && !busy;
    }
    // 4) everything
    {
        Step& s = steps[3];
        s.num = L"4"; s.title = L"Preparar tudo";
        s.desc = L"Executa o lift (se faltar ou se o hash n\u00e3o conferir) e compila o runtime em sequ\u00eancia.";
        s.status = L"Recomendado na primeira vez \u2014 roda em segundo plano e pode ser cancelado.";
        s.btn = L"Preparar tudo"; s.btnId = ID_STEP_ALL; s.btnOn = a.loc.ok && !busy;
        s.style = BtnStyle::Primary;
    }

    const float rowH = 66.0f;
    const float cardH = 4.0f * rowH + 8.0f;
    c.GlassH(x0, y, cw, cardH, 12.0f, 210, 100);
    for (int i = 0; i < 4; ++i) {
        const Step& s = steps[(size_t)i];
        float ry = y + 4.0f + (float)i * rowH;
        if (i > 0) c.Line(x0 + 20.0f, ry, x0 + cw - 20.0f, ry, 0xFFFFFF, 18, 1.0f);
        float ccx = x0 + 20.0f + 18.0f, ccy = ry + rowH * 0.5f;
        c.Dot(ccx, ccy, 32.0f, 0x1A222C);
        c.Ring(ccx, ccy, 32.0f, 0xFFFFFF, 40, 1.0f);
        c.Text(s.num, 13.5f, 2, kGold, ccx - 16.0f, ccy - 16.0f, 32.0f, 32.0f, 1, 1, false, false);
        float tx = x0 + 20.0f + 48.0f;
        float bw = 138.0f;
        float bx = x0 + cw - 20.0f - bw;
        float textW = bx - tx - 14.0f;
        c.Text(s.title, 13.0f, 1, 0xF3F6FA, tx, ry + 8.0f, textW, 20.0f, 0, 0, false, true);
        c.Text(s.desc, 11.0f, 0, 0xA9B6C4, tx, ry + 27.0f, textW, 17.0f, 0, 0, false, true);
        c.Text(s.status, 11.0f, 0, s.scol, tx, ry + 44.0f, textW, 17.0f, 0, 0, false, true);
        float by = ry + (rowH - 36.0f) * 0.5f;
        c.Button(s.btnId, bx, by, bw, 36.0f, s.btn, s.style, s.btnOn, IcoNone, 12.0f);
        if (!s.extra.empty()) c.Button(s.extraId, bx - 8.0f - 88.0f, by, 88.0f, 36.0f, s.extra, BtnStyle::Secondary, s.extraOn, IcoNone, 12.0f);
    }

    // progress strip
    float sy = y + cardH + 12.0f;
    if (a.WorkerActive()) {
        c.RoundFillStroke(x0, sy, cw, 36.0f, 9.0f, 0x241F14, 232, 0x6A5528, 200, 1.0f);
        c.Dot(x0 + 19.0f, sy + 18.0f, 8.0f, kWarn);
        std::wstring ptxt = util::Format(L"Executando: %s \u00b7 PID %lu \u00b7 %lu s \u2014 o progresso detalhado aparece abaixo e em work\\logs.",
                                         a.worker_title.c_str(), (unsigned long)a.worker_pid,
                                         (unsigned long)a.ElapsedSeconds(a.worker_start_tick));
        c.Text(ptxt, 11.5f, 1, 0xEEDDB0, x0 + 34.0f, sy, cw - 34.0f - 116.0f, 36.0f, 0, 1, false, true);
        c.Button(ID_CANCEL_WORKER, x0 + cw - 8.0f - 108.0f, sy + 3.0f, 108.0f, 30.0f, L"Cancelar", BtnStyle::Danger, true, IcoNone, 11.5f);
    } else {
        c.Text(L"Nenhuma tarefa em andamento.", 11.5f, 0, 0x8491A0, x0 + 4.0f, sy + 5.0f, 320.0f, 26.0f, 0, 1);
        c.Button(ID_LOG_OPEN_DIR, x0 + cw - 144.0f, sy + 5.0f, 144.0f, 28.0f, L"Abrir pasta de logs", BtnStyle::Ghost, util::DirExists(a.logs_dir), IcoFolder, 10.5f);
        c.Button(ID_REFRESH, x0 + cw - 144.0f - 8.0f - 96.0f, sy + 5.0f, 96.0f, 28.0f, L"Atualizar", BtnStyle::Ghost, true, IcoSync, 10.5f);
    }

    // output box
    float oy = sy + 36.0f + 10.0f;
    float oh = bottom - oy;
    if (oh < 60.0f) return;
    c.RoundFillStroke(x0, oy, cw, oh, 10.0f, 0x080C11, 242, 0xFFFFFF, 24, 1.0f);
    c.Reg(ID_LOG_BOX, x0, oy, cw, oh);
    c.Tracked(L"SA\u00cdDA", 9.5f, L"Segoe UI", true, 1.6f, 0x8491A0, 255, x0 + 16.0f, oy + 12.0f, 12.0f, 0);
    std::wstring path = a.CurrentLogPath();
    c.Text(path.empty() ? L"Nenhum log em work\\logs" : path, 10.5f, 0, 0x7E8B9A, x0 + cw - 16.0f - 340.0f, oy + 11.0f, 340.0f, 16.0f, 2, 0, false, true, true, nullptr, 5);

    const float padL = 16.0f, lineH = 16.0f;
    const float ly0 = oy + 34.0f;
    const float lmax = oy + oh - 12.0f;
    int visible = std::max(1, (int)((lmax - ly0) / lineH));
    std::vector<std::wstring> lines = SplitLines(a.ReadLogTail(3000, 224u * 1024u));
    int maxScroll = std::max(0, (int)lines.size() - visible);
    ui.log_max_scroll = maxScroll;
    if (a.log_scroll > maxScroll) a.log_scroll = maxScroll;
    if (a.log_scroll < 0) a.log_scroll = 0;
    if (lines.empty()) {
        c.Text(L"Sem sa\u00edda ainda. Rode uma das etapas acima ou clique em Atualizar quando houver um log em work\\logs.",
               11.5f, 0, 0x8491A0, x0 + padL, ly0, cw - 2.0f * padL, 40.0f, 0, 0, true, true);
    } else {
        int end = (int)lines.size() - a.log_scroll;
        int first = std::max(0, end - visible);
        float ly = ly0;
        for (int i = first; i < end; ++i) {
            c.Text(lines[i], 10.5f, 0, LineColor(lines[i]), x0 + padL, ly, cw - 2.0f * padL - 18.0f, lineH,
                   0, 0, false, true, true);
            ly += lineH;
        }
        if (maxScroll > 0) {
            float trackX = x0 + cw - 13.0f, trackY = oy + 32.0f, trackH = oh - 44.0f;
            c.FillRound(trackX, trackY, 4.0f, trackH, 2.0f, 0x1B2530, 255);
            float thumbH = std::max(24.0f, trackH * (float)visible / (float)lines.size());
            float t = (float)a.log_scroll / (float)maxScroll;
            float thumbY = trackY + (trackH - thumbH) * (1.0f - t);
            c.FillRound(trackX, thumbY, 4.0f, thumbH, 2.0f, 0x8A6A3A, 255);
        }
        std::wstring info = L"Linhas " + std::to_wstring(lines.size()) +
                            (a.log_scroll > 0 ? L" \u00b7 role com o mouse para voltar ao fim" : L" \u00b7 role com o mouse para ver o hist\u00f3rico");
        c.Text(info, 9.5f, 0, 0x5F6C7A, x0 + padL, oy + oh - 15.0f, cw - 2.0f * padL, 12.0f, 2, 0, false, false, true);
    }
}

// ---------------------------------------------------------------------------
// section 2: CONFIGURACOES
// ---------------------------------------------------------------------------

void PaintConfig(Canvas& c)
{
    AppState& a = c.app;
    const float x0 = kContentX;
    const float cw = c.LW() - kContentX - kMargin;
    const float bottom = c.LH() - 58.0f;
    float y = PaintPageHeader(c, L"CONFIGURA\u00c7\u00d5ES", L"Configura\u00e7\u00f5es",
        L"Pastas e arquivos usados pelo launcher. As altera\u00e7\u00f5es s\u00e3o salvas automaticamente em launcher.ini.");
    const float pad = 20.0f, ix = x0 + pad, iw = cw - 2.0f * pad;

    const float cardH = 346.0f;
    c.GlassH(x0, y, cw, cardH, 12.0f, 210, 100);
    c.Tracked(L"PASTAS E ARQUIVOS", 10.0f, L"Segoe UI", true, 1.8f, kGold, 255, ix, y + 14.0f, 14.0f, 0);

    auto pathRow = [&](float ry, const std::wstring& label, const std::wstring& desc, const std::wstring& value,
                       bool placeholder, int b1Id, const std::wstring& b1Label, float b1W,
                       int b2Id, const std::wstring& b2Label, float b2W, bool b2On) {
        c.Text(label, 12.5f, 1, 0xF3F6FA, ix, ry, iw, 18.0f, 0, 0, false, true);
        c.Text(desc, 11.0f, 0, 0xA9B6C4, ix, ry + 19.0f, iw, 16.0f, 0, 0, false, true);
        float bt = b1W + 8.0f + b2W;
        float boxW = iw - bt - 12.0f;
        c.RoundFillStroke(ix, ry + 42.0f, boxW, 34.0f, 8.0f, 0x0A0E14, 222, 0xFFFFFF, 24, 1.0f);
        c.Text(value, 11.5f, 0, placeholder ? 0x7E8B9A : 0xDCE4EC, ix + 12.0f, ry + 42.0f, boxW - 24.0f, 34.0f,
               0, 1, false, true, true, nullptr, placeholder ? 0 : 5);
        float bx = ix + iw - bt;
        c.Button(b1Id, bx, ry + 42.0f, b1W, 34.0f, b1Label, BtnStyle::Secondary, true, IcoNone, 11.5f);
        c.Button(b2Id, bx + b1W + 8.0f, ry + 42.0f, b2W, 34.0f, b2Label, BtnStyle::Secondary, b2On, IcoNone, 11.5f);
        c.Line(ix, ry + 88.0f, ix + iw, ry + 88.0f, 0xFFFFFF, 18, 1.0f);
    };

    float ry = y + 42.0f;
    pathRow(ry, L"Pasta do jogo",
            L"Cont\u00e9m data\\ (EBOOT.ELF e arquivos do jogo) e saves\\. O runtime usa esta pasta como raiz.",
            a.settings.game_dir.empty() ? L"(nenhuma pasta selecionada)" : a.settings.game_dir, a.settings.game_dir.empty(),
            ID_CHOOSE_GAMEDIR, L"Alterar pasta\u2026", 134.0f,
            ID_AUTO_GAMEDIR, L"Detectar", 88.0f, true);
    ry += 96.0f;
    pathRow(ry, L"Execut\u00e1vel ELF (avan\u00e7ado)",
            L"Opcional: for\u00e7a um EBOOT.ELF espec\u00edfico. Vazio = detec\u00e7\u00e3o autom\u00e1tica.",
            a.settings.elf_override.empty() ? L"Autom\u00e1tico (detec\u00e7\u00e3o na pasta do jogo)" : a.settings.elf_override,
            a.settings.elf_override.empty(),
            ID_CHOOSE_ELF, L"Escolher ELF\u2026", 124.0f,
            ID_CLEAR_ELF, L"Limpar", 78.0f, !a.settings.elf_override.empty());
    ry += 96.0f;
    pathRow(ry, L"Arquivo de chaves (scetool)",
            L"Usado somente para decriptar EBOOT.BIN. O projeto n\u00e3o inclui nem baixa chaves: aponte para o seu arquivo.",
            a.settings.keys_path.empty() ? L"Nenhum arquivo selecionado" : a.settings.keys_path,
            a.settings.keys_path.empty(),
            ID_CHOOSE_KEYS, L"Escolher\u2026", 100.0f,
            ID_CLEAR_KEYS, L"Limpar", 78.0f, !a.settings.keys_path.empty());

    // info card
    float iy = y + cardH + 12.0f;
    float ih = bottom - iy;
    if (ih < 78.0f) return;
    c.GlassH(x0, iy, cw, ih, 12.0f, 210, 100);
    c.Tracked(L"INFORMA\u00c7\u00d5ES", 10.0f, L"Segoe UI", true, 1.8f, kGold, 255, ix, iy + 14.0f, 14.0f, 0);
    struct KV { std::wstring k, v; };
    std::vector<KV> kvs = {
        { L"Launcher", a.ini_path },
        { L"Runtime", a.RuntimeExePath() + (a.status.runtime_exe ? L"" : L"   (ainda n\u00e3o compilado)") },
        { L"Lift", util::Join(util::Join(a.root, L"work"), L"recomp") + (a.status.lift_header ? L"" : L"   (ainda n\u00e3o gerado)") },
        { L"Logs", a.logs_dir },
        { L"SDK", util::Join(util::Join(a.root, L"sdk"), L"ps3recomp") + L"   (ps3recomp v0.20.0)" },
        { L"Projeto", a.root },
        { L"Saves", a.loc.pc_layout ? a.loc.saves_dir
                   : util::Join(!a.loc.vfs_root.empty() ? a.loc.vfs_root : a.settings.game_dir, L"saves") },
    };
    float ky = iy + 42.0f;
    int maxLines = std::max(0, (int)((ih - 42.0f - 10.0f) / 21.0f));
    for (int i = 0; i < (int)kvs.size() && i < maxLines; ++i) {
        c.Text(kvs[(size_t)i].k, 11.0f, 1, 0xB9C3CE, ix, ky, 76.0f, 17.0f, 0, 0, false, false);
        c.Text(kvs[(size_t)i].v, 11.0f, 0, 0x8491A0, ix + 84.0f, ky, iw - 84.0f, 17.0f, 0, 0, false, true, true, nullptr, 5);
        ky += 21.0f;
    }
}

// ---------------------------------------------------------------------------
// section 3: GRAFICOS
// ---------------------------------------------------------------------------

// Frame-rate presets offered in Graficos (the runtime accepts any integer 60..240).
static const int kFpsPresets[] = { 60, 75, 90, 120, 144, 165, 180, 240 };
static const int kFpsPresetCount = (int)(sizeof(kFpsPresets) / sizeof(kFpsPresets[0]));
static const int kDurPresets[] = { 30, 60, 120, 180, 300 };
static const int kDurPresetCount = (int)(sizeof(kDurPresets) / sizeof(kDurPresets[0]));

void PaintGraphics(Canvas& c)
{
    AppState& a = c.app;
    UiState& ui = c.ui;
    const float x0 = kContentX;
    const float cw = c.LW() - kContentX - kMargin;
    const float bottom = c.LH() - 58.0f;
    float y = PaintPageHeader(c, L"GR\u00c1FICOS", L"Gr\u00e1ficos",
        L"Resolu\u00e7\u00e3o, limite de FPS (60\u2013240), cache de shaders D3D12 e corre\u00e7\u00f5es visuais.");
    const float pad = 20.0f, ix = x0 + pad, iw = cw - 2.0f * pad;

    // ---------------------------------------------------------- resolution card
    const float c1h = 132.0f;
    c.GlassH(x0, y, cw, c1h, 12.0f, 210, 100);
    c.Tracked(L"RESOLU\u00c7\u00c3O DA JANELA", 10.0f, L"Segoe UI", true, 1.8f, kGold, 255, ix, y + 12.0f, 14.0f, 0);
    c.Text(L"Superf\u00edcie entregue ao runtime (GOW3_WIDTH / GOW3_HEIGHT).",
           10.5f, 0, 0xA9B6C4, ix, y + 27.0f, iw - 110.0f, 15.0f, 0, 0, false, true);
    c.Button(ID_REFRESH, ix + iw - 98.0f, y + 8.0f, 98.0f, 24.0f, L"Atualizar", BtnStyle::Ghost, true, IcoSync, 10.0f);

    static const int kRes[][2] = { { 1280, 720 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 } };
    static const wchar_t* kTag[] = { L"HD \u00b7 720p", L"HD+ \u00b7 900p", L"Full HD \u00b7 1080p", L"QHD \u00b7 1440p" };
    const float gap = 10.0f, tileW = (iw - 3.0f * gap) / 4.0f, tileH = 56.0f;
    const float ty = y + 46.0f;
    for (int i = 0; i < 4; ++i) {
        float tx = ix + (float)i * (tileW + gap);
        bool on = a.settings.width == kRes[i][0] && a.settings.height == kRes[i][1];
        bool hover = ui.hover == ID_RES_BASE + i;
        bool down = hover && ui.press == ID_RES_BASE + i;
        uint32_t fill = on ? (down ? 0x54301C : (hover ? 0x64381F : 0x4C2C1B)) : (down ? 0x161B22 : (hover ? 0x252D37 : 0x1A212A));
        uint32_t border = on ? 0xFF9A52 : (hover ? 0x6A7684 : 0xFFFFFF);
        BYTE ba = on ? 235 : (hover ? 170 : 34);
        c.RoundFillStroke(tx, ty, tileW, tileH, 10.0f, fill, on ? 232 : 214, border, ba, 1.0f);
        std::wstring lbl = std::to_wstring(kRes[i][0]) + L"\u00d7" + std::to_wstring(kRes[i][1]);
        c.Text(lbl, 13.5f, 1, on ? 0xFFE2C6 : 0xE9EEF4, tx, ty + 8.0f, tileW, 20.0f, 1, 1, false, false);
        c.Text(kTag[i], 9.5f, 0, on ? 0xFFB77C : 0x8491A0, tx, ty + 30.0f, tileW, 14.0f, 1, 1, false, false);
        if (on) {
            c.Dot(tx + tileW - 13.0f, ty + 13.0f, 6.5f, kOrange);
            c.Icon(IcoCheck, tx + 15.0f, ty + tileH - 16.0f, 12.0f, kOrange, 220);
        }
        c.Reg(ID_RES_BASE + i, tx, ty, tileW, tileH);
    }
    c.Dot(ix + 4.0f, y + 116.0f, 7.0f, kOk);
    wchar_t mpBuf[32];
    swprintf_s(mpBuf, L"%.1f MP", (double)a.settings.width * (double)a.settings.height / 1000000.0);
    std::wstring sel = L"Selecionada: " + std::to_wstring(a.settings.width) + L"\u00d7" + std::to_wstring(a.settings.height) +
                       L"  \u00b7  propor\u00e7\u00e3o 16:9  \u00b7  " + mpBuf +
                       L"  \u00b7  vale na pr\u00f3xima vez que o jogo for iniciado";
    c.Text(sel, 10.5f, 1, 0xD6DEE7, ix + 14.0f, y + 108.0f, iw - 14.0f, 18.0f, 0, 1, false, true);

    // ---------------------------------------------------------- frame rate card
    float y2 = y + c1h + 10.0f;
    const float c2h = 116.0f;
    c.GlassH(x0, y2, cw, c2h, 12.0f, 210, 100);
    c.Tracked(L"LIMITE DE QUADROS (FPS)", 10.0f, L"Segoe UI", true, 1.8f, kGold, 255, ix, y2 + 12.0f, 14.0f, 0);
    c.Text(util::Format(L"Alvo: %d FPS  \u00b7  GOW3_FPS", a.settings.fps), 10.5f, 1, 0xD6DEE7,
           ix + iw - 240.0f, y2 + 11.0f, 240.0f, 16.0f, 2, 0, false, true);
    const float fgap = 8.0f, ftileW = (iw - (kFpsPresetCount - 1) * fgap) / (float)kFpsPresetCount, ftileH = 44.0f;
    const float fy = y2 + 34.0f;
    for (int i = 0; i < kFpsPresetCount; ++i) {
        float tx = ix + (float)i * (ftileW + fgap);
        bool on = a.settings.fps == kFpsPresets[i];
        bool hover = ui.hover == ID_FPS_BASE + i;
        bool down = hover && ui.press == ID_FPS_BASE + i;
        uint32_t fill = on ? (down ? 0x54301C : (hover ? 0x64381F : 0x4C2C1B)) : (down ? 0x161B22 : (hover ? 0x252D37 : 0x1A212A));
        uint32_t border = on ? 0xFF9A52 : (hover ? 0x6A7684 : 0xFFFFFF);
        BYTE ba = on ? 235 : (hover ? 170 : 34);
        c.RoundFillStroke(tx, fy, ftileW, ftileH, 9.0f, fill, on ? 232 : 214, border, ba, 1.0f);
        c.Text(std::to_wstring(kFpsPresets[i]), 14.0f, 1, on ? 0xFFE2C6 : 0xE9EEF4, tx, fy + 3.0f, ftileW, 20.0f, 1, 1, false, false);
        c.Text(L"FPS", 8.5f, 0, on ? 0xFFB77C : 0x8491A0, tx, fy + 23.0f, ftileW, 13.0f, 1, 1, false, false);
        c.Reg(ID_FPS_BASE + i, tx, fy, ftileW, ftileH);
    }
    c.Text(L"Acima de 60 FPS o rel\u00f3gio de quadros/vblank acelera (e o VSync do backend \u00e9 desligado). Jogos presos ao vblank podem rodar mais r\u00e1pido; a taxa real depende do hardware e do jogo \u2014 me\u00e7a na sua m\u00e1quina.",
           10.0f, 0, 0x8491A0, ix, y2 + 84.0f, iw, 28.0f, 0, 0, true, true);

    // ---------------------------------------------------------- shaders card
    float y3 = y2 + c2h + 10.0f;
    const float c3h = 186.0f;
    c.GlassH(x0, y3, cw, c3h, 12.0f, 210, 100);
    c.Tracked(L"OTIMIZA\u00c7\u00c3O DE SHADERS E PIPELINES", 10.0f, L"Segoe UI", true, 1.8f, kGold, 255, ix, y3 + 12.0f, 14.0f, 0);

    const bool running = a.optimizing && a.RuntimeActive();
    const bool cacheOn = a.settings.shader_cache != 0;
    const bool ready = a.ShaderOptimizeReady();
    const bool sameElf = !a.loc.sha256.empty() && util::EqualsNoCase(a.shader_state.elf_sha256, a.loc.sha256);
    const float rightW = 208.0f;
    const float bx = ix + iw - rightW;
    const float leftW = iw - rightW - 22.0f;

    std::wstring pill;
    uint32_t pillCol = 0x8491A0;
    if (running) {
        pill = util::Format(L"AQUECENDO\u2026 %lu s / %d s", (unsigned long)a.ElapsedSeconds(a.runtime_start_tick), a.optimize_seconds);
        pillCol = kGold;
    } else if (!cacheOn) {
        pill = L"CACHE DESLIGADO";
        pillCol = kWarn;
    } else if (ready) {
        pill = L"PRONTA";
        pillCol = kOk;
    } else if (a.shader_state.present && a.shader_state.ok && !sameElf) {
        pill = L"OUTRO ELF (REFA\u00c7A)";
        pillCol = kWarn;
    } else if (a.shader_state.present && (a.shader_state.running || !a.shader_state.ok)) {
        pill = L"INCOMPLETA";
        pillCol = kWarn;
    } else {
        pill = L"N\u00c3O FEITA";
        pillCol = 0x8491A0;
    }
    StatusPill(c, ix, y3 + 32.0f, pill, pillCol);

    std::wstring cacheLine = a.shader_cache.files > 0
        ? L"Cache em disco: " + sopt::SummaryText(a.shader_cache) + L" em work\\shadercache"
        : std::wstring(L"Cache em disco: vazio (work\\shadercache)");
    c.Text(cacheLine, 11.0f, 1, 0xD6DEE7, ix, y3 + 66.0f, leftW, 16.0f, 0, 0, false, true);

    std::wstring line2;
    uint32_t line2Col = 0xA9B6C4;
    if (running) {
        line2 = L"O runtime est\u00e1 em execu\u00e7\u00e3o em modo de aquecimento (GOW3_WARMUP_SECONDS): compila os shaders e cria os pipelines D3D12 vistos em jogo; os bin\u00e1rios de shader (V/P) ficam em work\\shadercache; ele fecha sozinho ao completar o tempo.";
    } else if (!cacheOn) {
        line2 = L"O cache persistente est\u00e1 desligado: o runtime recebe RSX_NO_SHADER_DISK_CACHE=1 e recompila shaders a cada in\u00edcio. Ligue o cache para poder otimizar.";
    } else if (ready) {
        line2 = util::Format(L"Conclu\u00edda em %s \u00b7 dura\u00e7\u00e3o %d s \u00b7 %d quadros \u00b7 ELF %s. As pr\u00f3ximas execu\u00e7\u00f5es do JOGAR reutilizam o cache.",
                             a.shader_state.done_utc.c_str(), a.shader_state.elapsed, a.shader_state.frames,
                             a.loc.sha256.substr(0, 12).c_str());
    } else if (a.shader_state.present && a.shader_state.ok && !sameElf) {
        line2 = L"O cache foi gerado para outro ELF. Rode a otimiza\u00e7\u00e3o com o EBOOT atual para aquecer os shaders deste jogo.";
    } else if (a.shader_state.present && a.shader_state.running) {
        line2 = L"A \u00faltima otimiza\u00e7\u00e3o foi interrompida antes de terminar (runtime fechado ou queda). Rode de novo para concluir.";
    } else if (a.shader_state.present && !a.shader_state.ok) {
        line2 = L"\u00daltima tentativa n\u00e3o concluiu: " +
                (a.shader_state.error.empty() ? std::wstring(L"erro desconhecido") : a.shader_state.error) +
                L". Veja work\\logs\\shader-optimize.log e tente de novo.";
        line2Col = 0xF0B8B0;
    } else {
        std::wstring why;
        if (!a.Preconditions(&why)) {
            line2 = L"Para otimizar: " + why;
            line2Col = 0xE3C27E;
        } else if (a.settings.precompile != 0) {
            line2 = util::Format(L"Compila\u00e7\u00e3o \u00fanica antes de jogar: o primeiro JOGAR aquece os shaders por %d s (com progresso aqui) e depois abre o jogo; as pr\u00f3ximas execu\u00e7\u00f5es reutilizam o cache.",
                                 a.settings.shader_opt_seconds);
        } else {
            line2 = L"Rode uma vez antes de jogar (ou ligue \"Compilar antes de jogar\"): o runtime abre, compila e grava os shaders (V/P) em work\\shadercache e fecha sozinho. Depois o JOGAR reutiliza os bin\u00e1rios (menos engasgos de compila\u00e7\u00e3o de shader).";
        }
    }
    c.Text(line2, 10.5f, 0, line2Col, ix, y3 + 86.0f, leftW, 48.0f, 0, 0, true, true);

    c.Text(L"Tempo de aquecimento", 10.5f, 0, 0xA9B6C4, ix, y3 + 141.0f, 120.0f, 30.0f, 0, 1, false, true);
    c.Button(ID_SHADER_TIME, ix + 124.0f, y3 + 140.0f, 78.0f, 30.0f, util::Format(L"%d s", a.settings.shader_opt_seconds),
             BtnStyle::Secondary, !running, IcoNone, 10.5f);
    c.Text(L"Cache persistente", 10.5f, 0, 0xA9B6C4, ix + 232.0f, y3 + 141.0f, 122.0f, 30.0f, 0, 1, false, true);
    c.Button(ID_SHADER_TOGGLE_CACHE, ix + leftW - 136.0f, y3 + 140.0f, 136.0f, 30.0f, cacheOn ? L"LIGADO" : L"DESLIGADO",
             cacheOn ? BtnStyle::OptionOn : BtnStyle::OptionOff, !running, cacheOn ? IcoCheck : IcoNone, 10.5f);

    std::wstring optLabel;
    BtnStyle optStyle = BtnStyle::Primary;
    bool optEnabled = true;
    if (running) {
        optLabel = util::Format(L"Aquecendo\u2026 %lu s / %d s", (unsigned long)a.ElapsedSeconds(a.runtime_start_tick), a.optimize_seconds);
        optStyle = BtnStyle::Secondary;
        optEnabled = false;
    } else if (ready) {
        optLabel = L"Refazer otimiza\u00e7\u00e3o";
        optStyle = BtnStyle::Secondary;
        optEnabled = a.CanShaderOptimize(nullptr);
    } else {
        optLabel = L"Otimizar agora";
        optEnabled = a.CanShaderOptimize(nullptr);
    }
    c.Button(ID_SHADER_OPT, bx, y3 + 32.0f, rightW, 36.0f, optLabel, optStyle, optEnabled, IcoSync, 11.5f);
    const bool hasCache = a.shader_cache.files > 0 || a.shader_state.present;
    c.Button(ID_SHADER_CLEAR, bx, y3 + 78.0f, 100.0f, 32.0f, L"Limpar cache", BtnStyle::Ghost,
             !a.RuntimeActive() && !a.WorkerActive() && hasCache, IcoNone, 10.0f);
    c.Button(ID_SHADER_OPEN_DIR, bx + 106.0f, y3 + 78.0f, 102.0f, 32.0f, L"Abrir pasta", BtnStyle::Ghost, true, IcoFolder, 10.0f);
    const bool preOn = a.settings.precompile != 0;
    c.Text(L"Compilar antes de jogar (uma vez)", 9.5f, 0, 0xA9B6C4, bx, y3 + 114.0f, rightW, 14.0f, 0, 0, false, true);
    c.Button(ID_SHADER_TOGGLE_PRECOMPILE, bx, y3 + 130.0f, rightW, 28.0f, preOn ? L"LIGADO" : L"DESLIGADO",
             preOn ? BtnStyle::OptionOn : BtnStyle::OptionOff, cacheOn && !running, preOn ? IcoCheck : IcoNone, 10.0f);

    // ---------------------------------------------------------- visual patches card
    float y4 = y3 + c3h + 10.0f;
    float c4h = bottom - y4;
    if (c4h < 70.0f) return;
    c.GlassH(x0, y4, cw, c4h, 12.0f, 210, 100);
    const float panelW = 210.0f;
    const float notesW = iw - panelW - 20.0f;
    c.Tracked(L"CORRE\u00c7\u00d5ES VISUAIS (PATCHES E COMPATIBILIDADE)", 10.0f, L"Segoe UI", true, 1.8f, kGold, 255, ix, y4 + 8.0f, 13.0f, 0);
    const float pgap = 8.0f, pw = (notesW - 2.0f * pgap) / 3.0f;
    const float py = y4 + 24.0f, pbh = 27.0f;
    const float cy = py + pbh + 4.0f, cbh = 25.0f;
    struct PatchBtn { int id; const wchar_t* label; bool on; };
    const PatchBtn pbs[3] = {
        { ID_PATCH_DOF,  L"Sem Depth of Field", a.settings.patch_dof != 0 },
        { ID_PATCH_MLAA, L"Sem MLAA",           a.settings.patch_mlaa != 0 },
        { ID_PATCH_MB,   L"Sem Motion Blur",    a.settings.patch_mb != 0 },
    };
    for (int i = 0; i < 3; ++i) {
        const PatchBtn& pb = pbs[i];
        c.Button(pb.id, ix + (float)i * (pw + pgap), py, pw, pbh, pb.label,
                 pb.on ? BtnStyle::OptionOn : BtnStyle::OptionOff, true,
                 pb.on ? IcoCheck : IcoNone, 10.0f);
    }
    const PatchBtn cbs[3] = {
        { ID_VIS_CULL_OFF,   L"Mostrar faces ocultas", a.settings.vis_cull_off != 0 },
        { ID_VIS_CULL_FLIP,  L"Inverter culling",      a.settings.vis_cull_flip != 0 },
        { ID_VIS_FORCE_RGBA8, L"For\u00e7ar RGBA8",    a.settings.vis_force_rgba8 != 0 },
    };
    for (int i = 0; i < 3; ++i) {
        const PatchBtn& cb = cbs[i];
        c.Button(cb.id, ix + (float)i * (pw + pgap), cy, pw, cbh, cb.label,
                 cb.on ? BtnStyle::OptionOn : BtnStyle::OptionOff, true,
                 cb.on ? IcoCheck : IcoNone, 9.5f);
    }
    if (c4h >= 98.0f) {
        c.Text(L"Patches do EBOOT 1.03 e compatibilidade RSX: valem na pr\u00f3xima vez que o jogo for iniciado.",
               9.5f, 0, 0xA9B6C4, ix, cy + cbh + 3.0f, notesW, 13.0f, 0, 0, false, true, true);
    }

    const float rx = ix + iw - panelW;
    const float ph = c4h - 14.0f;
    c.RoundFillStroke(rx, y4 + 7.0f, panelW, ph, 9.0f, 0x0A0E14, 222, 0xFFFFFF, 24, 1.0f);
    struct KV { const wchar_t* k; std::wstring v; uint32_t col; };
    int patchesOn = (a.settings.patch_dof != 0 ? 1 : 0) + (a.settings.patch_mlaa != 0 ? 1 : 0) +
                    (a.settings.patch_mb != 0 ? 1 : 0);
    int compatOn = (a.settings.vis_cull_off != 0 ? 1 : 0) + (a.settings.vis_cull_flip != 0 ? 1 : 0) +
                   (a.settings.vis_force_rgba8 != 0 ? 1 : 0);
    auto countTxt = [](int n) -> std::wstring {
        if (n == 0) return L"desligados";
        if (n == 3) return L"3 ativos";
        return std::to_wstring(n) + L" ativo(s)";
    };
    std::vector<KV> kvs = {
        { L"Runtime", a.status.runtime_exe ? L"compilado" : L"n\u00e3o compilado", a.status.runtime_exe ? kOk : 0xE3C27E },
        { L"Lift", a.status.lift_header ? L"presente" : L"ausente", a.status.lift_header ? kOk : 0xE3C27E },
        { L"Jogo", a.loc.ok ? L"localizado" : (a.loc.needs_decrypt ? L"protegido" : L"n\u00e3o localizado"), a.loc.ok ? kOk : 0xE3C27E },
        { L"Patches", countTxt(patchesOn), patchesOn > 0 ? kOk : 0x8491A0 },
        { L"Compat.", countTxt(compatOn), compatOn > 0 ? kOk : 0x8491A0 },
    };
    float ky = y4 + 11.0f;
    const float step = std::min(14.5f, (ph - 10.0f) / 5.0f);
    for (const KV& kv : kvs) {
        if (ky + 13.0f > y4 + 7.0f + ph - 2.0f) break;
        c.Text(kv.k, 10.0f, 1, 0xB9C3CE, rx + 10.0f, ky, 48.0f, 14.0f, 0, 1, false, false);
        c.Text(kv.v, 10.0f, 1, kv.col, rx + 58.0f, ky, panelW - 68.0f, 14.0f, 2, 1, false, true);
        ky += step;
    }
}

// ---------------------------------------------------------------------------
// section 4: ATUALIZACOES (self-update via GitHub releases)
// ---------------------------------------------------------------------------

void PaintUpdates(Canvas& c)
{
    AppState& a = c.app;
    const float x0 = kContentX;
    const float cw = c.LW() - kContentX - kMargin;
    const float bottom = c.LH() - 58.0f;
    float y = PaintPageHeader(c, L"ATUALIZA\u00c7\u00d5ES", L"Atualiza\u00e7\u00f5es",
        L"Verifica e instala novas vers\u00f5es do launcher pelas releases p\u00fablicas do GitHub.");
    const float pad = 20.0f, ix = x0 + pad, iw = cw - 2.0f * pad;
    const bool busy = a.UpdateBusy();
    const upd::Info& info = a.update_info;
    const bool hasUpdate = info.HasUpdate();
    const float btnW = 232.0f;
    const float leftW = iw - btnW - 22.0f;

    // card 1: installed version + status + actions
    const float c1h = 182.0f;
    c.GlassH(x0, y, cw, c1h, 12.0f, 210, 100);
    c.Tracked(L"VERS\u00c3O INSTALADA", 10.0f, L"Segoe UI", true, 1.8f, kGold, 255, ix, y + 16.0f, 14.0f, 0);

    c.Text(std::wstring(L"v") + upd::CurrentVersion(), 28.0f, 2, 0xF3F6FA, ix - 1.0f, y + 32.0f, leftW, 38.0f,
           0, 0, false, true, false, L"Georgia");
    std::wstring pill;
    uint32_t pillCol = 0x8491A0;
    if (a.update_phase == UpdatePhase::Checking) { pill = L"VERIFICANDO\u2026"; pillCol = kGold; }
    else if (a.update_phase == UpdatePhase::Downloading) { pill = L"BAIXANDO\u2026"; pillCol = kGold; }
    else if (a.update_phase == UpdatePhase::Applying) { pill = L"APLICANDO\u2026"; pillCol = kGold; }
    else if (hasUpdate) { pill = L"ATUALIZA\u00c7\u00c3O DISPON\u00cdVEL"; pillCol = kOrange; }
    else if (info.checked && info.ok) { pill = L"VOC\u00ca EST\u00c1 NA VERS\u00c3O MAIS RECENTE"; pillCol = kOk; }
    else if (info.checked) { pill = L"N\u00c3O FOI POSS\u00cdVEL VERIFICAR"; pillCol = kErr; }
    else { pill = L"AINDA N\u00c3O VERIFICADO"; pillCol = 0x8491A0; }
    StatusPill(c, ix, y + 74.0f, pill, pillCol);

    std::wstring detail;
    uint32_t detailCol = 0xC3CDD8;
    if (a.update_phase == UpdatePhase::Checking) {
        detail = L"Consultando a release mais recente no GitHub\u2026";
    } else if (a.update_phase == UpdatePhase::Downloading) {
        detail = L"Baixando o novo Gow3Launcher.exe e conferindo o SHA-256\u2026";
    } else if (a.update_phase == UpdatePhase::Applying) {
        detail = L"Trocando o EXE e reiniciando o launcher\u2026";
    } else if (hasUpdate) {
        detail = L"Nova vers\u00e3o dispon\u00edvel: " + (info.tag.empty() ? L"v" + info.latest : info.tag) +
                 L" \u2014 use Baixar e atualizar.";
        detailCol = 0xFFD9B8;
    } else if (info.checked && info.ok) {
        detail = L"Vers\u00e3o mais recente publicada: v" + info.latest + L".";
    } else if (info.checked) {
        detail = L"Falha: " + info.error;
        detailCol = 0xF0B0A8;
    } else {
        detail = L"Use Verificar agora ou abra a p\u00e1gina de releases para baixar manualmente.";
    }
    c.Text(detail, 11.5f, (hasUpdate && !busy) ? 1 : 0, detailCol, ix, y + 110.0f, leftW, 18.0f, 0, 0, false, true);
    if (!info.checked_utc.empty()) {
        c.Text(L"\u00daltima verifica\u00e7\u00e3o (UTC): " + info.checked_utc, 10.5f, 0, 0x8491A0, ix, y + 132.0f, leftW, 16.0f,
               0, 0, false, true);
    } else {
        c.Text(L"Fonte: github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases", 10.5f, 0, 0x8491A0, ix,
               y + 132.0f, leftW, 16.0f, 0, 0, false, true, true);
    }
    c.Text(L"O pacote baixado \u00e9 s\u00f3 o launcher (Gow3Launcher.exe + SHA256SUMS.txt).",
           10.5f, 0, 0x7E8B9A, ix, y + 154.0f, leftW, 16.0f, 0, 0, false, true);

    const float bx = ix + iw - btnW;
    c.Button(ID_UPDATE_INSTALL, bx, y + 18.0f, btnW, 34.0f, L"Baixar e atualizar",
             (hasUpdate && !busy) ? BtnStyle::Primary : BtnStyle::Secondary, hasUpdate && !busy, IcoDownload, 11.5f);
    c.Button(ID_UPDATE_CHECK, bx, y + 60.0f, btnW, 34.0f, busy ? L"Verificando\u2026" : L"Verificar agora",
             BtnStyle::Secondary, !busy, IcoSync, 11.5f);
    c.Button(ID_UPDATE_OPEN_RELEASE, bx, y + 102.0f, btnW, 34.0f, L"Abrir release no navegador", BtnStyle::Ghost, !busy, IcoArrow, 11.5f);

    // card 2: options
    float oy = y + c1h + 12.0f;
    const float c2h = 96.0f;
    c.GlassH(x0, oy, cw, c2h, 12.0f, 210, 100);
    c.Tracked(L"OP\u00c7\u00d5ES", 10.0f, L"Segoe UI", true, 1.8f, kGold, 255, ix, oy + 16.0f, 14.0f, 0);
    c.Text(L"Verificar atualiza\u00e7\u00f5es ao iniciar", 12.5f, 1, 0xF3F6FA, ix, oy + 42.0f, iw - 150.0f, 18.0f, 0, 0, false, true);
    c.Text(L"Consulta a release mais recente ao abrir e avisa quando houver vers\u00e3o nova (update_check no launcher.ini).",
           11.0f, 0, 0xA9B6C4, ix, oy + 62.0f, iw - 150.0f, 16.0f, 0, 0, false, true);
    bool autoOn = a.settings.update_check != 0;
    c.Button(ID_UPDATE_TOGGLE_AUTO, ix + iw - 132.0f, oy + 44.0f, 132.0f, 34.0f, autoOn ? L"LIGADO" : L"DESLIGADO",
             autoOn ? BtnStyle::OptionOn : BtnStyle::OptionOff, true, autoOn ? IcoCheck : IcoNone, 11.0f);

    // card 3: how it works + paths
    float hy = oy + c2h + 12.0f;
    float hh = bottom - hy;
    if (hh < 96.0f) return;
    c.GlassH(x0, hy, cw, hh, 12.0f, 210, 100);
    c.Tracked(L"COMO FUNCIONA", 10.0f, L"Segoe UI", true, 1.8f, kGold, 255, ix, hy + 16.0f, 14.0f, 0);
    const wchar_t* bullets[] = {
        L"Verificar agora consulta a API p\u00fablica do GitHub (releases/latest) com o script embutido no EXE (RCDATA 103).",
        L"Baixar e atualizar baixa Gow3Launcher.exe e SHA256SUMS.txt, confere o SHA-256 e reinicia para trocar o EXE.",
        L"A troca ocorre depois que o launcher fecha: o EXE antigo vira Gow3Launcher.old.exe e \u00e9 apagado em seguida.",
        L"Nada em game\\, work\\recomp, build\\runtime ou launcher.ini \u00e9 alterado; pacote em work\\update, estado em work\\update-state.ini.",
    };
    float by = hy + 44.0f;
    float maxBy = hy + hh - 52.0f;
    for (const wchar_t* b : bullets) {
        float bh = c.WrapH(b, 11.5f, iw - 18.0f);
        if (by + bh > maxBy) break;
        c.Dot(ix + 5.0f, by + 8.0f, 6.0f, kOrange);
        c.Text(b, 11.5f, 0, 0xC3CDD8, ix + 18.0f, by, iw - 18.0f, bh + 2.0f, 0, 0, true, true);
        by += bh + 10.0f;
    }
    c.Line(ix, hy + hh - 44.0f, ix + iw, hy + hh - 44.0f, 0xFFFFFF, 20, 1.0f);
    c.Text(L"Estado", 10.5f, 1, 0xB9C3CE, ix, hy + hh - 36.0f, 54.0f, 15.0f, 0, 0, false, false);
    c.Text(a.update_state_path, 10.5f, 0, 0x8491A0, ix + 60.0f, hy + hh - 36.0f, iw - 60.0f, 15.0f, 0, 0, false, true, true);
    c.Text(L"Pacote", 10.5f, 1, 0xB9C3CE, ix, hy + hh - 20.0f, 54.0f, 15.0f, 0, 0, false, false);
    c.Text(a.update_out_dir, 10.5f, 0, 0x8491A0, ix + 60.0f, hy + hh - 20.0f, iw - 60.0f, 15.0f, 0, 0, false, true, true);
}

// ---------------------------------------------------------------------------
// actions
// ---------------------------------------------------------------------------

void StartWorkerUi(AppState& a, WorkerKind k)
{
    std::wstring err;
    if (!a.StartWorker(k, err)) {
        a.ShowToast(err, 6500);
        return;
    }
    a.ShowToast(L"Iniciado: " + AppState::WorkerLabel(k) + L" \u2014 acompanhe a sa\u00edda.", 3000);
}

void OnAction(HWND hwnd, int id)
{
    if (!g_ui || !g_ui->app) return;
    AppState& a = *g_ui->app;
    UiState& ui = *g_ui;

    if (id >= ID_TAB_BASE && id < ID_TAB_BASE + 5) {
        ui.section = id - ID_TAB_BASE;
        a.log_scroll = 0;
        return;
    }
    if (id >= ID_RES_BASE && id < ID_RES_BASE + 4) {
        static const int kRes[][2] = { { 1280, 720 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 } };
        int i = id - ID_RES_BASE;
        a.SetResolution(kRes[i][0], kRes[i][1]);
        a.ShowToast(util::Format(L"Resolu\u00e7\u00e3o: %d\u00d7%d", kRes[i][0], kRes[i][1]), 2200);
        return;
    }
    if (id >= ID_FPS_BASE && id < ID_FPS_BASE + kFpsPresetCount) {
        int i = id - ID_FPS_BASE;
        a.SetFps(kFpsPresets[i]);
        a.ShowToast(util::Format(L"Limite de quadros: %d FPS \u2014 vale na pr\u00f3xima vez que o jogo for iniciado.", kFpsPresets[i]), 3200);
        return;
    }

    switch (id) {
        case ID_PLAY: {
            std::wstring err;
            if (!a.StartPlay(err)) { a.ShowToast(err, 6500); break; }
            if (a.optimizing && a.RuntimeActive()) {
                // compilação única antes de jogar: permanece no launcher mostrando o progresso
                ui.section = 0;
                ui.game_minimized = false;
                break;
            }
            ui.section = 0;
            ui.game_minimized = true;
            ui.game_focused = false;
            // MCI (mpegvideo) playback can reactivate the launcher window and
            // fight its minimized state while the game is running; close the
            // track now and restart it when the runtime ends (settings.music
            // keeps the user's preference on).
            if (music::Active()) music::Stop();
            a.ShowToast(L"God of War III iniciado \u2014 feche o jogo para voltar ao launcher.", 5000);
            // Get out of the way: the game window opens right away (the
            // runtime creates it during boot, before the frame clock starts).
            ShowWindow(hwnd, SW_MINIMIZE);
            break;
        }
        case ID_MUSIC: {
            if (a.settings.music != 0 && music::Active()) {
                a.settings.music = 0;
                music::Stop();
                a.SaveSettingsFile();
                a.ShowToast(L"M\u00fasica desligada.", 2200);
            } else {
                if (ui.music_path.empty() || !util::FileExists(ui.music_path)) ui.music_path = music::Resolve(a.root);
                if (!ui.music_path.empty() && music::Start(ui.music_path)) {
                    a.settings.music = 1;
                    a.SaveSettingsFile();
                    a.ShowToast(L"M\u00fasica ligada.", 2200);
                } else {
                    a.ShowToast(L"Sem \u00e1udio: n\u00e3o foi poss\u00edvel tocar a faixa embutida (ou coloque music.mp3 ao lado do EXE).", 5200);
                }
            }
            break;
        }
        case ID_EXIT:
        case ID_CLOSE:
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
            break;
        case ID_MIN:
            ShowWindow(hwnd, SW_MINIMIZE);
            break;
        case ID_MAX:
            ShowWindow(hwnd, IsZoomed(hwnd) ? SW_RESTORE : SW_MAXIMIZE);
            break;
        case ID_GO_TOOLS:
            ui.section = 1;
            a.log_scroll = 0;
            break;
        case ID_GO_CONFIG:
            ui.section = 2;
            break;
        case ID_GO_GRAPHICS:
            ui.section = 3;
            break;
        case ID_GO_HOME:
            ui.section = 0;
            break;
        case ID_STEP_ALL:
            StartWorkerUi(a, WorkerKind::PrepareAll);
            break;
        case ID_STEP_DECRYPT: {
            if (a.settings.keys_path.empty() || !util::FileExists(a.settings.keys_path)) {
                COMDLG_FILTERSPEC spec[] = { { L"Arquivo de chaves (scetool, qualquer nome)", L"*.*" } };
                std::wstring f;
                std::wstring start = a.settings.keys_path.empty() ? a.settings.game_dir : a.settings.keys_path;
                if (PickFile(hwnd, L"Escolha o seu arquivo de chaves (formato scetool)", spec, 1, start, f)) a.SetKeysPath(f);
                a.ShowToast(L"Arquivo de chaves selecionado.", 3000);
            }
            if (a.settings.keys_path.empty() || !util::FileExists(a.settings.keys_path)) {
                a.ShowToast(L"Escolha o arquivo de chaves primeiro (bot\u00e3o \"Chaves\u2026\").", 5000);
                break;
            }
            StartWorkerUi(a, WorkerKind::Decrypt);
            break;
        }
        case ID_STEP_LIFT:
            StartWorkerUi(a, WorkerKind::Lifter);
            break;
        case ID_STEP_BUILD:
            StartWorkerUi(a, WorkerKind::RuntimeBuild);
            break;
        case ID_CANCEL_WORKER:
            a.CancelWorker();
            break;
        case ID_REFRESH:
            a.Refresh();
            a.ShowToast(L"Status e log atualizados.", 2200);
            break;
        case ID_LOG_OPEN_DIR:
            util::EnsureDir(a.logs_dir);
            OpenFolder(hwnd, a.logs_dir);
            break;
        case ID_OPEN_GAMEDIR: {
            std::wstring dir = (a.loc.ok || a.loc.needs_decrypt) ? a.loc.vfs_root : a.settings.game_dir;
            OpenFolder(hwnd, dir);
            break;
        }
        case ID_CHOOSE_GAMEDIR: {
            std::wstring dir;
            std::wstring start = util::DirExists(a.settings.game_dir) ? a.settings.game_dir : a.root;
            if (PickFolder(hwnd, L"Selecione a pasta do jogo (cont\u00e9m data\\ e saves\\)", start, dir)) {
                a.SetGameDir(dir);
                if (a.loc.ok) a.ShowToast(L"Jogo localizado: " + util::FileName(a.loc.elf_path), 4500);
                else if (a.loc.needs_decrypt) a.ShowToast(L"EBOOT.BIN encontrado (protegido).", 5000);
                else a.ShowToast(L"Pasta salva, mas o jogo n\u00e3o foi localizado.", 5000);
            }
            break;
        }
        case ID_AUTO_GAMEDIR:
            a.SetGameDir(util::Join(a.root, L"game"));
            a.ShowToast(a.loc.ok ? L"Jogo localizado em game\\." : L"Pasta redefinida para game\\ (nada localizado).", 4000);
            break;
        case ID_CHOOSE_ELF: {
            COMDLG_FILTERSPEC spec[] = {
                { L"ELF do jogo (*.elf)", L"*.elf;*.ELF" },
                { L"Todos os arquivos (*.*)", L"*.*" },
            };
            std::wstring f;
            std::wstring start = a.loc.ok ? a.loc.elf_path : a.settings.game_dir;
            if (PickFile(hwnd, L"Escolha o EBOOT.ELF", spec, 2, start, f)) {
                a.SetElfOverride(f);
                a.ShowToast(a.loc.ok ? L"ELF selecionado." : L"ELF selecionado, mas n\u00e3o foi aceito (veja o aviso).", 5000);
            }
            break;
        }
        case ID_CLEAR_ELF:
            a.SetElfOverride(L"");
            a.ShowToast(L"Detec\u00e7\u00e3o autom\u00e1tica de ELF restaurada.", 3000);
            break;
        case ID_CHOOSE_KEYS: {
            COMDLG_FILTERSPEC spec[] = { { L"Arquivo de chaves (scetool, qualquer nome)", L"*.*" } };
            std::wstring f;
            std::wstring start = a.settings.keys_path.empty() ? a.settings.game_dir : a.settings.keys_path;
            if (PickFile(hwnd, L"Escolha o seu arquivo de chaves (formato scetool)", spec, 1, start, f)) {
                a.SetKeysPath(f);
                a.ShowToast(L"Arquivo de chaves selecionado.", 3000);
            }
            break;
        }
        case ID_CLEAR_KEYS:
            a.SetKeysPath(L"");
            a.ShowToast(L"Arquivo de chaves removido das configura\u00e7\u00f5es.", 3000);
            break;
        case ID_PATCH_DOF:
        case ID_PATCH_MLAA:
        case ID_PATCH_MB:
        case ID_VIS_CULL_OFF:
        case ID_VIS_CULL_FLIP:
        case ID_VIS_FORCE_RGBA8: {
            int* v = id == ID_PATCH_DOF ? &a.settings.patch_dof
                  : id == ID_PATCH_MLAA ? &a.settings.patch_mlaa
                  : id == ID_PATCH_MB ? &a.settings.patch_mb
                  : id == ID_VIS_CULL_OFF ? &a.settings.vis_cull_off
                  : id == ID_VIS_CULL_FLIP ? &a.settings.vis_cull_flip : &a.settings.vis_force_rgba8;
            *v = *v ? 0 : 1;
            a.SaveSettingsFile();
            const wchar_t* name = id == ID_PATCH_DOF ? L"Sem Depth of Field"
                                : id == ID_PATCH_MLAA ? L"Sem MLAA"
                                : id == ID_PATCH_MB ? L"Sem Motion Blur"
                                : id == ID_VIS_CULL_OFF ? L"Mostrar faces ocultas"
                                : id == ID_VIS_CULL_FLIP ? L"Inverter culling" : L"For\u00e7ar RGBA8";
            const wchar_t* effect = id == ID_PATCH_DOF ? L"patch do EBOOT 1.03"
                                 : id == ID_PATCH_MLAA ? L"patch do EBOOT 1.03"
                                 : id == ID_PATCH_MB ? L"patch do EBOOT 1.03"
                                 : id == ID_VIS_CULL_OFF ? L"desenha as duas faces dos tri\u00e2ngulos (CULL_OFF)"
                                 : id == ID_VIS_CULL_FLIP ? L"inverte o lado da frente (CULL_FLIP)"
                                 : L"render targets em RGBA8 (RT_FORCE_RGBA8)";
            a.ShowToast(util::Format(L"%s: %s \u2014 %s. Vale na pr\u00f3xima vez que o jogo for iniciado.",
                                     name, *v ? L"LIGADO" : L"DESLIGADO", effect), 4200);
            break;
        }
        case ID_UPDATE_CHECK:
            if (!a.UpdateBusy()) a.StartUpdateCheck(true);
            break;
        case ID_UPDATE_INSTALL:
            a.StartUpdateDownload();
            break;
        case ID_UPDATE_OPEN_RELEASE: {
            std::wstring url = !a.update_info.url.empty()
                ? a.update_info.url
                : L"https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases";
            ShellExecuteW(hwnd, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        }
        case ID_UPDATE_TOGGLE_AUTO:
            a.settings.update_check = a.settings.update_check ? 0 : 1;
            a.SaveSettingsFile();
            a.ShowToast(a.settings.update_check
                            ? L"Verifica\u00e7\u00e3o de atualiza\u00e7\u00f5es ao iniciar ligada."
                            : L"Verifica\u00e7\u00e3o de atualiza\u00e7\u00f5es ao iniciar desligada.",
                        3200);
            break;
        case ID_SHADER_OPT: {
            if (a.optimizing && a.RuntimeActive()) {
                a.ShowToast(L"Otimiza\u00e7\u00e3o em andamento \u2014 aguarde o runtime concluir.", 3200);
                break;
            }
            std::wstring err;
            a.play_after_optimize = false;
            a.precompile_failed = false;
            if (!a.StartShaderOptimize(err)) { a.ShowToast(err, 7000); break; }
            a.ShowToast(L"Otimiza\u00e7\u00e3o iniciada: o runtime compila os shaders e fecha sozinho ao final.", 6000);
            break;
        }
        case ID_SHADER_CLEAR: {
            std::wstring err;
            int n = a.ClearShaderCache(err);
            if (n < 0) a.ShowToast(err, 7000);
            else a.ShowToast(util::Format(L"Cache de shaders limpo (%d arquivo(s) removido(s)).", n), 4000);
            break;
        }
        case ID_SHADER_TOGGLE_CACHE:
            if (a.optimizing && a.RuntimeActive()) break;
            a.settings.shader_cache = a.settings.shader_cache ? 0 : 1;
            a.SaveSettingsFile();
            a.ShowToast(a.settings.shader_cache
                            ? L"Cache persistente de shaders ligado (work\\shadercache)."
                            : L"Cache persistente de shaders desligado.",
                        3600);
            break;
        case ID_SHADER_TOGGLE_PRECOMPILE:
            if (a.optimizing && a.RuntimeActive()) break;
            a.settings.precompile = a.settings.precompile ? 0 : 1;
            a.precompile_failed = false;
            a.SaveSettingsFile();
            a.ShowToast(a.settings.precompile
                            ? L"Compilar antes de jogar (uma vez) ligado: o pr\u00f3ximo JOGAR compila os shaders e depois abre o jogo."
                            : L"Compilar antes de jogar desligado: o JOGAR abre direto; os shaders s\u00e3o compilados sob demanda e guardados no cache.",
                        4600);
            break;
        case ID_SHADER_OPEN_DIR:
            util::EnsureDir(a.shader_cache_dir);
            OpenFolder(hwnd, a.shader_cache_dir);
            break;
        case ID_SHADER_TIME: {
            int cur = a.settings.shader_opt_seconds;
            int next = kDurPresets[0];
            for (int i = 0; i < kDurPresetCount; ++i) {
                if (kDurPresets[i] > cur) { next = kDurPresets[i]; break; }
            }
            a.settings.shader_opt_seconds = next;
            a.SaveSettingsFile();
            a.ShowToast(util::Format(L"Tempo de aquecimento: %d s (GOW3_WARMUP_SECONDS).", next), 3000);
            break;
        }
        default:
            break;
    }
}

// ---------------------------------------------------------------------------
// painting / window procedure
// ---------------------------------------------------------------------------

void PaintWindow(HWND hwnd, HDC hdc)
{
    if (!g_ui) return;
    RECT rc;
    GetClientRect(hwnd, &rc);
    int W = rc.right - rc.left, H = rc.bottom - rc.top;
    if (W <= 0 || H <= 0) return;

    UiState& ui = *g_ui;
    AppState& a = *ui.app;
    float s = (float)GetDpiForHwndFallback(hwnd) / 96.0f;
    ui.s = s;
    ui.hits.clear();

    // hero art: local override (kratos/hero/background) or embedded RCDATA 102
    if (!ui.hero_checked) {
        ui.hero_checked = true;
        std::wstring hp = FindHeroArt(a);
        if (!hp.empty()) {
            Bitmap* bmp = new Bitmap(hp.c_str());
            if (bmp->GetLastStatus() == Ok && bmp->GetWidth() > 0) ui.hero = bmp;
            else delete bmp;
        }
        if (!ui.hero) ui.hero = LoadEmbeddedHero();
    }
    // cached procedural background for the current client size / DPI
    if (!ui.bg_cache || ui.bg_w != W || ui.bg_h != H || ui.bg_s != s) {
        delete ui.bg_cache;
        ui.bg_cache = new Bitmap(W, H, PixelFormat32bppPARGB);
        ui.bg_w = W; ui.bg_h = H; ui.bg_s = s;
        Graphics gb(ui.bg_cache);
        gb.SetSmoothingMode(SmoothingModeAntiAlias);
        gb.SetPixelOffsetMode(PixelOffsetModeHalf);
        gb.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        gb.Clear(Color(255, 5, 7, 11));
        RenderBackground(gb, W, H, s, ui.hero, (float)W / s, (float)H / s);
    }

    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H);
    HGDIOBJ old = SelectObject(mem, bmp);
    {
        Graphics g(mem);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        if (ui.bg_cache) g.DrawImage(ui.bg_cache, 0, 0, W, H);
        Canvas c(g, a, ui, s, W, H);
        PaintCaption(c);
        PaintSidebar(c);
        switch (ui.section) {
            case 1: PaintTools(c); break;
            case 2: PaintConfig(c); break;
            case 3: PaintGraphics(c); break;
            case 4: PaintUpdates(c); break;
            default: ui.section = 0; PaintHome(c); break;
        }
        PaintFooter(c);
        PaintToast(c);
    }
    BitBlt(hdc, 0, 0, W, H, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
}

int FindHit(int x, int y)
{
    if (!g_ui) return 0;
    for (auto it = g_ui->hits.rbegin(); it != g_ui->hits.rend(); ++it) {
        if (x >= it->r.left && x < it->r.right && y >= it->r.top && y < it->r.bottom) return it->id;
    }
    return 0;
}

LRESULT HitTestFrame(HWND hwnd, LPARAM lp)
{
    POINT pt{ (short)LOWORD(lp), (short)HIWORD(lp) };
    ScreenToClient(hwnd, &pt);
    if (IsZoomed(hwnd)) return HTCLIENT;
    RECT rc;
    GetClientRect(hwnd, &rc);
    float s = (float)GetDpiForHwndFallback(hwnd) / 96.0f;
    int b = std::max(5, (int)(7.0f * s));
    bool left = pt.x < b, right = pt.x >= rc.right - b;
    bool top = pt.y < b, bot = pt.y >= rc.bottom - b;
    if (top && left) return HTTOPLEFT;
    if (top && right) return HTTOPRIGHT;
    if (bot && left) return HTBOTTOMLEFT;
    if (bot && right) return HTBOTTOMRIGHT;
    if (left) return HTLEFT;
    if (right) return HTRIGHT;
    if (top) return HTTOP;
    if (bot) return HTBOTTOM;
    float capPx = kCapH * s;
    float bw = WindowButtonW() * s;
    float bx0 = (float)rc.right - bw * (float)WindowButtonCount();
    if ((float)pt.y < capPx) {
        if ((float)pt.x >= bx0) return HTCLIENT;   // caption buttons are client area
        if (g_music_hit.right > g_music_hit.left &&
            pt.x >= g_music_hit.left && pt.x < g_music_hit.right &&
            pt.y >= g_music_hit.top && pt.y < g_music_hit.bottom) return HTCLIENT;
        return HTCAPTION;                          // drag / double-click maximize / snap
    }
    return HTCLIENT;
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (!g_ui) return DefWindowProcW(hwnd, msg, wp, lp);
    UiState& ui = *g_ui;
    AppState& a = *ui.app;

    switch (msg) {
        case WM_NCCALCSIZE:
            if (wp) return 0;
            return DefWindowProcW(hwnd, msg, wp, lp);
        case WM_NCHITTEST:
            return HitTestFrame(hwnd, lp);
        case WM_CREATE:
            SetTimer(hwnd, 1, 250, nullptr);
            return 0;
        case WM_DESTROY:
            KillTimer(hwnd, 1);
            music::Shutdown();
            PostQuitMessage(0);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            PaintWindow(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_SIZE:
            ui.maximized = IsZoomed(hwnd) != 0;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_DPICHANGED: {
            const RECT* nr = (const RECT*)lp;
            if (nr) SetWindowPos(hwnd, nullptr, nr->left, nr->top, nr->right - nr->left, nr->bottom - nr->top, SWP_NOZORDER | SWP_NOACTIVATE);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_GETMINMAXINFO: {
            MINMAXINFO* mmi = (MINMAXINFO*)lp;
            float s = (float)GetDpiForHwndFallback(hwnd) / 96.0f;
            mmi->ptMinTrackSize.x = (LONG)(1024.0f * s);
            mmi->ptMinTrackSize.y = (LONG)(700.0f * s);
            HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(mon, &mi)) {
                mmi->ptMaxPosition.x = mi.rcWork.left - mi.rcMonitor.left;
                mmi->ptMaxPosition.y = mi.rcWork.top - mi.rcMonitor.top;
                mmi->ptMaxSize.x = mi.rcWork.right - mi.rcWork.left;
                mmi->ptMaxSize.y = mi.rcWork.bottom - mi.rcWork.top;
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            int x = (int)(short)LOWORD(lp), y = (int)(short)HIWORD(lp);
            int id = FindHit(x, y);
            if (id != ui.hover) {
                ui.hover = id;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            if (!ui.tracking) {
                TRACKMOUSEEVENT tme{};
                tme.cbSize = sizeof(tme);
                tme.dwFlags = TME_LEAVE;
                tme.hwndTrack = hwnd;
                TrackMouseEvent(&tme);
                ui.tracking = true;
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            ui.tracking = false;
            if (ui.hover) {
                ui.hover = 0;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_LBUTTONDOWN: {
            int x = (int)(short)LOWORD(lp), y = (int)(short)HIWORD(lp);
            ui.press = FindHit(x, y);
            if (ui.press) SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_LBUTTONUP: {
            int x = (int)(short)LOWORD(lp), y = (int)(short)HIWORD(lp);
            int id = FindHit(x, y);
            int pressed = ui.press;
            ui.press = 0;
            if (GetCapture() == hwnd) ReleaseCapture();
            if (pressed && pressed == id) OnAction(hwnd, id);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            if (ui.section == 1 && ui.hover == ID_LOG_BOX) {
                int delta = GET_WHEEL_DELTA_WPARAM(wp);
                int ns = a.log_scroll + (delta > 0 ? 3 : -3);
                if (ns < 0) ns = 0;
                if (ns > ui.log_max_scroll) ns = ui.log_max_scroll;
                if (ns != a.log_scroll) {
                    a.log_scroll = ns;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        }
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                POINT pt;
                GetCursorPos(&pt);
                ScreenToClient(hwnd, &pt);
                int id = FindHit(pt.x, pt.y);
                SetCursor(LoadCursorW(nullptr, id ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_KEYDOWN: {
            bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            if (wp == VK_F5) {
                a.Refresh();
                a.ShowToast(L"Status atualizado.", 2000);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (ctrl && wp == VK_TAB) {
                ui.section = (ui.section + 1) % 5;
                a.log_scroll = 0;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (ctrl && wp >= '1' && wp <= '5') {
                ui.section = (int)(wp - '1');
                a.log_scroll = 0;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wp == VK_RETURN && ui.section == 0) {
                if (a.CanPlay(nullptr)) OnAction(hwnd, ID_PLAY);
                return 0;
            }
            break;
        }
        case WM_TIMER:
            if (wp == 1) {
                music::Tick();
                bool wasBusy = a.WorkerActive() || a.RuntimeActive() || a.UpdateBusy();
                a.Poll();
                if (a.just_launched_game) {
                    // a compilação única terminou e abriu o jogo: sai da frente como no JOGAR
                    a.just_launched_game = false;
                    ui.section = 0;
                    ui.game_minimized = true;
                    ui.game_focused = false;
                    ShowWindow(hwnd, SW_MINIMIZE);
                    if (music::Active()) music::Stop();
                    a.ShowToast(L"God of War III iniciado \u2014 feche o jogo para voltar ao launcher.", 5000);
                }
                if (a.update_relaunch) {
                    // update.ps1 -Apply is waiting for this process to exit before swapping the EXE
                    a.update_relaunch = false;
                    PostMessageW(hwnd, WM_CLOSE, 0, 0);
                    return 0;
                }
                if (ui.game_minimized) {
                    if (a.RuntimeActive() && !a.optimizing) {
                        if (!ui.game_focused) {
                            HWND g = FindGameWindow(a.runtime_pid);
                            if (g) {
                                if (!IsWindowVisible(g)) ShowWindow(g, SW_SHOW);
                                SetForegroundWindow(g);
                                ui.game_focused = true;
                            }
                        }
                    } else if (!a.RuntimeActive()) {
                        ui.game_minimized = false;
                        ui.game_focused = false;
                        ShowWindow(hwnd, SW_RESTORE);
                        SetForegroundWindow(hwnd);
                        if (a.settings.music != 0 && !music::Active()) {
                            if (ui.music_path.empty() || !util::FileExists(ui.music_path)) ui.music_path = music::Resolve(a.root);
                            if (!ui.music_path.empty()) music::Start(ui.music_path);
                        }
                    }
                }
                bool active = a.WorkerActive() || a.RuntimeActive() || a.UpdateBusy() || !a.ActiveToast().empty();
                if (active || ui.was_active || wasBusy) InvalidateRect(hwnd, nullptr, FALSE);
                ui.was_active = active;
            }
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

int RunLauncherWindow(HINSTANCE hInst, AppState& app, int nCmdShow)
{
    UiState ui;
    ui.app = &app;
    ui.section = (app.start_tab >= 0 && app.start_tab < 5) ? app.start_tab : 0;
    g_ui = &ui;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"Gow3LauncherWindow";
    if (!RegisterClassExW(&wc)) { g_ui = nullptr; return 1; }

    const DWORD style = WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU;
    float s = (float)GetSystemDpiFallback() / 96.0f;
    RECT wa{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int workW = wa.right - wa.left, workH = wa.bottom - wa.top;
    float wantW = 1180.0f * s, wantH = 760.0f * s;
    if (wantW > workW * 0.96f) wantW = workW * 0.96f;
    if (wantH > workH * 0.95f) wantH = workH * 0.95f;
    int ww = (int)wantW, wh = (int)wantH;
    int wx = wa.left + (workW - ww) / 2, wy = wa.top + (workH - wh) / 2;

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"God of War III \u2014 Launcher \u00b7 gow3-recomp", style,
                                wx, wy, ww, wh, nullptr, nullptr, hInst, nullptr);
    if (!hwnd) { g_ui = nullptr; return 1; }
    ui.hwnd = hwnd;

    // background music: local file overrides, otherwise the embedded track
    ui.music_path = music::Resolve(app.root);
    if (app.settings.music != 0 && !ui.music_path.empty()) music::Start(ui.music_path);

    // rounded corners + dark chrome on Windows 11 (no-ops on older versions)
    {
        BOOL dark = TRUE;
        DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
        DWORD corner = 2;  // DWMWCP_ROUND
        DwmSetWindowAttribute(hwnd, 33, &corner, sizeof(corner));
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    // automatic update check on startup (silent unless an update is available)
    if (app.settings.update_check != 0) app.StartUpdateCheck(false);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    music::Shutdown();
    delete ui.bg_cache;
    ui.bg_cache = nullptr;
    delete ui.hero;
    ui.hero = nullptr;
    g_ui = nullptr;
    return (int)msg.wParam;
}
