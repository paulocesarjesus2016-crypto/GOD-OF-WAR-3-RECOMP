#include "music.h"
#include "util.h"

#include <windows.h>
#include <mmsystem.h>

#pragma comment(lib, "winmm.lib")

namespace {

const int kResId = 101;          // RCDATA 101: launcher\assets\music.mp3
bool g_open = false;
std::wstring g_temp_path;        // extracted embedded track (kept until Shutdown)

bool Mc(const wchar_t* cmd, std::wstring* out = nullptr)
{
    wchar_t buf[128] = { 0 };
    MCIERROR e = mciSendStringW(cmd, buf, 127, nullptr);
    if (out) *out = buf;
    return e == 0;
}

bool ResourceData(const void** data, DWORD* size)
{
    HRSRC h = FindResourceW(nullptr, MAKEINTRESOURCEW(kResId), RT_RCDATA);
    if (!h) return false;
    DWORD sz = SizeofResource(nullptr, h);
    if (sz == 0) return false;
    HGLOBAL g = LoadResource(nullptr, h);
    if (!g) return false;
    void* p = LockResource(g);
    if (!p) return false;
    *data = p;
    *size = sz;
    return true;
}

std::wstring TempDir()
{
    wchar_t buf[MAX_PATH + 2] = { 0 };
    DWORD n = GetTempPathW(MAX_PATH + 1, buf);
    if (n == 0 || n > MAX_PATH) return util::GetEnvVar(L"TEMP");
    std::wstring dir(buf, n);
    while (dir.size() > 3 && (dir.back() == L'\\' || dir.back() == L'/')) dir.pop_back();
    return dir;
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

bool HasEmbedded()
{
    const void* data = nullptr;
    DWORD size = 0;
    return ResourceData(&data, &size);
}

size_t EmbeddedSize()
{
    const void* data = nullptr;
    DWORD size = 0;
    return ResourceData(&data, &size) ? (size_t)size : 0;
}

std::wstring EmbeddedPath()
{
    const void* data = nullptr;
    DWORD size = 0;
    if (!ResourceData(&data, &size)) return {};
    if (!g_temp_path.empty() && util::FileExists(g_temp_path) && util::FileSize(g_temp_path) == size) {
        return g_temp_path;
    }
    std::wstring path = util::Join(TempDir(), util::Format(L"gow3-recomp-bgm-%lu.mp3", (unsigned long)GetCurrentProcessId()));
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    DWORD wr = 0;
    BOOL ok = WriteFile(h, data, size, &wr, nullptr);
    CloseHandle(h);
    if (!ok || wr != size) {
        DeleteFileW(path.c_str());
        return {};
    }
    g_temp_path = path;
    return g_temp_path;
}

std::wstring Resolve(const std::wstring& root)
{
    std::wstring local = FindFile(root);
    if (!local.empty()) return local;
    return EmbeddedPath();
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

void Shutdown()
{
    Stop();
    if (!g_temp_path.empty()) {
        DeleteFileW(g_temp_path.c_str());
        g_temp_path.clear();
    }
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
