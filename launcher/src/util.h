#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>

namespace util {

// --- text -------------------------------------------------------------------
std::wstring Utf8ToWide(const std::string& s);
std::string  WideToUtf8(const std::wstring& s);
std::wstring DecodeText(const std::string& bytes);   // UTF-8 strict, falls back to OEM/ACP
std::wstring Trim(const std::wstring& s);
std::wstring Lower(std::wstring s);
bool EqualsNoCase(const std::wstring& a, const std::wstring& b);
std::wstring Format(const wchar_t* fmt, ...);

// --- paths ------------------------------------------------------------------
std::wstring ExeDir();
std::wstring ExePath();
std::wstring ProjectRoot();
std::wstring FullPath(const std::wstring& p);
std::wstring Join(const std::wstring& a, const std::wstring& b);
std::wstring Parent(const std::wstring& p);
std::wstring FileName(const std::wstring& p);
std::wstring Stem(const std::wstring& p);            // file name without last extension
bool FileExists(const std::wstring& p);
bool DirExists(const std::wstring& p);
bool EnsureDir(const std::wstring& dir);
bool EnsureParentDir(const std::wstring& file);
uint64_t FileSize(const std::wstring& p);

// --- files ------------------------------------------------------------------
bool ReadFileBytes(const std::wstring& path, std::vector<uint8_t>& out, size_t maxBytes = 64u * 1024u * 1024u);
bool ReadFileHead(const std::wstring& path, uint8_t* buf, size_t n, size_t& got);
bool ReadFileText(const std::wstring& path, std::string& out);
bool WriteFileText(const std::wstring& path, const std::string& text);
std::wstring ReadTailText(const std::wstring& path, size_t maxLines, size_t maxBytes = 96u * 1024u);
std::wstring FormatFileTime(const FILETIME& ft);     // "yyyy-MM-dd HH:mm" local time

// --- crypto (bcrypt) ----------------------------------------------------------
std::wstring Sha256Bytes(const uint8_t* data, size_t n);   // lowercase hex, empty on error
std::wstring Sha256File(const std::wstring& path);          // lowercase hex, empty on error

// --- time / env / process arguments -------------------------------------------
std::wstring TimestampCompact();     // 20261231-142530 local
std::wstring TimestampUtcIso();      // 2026-12-31T14:25:30Z
std::wstring QuoteArg(const std::wstring& a);   // Windows command-line quoting
void SetEnvVar(const wchar_t* name, const std::wstring& value);
std::wstring GetEnvVar(const wchar_t* name);
DWORD TickNow();
int64_t UnixNow();                   // seconds since 1970-01-01 UTC

// --- play stats (launcher) ------------------------------------------------------
std::wstring FormatPlaytime(uint64_t seconds);    // "0MIN", "42MIN", "42H", "42H 10MIN"
std::wstring FormatLastAccess(int64_t utc_seconds, int64_t now_utc);  // "NUNCA", "HOJE", "ONTEM", "31/12/2026"

}  // namespace util
