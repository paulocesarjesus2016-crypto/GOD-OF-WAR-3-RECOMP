#include "ui.h"

#include <objidl.h>
#include <gdiplus.h>
#include <commctrl.h>
#include <shobjidl.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")

using namespace Gdiplus;

namespace {

// ---------------------------------------------------------------------------
// palette / ids
// ---------------------------------------------------------------------------

const uint32_t cBg0         = 0x0C1117;
const uint32_t cBg1         = 0x131A23;
const uint32_t cPanel       = 0x17202A;
const uint32_t cPanelBorder = 0x2A3543;
const uint32_t cPanelHi     = 0x1E2833;
const uint32_t cWell        = 0x0C1219;
const uint32_t cDivider     = 0x26303C;
const uint32_t cText        = 0xE9EEF4;
const uint32_t cText2       = 0xA8B3C0;
const uint32_t cText3       = 0x73808D;
const uint32_t cAccent      = 0xC13A2D;
const uint32_t cAccentHi    = 0xD2473A;
const uint32_t cGold        = 0xD9A85A;
const uint32_t cOk          = 0x4FC08D;
const uint32_t cWarn        = 0xE2B34A;
const uint32_t cErr         = 0xE0645A;
const uint32_t cInfo        = 0x5BA8E8;
const uint32_t cBtn         = 0x222C37;
const uint32_t cBtnBorder   = 0x364352;
const uint32_t cBtnHover    = 0x2C3846;
const uint32_t cPendingDot  = 0x3C4754;

enum {
    ID_NONE = 0,
    ID_TAB_BASE = 100,          // 100..103
    ID_PLAY = 200,
    ID_PREPARE_QUICK,
    ID_OPEN_LOGS,
    ID_OPEN_GAMEDIR,
    ID_CHOOSE_GAMEDIR = 210,
    ID_AUTO_GAMEDIR,
    ID_CHOOSE_ELF,
    ID_CLEAR_ELF,
    ID_CHOOSE_KEYS,
    ID_CLEAR_KEYS,
    ID_RES_BASE = 220,          // 220..223
    ID_STEP_DECRYPT = 230,
    ID_STEP_LIFT,
    ID_STEP_BUILD,
    ID_STEP_ALL,
    ID_CANCEL_WORKER,
    ID_LOG_REFRESH,
    ID_LOG_OPEN_DIR,
    ID_GO_PREPARE,
};

enum class BtnStyle { Primary, Secondary, Ghost, Danger, OptionOn, OptionOff };

struct Hit {
    int id;
    RECT r;
};

struct UiState {
    AppState* app = nullptr;
    HWND hwnd = nullptr;
    int tab = 0;
    int hover = 0;
    int press = 0;
    bool tracking = false;
    int log_max_scroll = 0;
    bool was_active = false;
    float s = 1.0f;
    std::vector<Hit> hits;
};

UiState* g_ui = nullptr;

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
        return 0xEFA39B;
    if (l.find(L"AVISO") != std::wstring::npos || l.find(L"warning") != std::wstring::npos ||
        l.find(L"WARN") != std::wstring::npos)
        return 0xE8D49B;
    if (l.find(L"==>") != std::wstring::npos) return 0xE7C788;
    return 0x9BA8B6;
}

UINT GetDpiForHwndFallback(HWND hwnd)
{
    using Fn = UINT(WINAPI*)(HWND);
    static Fn fn = (Fn)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    if (fn) {
        UINT d = fn(hwnd);
        if (d) return d;
    }
    HDC dc = GetDC(hwnd);
    UINT d = dc ? (UINT)GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(hwnd, dc);
    return d ? d : 96;
}

UINT GetSystemDpiFallback()
{
    using Fn = UINT(WINAPI*)();
    static Fn fn = (Fn)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForSystem");
    if (fn) {
        UINT d = fn();
        if (d) return d;
    }
    HDC dc = GetDC(nullptr);
    UINT d = dc ? (UINT)GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(nullptr, dc);
    return d ? d : 96;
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

    Color C(uint32_t rgb, BYTE a = 255) const
    {
        return Color(a, (BYTE)((rgb >> 16) & 0xFF), (BYTE)((rgb >> 8) & 0xFF), (BYTE)(rgb & 0xFF));
    }

    RectF R(float x, float y, float w, float h) const { return RectF(x * s, y * s, w * s, h * s); }

    void Reg(int id, float x, float y, float w, float h)
    {
        RECT rc{ (LONG)floorf(x * s), (LONG)floorf(y * s), (LONG)ceilf((x + w) * s), (LONG)ceilf((y + h) * s) };
        ui.hits.push_back({ id, rc });
    }

    static void MakeRound(GraphicsPath& p, const RectF& r, float rad)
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

    void Fill(float x, float y, float w, float h, uint32_t col)
    {
        SolidBrush b(C(col));
        g.FillRectangle(&b, R(x, y, w, h));
    }

    void Round(float x, float y, float w, float h, float rad, uint32_t fillCol,
               bool hasBorder = false, uint32_t borderCol = 0, float bw = 1.0f)
    {
        if (w <= 0.0f || h <= 0.0f) return;
        GraphicsPath p;
        MakeRound(p, R(x, y, w, h), rad * s);
        SolidBrush b(C(fillCol));
        g.FillPath(&b, &p);
        if (hasBorder) {
            Pen pen(C(borderCol), bw * s);
            g.DrawPath(&pen, &p);
        }
    }

    void Line(float x1, float y1, float x2, float y2, uint32_t col, float lw = 1.0f)
    {
        Pen p(C(col), lw * s);
        g.DrawLine(&p, x1 * s, y1 * s, x2 * s, y2 * s);
    }

    void Dot(float cx, float cy, float d, uint32_t col)
    {
        SolidBrush b(C(col));
        g.FillEllipse(&b, (cx - d / 2.0f) * s, (cy - d / 2.0f) * s, d * s, d * s);
    }

    void Ring(float cx, float cy, float d, uint32_t col, float lw = 1.0f)
    {
        Pen p(C(col), lw * s);
        g.DrawEllipse(&p, (cx - d / 2.0f) * s, (cy - d / 2.0f) * s, d * s, d * s);
    }

    void Card(float x, float y, float w, float h)
    {
        Round(x, y, w, h, 12.0f, cPanel, true, cPanelBorder, 1.0f);
    }

    static const wchar_t* FamilyFor(int weight, bool mono)
    {
        if (mono) return L"Consolas";
        return weight == 2 ? L"Segoe UI" : (weight == 1 ? L"Segoe UI Semibold" : L"Segoe UI");
    }

    static FontStyle StyleFor(int weight, bool mono)
    {
        return (!mono && weight == 2) ? FontStyleBold : FontStyleRegular;
    }

    float TextW(const std::wstring& text, float px, int weight = 0, bool mono = false)
    {
        if (text.empty()) return 0.0f;
        Font f(FamilyFor(weight, mono), px * s, StyleFor(weight, mono), UnitPixel);
        RectF out;
        StringFormat fmt(StringFormat::GenericTypographic());
        fmt.SetFormatFlags(fmt.GetFormatFlags() | StringFormatFlagsMeasureTrailingSpaces);
        g.MeasureString(text.c_str(), (INT)text.size(), &f, PointF(0, 0), &fmt, &out);
        return out.Width / s;
    }

    float WrapH(const std::wstring& text, float px, float widthLogical, int weight = 0)
    {
        if (text.empty()) return 0.0f;
        Font f(FamilyFor(weight, false), px * s, StyleFor(weight, false), UnitPixel);
        RectF layout(0, 0, widthLogical * s, 4000.0f * s);
        StringFormat fmt;
        fmt.SetFormatFlags(StringFormatFlagsLineLimit);
        fmt.SetTrimming(StringTrimmingNone);
        RectF out;
        g.MeasureString(text.c_str(), (INT)text.size(), &f, layout, &fmt, &out);
        return out.Height / s;
    }

    // align: 0 near, 1 center, 2 far; valign: 0 near, 1 center, 2 far
    void Text(const std::wstring& text, float px, int weight, uint32_t col, float x, float y, float w, float h,
              int align = 0, int valign = 0, bool wrap = false, bool ellipsis = true, bool mono = false)
    {
        if (text.empty() || w <= 0.0f) return;
        Font f(FamilyFor(weight, mono), px * s, StyleFor(weight, mono), UnitPixel);
        SolidBrush br(C(col));
        RectF r = R(x, y, w, h);
        StringFormat fmt;
        fmt.SetAlignment(align == 0 ? StringAlignmentNear : (align == 1 ? StringAlignmentCenter : StringAlignmentFar));
        fmt.SetLineAlignment(valign == 0 ? StringAlignmentNear : (valign == 1 ? StringAlignmentCenter : StringAlignmentFar));
        if (!wrap) {
            fmt.SetFormatFlags(StringFormatFlagsNoWrap);
            fmt.SetTrimming(ellipsis ? StringTrimmingEllipsisCharacter : StringTrimmingNone);
        } else {
            fmt.SetFormatFlags(StringFormatFlagsLineLimit);
            fmt.SetTrimming(ellipsis ? StringTrimmingEllipsisWord : StringTrimmingNone);
        }
        g.DrawString(text.c_str(), (INT)text.size(), &f, r, &fmt, &br);
    }

    float Chip(float x, float y, const std::wstring& label, uint32_t fillCol, uint32_t borderCol, uint32_t textCol)
    {
        float tw = TextW(label, 11.5f, 1);
        float w = tw + 22.0f;
        Round(x, y, w, 24.0f, 6.0f, fillCol, true, borderCol, 1.0f);
        Text(label, 11.5f, 1, textCol, x, y - 0.5f, w, 24.0f, 1, 1, false, false);
        return w;
    }

    void Button(int id, float x, float y, float w, float h, const std::wstring& label, BtnStyle style,
                bool enabled = true, bool play_icon = false)
    {
        if (enabled) Reg(id, x, y, w, h);
        bool hover = enabled && ui.hover == id;
        bool down = enabled && ui.press == id && hover;

        uint32_t fillCol, borderCol = 0, textCol;
        bool hasBorder = true;
        switch (style) {
            case BtnStyle::Primary:
                fillCol = !enabled ? 0x2A3038 : (down ? 0x8E1D17 : (hover ? cAccentHi : cAccent));
                borderCol = fillCol;
                textCol = enabled ? 0xFFFFFF : 0x646F7B;
                break;
            case BtnStyle::Secondary:
                fillCol = !enabled ? 0x1C232C : (down ? 0x1A222B : (hover ? cBtnHover : cBtn));
                borderCol = enabled ? (hover ? 0x4A5B6E : cBtnBorder) : 0x252E38;
                textCol = enabled ? cText : 0x5E6975;
                break;
            case BtnStyle::Ghost:
                fillCol = down ? 0x1B232D : (hover ? 0x1F2833 : cPanel);
                hasBorder = false;
                textCol = enabled ? cText2 : 0x55606C;
                break;
            case BtnStyle::Danger:
                fillCol = !enabled ? 0x22282F : (down ? 0x3A1B17 : (hover ? 0x4E2620 : 0x3B1E1A));
                borderCol = enabled ? 0x7A3B33 : 0x2E353D;
                textCol = enabled ? 0xF2C0B8 : 0x5E6975;
                break;
            case BtnStyle::OptionOn:
                fillCol = down ? 0x26303B : (hover ? 0x2D3845 : 0x25303C);
                borderCol = cGold;
                textCol = 0xF2D9A6;
                break;
            case BtnStyle::OptionOff:
                fillCol = down ? 0x1A222B : (hover ? 0x222C37 : 0x1B232D);
                borderCol = 0x2E3946;
                textCol = cText2;
                break;
            default:
                fillCol = cBtn; borderCol = cBtnBorder; textCol = cText;
                break;
        }
        Round(x, y, w, h, 8.0f, fillCol, hasBorder, borderCol, 1.0f);

        float fpx = style == BtnStyle::Primary ? 15.0f : 13.0f;
        int weight = style == BtnStyle::Primary ? 2 : 1;
        if (play_icon) {
            float labelW = TextW(label, fpx, weight);
            float total = 14.0f + 8.0f + labelW;
            float tx = x + (w - total) / 2.0f;
            float cy = y + h / 2.0f;
            PointF pts[3] = {
                PointF((tx + 1.5f) * s, (cy - 5.5f) * s),
                PointF((tx + 11.0f) * s, cy * s),
                PointF((tx + 1.5f) * s, (cy + 5.5f) * s),
            };
            SolidBrush tb(C(textCol));
            g.FillPolygon(&tb, pts, 3);
            Text(label, fpx, weight, textCol, tx + 17.0f, y, labelW + 6.0f, h, 0, 1, false, false);
        } else {
            Text(label, fpx, weight, textCol, x + 6.0f, y, w - 12.0f, h, 1, 1, false, true);
        }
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
        MessageBoxW(hwnd, L"Pasta não encontrada.", L"gow3-recomp", MB_ICONINFORMATION | MB_OK);
        return;
    }
    ShellExecuteW(hwnd, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// ---------------------------------------------------------------------------
// header / tabs / footer / toast
// ---------------------------------------------------------------------------

void PaintHeader(Canvas& c)
{
    AppState& a = c.app;
    c.Text(L"GOD OF WAR III", 23.0f, 2, cText, 28, 19, 420, 34, 0, 0, false, false);
    float tw = c.TextW(L"GOD OF WAR III", 23.0f, 2);
    float bx = 28.0f + tw + 14.0f;
    c.Round(bx, 26.0f, 70.0f, 21.0f, 5.0f, 0x2A1E1C, true, 0x7C3B31, 1.0f);
    c.Text(L"RECOMP", 10.0f, 2, 0xE9B27C, bx, 25.5f, 70.0f, 21.0f, 1, 1, false, false);
    c.Text(L"Recompilação estática para PC · launcher nativo em C++ · runtime ps3recomp v0.20.0", 11.5f, 0, cText3,
           28, 53, c.LW() - 56 - 240, 18);

    std::wstring pill;
    uint32_t pillCol = cText2;
    if (a.WorkerActive())            { pill = L"PREPARANDO…";         pillCol = cWarn; }
    else if (a.RuntimeActive())      { pill = L"EM EXECUÇÃO";         pillCol = cOk; }
    else if (a.CanPlay(nullptr))     { pill = L"PRONTO PARA JOGAR";   pillCol = cOk; }
    else if (a.loc.ok)               { pill = L"JOGO LOCALIZADO";     pillCol = cGold; }
    else if (a.loc.needs_decrypt)    { pill = L"EBOOT CRIPTOGRAFADO"; pillCol = cWarn; }
    else                             { pill = L"NÃO LOCALIZADO";      pillCol = 0xCF7A72; }

    float ptw = c.TextW(pill, 11.0f, 2);
    float pw = ptw + 42.0f;
    float px = c.LW() - 28.0f - pw;
    c.Round(px, 22.0f, pw, 28.0f, 14.0f, 0x151D26, true, 0x2C3744, 1.0f);
    c.Dot(px + 17.0f, 36.0f, 8.0f, pillCol);
    c.Text(pill, 11.0f, 2, pillCol, px + 28.0f, 22.0f, ptw + 4.0f, 28.0f, 0, 1, false, false);
}

void PaintTabs(Canvas& c)
{
    static const wchar_t* kTabs[] = { L"Início", L"Preparação", L"Configurações", L"Log" };
    c.Line(28, 115, c.LW() - 28, 115, 0x1F2935);
    float tx = 28.0f;
    const float ty = 80.0f, th = 34.0f;
    for (int i = 0; i < 4; ++i) {
        float tw = c.TextW(kTabs[i], 13.5f, 1);
        float w = tw + 34.0f;
        bool active = c.ui.tab == i;
        bool hover = c.ui.hover == ID_TAB_BASE + i;
        c.Text(kTabs[i], 13.5f, active ? 1 : 1, active ? cText : (hover ? 0xCFD8E2 : cText2), tx, ty - 1.0f, w, th, 1, 1, false, false);
        if (active) c.Round(tx + 10.0f, ty + th - 2.0f, w - 20.0f, 3.0f, 1.5f, cAccent);
        c.Reg(ID_TAB_BASE + i, tx, ty - 8.0f, w, th + 10.0f);
        tx += w;
    }
}

void PaintFooter(Canvas& c)
{
    float fy = c.LH() - 30.0f;
    c.Line(28, fy - 5, c.LW() - 28, fy - 5, 0x1D2731);
    c.Text(L"gow3-recomp 0.1.0 · launcher C++ nativo (Win32/GDI+) · runtime ps3recomp v0.20.0", 11.0f, 0, cText3, 28, fy, 520, 18);
    c.Text(L"Projeto: " + c.app.root, 11.0f, 0, cText3, c.LW() - 28 - 460, fy, 460, 18, 2, 0, false, true);
}

void PaintToast(Canvas& c)
{
    std::wstring toast = c.app.ActiveToast();
    if (toast.empty()) return;
    float tw = c.TextW(toast, 12.5f, 1);
    float w = std::min(tw + 44.0f, c.LW() - 60.0f);
    float x = (c.LW() - w) / 2.0f;
    float y = c.LH() - 90.0f;
    c.Round(x, y, w, 36.0f, 10.0f, 0x222C37, true, cGold, 1.0f);
    c.Text(toast, 12.5f, 1, cText, x + 12.0f, y, w - 24.0f, 36.0f, 1, 1, false, true);
}

// ---------------------------------------------------------------------------
// tab: Início
// ---------------------------------------------------------------------------

void PaintHome(Canvas& c)
{
    AppState& a = c.app;
    const float x0 = 28.0f;
    const float top = 130.0f;
    const float bottom = c.LH() - 46.0f;
    const float gap = 18.0f;
    float rightW = std::max(360.0f, std::min(440.0f, (c.LW() - 2.0f * x0) * 0.36f));
    float leftW = c.LW() - 2.0f * x0 - gap - rightW;
    float leftX = x0;
    float rightX = x0 + leftW + gap;

    // ---------------- left: game card ----------------
    float gy = top;
    float gh = 208.0f;
    c.Card(leftX, gy, leftW, gh);
    c.Text(L"JOGO", 10.5f, 2, cText3, leftX + 20, gy + 14, 200, 16);
    std::wstring title = a.loc.title.empty() ? L"God of War III" : a.loc.title;
    c.Text(title, 25.0f, 2, cText, leftX + 20, gy + 29, leftW - 40, 38, 0, 0, false, true);

    float cx = leftX + 20.0f;
    const float cy = gy + 74.0f;
    {
        std::wstring id = a.loc.title_id.empty() ? L"TITLE_ID —" : a.loc.title_id;
        if (a.loc.sfo.valid && !a.loc.title_id.empty()) {
            if (a.loc.known_title) cx += c.Chip(cx, cy, id, 0x33211E, 0x7A3B31, 0xF0C9A8) + 8.0f;
            else                   cx += c.Chip(cx, cy, id, 0x3A301A, 0x8A6A2C, 0xF0D48A) + 8.0f;
        } else {
            cx += c.Chip(cx, cy, id, 0x2A2F36, 0x454F5B, 0xB8C2CD) + 8.0f;
        }
        if (a.loc.known_title && !a.loc.region.empty())
            cx += c.Chip(cx, cy, a.loc.region, 0x222B36, 0x33404E, 0xC3CDD8) + 8.0f;
        else if (a.loc.sfo.valid && !a.loc.known_title)
            cx += c.Chip(cx, cy, L"ID não reconhecido", 0x3A301A, 0x8A6A2C, 0xF0D48A) + 8.0f;
        else if (!a.loc.sfo.valid)
            cx += c.Chip(cx, cy, L"PARAM.SFO ausente", 0x3A301A, 0x8A6A2C, 0xF0D48A) + 8.0f;
        if (a.loc.sfo.valid && !a.loc.sfo.app_ver.empty())
            cx += c.Chip(cx, cy, L"v" + a.loc.sfo.app_ver, 0x222B36, 0x33404E, 0xC3CDD8) + 8.0f;
        if (a.loc.sfo.valid && !a.loc.sfo.category.empty())
            cx += c.Chip(cx, cy, a.loc.sfo.category, 0x222B36, 0x33404E, 0xC3CDD8) + 8.0f;
        c.Chip(cx, cy, L"PS3", 0x222B36, 0x33404E, 0xC3CDD8);
    }

    c.Line(leftX + 20, gy + 110, leftX + leftW - 20, gy + 110, cDivider);

    // row 1: game folder
    bool locatedAny = a.loc.ok || a.loc.needs_decrypt;
    c.Text(L"PASTA DO JOGO", 10.0f, 2, cText3, leftX + 20, gy + 118, 240, 14);
    std::wstring folder = locatedAny ? a.loc.vfs_root : a.settings.game_dir;
    c.Text(folder.empty() ? L"(nenhuma pasta selecionada)" : folder, 12.5f, 0, locatedAny ? cText : cText2,
           leftX + 20, gy + 134, leftW - 40 - 218, 20);
    c.Button(ID_OPEN_GAMEDIR, leftX + leftW - 20 - 64, gy + 123, 64, 28, L"Abrir", BtnStyle::Secondary, util::DirExists(folder));
    c.Button(ID_CHOOSE_GAMEDIR, leftX + leftW - 20 - 64 - 8 - 134, gy + 123, 134, 28, L"Alterar pasta…", BtnStyle::Secondary);

    // row 2: executable
    c.Text(L"EXECUTÁVEL", 10.0f, 2, cText3, leftX + 20, gy + 160, 240, 14);
    std::wstring exeLine;
    uint32_t exeCol = cText2;
    if (a.loc.ok) { exeLine = a.loc.elf_path; exeCol = cText; }
    else if (!a.loc.bin_path.empty()) { exeLine = a.loc.bin_path + (a.loc.needs_decrypt ? L"  (SELF criptografado)" : L""); exeCol = a.loc.needs_decrypt ? cWarn : cText2; }
    else if (!a.loc.elf_path.empty()) { exeLine = a.loc.elf_path + L"  (inválido)"; }
    else exeLine = L"—";
    c.Text(exeLine, 12.5f, 0, exeCol, leftX + 20, gy + 176, leftW - 40 - 150, 20);
    if (a.loc.ok && !a.loc.sha256.empty()) {
        std::wstring sh = L"SHA-256 " + a.loc.sha256.substr(0, 12) + L"…";
        c.Text(sh, 10.5f, 0, cText3, leftX + leftW - 20 - 150, gy + 179, 150, 16, 2, 0, false, false, true);
    }

    // notice box
    float ny = gy + gh + 12.0f;
    bool hasProblem = !a.loc.ok && !a.loc.problem.empty();
    bool hasWarning = !a.loc.warning.empty();
    if (hasProblem || hasWarning) {
        std::wstring msg = hasProblem ? a.loc.problem : a.loc.warning;
        bool clickable = a.loc.needs_decrypt && !a.loc.ok;
        if (clickable) msg += L"  Clique aqui para abrir a Preparação.";
        uint32_t fillCol = hasProblem ? 0x2A1B19 : 0x2A2518;
        uint32_t borderCol = hasProblem ? 0x6B3029 : 0x63532A;
        uint32_t tcol = hasProblem ? 0xF2C6C0 : 0xEAD9AE;
        uint32_t bar = hasProblem ? cErr : cWarn;
        float tw = leftW - 2.0f * 16.0f - 10.0f;
        float th = c.WrapH(msg, 12.5f, tw);
        float nh = std::max(50.0f, th + 20.0f);
        c.Round(leftX, ny, leftW, nh, 10.0f, fillCol, true, borderCol, 1.0f);
        c.Round(leftX, ny + 8.0f, 4.0f, nh - 16.0f, 2.0f, bar);
        c.Text(msg, 12.5f, 0, tcol, leftX + 16.0f + 4.0f, ny + 9.0f, tw, nh - 14.0f, 0, 0, true, true);
        if (clickable) c.Reg(ID_GO_PREPARE, leftX, ny, leftW, nh);
        ny += nh + 12.0f;
    }

    // steps card
    const float actionH = 108.0f;
    float actY = bottom - actionH;
    float sy = ny;
    float sh = actY - 12.0f - sy;
    if (sh >= 92.0f) {
        c.Card(leftX, sy, leftW, sh);
        c.Text(L"PRÓXIMOS PASSOS", 10.5f, 2, cText3, leftX + 20, sy + 13, 300, 16);

        struct StepRow { std::wstring label, detail; int state; };  // state: 0 done, 1 next, 2 pending, 3 problem
        std::vector<StepRow> rows;
        bool s1 = locatedAny;
        rows.push_back({ L"Localizar o jogo", a.loc.ok ? (a.loc.title_id.empty() ? L"EBOOT.ELF encontrado" : L"EBOOT.ELF encontrado · " + a.loc.title_id)
                                                       : (a.loc.needs_decrypt ? L"EBOOT.BIN encontrado (criptografado)" : L"selecione a pasta do jogo"), s1 ? 0 : 1 });
        if (a.loc.ok) rows.push_back({ L"Decriptar o EBOOT.BIN", L"não é necessário", 0 });
        else if (a.loc.needs_decrypt) rows.push_back({ L"Decriptar o EBOOT.BIN", L"pendente — use o seu arquivo de chaves", 3 });
        else rows.push_back({ L"Decriptar o EBOOT.BIN", L"nenhum EBOOT.BIN encontrado", 2 });
        bool liftOk = a.status.lift_header && !(a.status.lift.present && !a.status.lift_matches);
        if (liftOk) rows.push_back({ L"Lift PPU + SPU", a.status.lift.present ? (std::to_wstring(a.status.lift.ppu_chunks) + L" arquivo(s) PPU · " + std::to_wstring(a.status.lift.spu_images) + L" imagem(ns) SPU") : L"ppu_recomp.h presente", 0 });
        else if (a.status.lift_header) rows.push_back({ L"Lift PPU + SPU", L"hash do lift não confere — refaça", 3 });
        else rows.push_back({ L"Lift PPU + SPU", L"pendente", 2 });
        if (a.status.runtime_exe) rows.push_back({ L"Compilar o runtime", L"Gow3Recomp.exe compilado", 0 });
        else rows.push_back({ L"Compilar o runtime", L"pendente", 2 });

        // The first not-done row becomes the highlighted next action.
        bool nextMarked = false;
        for (auto& r : rows) {
            if (r.state == 1 || (r.state == 2 && !nextMarked && r.label != L"Decriptar o EBOOT.BIN")) {
                if (!nextMarked) { r.state = 1; nextMarked = true; }
            }
            if (r.state == 0) nextMarked = true;
        }
        float ry = sy + 38.0f;
        int maxRows = std::max(1, (int)((sh - 38.0f - 6.0f) / 30.0f));
        for (int i = 0; i < (int)rows.size() && i < maxRows; ++i) {
            uint32_t dcol = rows[i].state == 0 ? cOk : (rows[i].state == 1 ? cGold : (rows[i].state == 3 ? cWarn : cPendingDot));
            c.Dot(leftX + 29.0f, ry + 9.0f, 8.0f, dcol);
            c.Text(rows[i].label, 12.5f, 1, cText, leftX + 42.0f, ry, 178.0f, 18.0f);
            c.Text(rows[i].detail, 12.0f, 0, rows[i].state == 0 ? cText2 : cText3, leftX + 42.0f + 182.0f, ry, leftW - 42.0f - 182.0f - 20.0f, 18.0f);
            ry += 30.0f;
        }
    }

    // action card (anchored to the bottom)
    c.Card(leftX, actY, leftW, actionH);
    std::wstring why;
    bool canPlay = a.CanPlay(&why);
    c.Button(ID_PLAY, leftX + 20, actY + 16, 208, 52, L"JOGAR", BtnStyle::Primary, canPlay, true);
    bool canPrepare = a.loc.ok && !a.WorkerActive() && !a.RuntimeActive();
    c.Button(ID_PREPARE_QUICK, leftX + 20 + 208 + 12, actY + 20, 232, 44, L"Preparar (lift + runtime)", BtnStyle::Secondary, canPrepare);
    c.Button(ID_OPEN_LOGS, leftX + leftW - 20 - 84, actY + 20, 84, 44, L"Logs", BtnStyle::Secondary, true);

    std::wstring hint;
    uint32_t hcol = cText3;
    if (a.RuntimeActive()) {
        hint = util::Format(L"Runtime em execução (PID %lu, %lu s) — log: %s", (unsigned long)a.runtime_pid,
                            (unsigned long)a.ElapsedSeconds(a.runtime_start_tick), util::FileName(a.runtime_log).c_str());
        hcol = cOk;
    } else if (a.WorkerActive()) {
        hint = util::Format(L"Preparando: %s (PID %lu, %lu s) — acompanhe na aba Preparação.", a.worker_title.c_str(),
                            (unsigned long)a.worker_pid, (unsigned long)a.ElapsedSeconds(a.worker_start_tick));
        hcol = cWarn;
    } else if (canPlay) {
        hint = L"Tudo pronto — clique em JOGAR para iniciar o runtime.";
        hcol = cText2;
    } else {
        // When the notice box already shows the same problem, don't repeat it here.
        hint = (hasProblem && why == a.loc.problem) ? L"Resolva o problema indicado acima para continuar." : why;
        hcol = cText2;
    }
    c.Text(hint, 11.5f, 0, hcol, leftX + 20, actY + 78, leftW - 40, 20);

    // ---------------- right: readiness card ----------------
    float ry = top;
    c.Card(rightX, ry, rightW, 334.0f);
    c.Text(L"PRONTIDÃO", 10.5f, 2, cText3, rightX + 20, ry + 14, 200, 16);

    std::wstring head;
    uint32_t hcolor = cText2;
    if (a.RuntimeActive())          { head = L"Em execução";           hcolor = cOk; }
    else if (a.WorkerActive())      { head = L"Preparando…";           hcolor = cWarn; }
    else if (a.CanPlay(nullptr))    { head = L"Pronto para jogar";     hcolor = cOk; }
    else if (a.loc.ok)              { head = L"Falta preparar";        hcolor = cGold; }
    else if (a.loc.needs_decrypt)   { head = L"EBOOT criptografado";   hcolor = cWarn; }
    else                            { head = L"Jogo não localizado";   hcolor = 0xCF7A72; }
    c.Text(head, 19.0f, 2, hcolor, rightX + 20, ry + 31, rightW - 40, 28);
    std::wstring sub = locatedAny ? (a.loc.title + (a.loc.title_id.empty() ? L"" : L" · " + a.loc.title_id))
                                  : L"Selecione a pasta com o dump de God of War III (PS3).";
    c.Text(sub, 11.5f, 0, cText3, rightX + 20, ry + 62, rightW - 40, 18);
    c.Line(rightX + 20, ry + 86, rightX + rightW - 20, ry + 86, cDivider);

    struct Row { std::wstring label, detail; uint32_t dot; };
    std::vector<Row> rows;
    if (a.loc.ok) rows.push_back({ L"Jogo localizado", a.loc.title_id.empty() ? L"EBOOT.ELF do PS3 PPU" : L"EBOOT.ELF do PS3 PPU · " + a.loc.title_id, cOk });
    else if (a.loc.needs_decrypt) rows.push_back({ L"Jogo localizado", L"EBOOT.BIN SELF — falta decriptar", cWarn });
    else rows.push_back({ L"Jogo localizado", L"nenhum EBOOT.ELF encontrado", cErr });

    if (a.loc.sfo.valid) {
        if (a.loc.known_title) rows.push_back({ L"PARAM.SFO", L"TITLE_ID reconhecido" + (a.loc.region.empty() ? L"" : L" · " + a.loc.region), cOk });
        else rows.push_back({ L"PARAM.SFO", L"TITLE_ID desconhecido — veja o aviso", cWarn });
    } else if (a.loc.sfo_path.empty()) rows.push_back({ L"PARAM.SFO", L"não encontrado", cWarn });
    else rows.push_back({ L"PARAM.SFO", L"inválido", cWarn });

    if (!a.status.lift_header) rows.push_back({ L"Lift PPU", L"ausente (work\\recomp\\ppu_recomp.h)", cPendingDot });
    else if (a.status.lift.present && !a.status.lift_matches) rows.push_back({ L"Lift PPU", L"hash diferente do EBOOT.ELF atual", cErr });
    else {
        std::wstring d = std::to_wstring(a.status.ppu_sources) + L" arquivo(s)";
        d += a.status.lift.present ? (a.status.lift_matches ? L" · hash confere" : L" · sem hash para conferir") : L" · sem lift-state.ini";
        rows.push_back({ L"Lift PPU", d, cOk });
    }

    if (a.status.runtime_exe) rows.push_back({ L"Runtime", L"compilado" + (a.status.runtime_exe_time.empty() ? L"" : L" · " + a.status.runtime_exe_time), cOk });
    else rows.push_back({ L"Runtime", L"não compilado (build\\runtime\\Gow3Recomp.exe)", cPendingDot });

    if (a.status.lift.present) {
        if (a.status.lift.spu_images > 0) rows.push_back({ L"SPU", std::to_wstring(a.status.lift.spu_images) + L" imagem(ns) lifted", cInfo });
        else rows.push_back({ L"SPU", L"nenhuma imagem lifted (interpretador SPU)", cInfo });
    } else rows.push_back({ L"SPU", L"—", cPendingDot });

    rows.push_back({ L"Resolução", std::to_wstring(a.settings.width) + L"×" + std::to_wstring(a.settings.height), cInfo });

    float yy = ry + 95.0f;
    int maxRows = 6;
    for (int i = 0; i < (int)rows.size() && i < maxRows; ++i) {
        c.Dot(rightX + 27.0f, yy + 10.0f, 8.0f, rows[i].dot);
        c.Text(rows[i].label, 12.5f, 1, cText, rightX + 40.0f, yy, rightW - 60.0f, 18.0f);
        c.Text(rows[i].detail, 11.0f, 0, cText3, rightX + 40.0f, yy + 17.0f, rightW - 60.0f, 16.0f);
        yy += 36.0f;
    }

    // recent log card
    float ly = ry + 334.0f + 12.0f;
    float lh = bottom - ly;
    if (lh >= 90.0f) {
        c.Card(rightX, ly, rightW, lh);
        std::wstring lp = a.CurrentLogPath();
        c.Text(L"LOG RECENTE", 10.5f, 2, cText3, rightX + 20, ly + 13, 130, 16);
        c.Text(lp.empty() ? L"—" : util::FileName(lp), 10.5f, 0, cText3, rightX + 20 + 134, ly + 13, rightW - 40 - 134, 16, 2, 0, false, true, true);
        std::wstring tail = a.ReadLogTail(14);
        float ty = ly + 36.0f;
        float maxY = ly + lh - 12.0f;
        if (tail.empty()) {
            c.Text(L"Sem logs ainda. O lift, o build e o runtime gravam em work\\logs.", 11.5f, 0, cText3, rightX + 20, ty, rightW - 40, 40, 0, 0, true, true);
        } else {
            std::vector<std::wstring> lines = SplitLines(tail);
            const float lineH = 15.5f;
            int fit = std::max(1, (int)((maxY - ty) / lineH));
            int first = std::max(0, (int)lines.size() - fit);
            for (int i = first; i < (int)lines.size(); ++i) {
                c.Text(lines[i], 10.5f, 0, LineColor(lines[i]), rightX + 20, ty, rightW - 40, lineH, 0, 0, false, true, true);
                ty += lineH;
            }
        }
        c.Reg(ID_TAB_BASE + 3, rightX, ly, rightW, lh);
    }
}

// ---------------------------------------------------------------------------
// tab: Preparação
// ---------------------------------------------------------------------------

void PaintPrepare(Canvas& c)
{
    AppState& a = c.app;
    const float x0 = 28.0f;
    const float top = 130.0f;
    const float bottom = c.LH() - 46.0f;
    const float cw = c.LW() - 2.0f * x0;

    std::wstring intro = L"O pipeline usa os scripts do projeto e o SDK ps3recomp v0.20.0 (sdk\\ps3recomp): decripta o EBOOT.BIN (opcional), faz o lift estático PPU/SPU para C++ e compila o runtime nativo com clang-cl + Ninja. Tudo roda em segundo plano e pode ser cancelado.";
    c.Text(intro, 12.5f, 0, cText2, x0, top, cw, 38, 0, 0, true, true);

    float y = top + 44.0f;
    const float stepH = 84.0f, stepGap = 8.0f;
    const bool busy = a.WorkerActive() || a.RuntimeActive();

    auto stepCard = [&](float sy, const std::wstring& num, const std::wstring& title, const std::wstring& desc,
                        const std::wstring& status, uint32_t scol, const std::wstring& btn, int btnId, bool btnOn,
                        BtnStyle bstyle, bool extra, const std::wstring& extraLabel, int extraId, bool extraOn) {
        c.Card(x0, sy, cw, stepH);
        float ccy = sy + stepH / 2.0f;
        c.Dot(x0 + 40.0f, ccy, 32.0f, cPanelHi);
        c.Ring(x0 + 40.0f, ccy, 32.0f, 0x3A4757, 1.0f);
        c.Text(num, 14.0f, 2, cGold, x0 + 40.0f - 16.0f, ccy - 16.0f, 32.0f, 32.0f, 1, 1, false, false);
        c.Text(title, 15.0f, 1, cText, x0 + 72.0f, sy + 11.0f, cw - 72.0f - 360.0f, 22.0f);
        c.Text(desc, 11.5f, 0, cText2, x0 + 72.0f, sy + 35.0f, cw - 72.0f - 360.0f, 18.0f);
        c.Text(status, 11.5f, 0, scol, x0 + 72.0f, sy + 55.0f, cw - 72.0f - 360.0f, 18.0f);
        const float bw = 150.0f, bh = 38.0f;
        float bx = x0 + cw - 20.0f - bw;
        float by = sy + (stepH - bh) / 2.0f;
        c.Button(btnId, bx, by, bw, bh, btn, bstyle, btnOn);
        if (extra) c.Button(extraId, bx - 8.0f - 92.0f, by, 92.0f, bh, extraLabel, BtnStyle::Secondary, extraOn);
    };

    // step 1: decrypt
    {
        std::wstring st;
        uint32_t sc = cText3;
        bool on = false;
        if (a.loc.ok) {
            st = L"EBOOT.ELF pronto — decriptação não é necessária.";
            sc = cOk;
        } else if (a.loc.needs_decrypt) {
            bool haveKeys = !a.settings.keys_path.empty() && util::FileExists(a.settings.keys_path);
            st = haveKeys ? L"EBOOT.BIN SELF encontrado. Chaves: " + a.settings.keys_path
                          : L"EBOOT.BIN SELF encontrado. Selecione o seu arquivo de chaves (botão \"Chaves…\").";
            sc = cWarn;
            on = haveKeys && !busy;
        } else if (!a.loc.bin_path.empty()) {
            st = L"EBOOT.BIN encontrado, mas não é um SELF reconhecido.";
        } else {
            st = L"Nenhum EBOOT.BIN encontrado (só é necessário se o dump vier criptografado).";
        }
        stepCard(y, L"1", L"Decriptar EBOOT.BIN (opcional)",
                 L"SELF retail → ELF decriptado com o seu arquivo de chaves (scetool). O projeto não inclui nem baixa chaves.",
                 st, sc, L"Decriptar…", ID_STEP_DECRYPT, on, BtnStyle::Secondary,
                 true, L"Chaves…", ID_CHOOSE_KEYS, a.loc.needs_decrypt && !busy);
        y += stepH + stepGap;
    }

    // step 2: lift
    {
        std::wstring st;
        uint32_t sc = cText3;
        if (a.status.lift_header && !(a.status.lift.present && !a.status.lift_matches)) {
            if (a.status.lift.present) {
                st = L"Concluído: " + std::to_wstring(a.status.lift.ppu_chunks) + L" arquivo(s) PPU · " +
                     std::to_wstring(a.status.lift.spu_images) + L" imagem(ns) SPU · " +
                     std::to_wstring(a.status.lift.elapsed_seconds) + L" s · " + a.status.lift.finished_utc;
            } else {
                st = L"work\\recomp\\ppu_recomp.h presente (sem lift-state.ini para conferir o hash).";
            }
            sc = cOk;
        } else if (a.status.lift_header) {
            st = L"O lift existente foi gerado de outro EBOOT.ELF (hash diferente) — refaça o lift.";
            sc = cWarn;
        } else if (!a.loc.ok) {
            st = L"Localize o EBOOT.ELF primeiro.";
        } else {
            st = L"Ainda não feito: gera work\\recomp (C++) e work\\spu (imagens SPU).";
        }
        stepCard(y, L"2", L"Lift PPU + SPU",
                 L"ppu_loader → ppu_lifter → gen_hle_nids; extrai os ELFs SPU embutidos e os transforma em C++ (work\\spu\\lifted).",
                 st, sc, L"Liftar", ID_STEP_LIFT, a.loc.ok && !busy, BtnStyle::Secondary, false, L"", 0, false);
        y += stepH + stepGap;
    }

    // step 3: build runtime
    {
        std::wstring st;
        uint32_t sc = cText3;
        if (a.status.runtime_exe) {
            wchar_t mb[32];
            swprintf_s(mb, L"%.1f", a.status.runtime_exe_size / (1024.0 * 1024.0));
            st = L"Compilado em " + a.status.runtime_exe_time + L" · " + mb + L" MB · Gow3Recomp.exe";
            sc = cOk;
        } else if (!a.status.lift_header) {
            st = L"Faça o lift primeiro (work\\recomp\\ppu_recomp.h ausente).";
        } else {
            st = L"Ainda não compilado: gera build\\runtime\\Gow3Recomp.exe.";
        }
        stepCard(y, L"3", L"Compilar runtime",
                 L"clang-cl + Ninja (CMake) ligam runtime\\ (Gow3Recomp) à biblioteca ps3recomp_runtime do SDK.",
                 st, sc, L"Compilar", ID_STEP_BUILD, a.status.lift_header && !busy, BtnStyle::Secondary, false, L"", 0, false);
        y += stepH + stepGap;
    }

    // step 4: everything
    stepCard(y, L"4", L"Preparar tudo",
             L"Executa o lift (se faltar ou se o hash não conferir) e compila o runtime em sequência. Recomendado na primeira vez.",
             L"O launcher e o jogo continuam utilizáveis enquanto a tarefa roda em segundo plano.",
             cText3, L"Preparar tudo", ID_STEP_ALL, a.loc.ok && !busy, BtnStyle::Primary, false, L"", 0, false);
    y += stepH + stepGap;

    // progress strip
    if (a.WorkerActive()) {
        c.Round(x0, y, cw, 36.0f, 8.0f, 0x24221A, true, 0x5E4E28, 1.0f);
        c.Dot(x0 + 19.0f, y + 18.0f, 8.0f, cWarn);
        std::wstring ptxt = util::Format(L"Executando: %s · PID %lu · %lu s — o progresso detalhado aparece abaixo e em work\\logs.",
                                         a.worker_title.c_str(), (unsigned long)a.worker_pid, (unsigned long)a.ElapsedSeconds(a.worker_start_tick));
        c.Text(ptxt, 12.0f, 1, 0xEEDDB0, x0 + 34.0f, y, cw - 34.0f - 132.0f, 36.0f, 0, 1);
        c.Button(ID_CANCEL_WORKER, x0 + cw - 12.0f - 110.0f, y + 3.0f, 110.0f, 30.0f, L"Cancelar", BtnStyle::Danger);
    } else if (!a.ActiveToast().empty()) {
        c.Text(L"", 12.0f, 0, cText3, x0, y, cw, 36.0f, 0, 1);
    } else {
        c.Text(L"Nenhuma tarefa em andamento.", 12.0f, 0, cText3, x0, y, cw, 36.0f, 0, 1);
    }
    y += 44.0f;

    // output box
    float oh = bottom - y;
    if (oh >= 40.0f) {
        c.Round(x0, y, cw, oh, 10.0f, cWell, true, cPanelBorder, 1.0f);
        c.Text(L"SAÍDA", 9.5f, 2, cText3, x0 + cw - 76.0f, y + 7.0f, 62.0f, 14.0f, 2, 0, false, false);
        const float pad = 12.0f, lineH = 15.5f;
        int maxLines = std::max(1, (int)((oh - 2.0f * pad) / lineH));
        std::wstring tail = a.ReadLogTail(200, 64 * 1024);
        std::vector<std::wstring> lines = SplitLines(tail);
        float ty = y + pad - 2.0f;
        if (lines.empty()) {
            c.Text(L"Sem saída ainda. Rode uma das etapas acima.", 11.5f, 0, cText3, x0 + pad, ty, cw - 2.0f * pad, 20.0f);
        } else {
            int first = std::max(0, (int)lines.size() - maxLines);
            for (int i = first; i < (int)lines.size(); ++i) {
                c.Text(lines[i], 11.0f, 0, LineColor(lines[i]), x0 + pad, ty, cw - 2.0f * pad - 54.0f, lineH, 0, 0, false, true, true);
                ty += lineH;
            }
        }
    }
}

// ---------------------------------------------------------------------------
// tab: Configurações
// ---------------------------------------------------------------------------

void PaintSettings(Canvas& c)
{
    AppState& a = c.app;
    const float x0 = 28.0f;
    const float top = 130.0f;
    const float bottom = c.LH() - 46.0f;
    const float cw = c.LW() - 2.0f * x0;
    const float pad = 22.0f;
    const float ix = x0 + pad;
    const float iw = cw - 2.0f * pad;

    const float cardH = 460.0f;
    c.Card(x0, top, cw, cardH);

    auto pathRow = [&](float ry, const std::wstring& label, const std::wstring& desc, const std::wstring& value,
                       bool placeholder, int btn1Id, const std::wstring& btn1Label, float btn1W,
                       int btn2Id, const std::wstring& btn2Label, float btn2W, bool btn2On) {
        c.Text(label, 14.0f, 1, cText, ix, ry + 10.0f, iw, 20.0f);
        c.Text(desc, 11.5f, 0, cText2, ix, ry + 31.0f, iw, 18.0f);
        float bwTotal = btn1W + 8.0f + btn2W;
        float boxW = iw - bwTotal - 12.0f;
        c.Round(ix, ry + 55.0f, boxW, 32.0f, 7.0f, cWell, true, 0x2B3644, 1.0f);
        c.Text(value, 12.0f, 0, placeholder ? cText3 : cText, ix + 10.0f, ry + 55.0f, boxW - 20.0f, 32.0f, 0, 1, false, true, true);
        float bx = ix + iw - bwTotal;
        c.Button(btn1Id, bx, ry + 54.0f, btn1W, 34.0f, btn1Label, BtnStyle::Secondary);
        c.Button(btn2Id, bx + btn1W + 8.0f, ry + 54.0f, btn2W, 34.0f, btn2Label, BtnStyle::Secondary, btn2On);
        c.Line(ix, ry + 98.0f, ix + iw, ry + 98.0f, cDivider);
        return ry + 104.0f;
    };

    float ry = top;
    ry = pathRow(ry, L"Pasta do jogo",
                 L"Pasta que contém PS3_GAME (ou USRDIR / EBOOT.ELF). O runtime recebe como VFS a pasta acima de PS3_GAME.",
                 a.settings.game_dir, false,
                 ID_CHOOSE_GAMEDIR, L"Alterar pasta…", 140.0f,
                 ID_AUTO_GAMEDIR, L"Detectar", 96.0f, true);
    ry = pathRow(ry, L"Executável ELF (avançado)",
                 L"Opcional: força um EBOOT.ELF específico (por exemplo o extraído pelo RPCS3). Vazio = detecção automática na pasta do jogo.",
                 a.settings.elf_override.empty() ? L"Automático (detecção na pasta do jogo)" : a.settings.elf_override,
                 a.settings.elf_override.empty(),
                 ID_CHOOSE_ELF, L"Escolher ELF…", 138.0f,
                 ID_CLEAR_ELF, L"Limpar", 84.0f, !a.settings.elf_override.empty());
    ry = pathRow(ry, L"Arquivo de chaves (scetool)",
                 L"Só é usado para decriptar EBOOT.BIN. O projeto não inclui chaves: aponte para o seu próprio arquivo.",
                 a.settings.keys_path.empty() ? L"Nenhum arquivo selecionado" : a.settings.keys_path,
                 a.settings.keys_path.empty(),
                 ID_CHOOSE_KEYS, L"Escolher…", 116.0f,
                 ID_CLEAR_KEYS, L"Limpar", 84.0f, !a.settings.keys_path.empty());

    c.Text(L"Resolução da janela", 14.0f, 1, cText, ix, ry + 10.0f, iw, 20.0f);
    c.Text(L"Tamanho da superfície entregue ao runtime (variáveis GOW3_WIDTH / GOW3_HEIGHT).", 11.5f, 0, cText2, ix, ry + 31.0f, iw, 18.0f);
    static const int kRes[][2] = { { 1280, 720 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 } };
    float bx = ix;
    for (int i = 0; i < 4; ++i) {
        bool on = a.settings.width == kRes[i][0] && a.settings.height == kRes[i][1];
        std::wstring label = std::to_wstring(kRes[i][0]) + L"×" + std::to_wstring(kRes[i][1]);
        c.Button(ID_RES_BASE + i, bx, ry + 56.0f, 132.0f, 34.0f, label, on ? BtnStyle::OptionOn : BtnStyle::OptionOff);
        bx += 132.0f + 10.0f;
    }
    ry += 92.0f;
    c.Line(ix, ry + 2.0f, ix + iw, ry + 2.0f, cDivider);
    c.Text(L"Configurações salvas automaticamente em " + a.ini_path, 11.0f, 0, cText3, ix, ry + 13.0f, iw, 18.0f);
    c.Text(L"Projeto: " + a.root, 11.0f, 0, cText3, ix, ry + 31.0f, iw, 18.0f);

    // info card (only when there is room for at least a couple of lines)
    float iy = top + cardH + 12.0f;
    float ih = bottom - iy;
    if (ih >= 92.0f) {
        c.Card(x0, iy, cw, ih);
        c.Text(L"INFORMAÇÕES", 10.5f, 2, cText3, ix, iy + 14.0f, 200.0f, 16.0f);
        struct KV { std::wstring k, v; };
        std::vector<KV> kvs = {
            { L"Runtime", a.RuntimeExePath() + (a.status.runtime_exe ? L"" : L"  (ainda não compilado)") },
            { L"Lift", util::Join(util::Join(a.root, L"work"), L"recomp") + (a.status.lift_header ? L"" : L"  (ainda não gerado)") },
            { L"Logs", a.logs_dir },
            { L"SDK", util::Join(util::Join(a.root, L"sdk"), L"ps3recomp") + L" (ps3recomp v0.20.0)" },
            { L"Chaves", L"O projeto não inclui nem baixa chaves de decriptação; use o seu próprio arquivo no formato scetool." },
        };
        float ly = iy + 38.0f;
        int maxLines = std::max(0, (int)((ih - 38.0f - 8.0f) / 21.0f));
        for (int i = 0; i < (int)kvs.size() && i < maxLines; ++i) {
            c.Text(kvs[i].k, 11.5f, 1, cText2, ix, ly, 74.0f, 18.0f);
            c.Text(kvs[i].v, 11.5f, 0, cText3, ix + 80.0f, ly, iw - 80.0f, 18.0f, 0, 0, false, true, true);
            ly += 21.0f;
        }
    }
}

// ---------------------------------------------------------------------------
// tab: Log
// ---------------------------------------------------------------------------

void PaintLog(Canvas& c)
{
    AppState& a = c.app;
    UiState& ui = c.ui;
    const float x0 = 28.0f;
    const float top = 130.0f;
    const float bottom = c.LH() - 46.0f;
    const float cw = c.LW() - 2.0f * x0;

    std::wstring path = a.CurrentLogPath();
    bool live = a.WorkerActive() || a.RuntimeActive();
    c.Text(L"LOG ATUAL", 10.5f, 2, cText3, x0, top, 120.0f, 14.0f);
    c.Text(path.empty() ? L"Nenhum log encontrado em work\\logs." : path, 12.5f, 0, path.empty() ? cText3 : cText,
           x0, top + 16.0f, cw - 290.0f, 24.0f);

    c.Button(ID_LOG_REFRESH, x0 + cw - 252.0f, top + 5.0f, 104.0f, 34.0f, L"Atualizar", BtnStyle::Secondary);
    c.Button(ID_LOG_OPEN_DIR, x0 + cw - 140.0f, top + 5.0f, 140.0f, 34.0f, L"Abrir pasta", BtnStyle::Secondary);
    if (live) {
        std::wstring lv = L"AO VIVO";
        float tw = c.TextW(lv, 10.5f, 2);
        float px = x0 + cw - 252.0f - 10.0f - (tw + 34.0f);
        c.Round(px, top + 11.0f, tw + 34.0f, 22.0f, 11.0f, 0x1B2A22, true, 0x2F6B4F, 1.0f);
        c.Dot(px + 13.0f, top + 22.0f, 7.0f, cOk);
        c.Text(lv, 10.5f, 2, cOk, px + 23.0f, top + 10.5f, tw + 6.0f, 22.0f, 0, 1, false, false);
    }

    float by = top + 48.0f;
    float bh = bottom - by;
    c.Round(x0, by, cw, bh, 10.0f, cWell, true, cPanelBorder, 1.0f);

    const float pad = 14.0f, lineH = 17.0f;
    std::wstring tail = a.ReadLogTail(3000, 224u * 1024u);
    std::vector<std::wstring> lines = SplitLines(tail);
    int visible = std::max(1, (int)((bh - 2.0f * pad) / lineH));
    int maxScroll = std::max(0, (int)lines.size() - visible);
    ui.log_max_scroll = maxScroll;
    if (a.log_scroll > maxScroll) a.log_scroll = maxScroll;
    if (a.log_scroll < 0) a.log_scroll = 0;

    if (lines.empty()) {
        c.Text(L"Nada foi registrado ainda. Use a aba Preparação para gerar o lift/runtime ou clique em JOGAR quando estiver pronto.",
               12.0f, 0, cText3, x0 + pad, by + pad, cw - 2.0f * pad, 44.0f, 0, 0, true, true);
    } else {
        int end = (int)lines.size() - a.log_scroll;
        int start = std::max(0, end - visible);
        float ly = by + pad - 1.0f;
        for (int i = start; i < end; ++i) {
            c.Text(lines[i], 11.5f, 0, LineColor(lines[i]), x0 + pad, ly, cw - 2.0f * pad - 14.0f, lineH, 0, 0, false, true, true);
            ly += lineH;
        }
        if (maxScroll > 0) {
            float trackX = x0 + cw - 12.0f, trackY = by + 10.0f, trackH = bh - 20.0f;
            c.Round(trackX, trackY, 4.0f, trackH, 2.0f, 0x1B2530);
            float thumbH = std::max(24.0f, trackH * (float)visible / (float)lines.size());
            float t = (float)a.log_scroll / (float)maxScroll;   // 0 = tail (bottom), 1 = top
            float thumbY = trackY + (trackH - thumbH) * (1.0f - t);
            c.Round(trackX, thumbY, 4.0f, thumbH, 2.0f, 0x44546A);
        }
    }
    if (!lines.empty()) {
        std::wstring info = L"Linhas " + std::to_wstring(lines.size()) + (a.log_scroll > 0 ? L" · role com o mouse para voltar ao fim" : L" · role com o mouse para ver o histórico");
        c.Text(info, 10.0f, 0, cText3, x0 + pad, by + bh - 14.0f, cw - 2.0f * pad, 12.0f, 2, 0, false, false);
    }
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
    a.ShowToast(L"Iniciado: " + AppState::WorkerLabel(k) + L" — acompanhe a saída.", 3000);
}

void OnAction(HWND hwnd, int id)
{
    if (!g_ui || !g_ui->app) return;
    AppState& a = *g_ui->app;

    if (id >= ID_TAB_BASE && id < ID_TAB_BASE + 4) {
        g_ui->tab = id - ID_TAB_BASE;
        a.log_scroll = 0;
        return;
    }
    if (id >= ID_RES_BASE && id < ID_RES_BASE + 4) {
        static const int kRes[][2] = { { 1280, 720 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 } };
        int i = id - ID_RES_BASE;
        a.SetResolution(kRes[i][0], kRes[i][1]);
        a.ShowToast(util::Format(L"Resolução: %d×%d", kRes[i][0], kRes[i][1]), 2200);
        return;
    }

    switch (id) {
        case ID_PLAY: {
            std::wstring err;
            if (!a.LaunchRuntime(err)) { a.ShowToast(err, 6500); break; }
            g_ui->tab = 0;
            a.ShowToast(L"Runtime iniciado — o log fica em work\\logs.", 4000);
            break;
        }
        case ID_PREPARE_QUICK:
            StartWorkerUi(a, WorkerKind::PrepareAll);
            break;
        case ID_OPEN_LOGS:
            g_ui->tab = 3;
            a.log_scroll = 0;
            break;
        case ID_OPEN_GAMEDIR: {
            std::wstring dir = (a.loc.ok || a.loc.needs_decrypt) ? a.loc.vfs_root : a.settings.game_dir;
            OpenFolder(hwnd, dir);
            break;
        }
        case ID_CHOOSE_GAMEDIR: {
            std::wstring dir;
            std::wstring start = util::DirExists(a.settings.game_dir) ? a.settings.game_dir : a.root;
            if (PickFolder(hwnd, L"Selecione a pasta do jogo (contém PS3_GAME ou USRDIR)", start, dir)) {
                a.SetGameDir(dir);
                if (a.loc.ok) a.ShowToast(L"Jogo localizado: " + util::FileName(a.loc.elf_path), 4500);
                else if (a.loc.needs_decrypt) a.ShowToast(L"EBOOT.BIN encontrado (SELF criptografado).", 5000);
                else a.ShowToast(L"Pasta salva, mas o jogo não foi localizado.", 5000);
            }
            break;
        }
        case ID_AUTO_GAMEDIR:
            a.SetGameDir(util::Join(a.root, L"game"));
            a.ShowToast(a.loc.ok ? L"Jogo localizado em game\\." : L"Pasta redefinida para game\\ (nada localizado).", 4000);
            break;
        case ID_CHOOSE_ELF: {
            COMDLG_FILTERSPEC spec[] = {
                { L"ELF do PS3 (*.elf)", L"*.elf;*.ELF" },
                { L"Todos os arquivos (*.*)", L"*.*" },
            };
            std::wstring f;
            std::wstring start = a.loc.ok ? a.loc.elf_path : a.settings.game_dir;
            if (PickFile(hwnd, L"Escolha o EBOOT.ELF decriptado", spec, 2, start, f)) {
                a.SetElfOverride(f);
                a.ShowToast(a.loc.ok ? L"ELF selecionado." : L"ELF selecionado, mas não foi aceito (veja o aviso).", 5000);
            }
            break;
        }
        case ID_CLEAR_ELF:
            a.SetElfOverride(L"");
            a.ShowToast(L"Detecção automática de ELF restaurada.", 3000);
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
            a.ShowToast(L"Arquivo de chaves removido das configurações.", 3000);
            break;
        case ID_STEP_DECRYPT: {
            if (a.settings.keys_path.empty() || !util::FileExists(a.settings.keys_path)) {
                COMDLG_FILTERSPEC spec[] = { { L"Arquivo de chaves (scetool, qualquer nome)", L"*.*" } };
                std::wstring f;
                std::wstring start = a.settings.keys_path.empty() ? a.settings.game_dir : a.settings.keys_path;
                if (PickFile(hwnd, L"Escolha o seu arquivo de chaves (formato scetool)", spec, 1, start, f)) a.SetKeysPath(f);
            }
            if (a.settings.keys_path.empty() || !util::FileExists(a.settings.keys_path)) {
                a.ShowToast(L"Escolha o arquivo de chaves primeiro (botão \"Chaves…\").", 5000);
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
        case ID_STEP_ALL:
            StartWorkerUi(a, WorkerKind::PrepareAll);
            break;
        case ID_CANCEL_WORKER:
            a.CancelWorker();
            break;
        case ID_LOG_REFRESH:
            a.Refresh();
            a.ShowToast(L"Log e status atualizados.", 2000);
            break;
        case ID_LOG_OPEN_DIR:
            util::EnsureDir(a.logs_dir);
            OpenFolder(hwnd, a.logs_dir);
            break;
        case ID_GO_PREPARE:
            g_ui->tab = 1;
            break;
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

    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H);
    HGDIOBJ old = SelectObject(mem, bmp);
    {
        Graphics g(mem);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);

        UINT dpi = GetDpiForHwndFallback(hwnd);
        float s = dpi / 96.0f;
        g_ui->s = s;
        g_ui->hits.clear();
        AppState& a = *g_ui->app;
        Canvas c(g, a, *g_ui, s, W, H);

        // background: vertical gradient + thin accent bar at the very top
        {
            LinearGradientBrush bg(RectF(0, 0, (REAL)W, (REAL)H), c.C(cBg0), c.C(cBg1), LinearGradientModeVertical);
            g.FillRectangle(&bg, 0, 0, W, H);
            LinearGradientBrush hl(RectF(28.0f * s, 0, (c.LW() - 56.0f) * s, 3.0f * s), c.C(cAccent), c.C(cAccent, 0), LinearGradientModeHorizontal);
            g.FillRectangle(&hl, RectF(28.0f * s, 0.0f, (c.LW() - 56.0f) * s, 3.0f * s));
        }

        PaintHeader(c);
        PaintTabs(c);
        switch (g_ui->tab) {
            case 0: PaintHome(c); break;
            case 1: PaintPrepare(c); break;
            case 2: PaintSettings(c); break;
            case 3: PaintLog(c); break;
            default: g_ui->tab = 0; PaintHome(c); break;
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

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (!g_ui) return DefWindowProcW(hwnd, msg, wp, lp);
    UiState& ui = *g_ui;
    AppState& a = *ui.app;

    switch (msg) {
        case WM_CREATE:
            SetTimer(hwnd, 1, 250, nullptr);
            return 0;
        case WM_DESTROY:
            KillTimer(hwnd, 1);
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
            float s = GetDpiForHwndFallback(hwnd) / 96.0f;
            mmi->ptMinTrackSize.x = (LONG)(1020.0f * s);
            mmi->ptMinTrackSize.y = (LONG)(700.0f * s);
            return 0;
        }
        case WM_MOUSEMOVE: {
            int x = (int)(short)LOWORD(lp);
            int y = (int)(short)HIWORD(lp);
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
            int x = (int)(short)LOWORD(lp);
            int y = (int)(short)HIWORD(lp);
            ui.press = FindHit(x, y);
            if (ui.press) SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_LBUTTONUP: {
            int x = (int)(short)LOWORD(lp);
            int y = (int)(short)HIWORD(lp);
            int id = FindHit(x, y);
            int pressed = ui.press;
            ui.press = 0;
            if (GetCapture() == hwnd) ReleaseCapture();
            if (pressed && pressed == id) OnAction(hwnd, id);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            if (ui.tab == 3) {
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
                SetCursor(LoadCursorW(nullptr, ui.hover ? IDC_HAND : IDC_ARROW));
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
                ui.tab = (ui.tab + 1) % 4;
                a.log_scroll = 0;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (ctrl && wp >= '1' && wp <= '4') {
                ui.tab = (int)(wp - '1');
                a.log_scroll = 0;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wp == VK_RETURN && ui.tab == 0) {
                if (a.CanPlay(nullptr)) OnAction(hwnd, ID_PLAY);
                return 0;
            }
            break;
        }
        case WM_TIMER:
            if (wp == 1) {
                a.Poll();
                bool active = a.WorkerActive() || a.RuntimeActive() || !a.ActiveToast().empty();
                if (active || ui.was_active) InvalidateRect(hwnd, nullptr, FALSE);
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
    ui.tab = (app.start_tab >= 0 && app.start_tab < 4) ? app.start_tab : 0;
    g_ui = &ui;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"Gow3LauncherWindow";
    if (!RegisterClassExW(&wc)) { g_ui = nullptr; return 1; }

    const DWORD style = WS_OVERLAPPEDWINDOW;
    float s = GetSystemDpiFallback() / 96.0f;
    RECT wa{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int workW = wa.right - wa.left, workH = wa.bottom - wa.top;
    float wantW = 1180.0f * s, wantH = 760.0f * s;
    if (wantW > workW * 0.96f) wantW = workW * 0.96f;
    if (wantH > workH * 0.94f) wantH = workH * 0.94f;
    RECT rc{ 0, 0, (LONG)wantW, (LONG)wantH };
    AdjustWindowRectEx(&rc, style, FALSE, 0);
    int ww = rc.right - rc.left, wh = rc.bottom - rc.top;
    int wx = wa.left + (workW - ww) / 2, wy = wa.top + (workH - wh) / 2;

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"God of War III — Launcher · gow3-recomp", style,
                                wx, wy, ww, wh, nullptr, nullptr, hInst, nullptr);
    if (!hwnd) { g_ui = nullptr; return 1; }
    ui.hwnd = hwnd;
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    g_ui = nullptr;
    return (int)msg.wParam;
}
