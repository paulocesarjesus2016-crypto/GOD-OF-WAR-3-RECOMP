#pragma once
#include <cstdint>
#include <string>

// Shader/pipeline warm-up helpers.
//
// ps3recomp's D3D12 live-draw path keeps a persistent shader disk cache
// (rsx_live_draw.c: RSX_SHADER_CACHE_DIR, V_*.bin / P_*.bin). The launcher
// points it at <root>\work\shadercache, runs the game once in warm-up mode
// (GOW3_WARMUP_SECONDS) to populate the cache, and records the result in
// <root>\work\shader-opt-state.ini so later launches reuse the compiled blobs.
namespace sopt {

constexpr int kDefaultWarmupSeconds = 60;
constexpr int kMinWarmupSeconds = 15;
constexpr int kMaxWarmupSeconds = 600;

struct CacheStats {
    int files = 0;      // compiled shader blobs (V_*.bin / P_*.bin)
    int vs = 0;         // vertex shaders
    int ps = 0;         // pixel shaders
    uint64_t bytes = 0;
};

struct State {
    bool present = false;
    bool ok = false;        // status=ok
    bool running = false;   // status=running (a warm-up was started and not recorded as finished)
    std::wstring status;
    std::wstring started_utc;
    std::wstring done_utc;
    std::wstring elf_sha256;
    std::wstring elf_path;
    int seconds = 0;
    int elapsed = 0;
    int frames = 0;
    CacheStats cache;
    std::wstring error;

    // True when the state is a finished warm-up for this exact EBOOT.ELF.
    bool ReadyFor(const std::wstring& sha) const;
};

std::wstring CacheDir(const std::wstring& root);      // <root>\work\shadercache
std::wstring StatePath(const std::wstring& root);     // <root>\work\shader-opt-state.ini

CacheStats ScanCache(const std::wstring& dir);
bool EnsureCacheDir(const std::wstring& dir);
int  ClearCache(const std::wstring& dir);             // removes V_*.bin / P_*.bin; returns count
bool DeleteState(const std::wstring& state_path);

State LoadState(const std::wstring& state_path);
bool SaveState(const std::wstring& state_path, const State& s);
bool ParseWarmupComplete(const std::wstring& log_path, int& seconds, int& frames);
std::wstring FormatBytes(uint64_t bytes);

// "42 (V 12, P 30) - 1.2 MB"
std::wstring SummaryText(const CacheStats& s);

}  // namespace sopt
