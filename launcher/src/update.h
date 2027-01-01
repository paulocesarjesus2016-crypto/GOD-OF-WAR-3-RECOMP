#pragma once
#include <cstdint>
#include <string>

// Launcher self-update helpers: version comparison, release metadata read from
// work\update-state.ini (written by scripts\update.ps1 -Check) and extraction
// of the embedded update script (RCDATA 103).
namespace upd {

const wchar_t* CurrentVersion();          // e.g. "0.2.2"
std::wstring NormalizeVersion(std::wstring v);
int CompareVersions(const std::wstring& a, const std::wstring& b);  // -1, 0, 1

struct Info {
    bool checked = false;   // a check was attempted (or state loaded)
    bool ok = false;        // status=ok from the check
    std::wstring latest;    // normalized version, e.g. "0.2.2"
    std::wstring tag;       // e.g. "v0.2.2"
    std::wstring name;
    std::wstring url;
    std::wstring asset_exe;
    std::wstring asset_sums;
    std::wstring error;
    std::wstring checked_utc;
    bool HasUpdate() const { return ok && !latest.empty() && CompareVersions(latest, CurrentVersion()) > 0; }
};

Info LoadInfo(const std::wstring& state_path);

struct DownloadResult {
    bool ok = false;
    std::wstring exe;       // downloaded Gow3Launcher.exe
    std::wstring sha256;
    uint64_t size = 0;
    std::wstring error;
};
// Reads <out_dir>\result.ini written by "update.ps1 -Download".
DownloadResult LoadDownloadResult(const std::wstring& out_dir);

// Writes the embedded update script to a fresh temp file (self-deleting copy)
// and returns its path; falls back to <root>\scripts\update.ps1 when the
// resource is absent. Returns "" when neither is available.
std::wstring ExtractScript(const std::wstring& root, bool& embedded);

}  // namespace upd
