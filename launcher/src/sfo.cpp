#include "sfo.h"
#include <algorithm>
#include <cstdio>

namespace {

uint16_t Rd16(const uint8_t* p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

uint32_t Rd32(const uint8_t* p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// SFO strings are UTF-8 without a terminator guarantee (fmt 0x0004) or with one
// (fmt 0x0204). Decode strictly as UTF-8, fall back to Latin-1 per byte so a
// mangled title can never abort parsing.
std::wstring DecodeSfoString(const uint8_t* p, size_t n)
{
    while (n > 0 && p[n - 1] == 0) --n;
    if (n == 0) return {};
    int k = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char*)p, (int)n, nullptr, 0);
    if (k > 0) {
        std::wstring w((size_t)k, L'\0');
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char*)p, (int)n, w.data(), k);
        return w;
    }
    std::wstring w;
    w.reserve(n);
    for (size_t i = 0; i < n; ++i) w.push_back((wchar_t)p[i]);
    return w;
}

}  // namespace

bool ParseSfo(const std::vector<uint8_t>& data, SfoInfo& out)
{
    out = SfoInfo{};
    const uint8_t* d = data.data();
    const size_t n = data.size();
    if (n < 20) {
        out.error = "PARAM.SFO truncado (menos de 20 bytes)";
        return false;
    }
    if (!(d[0] == 0x00 && d[1] == 'P' && d[2] == 'S' && d[3] == 'F')) {
        out.error = "magic invalido (esperado 00 50 53 46)";
        return false;
    }
    const uint32_t version   = Rd32(d + 4);
    const uint32_t keyStart  = Rd32(d + 8);
    const uint32_t dataStart = Rd32(d + 12);
    const uint32_t entries   = Rd32(d + 16);
    if (version != 0x00000101u) {
        out.error = "versao do SFO nao suportada";
        return false;
    }
    if (entries == 0 || entries > 4096) {
        out.error = "numero de entradas invalido";
        return false;
    }
    const uint64_t indexEnd = 20ull + (uint64_t)entries * 16ull;
    if (indexEnd > n || keyStart < indexEnd || keyStart > n || dataStart < keyStart || dataStart > n) {
        out.error = "tabelas fora dos limites do arquivo";
        return false;
    }

    size_t parsed = 0;
    for (uint32_t i = 0; i < entries; ++i) {
        const uint8_t* e = d + 20 + (size_t)i * 16;
        const uint16_t keyOff  = Rd16(e + 0);
        const uint16_t fmt     = Rd16(e + 2);
        const uint32_t len     = Rd32(e + 4);
        const uint32_t maxLen  = Rd32(e + 8);
        const uint32_t dataOff = Rd32(e + 12);
        (void)maxLen;

        const uint64_t keyPos = (uint64_t)keyStart + keyOff;
        if (keyPos >= n) {
            out.error = "chave fora dos limites";
            return false;
        }
        size_t keyLen = 0;
        while (keyPos + keyLen < n && d[keyPos + keyLen] != 0 && keyLen < 256) ++keyLen;
        if (keyLen == 0 || keyLen >= 256 || keyPos + keyLen >= n) {
            out.error = "chave malformada";
            return false;
        }
        std::string key((const char*)d + keyPos, keyLen);

        const uint64_t dPos = (uint64_t)dataStart + dataOff;
        if (dPos > n || len > n - dPos) {
            out.error = "valor fora dos limites";
            return false;
        }

        std::wstring value;
        if (fmt == 0x0404) {
            if (len != 4) {
                out.error = "inteiro com tamanho invalido";
                return false;
            }
            value = std::to_wstring(Rd32(d + dPos));
        } else if (fmt == 0x0204 || fmt == 0x0004) {
            value = DecodeSfoString(d + dPos, len);
        } else {
            continue;   // unknown format: skip the entry, keep parsing the rest
        }
        out.fields[key] = value;
        ++parsed;
    }

    if (parsed == 0) {
        out.error = "nenhuma entrada reconhecida";
        return false;
    }

    auto field = [&](const char* k) -> std::wstring {
        auto it = out.fields.find(k);
        return it == out.fields.end() ? std::wstring() : it->second;
    };
    out.title           = field("TITLE");
    out.title_id        = util::Trim(field("TITLE_ID"));
    out.app_ver         = field("APP_VER");
    out.version         = field("VERSION");
    out.category        = field("CATEGORY");
    out.ps3_system_ver  = field("PS3_SYSTEM_VER");
    IsKnownGotTitleId(out.title_id, &out.region);
    out.valid = true;
    return true;
}

bool LoadSfo(const std::wstring& path, SfoInfo& out)
{
    out = SfoInfo{};
    std::vector<uint8_t> bytes;
    if (!util::ReadFileBytes(path, bytes, 1024u * 1024u)) {
        out.error = "nao foi possivel ler o arquivo";
        return false;
    }
    return ParseSfo(bytes, out);
}

bool IsKnownGotTitleId(const std::wstring& title_id, std::wstring* region)
{
    // God of War III (PS3, 2010). Keep this table strictly to IDs actually
    // attributed to the original PS3 release; other regions/demos are accepted
    // with a warning instead of inventing IDs here.
    struct Known { const wchar_t* id; const wchar_t* region; };
    static const Known kKnown[] = {
        { L"BCUS98111", L"América do Norte" },
        { L"BCUS98231", L"América do Norte (Blu-ray)" },
        { L"BCES00533", L"Europa (Blu-ray)" },
    };
    std::wstring id = util::Trim(title_id);
    for (const auto& k : kKnown) {
        if (util::EqualsNoCase(id, k.id)) {
            if (region) *region = k.region;
            return true;
        }
    }
    return false;
}
