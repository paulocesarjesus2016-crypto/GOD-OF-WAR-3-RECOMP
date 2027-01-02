#include "settings.h"
#include <cstdlib>

bool LoadKeyValues(const std::wstring& path, std::map<std::wstring, std::wstring>& out)
{
    out.clear();
    std::vector<uint8_t> bytes;
    if (!util::ReadFileBytes(path, bytes, 4u * 1024u * 1024u)) return false;
    std::wstring text = util::DecodeText(std::string((const char*)bytes.data(), bytes.size()));
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find(L'\n', pos);
        std::wstring line = text.substr(pos, nl == std::wstring::npos ? std::wstring::npos : nl - pos);
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        pos = (nl == std::wstring::npos) ? text.size() + 1 : nl + 1;

        std::wstring t = util::Trim(line);
        if (t.empty() || t[0] == L'#' || t[0] == L';' || t[0] == L'[') continue;
        size_t eq = t.find(L'=');
        if (eq == std::wstring::npos) continue;
        std::wstring key = util::Lower(util::Trim(t.substr(0, eq)));
        std::wstring val = util::Trim(t.substr(eq + 1));
        if (!key.empty()) out[key] = val;
    }
    return true;
}

static std::wstring CleanValue(std::wstring v)
{
    for (auto& c : v) {
        if (c == L'\r' || c == L'\n') c = L' ';
    }
    return util::Trim(v);
}

bool SaveKeyValues(const std::wstring& path, const std::vector<std::pair<std::wstring, std::wstring>>& items)
{
    std::string text;
    text += "# gow3-recomp launcher -- gerado automaticamente\r\n";
    for (const auto& kv : items) {
        text += util::WideToUtf8(kv.first);
        text += "=";
        text += util::WideToUtf8(CleanValue(kv.second));
        text += "\r\n";
    }
    return util::WriteFileText(path, text);
}

Settings LoadSettings(const std::wstring& path, const std::wstring& root)
{
    Settings s;
    s.game_dir = util::Join(root, L"game");
    s.width = 1280;
    s.height = 720;

    std::map<std::wstring, std::wstring> kv;
    if (!LoadKeyValues(path, kv)) return s;

    auto get = [&](const wchar_t* k) -> std::wstring {
        auto it = kv.find(k);
        return it == kv.end() ? std::wstring() : it->second;
    };
    std::wstring g = get(L"game_dir");
    if (!g.empty()) s.game_dir = g;
    s.elf_override = get(L"elf_override");
    s.keys_path = get(L"keys_path");
    s.music = (get(L"music") == L"0") ? 0 : 1;
    s.update_check = (get(L"update_check") == L"0") ? 0 : 1;
    s.shader_cache = (get(L"shader_cache") == L"0") ? 0 : 1;
    s.precompile = (get(L"precompile") == L"0") ? 0 : 1;
    int so = _wtoi(get(L"shader_opt_seconds").c_str());
    if (so >= 15 && so <= 600) s.shader_opt_seconds = so;
    int fp = _wtoi(get(L"fps").c_str());
    if (fp >= 60 && fp <= 240) s.fps = fp;
    s.patch_dof = (get(L"patch_dof") == L"1") ? 1 : 0;
    s.patch_mlaa = (get(L"patch_mlaa") == L"1") ? 1 : 0;
    s.patch_mb = (get(L"patch_mb") == L"1") ? 1 : 0;
    s.vis_cull_off = (get(L"vis_cull_off") == L"1") ? 1 : 0;
    s.vis_cull_flip = (get(L"vis_cull_flip") == L"1") ? 1 : 0;
    s.vis_force_rgba8 = (get(L"vis_force_rgba8") == L"1") ? 1 : 0;
    int w = _wtoi(get(L"width").c_str());
    int h = _wtoi(get(L"height").c_str());
    if (w >= 320 && w <= 7680) s.width = w;
    if (h >= 240 && h <= 4320) s.height = h;
    int64_t lp = _wtoi64(get(L"last_play_utc").c_str());
    if (lp > 0) s.last_play_utc = lp;
    int64_t ps = _wtoi64(get(L"played_seconds").c_str());
    if (ps > 0) s.played_seconds = (uint64_t)ps;
    return s;
}

bool SaveSettings(const std::wstring& path, const Settings& s)
{
    std::vector<std::pair<std::wstring, std::wstring>> items = {
        { L"game_dir", s.game_dir },
        { L"elf_override", s.elf_override },
        { L"keys_path", s.keys_path },
        { L"music", std::to_wstring(s.music ? 1 : 0) },
        { L"update_check", std::to_wstring(s.update_check ? 1 : 0) },
        { L"shader_cache", std::to_wstring(s.shader_cache ? 1 : 0) },
        { L"precompile", std::to_wstring(s.precompile ? 1 : 0) },
        { L"shader_opt_seconds", std::to_wstring(s.shader_opt_seconds) },
        { L"fps", std::to_wstring(s.fps) },
        { L"patch_dof", std::to_wstring(s.patch_dof ? 1 : 0) },
        { L"patch_mlaa", std::to_wstring(s.patch_mlaa ? 1 : 0) },
        { L"patch_mb", std::to_wstring(s.patch_mb ? 1 : 0) },
        { L"vis_cull_off", std::to_wstring(s.vis_cull_off ? 1 : 0) },
        { L"vis_cull_flip", std::to_wstring(s.vis_cull_flip ? 1 : 0) },
        { L"vis_force_rgba8", std::to_wstring(s.vis_force_rgba8 ? 1 : 0) },
        { L"width", std::to_wstring(s.width) },
        { L"height", std::to_wstring(s.height) },
        { L"last_play_utc", std::to_wstring(s.last_play_utc) },
        { L"played_seconds", std::to_wstring(s.played_seconds) },
    };
    return SaveKeyValues(path, items);
}
