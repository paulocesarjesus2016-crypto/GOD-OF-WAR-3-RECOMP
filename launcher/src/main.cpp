#include "util.h"
#include "app.h"
#include "ui.h"
#include "selftest.h"

#include <objbase.h>
#include <objidl.h>
#include <gdiplus.h>
#include <commctrl.h>
#include <shellapi.h>

#include <string>

namespace {

void PrintToConsole(const std::wstring& text)
{
    HANDLE h = INVALID_HANDLE_VALUE;
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        h = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    }
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD wr = 0;
    WriteConsoleW(h, text.c_str(), (DWORD)text.size(), &wr, nullptr);
    CloseHandle(h);
    FreeConsole();
}

void EnablePerMonitorDpi()
{
    using Fn = BOOL(WINAPI*)(HANDLE);
    static Fn fn = (Fn)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext");
    // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 == (HANDLE)-4
    if (fn) fn((HANDLE)(INT_PTR)-4);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow)
{
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool self_test = false;
    std::wstring self_test_report;
    std::wstring game_override;
    int start_tab = 0;

    for (int i = 1; i < argc; ++i) {
        std::wstring arg = argv[i];
        if (arg == L"--self-test" || arg == L"--selftest") {
            self_test = true;
            if (i + 1 < argc) {
                std::wstring next = argv[i + 1];
                if (next.rfind(L"--", 0) != 0) {
                    self_test_report = next;
                    ++i;
                }
            }
        } else if (arg == L"--game" && i + 1 < argc) {
            game_override = argv[++i];
        } else if (arg == L"--tab" && i + 1 < argc) {
            start_tab = _wtoi(argv[++i]);
        } else if (arg == L"--help" || arg == L"-h" || arg == L"/?") {
            std::wstring ver = upd::CurrentVersion();
            PrintToConsole(
                L"gow3-recomp launcher " + ver + L"\n\n" +
                L"Uso: Gow3Launcher.exe [--game <pasta>] [--tab 0..4] [--self-test [relatorio.txt]]\n\n"
                L"  --game <pasta>   usa a pasta informada como pasta do jogo nesta execucao\n"
                L"  --tab <0..4>     abre em Jogar(0), Mods/Dublagem(1), Configuracoes(2), Graficos(3)\n"
                L"                   ou Atualizacoes(4)\n"
                L"  --self-test      roda os testes sem interface e grava um relatorio\n"
                L"  --version        mostra a versao\n");
            if (argv) LocalFree(argv);
            return 0;
        } else if (arg == L"--version") {
            PrintToConsole(L"gow3-recomp launcher " + std::wstring(upd::CurrentVersion()) +
                           L" (runtime ps3recomp v0.20.0)\n");
            if (argv) LocalFree(argv);
            return 0;
        }
    }
    if (argv) LocalFree(argv);

    if (self_test) return RunLauncherSelfTest(self_test_report);

    EnablePerMonitorDpi();

    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    Gdiplus::GdiplusStartupInput gsi;
    ULONG_PTR gdip_token = 0;
    if (Gdiplus::GdiplusStartup(&gdip_token, &gsi, nullptr) != Gdiplus::Ok) {
        MessageBoxW(nullptr, L"Falha ao inicializar o GDI+.", L"gow3-recomp", MB_ICONERROR | MB_OK);
        if (SUCCEEDED(hr)) CoUninitialize();
        return 1;
    }

    int rc = 1;
    {
        AppState app;
        std::wstring err;
        if (!app.Init(err)) {
            MessageBoxW(nullptr, (L"Falha ao iniciar o launcher: " + err).c_str(), L"gow3-recomp", MB_ICONERROR | MB_OK);
        } else {
            if (!game_override.empty()) app.SetGameDirTransient(game_override);
            app.start_tab = start_tab;
            rc = RunLauncherWindow(hInst, app, nCmdShow);
        }
    }

    Gdiplus::GdiplusShutdown(gdip_token);
    if (SUCCEEDED(hr)) CoUninitialize();
    return rc;
}
