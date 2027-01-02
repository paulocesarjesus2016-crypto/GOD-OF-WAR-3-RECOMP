#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "util.h"

// Launcher settings and simple UTF-8 key=value files (launcher.ini, lift-state.ini).

struct Settings {
    std::wstring game_dir;       // game folder: PC layout (data\ + saves\) or legacy layout
    std::wstring elf_override;   // optional explicit EBOOT.ELF (overrides detection)
    std::wstring keys_path;      // optional scetool-format key file, only for decrypt
    int music = 1;               // background music (embedded RCDATA 101, or local override)
    int update_check = 1;        // check GitHub for a newer release on startup
    int shader_cache = 1;        // persistent D3D12 shader cache (work\shadercache)
    int precompile = 1;          // compile shaders once before the first JOGAR (auto warm-up, like the Ascension launcher)
    int shader_opt_seconds = 60; // one-time shader/pipeline warm-up duration (GOW3_WARMUP_SECONDS)
    int fps = 60;                // frame clock target 60..240 (GOW3_FPS)
    int patch_dof = 0;           // Disable Depth of Field (GOW3_PATCH_DOF, EBOOT 1.03)
    int patch_mlaa = 0;          // Disable MLAA (GOW3_PATCH_MLAA, EBOOT 1.03)
    int patch_mb = 0;            // Disable Motion Blur (GOW3_PATCH_MB, EBOOT 1.03)
    int vis_cull_off = 0;        // RSX CULL_OFF=1: draw both face sides (fix vanishing geometry)
    int vis_cull_flip = 0;       // RSX CULL_FLIP=1: invert the front-face winding
    int vis_force_rgba8 = 0;     // RSX RT_FORCE_RGBA8=1: render targets as RGBA8 (composite workaround)
    int width = 1280;            // runtime presentation surface (GOW3_WIDTH)
    int height = 720;            // (GOW3_HEIGHT)
    int64_t last_play_utc = 0;   // unix seconds of the last JOGAR launch (0 = never)
    uint64_t played_seconds = 0; // accumulated runtime play time
};

bool LoadKeyValues(const std::wstring& path, std::map<std::wstring, std::wstring>& out);
bool SaveKeyValues(const std::wstring& path, const std::vector<std::pair<std::wstring, std::wstring>>& items);

Settings LoadSettings(const std::wstring& path, const std::wstring& root);
bool SaveSettings(const std::wstring& path, const Settings& s);
