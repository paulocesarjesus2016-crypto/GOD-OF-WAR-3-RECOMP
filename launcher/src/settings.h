#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "util.h"

// Launcher settings and simple UTF-8 key=value files (launcher.ini, lift-state.ini).

struct Settings {
    std::wstring game_dir;       // folder that holds PS3_GAME / USRDIR / EBOOT.*
    std::wstring elf_override;   // optional explicit EBOOT.ELF (overrides detection)
    std::wstring keys_path;      // optional scetool-format key file, only for decrypt
    int width = 1280;            // runtime presentation surface (GOW3_WIDTH)
    int height = 720;            // (GOW3_HEIGHT)
};

bool LoadKeyValues(const std::wstring& path, std::map<std::wstring, std::wstring>& out);
bool SaveKeyValues(const std::wstring& path, const std::vector<std::pair<std::wstring, std::wstring>>& items);

Settings LoadSettings(const std::wstring& path, const std::wstring& root);
bool SaveSettings(const std::wstring& path, const Settings& s);
