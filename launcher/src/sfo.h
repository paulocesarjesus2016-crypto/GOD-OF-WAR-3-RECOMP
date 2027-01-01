#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include "util.h"

// PS3 PARAM.SFO (format version 0x0101, little-endian, magic "\0PSF").
// Layout reference: psdevwiki "PARAM.SFO" (header 20 bytes, 16-byte index
// entries, key table, data table). Every offset is bounds-checked.

struct SfoInfo {
    bool valid = false;
    std::string error;          // technical reason when !valid (ASCII)
    std::wstring title;
    std::wstring title_id;
    std::wstring app_ver;
    std::wstring version;
    std::wstring category;
    std::wstring ps3_system_ver;
    std::wstring region;
    std::map<std::string, std::wstring> fields;
};

bool ParseSfo(const std::vector<uint8_t>& data, SfoInfo& out);
bool LoadSfo(const std::wstring& path, SfoInfo& out);

// TITLE_IDs of God of War III (PS3) this port knows about. Anything else is
// still accepted by the launcher with a warning -- no ID is ever guessed.
bool IsKnownGotTitleId(const std::wstring& title_id, std::wstring* region = nullptr);
