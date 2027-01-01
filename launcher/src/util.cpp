#include "util.h"
#include <bcrypt.h>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <cwctype>
#include <vector>

#pragma comment(lib, "bcrypt.lib")

namespace util {

// ---------------------------------------------------------------------------
// text
// ---------------------------------------------------------------------------

std::wstring Utf8ToWide(const std::string& s)
{
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

std::string WideToUtf8(const std::wstring& s)
{
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring DecodeText(const std::string& bytes)
{
    if (bytes.empty()) return {};
    size_t skip = 0;
    if (bytes.size() >= 3 && (unsigned char)bytes[0] == 0xEF && (unsigned char)bytes[1] == 0xBB && (unsigned char)bytes[2] == 0xBF) {
        skip = 3;
    }
    const char* data = bytes.data() + skip;
    size_t len = bytes.size() - skip;
    if (len == 0) return {};
    // UTF-8 strict first (the scripts, Python tools and launcher files write UTF-8).
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data, (int)len, nullptr, 0);
    UINT cp = CP_UTF8;
    DWORD flags = MB_ERR_INVALID_CHARS;
    if (n <= 0) {
        // Windows PowerShell 5.1 redirects native output in the OEM code page.
        cp = CP_OEMCP; flags = 0;
        n = MultiByteToWideChar(cp, flags, data, (int)len, nullptr, 0);
    }
    if (n <= 0) {
        cp = CP_ACP; flags = 0;
        n = MultiByteToWideChar(cp, flags, data, (int)len, nullptr, 0);
    }
    if (n <= 0) return {};
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(cp, flags, data, (int)len, w.data(), n);
    return w;
}

std::wstring Trim(const std::wstring& s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'\r' || s[a] == L'\n' || s[a] == L'"')) ++a;
    while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t' || s[b - 1] == L'\r' || s[b - 1] == L'\n' || s[b - 1] == L'"')) --b;
    return s.substr(a, b - a);
}

std::wstring Lower(std::wstring s)
{
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}

bool EqualsNoCase(const std::wstring& a, const std::wstring& b)
{
    return CompareStringOrdinal(a.c_str(), (int)a.size(), b.c_str(), (int)b.size(), TRUE) == CSTR_EQUAL;
}

std::wstring Format(const wchar_t* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    va_list ap2;
    va_copy(ap2, ap);
    int n = _vscwprintf(fmt, ap);
    va_end(ap);
    if (n < 0) { va_end(ap2); return {}; }
    std::wstring out((size_t)n + 1, L'\0');
    _vsnwprintf_s(out.data(), out.size(), _TRUNCATE, fmt, ap2);
    va_end(ap2);
    out.resize((size_t)n);
    return out;
}

// ---------------------------------------------------------------------------
// paths
// ---------------------------------------------------------------------------

std::wstring ExePath()
{
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        DWORD n = GetModuleFileNameW(nullptr, buf.data(), (DWORD)buf.size());
        if (n == 0) return {};
        if (n < buf.size() - 1) { buf.resize(n); return buf; }
        buf.resize(buf.size() * 2);
    }
}

std::wstring ExeDir()
{
    std::wstring p = ExePath();
    size_t pos = p.find_last_of(L"\\/");
    return pos == std::wstring::npos ? L"." : p.substr(0, pos);
}

std::wstring ProjectRoot()
{
    // build\launcher\Gow3Launcher.exe -> up until the folder that has scripts\lift.ps1 and runtime\CMakeLists.txt
    std::wstring cur = ExeDir();
    for (int i = 0; i < 8; ++i) {
        if (FileExists(Join(Join(cur, L"scripts"), L"lift.ps1")) &&
            FileExists(Join(Join(cur, L"runtime"), L"CMakeLists.txt"))) {
            return cur;
        }
        std::wstring up = Parent(cur);
        if (up == cur || up.empty()) break;
        cur = up;
    }
    return ExeDir();
}

std::wstring Parent(const std::wstring& p)
{
    std::wstring s = p;
    while (s.size() > 1 && (s.back() == L'\\' || s.back() == L'/')) {
        if (s.size() == 3 && s[1] == L':') break;
        s.pop_back();
    }
    size_t pos = s.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return s;
    if (pos == 2 && s[1] == L':') return s.substr(0, 3);
    if (pos == 0) return s.substr(0, 1);
    return s.substr(0, pos);
}

std::wstring Join(const std::wstring& a, const std::wstring& b)
{
    if (b.empty()) return a;
    if (b.size() >= 2 && b[1] == L':') return b;
    if (b[0] == L'\\' || b[0] == L'/') return b;
    if (a.empty()) return b;
    std::wstring r = a;
    while (!r.empty() && (r.back() == L'\\' || r.back() == L'/')) r.pop_back();
    if (r.size() == 2 && r[1] == L':') return r + L"\\" + b;
    return r + L"\\" + b;
}

std::wstring FileName(const std::wstring& p)
{
    size_t pos = p.find_last_of(L"\\/");
    return pos == std::wstring::npos ? p : p.substr(pos + 1);
}

std::wstring Stem(const std::wstring& p)
{
    std::wstring f = FileName(p);
    size_t dot = f.find_last_of(L'.');
    if (dot == std::wstring::npos || dot == 0) return f;
    return f.substr(0, dot);
}

std::wstring FullPath(const std::wstring& p)
{
    if (p.empty()) return p;
    wchar_t buf[32768];
    DWORD n = GetFullPathNameW(p.c_str(), (DWORD)(sizeof(buf) / sizeof(buf[0])), buf, nullptr);
    if (n == 0 || n >= sizeof(buf) / sizeof(buf[0])) return p;
    return std::wstring(buf, n);
}

bool FileExists(const std::wstring& p)
{
    if (p.empty()) return false;
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool DirExists(const std::wstring& p)
{
    if (p.empty()) return false;
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

bool EnsureDir(const std::wstring& dir)
{
    if (dir.empty() || DirExists(dir)) return true;
    std::vector<std::wstring> chain;
    std::wstring cur = dir;
    while (!cur.empty() && !DirExists(cur)) {
        chain.push_back(cur);
        std::wstring up = Parent(cur);
        if (up == cur) break;
        cur = up;
    }
    bool ok = true;
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        if (!CreateDirectoryW(it->c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) ok = false;
    }
    return ok && DirExists(dir);
}

bool EnsureParentDir(const std::wstring& file)
{
    std::wstring dir = Parent(file);
    return dir.empty() || dir == file || EnsureDir(dir);
}

uint64_t FileSize(const std::wstring& p)
{
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &fad)) return 0;
    if (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return 0;
    return ((uint64_t)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
}

// ---------------------------------------------------------------------------
// files
// ---------------------------------------------------------------------------

bool ReadFileBytes(const std::wstring& path, std::vector<uint8_t>& out, size_t maxBytes)
{
    out.clear();
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 0 || (uint64_t)sz.QuadPart > maxBytes) { CloseHandle(h); return false; }
    out.resize((size_t)sz.QuadPart);
    size_t got = 0;
    while (got < out.size()) {
        DWORD chunk = (DWORD)((out.size() - got) > 0x1000000 ? 0x1000000 : (out.size() - got));
        DWORD rd = 0;
        if (!ReadFile(h, out.data() + got, chunk, &rd, nullptr) || rd == 0) break;
        got += rd;
    }
    CloseHandle(h);
    out.resize(got);
    return true;
}

bool ReadFileHead(const std::wstring& path, uint8_t* buf, size_t n, size_t& got)
{
    got = 0;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD rd = 0;
    BOOL ok = ReadFile(h, buf, (DWORD)n, &rd, nullptr);
    CloseHandle(h);
    got = rd;
    return ok != 0;
}

bool ReadFileText(const std::wstring& path, std::string& out)
{
    std::vector<uint8_t> b;
    if (!ReadFileBytes(path, b, 16u * 1024u * 1024u)) return false;
    out.assign((const char*)b.data(), b.size());
    return true;
}

bool WriteFileText(const std::wstring& path, const std::string& text)
{
    if (!EnsureParentDir(path)) return false;
    std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    size_t off = 0;
    bool ok = true;
    while (off < text.size()) {
        DWORD wr = 0;
        DWORD chunk = (DWORD)((text.size() - off) > 0x1000000 ? 0x1000000 : (text.size() - off));
        if (!WriteFile(h, text.data() + off, chunk, &wr, nullptr) || wr == 0) { ok = false; break; }
        off += wr;
    }
    FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok) { DeleteFileW(tmp.c_str()); return false; }
    return MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

std::wstring ReadTailText(const std::wstring& path, size_t maxLines, size_t maxBytes)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart <= 0) { CloseHandle(h); return {}; }
    uint64_t total = (uint64_t)sz.QuadPart;
    uint64_t start = total > maxBytes ? total - maxBytes : 0;
    LARGE_INTEGER pos{};
    pos.QuadPart = (LONGLONG)start;
    SetFilePointerEx(h, pos, nullptr, FILE_BEGIN);
    std::vector<uint8_t> buf((size_t)(total - start));
    size_t got = 0;
    while (got < buf.size()) {
        DWORD chunk = (DWORD)((buf.size() - got) > 0x1000000 ? 0x1000000 : (buf.size() - got));
        DWORD rd = 0;
        if (!ReadFile(h, buf.data() + got, chunk, &rd, nullptr) || rd == 0) break;
        got += rd;
    }
    CloseHandle(h);
    buf.resize(got);
    std::string text((const char*)buf.data(), buf.size());
    // Drop the partial first line when the window does not start at file start.
    if (start > 0) {
        size_t nl = text.find('\n');
        if (nl != std::string::npos) text.erase(0, nl + 1);
        else text.clear();
    }
    std::wstring w = DecodeText(text);
    // Split into lines, normalise CRLF, keep the last maxLines.
    std::vector<std::wstring> lines;
    std::wstring cur;
    for (wchar_t c : w) {
        if (c == L'\n') {
            if (!cur.empty() && cur.back() == L'\r') cur.pop_back();
            lines.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    if (!cur.empty()) {
        if (cur.back() == L'\r') cur.pop_back();
        lines.push_back(cur);
    }
    size_t firstLine = lines.size() > maxLines ? lines.size() - maxLines : 0;
    std::wstring out;
    for (size_t i = firstLine; i < lines.size(); ++i) {
        if (i > firstLine) out.push_back(L'\n');
        out += lines[i];
    }
    return out;
}

std::wstring FormatFileTime(const FILETIME& ft)
{
    FILETIME local{};
    SYSTEMTIME st{};
    if (!FileTimeToLocalFileTime(&ft, &local) || !FileTimeToSystemTime(&local, &st)) return {};
    return Format(L"%04u-%02u-%02u %02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
}

// ---------------------------------------------------------------------------
// crypto
// ---------------------------------------------------------------------------

static std::wstring HexLower(const uint8_t* d, size_t n)
{
    static const wchar_t kHex[] = L"0123456789abcdef";
    std::wstring s(n * 2, L'0');
    for (size_t i = 0; i < n; ++i) {
        s[i * 2]     = kHex[d[i] >> 4];
        s[i * 2 + 1] = kHex[d[i] & 0xF];
    }
    return s;
}

namespace {
struct Sha256Ctx {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::vector<uint8_t> obj;
    bool ok = false;

    Sha256Ctx()
    {
        if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return;
        DWORD objLen = 0, got = 0;
        if (BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objLen, sizeof(objLen), &got, 0) < 0) return;
        obj.resize(objLen);
        if (BCryptCreateHash(alg, &hash, obj.data(), objLen, nullptr, 0, 0) < 0) return;
        ok = true;
    }
    ~Sha256Ctx()
    {
        if (hash) BCryptDestroyHash(hash);
        if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    }
    bool Update(const uint8_t* p, size_t n)
    {
        if (!ok) return false;
        while (n > 0) {
            ULONG chunk = (ULONG)(n > 0x40000000u ? 0x40000000u : n);
            if (BCryptHashData(hash, const_cast<PUCHAR>(p), chunk, 0) < 0) { ok = false; return false; }
            p += chunk;
            n -= chunk;
        }
        return true;
    }
    std::wstring Finish()
    {
        if (!ok) return {};
        uint8_t digest[32]{};
        if (BCryptFinishHash(hash, digest, sizeof(digest), 0) < 0) return {};
        return HexLower(digest, sizeof(digest));
    }
};
}  // namespace

std::wstring Sha256Bytes(const uint8_t* data, size_t n)
{
    Sha256Ctx ctx;
    if (!ctx.Update(data, n)) return {};
    return ctx.Finish();
}

std::wstring Sha256File(const std::wstring& path)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    Sha256Ctx ctx;
    std::vector<uint8_t> buf(1u << 20);
    bool ok = ctx.ok;
    while (ok) {
        DWORD rd = 0;
        if (!ReadFile(h, buf.data(), (DWORD)buf.size(), &rd, nullptr)) { ok = false; break; }
        if (rd == 0) break;
        if (!ctx.Update(buf.data(), rd)) { ok = false; break; }
    }
    CloseHandle(h);
    return ok ? ctx.Finish() : std::wstring();
}

// ---------------------------------------------------------------------------
// time / env / quoting
// ---------------------------------------------------------------------------

std::wstring TimestampCompact()
{
    SYSTEMTIME st{};
    GetLocalTime(&st);
    return Format(L"%04u%02u%02u-%02u%02u%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
}

std::wstring TimestampUtcIso()
{
    SYSTEMTIME st{};
    GetSystemTime(&st);
    return Format(L"%04u-%02u-%02uT%02u:%02u:%02uZ", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
}

std::wstring QuoteArg(const std::wstring& a)
{
    if (!a.empty() && a.find_first_of(L" \t\n\v\"") == std::wstring::npos) return a;
    std::wstring r = L"\"";
    size_t bs = 0;
    for (wchar_t c : a) {
        if (c == L'\\') {
            ++bs;
        } else if (c == L'"') {
            r.append(bs * 2 + 1, L'\\');
            r.push_back(L'"');
            bs = 0;
        } else {
            r.append(bs, L'\\');
            r.push_back(c);
            bs = 0;
        }
    }
    r.append(bs * 2, L'\\');
    r.push_back(L'"');
    return r;
}

void SetEnvVar(const wchar_t* name, const std::wstring& value)
{
    SetEnvironmentVariableW(name, value.empty() ? nullptr : value.c_str());
}

std::wstring GetEnvVar(const wchar_t* name)
{
    DWORD n = GetEnvironmentVariableW(name, nullptr, 0);
    if (n == 0) return {};
    std::wstring v(n, L'\0');
    DWORD got = GetEnvironmentVariableW(name, v.data(), n);
    if (got == 0 || got >= n) return {};
    v.resize(got);
    return v;
}

DWORD TickNow()
{
    return (DWORD)GetTickCount64();
}

int64_t UnixNow()
{
    return (int64_t)std::time(nullptr);
}

std::wstring FormatPlaytime(uint64_t seconds)
{
    uint64_t minutes = seconds / 60u;
    if (minutes < 1) return L"0MIN";
    if (minutes < 60) return std::to_wstring(minutes) + L"MIN";
    uint64_t hours = minutes / 60u;
    uint64_t rem = minutes % 60u;
    if (rem == 0) return std::to_wstring(hours) + L"H";
    return std::to_wstring(hours) + L"H " + std::to_wstring(rem) + L"MIN";
}

static bool IsLeapYear(int y)
{
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

std::wstring FormatLastAccess(int64_t utc_seconds, int64_t now_utc)
{
    if (utc_seconds <= 0) return L"NUNCA";
    std::time_t t = (std::time_t)utc_seconds;
    std::time_t n = (std::time_t)now_utc;
    std::tm lt{}, ln{};
    if (localtime_s(&lt, &t) != 0 || localtime_s(&ln, &n) != 0) return L"\u2014";
    if (lt.tm_year == ln.tm_year && lt.tm_yday == ln.tm_yday) return L"HOJE";
    bool yesterday = false;
    if (lt.tm_year == ln.tm_year) {
        yesterday = (ln.tm_yday - lt.tm_yday == 1);
    } else if (lt.tm_year == ln.tm_year - 1 && ln.tm_yday == 0) {
        yesterday = (lt.tm_yday == (IsLeapYear(lt.tm_year + 1900) ? 365 : 364));
    }
    if (yesterday) return L"ONTEM";
    wchar_t buf[32];
    swprintf_s(buf, L"%02d/%02d/%04d", lt.tm_mday, lt.tm_mon + 1, lt.tm_year + 1900);
    return buf;
}

}  // namespace util
