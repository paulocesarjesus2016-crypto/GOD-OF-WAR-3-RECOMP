#include "music.h"
#include "util.h"

#include <windows.h>
#include <mmsystem.h>

#pragma comment(lib, "winmm.lib")

namespace {

bool g_open = false;

bool Mc(const wchar_t* cmd, std::wstring* out = nullptr)
{
    wchar_t buf[128] = { 0 };
    MCIERROR e = mciSendStringW(cmd, buf, 127, nullptr);
    if (out) *out = buf;
    return e == 0;
}

}  // namespace

namespace music {

std::wstring FindFile(const std::wstring& root)
{
    static const wchar_t* kNames[] = {
        L"music.mp3", L"music.wav", L"theme.mp3", L"theme.wav",
        L"bgm.mp3", L"bgm.wav", L"gow3.mp3", L"gow3.wav",
    };
    std::wstring dirs[3] = {
        util::Join(util::Join(root, L"launcher"), L"assets"),
        util::Join(util::ExeDir(), L"assets"),
        util::ExeDir(),
    };
    for (const auto& d : dirs) {
        for (const wchar_t* n : kNames) {
            std::wstring p = util::Join(d, n);
            if (util::FileExists(p)) return p;
        }
    }
    return {};
}

bool Start(const std::wstring& path)
{
    Stop();
    if (path.empty()) return false;
    size_t dot = path.find_last_of(L'.');
    std::wstring ext = dot == std::wstring::npos ? L"" : util::Lower(path.substr(dot + 1));
    const wchar_t* type = (ext == L"wav") ? L"waveaudio" : L"mpegvideo";
    std::wstring open = L"open \"" + path + L"\" type " + type + L" alias gow3bgm";
    if (!Mc(open.c_str())) {
        // let MCI choose the device by extension
        std::wstring plain = L"open \"" + path + L"\" alias gow3bgm";
        if (!Mc(plain.c_str())) return false;
    }
    g_open = true;
    Mc(L"setaudio gow3bgm volume to 550");
    if (!Mc(L"play gow3bgm from 0")) {
        Stop();
        return false;
    }
    return true;
}

void Stop()
{
    if (!g_open) return;
    Mc(L"stop gow3bgm");
    Mc(L"close gow3bgm");
    g_open = false;
}

bool Active()
{
    return g_open;
}

bool Playing()
{
    if (!g_open) return false;
    std::wstring mode;
    if (!Mc(L"status gow3bgm mode", &mode)) return false;
    return mode == L"playing";
}

void Tick()
{
    if (!g_open) return;
    std::wstring mode;
    if (!Mc(L"status gow3bgm mode", &mode)) return;
    if (mode == L"stopped") Mc(L"play gow3bgm from 0");
}

}  // namespace music
