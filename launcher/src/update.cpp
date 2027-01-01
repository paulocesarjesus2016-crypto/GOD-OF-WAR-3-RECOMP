#include "update.h"
#include "res.h"
#include "settings.h"
#include "util.h"

#include <windows.h>
#include <algorithm>
#include <cstdlib>
#include <cwctype>
#include <map>
#include <vector>

namespace {

std::vector<long long> VersionParts(std::wstring s)
{
    s = upd::NormalizeVersion(s);
    std::vector<long long> out;
    size_t pos = 0;
    while (pos <= s.size()) {
        size_t dot = s.find(L'.', pos);
        std::wstring comp = s.substr(pos, dot == std::wstring::npos ? std::wstring::npos : dot - pos);
        long long n = 0;
        for (wchar_t c : comp) {
            if (c < L'0' || c > L'9') break;
            n = n * 10 + (c - L'0');
            if (n > 1000000000LL) break;
        }
        out.push_back(n);
        if (dot == std::wstring::npos) break;
        pos = dot + 1;
    }
    return out;
}

}  // namespace

namespace upd {

const wchar_t* CurrentVersion()
{
    return L"0.2.3";
}

std::wstring NormalizeVersion(std::wstring v)
{
    v = util::Trim(v);
    while (!v.empty() && (v[0] == L'v' || v[0] == L'V')) v.erase(v.begin());
    return v;
}

int CompareVersions(const std::wstring& a, const std::wstring& b)
{
    std::vector<long long> x = VersionParts(a);
    std::vector<long long> y = VersionParts(b);
    size_t n = std::max(x.size(), y.size());
    for (size_t i = 0; i < n; ++i) {
        long long xa = i < x.size() ? x[i] : 0;
        long long yb = i < y.size() ? y[i] : 0;
        if (xa != yb) return xa < yb ? -1 : 1;
    }
    return 0;
}

Info LoadInfo(const std::wstring& state_path)
{
    Info info;
    info.checked = true;
    std::map<std::wstring, std::wstring> kv;
    if (!LoadKeyValues(state_path, kv)) {
        info.error = L"sem resposta da verificação";
        return info;
    }
    auto get = [&](const wchar_t* k) -> std::wstring {
        auto it = kv.find(k);
        return it == kv.end() ? std::wstring() : it->second;
    };
    info.ok = get(L"status") == L"ok";
    info.tag = get(L"tag");
    info.latest = NormalizeVersion(get(L"latest"));
    if (info.latest.empty()) info.latest = NormalizeVersion(info.tag);
    info.name = get(L"name");
    info.url = get(L"url");
    info.asset_exe = get(L"asset_exe");
    info.asset_sums = get(L"asset_sums");
    info.error = get(L"error");
    info.checked_utc = get(L"checked_utc");
    if (!info.ok && info.error.empty()) info.error = L"falha desconhecida";
    return info;
}

DownloadResult LoadDownloadResult(const std::wstring& out_dir)
{
    DownloadResult r;
    std::map<std::wstring, std::wstring> kv;
    if (!LoadKeyValues(util::Join(out_dir, L"result.ini"), kv)) {
        r.error = L"resultado do download ausente";
        return r;
    }
    auto get = [&](const wchar_t* k) -> std::wstring {
        auto it = kv.find(k);
        return it == kv.end() ? std::wstring() : it->second;
    };
    r.ok = get(L"status") == L"ok";
    r.exe = get(L"exe");
    r.sha256 = get(L"sha256");
    r.error = get(L"error");
    r.size = (uint64_t)_wtoi64(get(L"size").c_str());
    if (!r.ok && r.error.empty()) r.error = L"falha desconhecida";
    return r;
}

std::wstring ExtractScript(const std::wstring& root, bool& embedded)
{
    embedded = false;
    const void* data = nullptr;
    size_t size = 0;
    if (res::Find(res::kUpdateScriptId, &data, &size) && size > 0 && size <= 0xFFFFFFFFull) {
        wchar_t tmp[MAX_PATH + 2] = { 0 };
        DWORD n = GetTempPathW(MAX_PATH + 1, tmp);
        std::wstring dir = n ? std::wstring(tmp, n) : util::GetEnvVar(L"TEMP");
        while (dir.size() > 3 && (dir.back() == L'\\' || dir.back() == L'/')) dir.pop_back();
        static LONG counter = 0;
        LONG seq = InterlockedIncrement(&counter);
        std::wstring path = util::Join(dir, util::Format(L"gow3-recomp-update-%lu-%ld.ps1",
                                                         (unsigned long)GetCurrentProcessId(), seq));
        HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            DWORD wr = 0;
            BOOL ok = WriteFile(h, data, (DWORD)size, &wr, nullptr);
            CloseHandle(h);
            if (ok && wr == (DWORD)size) {
                embedded = true;
                return path;
            }
            DeleteFileW(path.c_str());
        }
    }
    std::wstring fallback = util::Join(util::Join(root, L"scripts"), L"update.ps1");
    return util::FileExists(fallback) ? fallback : std::wstring();
}

}  // namespace upd
