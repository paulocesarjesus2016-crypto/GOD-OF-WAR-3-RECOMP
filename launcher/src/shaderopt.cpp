#include "shaderopt.h"
#include "settings.h"
#include "util.h"

#include <windows.h>
#include <cwchar>
#include <map>
#include <vector>

namespace {

bool IsShaderCacheName(const wchar_t* name, bool* is_vs, bool* is_ps)
{
    if (is_vs) *is_vs = false;
    if (is_ps) *is_ps = false;
    if (!name || !name[0]) return false;
    wchar_t first = name[0];
    if (first != L'V' && first != L'P' && first != L'v' && first != L'p') return false;
    if (name[1] != L'_') return false;
    size_t n = wcslen(name);
    if (n < 8) return false;   /* V_<hash>_<len>.bin is always longer than V_.bin */
    const wchar_t* ext = name + n - 4;
    if (!util::EqualsNoCase(ext, L".bin")) return false;
    if (first == L'V' || first == L'v') { if (is_vs) *is_vs = true; }
    else { if (is_ps) *is_ps = true; }
    return true;
}

}  // namespace

namespace sopt {

bool State::ReadyFor(const std::wstring& sha) const
{
    return ok && !sha.empty() && util::EqualsNoCase(elf_sha256, sha);
}

std::wstring CacheDir(const std::wstring& root)
{
    return util::Join(util::Join(root, L"work"), L"shadercache");
}

std::wstring StatePath(const std::wstring& root)
{
    return util::Join(util::Join(root, L"work"), L"shader-opt-state.ini");
}

CacheStats ScanCache(const std::wstring& dir)
{
    CacheStats s;
    if (dir.empty() || !util::DirExists(dir)) return s;
    WIN32_FIND_DATAW fd{};
    HANDLE hf = FindFirstFileW(util::Join(dir, L"*").c_str(), &fd);
    if (hf == INVALID_HANDLE_VALUE) return s;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        bool is_vs = false, is_ps = false;
        if (!IsShaderCacheName(fd.cFileName, &is_vs, &is_ps)) continue;
        ++s.files;
        if (is_vs) ++s.vs;
        if (is_ps) ++s.ps;
        ULARGE_INTEGER sz{};
        sz.LowPart = fd.nFileSizeLow;
        sz.HighPart = fd.nFileSizeHigh;
        s.bytes += sz.QuadPart;
    } while (FindNextFileW(hf, &fd));
    FindClose(hf);
    return s;
}

bool EnsureCacheDir(const std::wstring& dir)
{
    if (dir.empty()) return false;
    return util::EnsureDir(dir) && util::DirExists(dir);
}

int ClearCache(const std::wstring& dir)
{
    if (dir.empty() || !util::DirExists(dir)) return 0;
    std::vector<std::wstring> victims;
    WIN32_FIND_DATAW fd{};
    HANDLE hf = FindFirstFileW(util::Join(dir, L"*").c_str(), &fd);
    if (hf != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            if (!IsShaderCacheName(fd.cFileName, nullptr, nullptr)) continue;
            victims.push_back(util::Join(dir, fd.cFileName));
        } while (FindNextFileW(hf, &fd));
        FindClose(hf);
    }
    int removed = 0;
    for (const auto& p : victims) {
        SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL);
        if (DeleteFileW(p.c_str())) ++removed;
    }
    return removed;
}

bool DeleteState(const std::wstring& state_path)
{
    if (state_path.empty() || !util::FileExists(state_path)) return true;
    return DeleteFileW(state_path.c_str()) != 0;
}

State LoadState(const std::wstring& state_path)
{
    State st;
    std::map<std::wstring, std::wstring> kv;
    if (!LoadKeyValues(state_path, kv)) return st;
    st.present = true;
    auto get = [&](const wchar_t* k) -> std::wstring {
        auto it = kv.find(k);
        return it == kv.end() ? std::wstring() : it->second;
    };
    st.status = get(L"status");
    st.ok = st.status == L"ok";
    st.running = st.status == L"running";
    st.started_utc = get(L"started_utc");
    st.done_utc = get(L"done_utc");
    st.elf_sha256 = get(L"elf_sha256");
    st.elf_path = get(L"elf_path");
    st.seconds = _wtoi(get(L"seconds").c_str());
    st.elapsed = _wtoi(get(L"elapsed").c_str());
    st.frames = _wtoi(get(L"frames").c_str());
    st.cache.files = _wtoi(get(L"cache_files").c_str());
    st.cache.vs = _wtoi(get(L"cache_vs").c_str());
    st.cache.ps = _wtoi(get(L"cache_ps").c_str());
    if (st.cache.files < 0) st.cache.files = 0;
    if (st.cache.vs < 0) st.cache.vs = 0;
    if (st.cache.ps < 0) st.cache.ps = 0;
    if (st.seconds < 0) st.seconds = 0;
    if (st.elapsed < 0) st.elapsed = 0;
    if (st.frames < 0) st.frames = 0;
    std::wstring bytes = get(L"cache_bytes");
    st.cache.bytes = (bytes.empty() || bytes[0] == L'-') ? 0 : (uint64_t)_wtoi64(bytes.c_str());
    st.error = get(L"error");
    if (!st.ok && !st.running && st.error.empty()) st.error = L"otimização não concluída";
    return st;
}

bool SaveState(const std::wstring& state_path, const State& s)
{
    std::wstring status = s.status;
    if (status.empty()) status = s.ok ? L"ok" : (s.running ? L"running" : L"error");
    std::vector<std::pair<std::wstring, std::wstring>> items = {
        { L"status", status },
        { L"started_utc", s.started_utc },
        { L"done_utc", s.done_utc },
        { L"elf_sha256", s.elf_sha256 },
        { L"elf_path", s.elf_path },
        { L"seconds", std::to_wstring(s.seconds) },
        { L"elapsed", std::to_wstring(s.elapsed) },
        { L"frames", std::to_wstring(s.frames) },
        { L"cache_files", std::to_wstring(s.cache.files) },
        { L"cache_vs", std::to_wstring(s.cache.vs) },
        { L"cache_ps", std::to_wstring(s.cache.ps) },
        { L"cache_bytes", std::to_wstring(s.cache.bytes) },
        { L"error", s.error },
    };
    util::EnsureParentDir(state_path);
    return SaveKeyValues(state_path, items);
}

bool ParseWarmupComplete(const std::wstring& log_path, int& seconds, int& frames)
{
    seconds = 0;
    frames = 0;
    if (log_path.empty() || !util::FileExists(log_path)) return false;
    std::wstring tail = util::ReadTailText(log_path, 6000, 512u * 1024u);
    const std::wstring marker = L"[warmup] complete";
    size_t pos = tail.rfind(marker);
    if (pos == std::wstring::npos) return false;
    size_t line_end = tail.find(L'\n', pos);
    std::wstring line = tail.substr(pos, line_end == std::wstring::npos ? std::wstring::npos : line_end - pos);
    auto value_after = [&](const wchar_t* key) -> int {
        size_t k = line.find(key);
        if (k == std::wstring::npos) return 0;
        k += wcslen(key);
        int v = 0;
        while (k < line.size() && line[k] >= L'0' && line[k] <= L'9') {
            if (v < 100000000) v = v * 10 + (int)(line[k] - L'0');
            ++k;
        }
        return v;
    };
    seconds = value_after(L"seconds=");
    frames = value_after(L"frames=");
    return true;
}

std::wstring FormatBytes(uint64_t bytes)
{
    if (bytes < 1024ull) return util::Format(L"%llu B", (unsigned long long)bytes);
    if (bytes < 1024ull * 1024ull) return util::Format(L"%.1f KB", (double)bytes / 1024.0);
    if (bytes < 1024ull * 1024ull * 1024ull) return util::Format(L"%.1f MB", (double)bytes / (1024.0 * 1024.0));
    return util::Format(L"%.2f GB", (double)bytes / (1024.0 * 1024.0 * 1024.0));
}

std::wstring SummaryText(const CacheStats& s)
{
    return util::Format(L"%d shader(s) (V %d, P %d) - %s", s.files, s.vs, s.ps, FormatBytes(s.bytes).c_str());
}

}  // namespace sopt
