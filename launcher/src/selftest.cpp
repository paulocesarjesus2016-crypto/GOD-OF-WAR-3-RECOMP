#include "selftest.h"
#include "util.h"
#include "sfo.h"
#include "locate.h"
#include "settings.h"
#include "shaderopt.h"
#include "app.h"
#include "music.h"
#include "res.h"
#include "update.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

struct Runner {
    int passed = 0;
    int failed = 0;
    std::wstring lines;

    void Check(bool cond, const std::wstring& name, const std::wstring& detail = L"")
    {
        if (cond) {
            ++passed;
            lines += L"[PASS] " + name + L"\n";
        } else {
            ++failed;
            lines += L"[FAIL] " + name + (detail.empty() ? L"" : L" -- " + detail) + L"\n";
        }
    }
};

bool WriteBytes(const std::wstring& path, const std::vector<uint8_t>& data)
{
    if (!util::EnsureParentDir(path)) return false;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0;
    BOOL ok = data.empty() ? TRUE : WriteFile(h, data.data(), (DWORD)data.size(), &wr, nullptr);
    CloseHandle(h);
    return ok && wr == data.size();
}

bool WriteAscii(const std::wstring& path, const std::string& text)
{
    return WriteBytes(path, std::vector<uint8_t>(text.begin(), text.end()));
}

void DeleteTree(const std::wstring& dir)
{
    WIN32_FIND_DATAW fd{};
    HANDLE hf = FindFirstFileW(util::Join(dir, L"*").c_str(), &fd);
    if (hf != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            std::wstring p = util::Join(dir, fd.cFileName);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) DeleteTree(p);
            } else {
                SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(p.c_str());
            }
        } while (FindNextFileW(hf, &fd));
        FindClose(hf);
    }
    RemoveDirectoryW(dir.c_str());
}

// --- synthetic binaries ------------------------------------------------------

std::vector<uint8_t> Ps3ElfHeader()
{
    std::vector<uint8_t> h(128, 0);
    h[0] = 0x7F; h[1] = 'E'; h[2] = 'L'; h[3] = 'F';
    h[4] = 2;            // ELFCLASS64
    h[5] = 2;            // ELFDATA2MSB (big-endian)
    h[6] = 1;            // EV_CURRENT
    h[16] = 0; h[17] = 2;    // e_type ET_EXEC (BE)
    h[18] = 0; h[19] = 0x15; // e_machine EM_PPC64 (BE 21)
    return h;
}

std::vector<uint8_t> Ps4ElfHeader()
{
    std::vector<uint8_t> h(128, 0);
    h[0] = 0x7F; h[1] = 'E'; h[2] = 'L'; h[3] = 'F';
    h[4] = 2;            // ELFCLASS64
    h[5] = 1;            // ELFDATA2LSB (little-endian)
    h[6] = 1;
    h[16] = 2; h[17] = 0;    // ET_EXEC (LE)
    h[18] = 0x3E; h[19] = 0; // EM_X86_64 (LE)
    return h;
}

std::vector<uint8_t> SelfHeader()
{
    std::vector<uint8_t> h(128, 0);
    h[0] = 'S'; h[1] = 'C'; h[2] = 'E'; h[3] = 0;
    return h;
}

// --- synthetic PARAM.SFO -------------------------------------------------------

struct SfoField {
    std::string key;
    uint16_t fmt = 0x0204;
    std::vector<uint8_t> data;
    uint32_t maxlen = 0;
};

SfoField SfoStr(const char* key, const std::string& value, bool null_term = true)
{
    SfoField f;
    f.key = key;
    f.fmt = null_term ? 0x0204 : 0x0004;
    f.data.assign(value.begin(), value.end());
    if (null_term) f.data.push_back(0);
    f.maxlen = (uint32_t)f.data.size();
    return f;
}

SfoField SfoU32(const char* key, uint32_t v)
{
    SfoField f;
    f.key = key;
    f.fmt = 0x0404;
    f.data = { (uint8_t)(v & 0xFF), (uint8_t)((v >> 8) & 0xFF), (uint8_t)((v >> 16) & 0xFF), (uint8_t)((v >> 24) & 0xFF) };
    f.maxlen = 4;
    return f;
}

void Put16(std::vector<uint8_t>& b, size_t off, uint16_t v)
{
    b[off] = (uint8_t)(v & 0xFF);
    b[off + 1] = (uint8_t)((v >> 8) & 0xFF);
}

void Put32(std::vector<uint8_t>& b, size_t off, uint32_t v)
{
    b[off] = (uint8_t)(v & 0xFF);
    b[off + 1] = (uint8_t)((v >> 8) & 0xFF);
    b[off + 2] = (uint8_t)((v >> 16) & 0xFF);
    b[off + 3] = (uint8_t)((v >> 24) & 0xFF);
}

std::vector<uint8_t> BuildSfo(const std::vector<SfoField>& fields)
{
    const size_t n = fields.size();
    const size_t key_start = 20 + 16 * n;
    std::string key_table;
    std::vector<uint16_t> key_offs;
    for (const auto& f : fields) {
        key_offs.push_back((uint16_t)key_table.size());
        key_table += f.key;
        key_table.push_back('\0');
    }
    size_t data_start = key_start + key_table.size();
    data_start = (data_start + 3) & ~size_t(3);

    std::vector<uint8_t> data_table;
    std::vector<uint32_t> data_offs;
    for (const auto& f : fields) {
        while (data_table.size() % 4 != 0) data_table.push_back(0);
        data_offs.push_back((uint32_t)data_table.size());
        data_table.insert(data_table.end(), f.data.begin(), f.data.end());
        while (data_table.size() % 4 != 0) data_table.push_back(0);
    }

    std::vector<uint8_t> out(data_start + data_table.size(), 0);
    out[0] = 0; out[1] = 'P'; out[2] = 'S'; out[3] = 'F';
    Put32(out, 4, 0x00000101);
    Put32(out, 8, (uint32_t)key_start);
    Put32(out, 12, (uint32_t)data_start);
    Put32(out, 16, (uint32_t)n);
    for (size_t i = 0; i < n; ++i) {
        size_t e = 20 + 16 * i;
        Put16(out, e + 0, key_offs[i]);
        Put16(out, e + 2, fields[i].fmt);
        Put32(out, e + 4, (uint32_t)fields[i].data.size());
        Put32(out, e + 8, fields[i].maxlen);
        Put32(out, e + 12, data_offs[i]);
    }
    memcpy(out.data() + key_start, key_table.data(), key_table.size());
    memcpy(out.data() + data_start, data_table.data(), data_table.size());
    return out;
}

std::vector<uint8_t> GotSfo(const std::string& title_id)
{
    return BuildSfo({
        SfoStr("TITLE", "God of War III"),
        SfoStr("TITLE_ID", title_id),
        SfoStr("VERSION", "01.00"),
        SfoStr("APP_VER", "01.00"),
        SfoStr("CATEGORY", "DG"),
        SfoStr("PS3_SYSTEM_VER", "04.0000"),
        SfoU32("PARENTAL_LEVEL", 5),
        SfoU32("ATTRIBUTE", 0),
    });
}

bool EndsWithNoCase(const std::wstring& s, const std::wstring& suffix)
{
    if (s.size() < suffix.size()) return false;
    return util::EqualsNoCase(s.substr(s.size() - suffix.size()), suffix);
}

bool Contains(const std::wstring& s, const std::wstring& needle)
{
    return s.find(needle) != std::wstring::npos;
}

}  // namespace

int RunLauncherSelfTest(const std::wstring& report_path)
{
    Runner R;
    std::wstring temp = util::Join(util::GetEnvVar(L"TEMP"), util::Format(L"gow3-selftest-%lu-%lu",
                                (unsigned long)GetCurrentProcessId(), (unsigned long)util::TickNow()));

    // --- quoting and hashing -------------------------------------------------
    R.Check(util::QuoteArg(L"simple") == L"simple", L"QuoteArg sem espacos nao altera");
    R.Check(util::QuoteArg(L"C:\\God of War III\\EBOOT.ELF") == L"\"C:\\God of War III\\EBOOT.ELF\"", L"QuoteArg com espacos");
    R.Check(util::QuoteArg(L"C:\\dir with space\\") == L"\"C:\\dir with space\\\\\"", L"QuoteArg barra final antes da aspa",
            util::QuoteArg(L"C:\\dir with space\\"));
    {
        const uint8_t abc[3] = { 'a', 'b', 'c' };
        std::wstring h = util::Sha256Bytes(abc, 3);
        R.Check(h == L"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", L"SHA-256 de \"abc\"", h);
        std::wstring f = util::Join(temp, L"abc.txt");
        WriteBytes(f, { 'a', 'b', 'c' });
        R.Check(util::Sha256File(f) == h, L"SHA-256 de arquivo == SHA-256 de bytes");
    }

    // --- PARAM.SFO -------------------------------------------------------------
    {
        SfoInfo info;
        std::vector<uint8_t> sfo = GotSfo("BCUS98231");
        R.Check(ParseSfo(sfo, info) && info.valid, L"SFO valido (BCUS98231) parseia");
        R.Check(info.title == L"God of War III", L"SFO TITLE", info.title);
        R.Check(info.title_id == L"BCUS98231", L"SFO TITLE_ID", info.title_id);
        R.Check(info.app_ver == L"01.00" && info.category == L"DG", L"SFO APP_VER/CATEGORY");
        R.Check(info.fields["PARENTAL_LEVEL"] == L"5", L"SFO inteiro u32 (PARENTAL_LEVEL=5)", info.fields["PARENTAL_LEVEL"]);
        R.Check(IsKnownGotTitleId(info.title_id) && !info.region.empty(), L"SFO TITLE_ID conhecido (BCUS98231)");

        SfoInfo eu;
        R.Check(ParseSfo(GotSfo("BCES00533"), eu) && IsKnownGotTitleId(eu.title_id) && Contains(eu.region, L"Europa"),
                L"SFO TITLE_ID conhecido (BCES00533 / Europa)");

        SfoInfo unk;
        R.Check(ParseSfo(GotSfo("BCXX99999"), unk) && unk.valid && !IsKnownGotTitleId(unk.title_id),
                L"SFO TITLE_ID desconhecido continua valido, mas nao e conhecido");

        std::vector<uint8_t> bad = sfo;
        bad[1] = 'X';
        SfoInfo i1;
        R.Check(!ParseSfo(bad, i1) && !i1.error.empty(), L"SFO magic invalido e rejeitado");

        SfoInfo i2;
        R.Check(!ParseSfo(std::vector<uint8_t>(sfo.begin(), sfo.begin() + 12), i2), L"SFO truncado e rejeitado");

        std::vector<uint8_t> oob = sfo;
        Put32(oob, 20 + 12, 0xFFFF);   // first entry's data offset past EOF
        SfoInfo i3;
        R.Check(!ParseSfo(oob, i3) && Contains(util::Utf8ToWide(i3.error), L"limites"), L"SFO offset fora dos limites e rejeitado",
                util::Utf8ToWide(i3.error));

        std::vector<uint8_t> no_null = BuildSfo({ SfoStr("TITLE", "God of War III", false), SfoStr("TITLE_ID", "BCUS98231", false) });
        SfoInfo i4;
        R.Check(ParseSfo(no_null, i4) && i4.title == L"God of War III", L"SFO formato 0x0004 (sem NUL)");
    }

    // --- settings INI -------------------------------------------------------------
    {
        std::wstring ini = util::Join(temp, L"cfg\\launcher.ini");
        Settings s;
        s.game_dir = L"D:\\Jogos\\God of War III — Ação\\PS3_GAME";
        s.elf_override = L"";
        s.keys_path = L"C:\\chaves\\scetool keys.txt";
        s.width = 1920;
        s.height = 1080;
        R.Check(SaveSettings(ini, s), L"Settings grava launcher.ini");
        Settings l = LoadSettings(ini, L"C:\\fallback");
        R.Check(l.game_dir == s.game_dir, L"Settings round-trip game_dir (Unicode/espacos)", l.game_dir);
        R.Check(l.keys_path == s.keys_path, L"Settings round-trip keys_path", l.keys_path);
        R.Check(l.width == 1920 && l.height == 1080, L"Settings round-trip resolucao");
        R.Check(l.elf_override.empty(), L"Settings round-trip override vazio");

        std::wstring manual = util::Join(temp, L"cfg\\manual.ini");
        WriteAscii(manual, "# comentario\r\n[secao]\r\n  Width = 1600 \r\nunknown_key=abc\r\nheight=900\r\n");
        std::map<std::wstring, std::wstring> kv;
        LoadKeyValues(manual, kv);
        R.Check(kv[L"width"] == L"1600" && kv[L"height"] == L"900", L"LoadKeyValues: comentario, secao, espacos e chaves minusculas");

        Settings def = LoadSettings(util::Join(temp, L"nao_existe.ini"), L"C:\\proj");
        R.Check(def.game_dir == L"C:\\proj\\game" && def.width == 1280 && def.height == 720, L"Settings default: <root>\\game, 1280x720");
        R.Check(def.update_check == 1, L"Settings default: update_check=1 (verifica ao iniciar)");
        R.Check(def.precompile == 1, L"Settings default: precompile=1 (compila shaders uma vez antes de jogar)");

        s.update_check = 0;
        R.Check(SaveSettings(ini, s) && LoadSettings(ini, L"C:\\fallback").update_check == 0,
                L"Settings round-trip update_check=0");

        s.update_check = 1;
        s.shader_cache = 0;
        s.precompile = 0;
        s.shader_opt_seconds = 120;
        s.fps = 144;
        Settings l2 = (SaveSettings(ini, s) ? LoadSettings(ini, L"C:\\fallback") : Settings{});
        R.Check(l2.shader_cache == 0 && l2.precompile == 0 && l2.shader_opt_seconds == 120 && l2.fps == 144,
                L"Settings round-trip shader_cache=0, precompile=0, shader_opt_seconds=120, fps=144");
        s.precompile = 1;
        R.Check(def.patch_dof == 0 && def.patch_mlaa == 0 && def.patch_mb == 0,
                L"Settings default: patches visuais desligados");
        s.patch_dof = 1;
        s.patch_mlaa = 1;
        s.patch_mb = 1;
        Settings l3 = (SaveSettings(ini, s) ? LoadSettings(ini, L"C:\\fallback") : Settings{});
        R.Check(l3.patch_dof == 1 && l3.patch_mlaa == 1 && l3.patch_mb == 1,
                L"Settings round-trip patch_dof/mlaa/mb=1");
        R.Check(def.vis_cull_off == 0 && def.vis_cull_flip == 0 && def.vis_force_rgba8 == 0,
                L"Settings default: compatibilidade visual (culling/RGBA8) desligada");
        s.patch_dof = 0;
        s.patch_mlaa = 0;
        s.patch_mb = 0;
        s.vis_cull_off = 1;
        s.vis_cull_flip = 1;
        s.vis_force_rgba8 = 1;
        Settings l3v = (SaveSettings(ini, s) ? LoadSettings(ini, L"C:\\fallback") : Settings{});
        R.Check(l3v.vis_cull_off == 1 && l3v.vis_cull_flip == 1 && l3v.vis_force_rgba8 == 1 &&
                l3v.patch_dof == 0 && l3v.patch_mlaa == 0 && l3v.patch_mb == 0,
                L"Settings round-trip vis_cull_off/vis_cull_flip/vis_force_rgba8=1");

        std::wstring badIni = util::Join(temp, L"cfg\\bad.ini");
        WriteAscii(badIni, "fps=500\r\nshader_opt_seconds=2\r\nshader_cache=0\r\n");
        Settings bad = LoadSettings(badIni, L"C:\\proj");
        R.Check(bad.fps == 60 && bad.shader_opt_seconds == 60 && bad.shader_cache == 0 && bad.precompile == 1,
                L"Settings: fps e shader_opt_seconds fora da faixa usam o padrao");
    }

    // --- game location --------------------------------------------------------------
    std::wstring stdRoot = util::Join(temp, L"std");
    std::wstring stdGame = util::Join(stdRoot, L"PS3_GAME");
    std::wstring stdElf = util::Join(stdGame, L"USRDIR\\EBOOT.ELF");
    WriteBytes(stdElf, Ps3ElfHeader());
    WriteBytes(util::Join(stdGame, L"PARAM.SFO"), GotSfo("BCUS98231"));
    std::wstring stdSha = util::Sha256File(stdElf);
    {
        GameLocation loc;
        R.Check(LocateGame(stdRoot, loc) && loc.ok, L"LocateGame: layout padrao (PS3_GAME\\USRDIR\\EBOOT.ELF)", loc.problem);
        R.Check(util::EqualsNoCase(loc.elf_path, stdElf), L"LocateGame: elf_path", loc.elf_path);
        R.Check(util::EqualsNoCase(loc.ps3_game_dir, stdGame), L"LocateGame: ps3_game_dir", loc.ps3_game_dir);
        R.Check(util::EqualsNoCase(loc.vfs_root, stdRoot), L"LocateGame: vfs_root == pasta que contem PS3_GAME", loc.vfs_root);
        R.Check(loc.sfo.valid && loc.known_title && loc.title == L"God of War III", L"LocateGame: PARAM.SFO lido (titulo/TITLE_ID conhecido)");
        R.Check(loc.warning.empty(), L"LocateGame: sem avisos no layout padrao", loc.warning);
        R.Check(loc.standard_layout, L"LocateGame: standard_layout");
        R.Check(loc.sha256 == stdSha && !stdSha.empty(), L"LocateGame: SHA-256 do ELF");

        GameLocation l2, l3, l4;
        R.Check(LocateGame(stdGame, l2) && l2.ok && util::EqualsNoCase(l2.elf_path, stdElf), L"LocateGame: selecionando PS3_GAME");
        R.Check(LocateGame(util::Join(stdGame, L"USRDIR"), l3) && l3.ok && util::EqualsNoCase(l3.vfs_root, stdRoot), L"LocateGame: selecionando USRDIR");
        R.Check(LocateGame(stdElf, l4) && l4.ok && util::EqualsNoCase(l4.vfs_root, stdRoot), L"LocateGame: selecionando o proprio EBOOT.ELF");
    }

    std::wstring selfRoot = util::Join(temp, L"self");
    WriteBytes(util::Join(selfRoot, L"PS3_GAME\\USRDIR\\EBOOT.BIN"), SelfHeader());
    WriteBytes(util::Join(selfRoot, L"PS3_GAME\\PARAM.SFO"), GotSfo("BCES00533"));
    {
        GameLocation loc;
        R.Check(!LocateGame(selfRoot, loc) && !loc.ok, L"LocateGame: EBOOT.BIN SELF nao e usado como ELF");
        R.Check(loc.needs_decrypt, L"LocateGame: SELF marca needs_decrypt");
        R.Check(Contains(loc.problem, L"protegido"), L"LocateGame: mensagem explica arquivo protegido", loc.problem);
        R.Check(!loc.bin_path.empty() && loc.elf_path.empty(), L"LocateGame: bin_path preenchido, elf_path vazio");
        R.Check(util::EqualsNoCase(loc.vfs_root, selfRoot) && loc.title_id == L"BCES00533", L"LocateGame: layout/SFO derivados do BIN");
    }

    std::wstring binElfRoot = util::Join(temp, L"binelf");
    WriteBytes(util::Join(binElfRoot, L"PS3_GAME\\USRDIR\\EBOOT.BIN"), Ps3ElfHeader());
    WriteBytes(util::Join(binElfRoot, L"PS3_GAME\\PARAM.SFO"), GotSfo("BCUS98231"));
    {
        GameLocation loc;
        R.Check(LocateGame(binElfRoot, loc) && loc.ok && EndsWithNoCase(loc.elf_path, L"EBOOT.BIN"), L"LocateGame: EBOOT.BIN que ja e ELF e aceito");
    }

    std::wstring ps4Root = util::Join(temp, L"ps4");
    WriteBytes(util::Join(ps4Root, L"PS3_GAME\\USRDIR\\EBOOT.ELF"), Ps4ElfHeader());
    WriteBytes(util::Join(ps4Root, L"PS3_GAME\\PARAM.SFO"), GotSfo("BCUS98231"));
    {
        GameLocation loc;
        R.Check(!LocateGame(ps4Root, loc) && !loc.ok && !loc.needs_decrypt, L"LocateGame: ELF x86-64 (PS4) e rejeitado");
        R.Check(Contains(loc.problem, L"PS4") || Contains(loc.problem, L"x86-64"), L"LocateGame: mensagem identifica ELF x86-64/PS4", loc.problem);
    }

    std::wstring unkRoot = util::Join(temp, L"unk");
    WriteBytes(util::Join(unkRoot, L"PS3_GAME\\USRDIR\\EBOOT.ELF"), Ps3ElfHeader());
    WriteBytes(util::Join(unkRoot, L"PS3_GAME\\PARAM.SFO"), GotSfo("BCXX99999"));
    {
        GameLocation loc;
        R.Check(LocateGame(unkRoot, loc) && loc.ok && loc.sfo.valid, L"LocateGame: TITLE_ID desconhecido continua aceito");
        R.Check(!loc.known_title && Contains(loc.warning, L"BCXX99999"), L"LocateGame: aviso para TITLE_ID desconhecido", loc.warning);
    }

    std::wstring noSfoRoot = util::Join(temp, L"nosfo");
    WriteBytes(util::Join(noSfoRoot, L"USRDIR\\EBOOT.ELF"), Ps3ElfHeader());
    {
        GameLocation loc;
        R.Check(LocateGame(noSfoRoot, loc) && loc.ok && !loc.standard_layout && !loc.pc_layout, L"LocateGame: layout legado ainda localiza o ELF");
        R.Check(Contains(loc.warning, L"identificação") && Contains(loc.warning, L"data\\"), L"LocateGame: avisos de metadados ausentes e layout alternativo", loc.warning);
    }

    // PC layout: <root>/data/EBOOT.ELF + <root>/saves
    std::wstring pcRoot = util::Join(temp, L"pc");
    std::wstring pcData = util::Join(pcRoot, L"data");
    std::wstring pcElf = util::Join(pcData, L"EBOOT.ELF");
    WriteBytes(pcElf, Ps3ElfHeader());
    WriteBytes(util::Join(pcData, L"PARAM.SFO"), GotSfo("BCUS98111"));
    {
        GameLocation loc;
        R.Check(LocateGame(pcRoot, loc) && loc.ok, L"LocateGame: layout PC (data\\EBOOT.ELF)", loc.problem);
        R.Check(loc.pc_layout, L"LocateGame: layout PC marcado");
        R.Check(util::EqualsNoCase(loc.elf_path, pcElf), L"LocateGame PC: elf_path em data", loc.elf_path);
        R.Check(util::EqualsNoCase(loc.vfs_root, pcRoot), L"LocateGame PC: vfs_root == pasta que contem data", loc.vfs_root);
        R.Check(util::EqualsNoCase(loc.data_dir, pcData), L"LocateGame PC: data_dir", loc.data_dir);
        R.Check(util::EqualsNoCase(loc.saves_dir, util::Join(pcRoot, L"saves")), L"LocateGame PC: saves_dir", loc.saves_dir);
        R.Check(loc.sfo.valid && loc.known_title && loc.sfo.title_id == L"BCUS98111", L"LocateGame PC: PARAM.SFO lido (BCUS98111)");
        R.Check(loc.warning.empty(), L"LocateGame PC: sem avisos", loc.warning);

        GameLocation l2, l3;
        R.Check(LocateGame(pcData, l2) && l2.ok && l2.pc_layout && util::EqualsNoCase(l2.vfs_root, pcRoot),
                L"LocateGame PC: selecionando a pasta data", l2.problem);
        R.Check(LocateGame(pcElf, l3) && l3.ok && l3.pc_layout && util::EqualsNoCase(l3.vfs_root, pcRoot),
                L"LocateGame PC: selecionando data\\EBOOT.ELF", l3.problem);
    }
    std::wstring pcNoSfoRoot = util::Join(temp, L"pcnosfo");
    WriteBytes(util::Join(pcNoSfoRoot, L"data\\EBOOT.ELF"), Ps3ElfHeader());
    {
        GameLocation loc;
        R.Check(LocateGame(pcNoSfoRoot, loc) && loc.ok && loc.pc_layout && loc.sfo_path.empty(),
                L"LocateGame PC: sem PARAM.SFO ainda localiza", loc.problem);
        R.Check(loc.warning.empty() && loc.title == L"God of War III", L"LocateGame PC: sem aviso e titulo padrao", loc.warning);
    }
    {
        GameLocation loc;
        R.Check(!LocateGame(util::Join(temp, L"nao-existe"), loc) && Contains(loc.problem, L"não encontrada"), L"LocateGame: pasta inexistente tem mensagem clara", loc.problem);
    }

    // --- runtime status + AppState::CanPlay ---------------------------------------------
    {
        std::wstring proj = util::Join(temp, L"proj");
        std::wstring exe = util::Join(proj, L"build\\runtime\\Gow3Recomp.exe");
        WriteBytes(exe, { 0x4D, 0x5A, 0, 0 });
        WriteAscii(util::Join(proj, L"work\\recomp\\ppu_recomp.h"), "// header\n");
        WriteAscii(util::Join(proj, L"work\\recomp\\ppu_recomp_000_p00.cpp"), "// chunk\n");
        WriteAscii(util::Join(proj, L"work\\lift-state.ini"),
                   "version=1\nelf=game/PC/data/EBOOT.ELF\nelf_sha256=" + util::WideToUtf8(stdSha) +
                   "\nppu_hash=19724fde16a5b111b7b4d2a065f5dccaf8e01962\npatches=1\nppu_chunks=1\nspu_images=0\nfinished_utc=2026-12-31T12:00:00Z\nelapsed_seconds=42\n");

        RuntimeStatus st = QueryRuntimeStatus(proj, stdSha);
        R.Check(st.runtime_exe && st.lift_header && st.ppu_sources == 1, L"QueryRuntimeStatus: exe, header e 1 fonte PPU");
        R.Check(st.lift.present && st.lift.ppu_chunks == 1 && st.lift.elapsed_seconds == 42, L"QueryRuntimeStatus: lift-state.ini lido");
        R.Check(st.lift.patches == 1 && st.lift.ppu_hash == L"19724fde16a5b111b7b4d2a065f5dccaf8e01962",
                L"QueryRuntimeStatus: ppu_hash/patches do lift-state.ini lidos");
        R.Check(st.lift_matches, L"QueryRuntimeStatus: hash do lift confere");
        R.Check(!QueryRuntimeStatus(proj, L"0000").lift_matches, L"QueryRuntimeStatus: hash diferente nao confere");

        AppState app;
        app.root = proj;
        app.ini_path = util::Join(proj, L"launcher.ini");
        app.logs_dir = util::Join(proj, L"work\\logs");
        app.shader_cache_dir = sopt::CacheDir(proj);
        app.shader_state_path = sopt::StatePath(proj);
        app.shader_opt_log = util::Join(proj, L"work\\logs\\shader-optimize.log");
        app.settings.game_dir = stdRoot;
        app.settings.width = 1280;
        app.settings.height = 720;
        app.Refresh();
        std::wstring why;
        R.Check(app.loc.ok && app.CanPlay(&why), L"AppState: pronto para jogar com jogo + lift + runtime", why);

        app.settings.game_dir = pcRoot;
        app.Refresh();
        R.Check(app.loc.ok && app.loc.pc_layout && app.CanPlay(&why), L"AppState: layout PC jogavel", why);
        app.settings.game_dir = stdRoot;
        app.Refresh();

        app.SetFps(144);
        R.Check(app.settings.fps == 144 && LoadSettings(app.ini_path, proj).fps == 144, L"AppState: SetFps grava fps=144");
        app.SetFps(500);
        R.Check(app.settings.fps == 144, L"AppState: SetFps ignora valor fora de 60..240");
        std::wstring optErr;
        int clr = app.ClearShaderCache(optErr);
        R.Check(clr == 0 && optErr.empty(), L"AppState: ClearShaderCache em cache vazio = 0", optErr);
        {
            R.Check(app.settings.precompile == 1 && app.NeedsShaderPrecompile(),
                    L"AppState: precompile=1 padrao e pendente sem estado");
            sopt::State st;
            st.present = true; st.ok = true; st.status = L"ok"; st.elf_sha256 = stdSha;
            sopt::SaveState(app.shader_state_path, st);
            app.Refresh();
            R.Check(app.ShaderOptimizeReady() && !app.NeedsShaderPrecompile(),
                    L"AppState: precompile nao repete com estado ok do ELF atual");
            app.settings.precompile = 0;
            R.Check(!app.NeedsShaderPrecompile(), L"AppState: precompile desligado nao compila antes de jogar");
            app.settings.precompile = 1;
            app.settings.shader_cache = 0;
            R.Check(!app.NeedsShaderPrecompile(), L"AppState: precompile exige cache persistente ligado");
            app.settings.shader_cache = 1;
            sopt::State bad; bad.present = true; bad.ok = false; bad.status = L"error"; bad.elf_sha256 = stdSha;
            sopt::SaveState(app.shader_state_path, bad);
            app.Refresh();
            R.Check(!app.ShaderOptimizeReady() && app.NeedsShaderPrecompile(),
                    L"AppState: estado com erro volta a pedir compilacao antes de jogar");
            app.ClearShaderCache(optErr);
        }

        app.settings.elf_override = util::Join(ps4Root, L"PS3_GAME\\USRDIR\\EBOOT.ELF");
        app.Refresh();
        R.Check(!app.CanPlay(&why) && !why.empty(), L"AppState: override PS4 impede jogar", why);
        R.Check(app.Preconditions(&why) == false && (Contains(why, L"PS4") || Contains(why, L"x86-64") || Contains(why, L"PNG") || Contains(why, L"não serve")),
                L"AppState: motivo do override invalido", why);

        app.settings.elf_override.clear();
        WriteAscii(util::Join(proj, L"work\\lift-state.ini"),
                   "version=1\nelf_sha256=ffff\nppu_chunks=1\nspu_images=0\n");
        app.Refresh();
        R.Check(!app.CanPlay(&why) && Contains(why, L"SHA-256"), L"AppState: lift de outro ELF impede jogar", why);

        std::wstring runErr;
        R.Check(!app.LaunchRuntime(runErr) && !runErr.empty(), L"AppState: LaunchRuntime recusa com pre-condicao falha", runErr);
        std::wstring shaderErr;
        R.Check(!app.StartShaderOptimize(shaderErr) && !shaderErr.empty(),
                L"AppState: StartShaderOptimize recusa com pre-condicao falha", shaderErr);
    }

    // --- log tail ------------------------------------------------------------------
    {
        std::wstring log = util::Join(temp, L"tail.log");
        std::string text;
        for (int i = 1; i <= 200; ++i) text += "line " + std::to_string(i) + "\r\n";
        text += "ação concluída\r\n";
        WriteAscii(log, text);
        std::wstring tail = util::ReadTailText(log, 3);
        R.Check(Contains(tail, L"ação concluída"), L"ReadTailText: UTF-8 preservado", tail);
        R.Check(Contains(tail, L"line 200") && !Contains(tail, L"line 197"), L"ReadTailText: somente as ultimas linhas", tail);
    }

    // --- embedded music ---------------------------------------------------------------
    {
        size_t emb_size = music::EmbeddedSize();
        R.Check(music::HasEmbedded() && emb_size > 1000000, L"music: faixa embutida presente no EXE");
        std::wstring emb = music::EmbeddedPath();
        R.Check(!emb.empty() && util::FileExists(emb) && util::FileSize(emb) == emb_size,
                L"music: faixa embutida extraida para arquivo temporario", emb);
        music::Shutdown();
        R.Check(emb.empty() || !util::FileExists(emb), L"music: arquivo temporario removido no Shutdown");
    }

    // --- embedded hero art -------------------------------------------------------------
    {
        const void* data = nullptr;
        size_t sz = 0;
        bool ok = res::Find(res::kHeroId, &data, &sz) && sz == res::Size(res::kHeroId) && sz > 100000;
        bool jpeg = ok && ((const unsigned char*)data)[0] == 0xFF && ((const unsigned char*)data)[1] == 0xD8;
        R.Check(ok && jpeg, L"res: arte de fundo (hero.jpg) embutida no EXE");
    }

    // --- self-update (RCDATA 103 + update-state.ini / result.ini) -----------------------
    {
        R.Check(upd::CompareVersions(L"0.2.1", L"0.2.2") < 0, L"upd: 0.2.1 < 0.2.2");
        R.Check(upd::CompareVersions(L"v0.2.2", L"0.2.2") == 0, L"upd: prefixo v ignorado");
        R.Check(upd::CompareVersions(L"0.2.10", L"0.2.2") > 0, L"upd: 0.2.10 > 0.2.2 (comparacao numerica)");
        R.Check(upd::CompareVersions(L"1.0", L"1.0.0") == 0, L"upd: 1.0 == 1.0.0");
        R.Check(upd::CompareVersions(upd::CurrentVersion(), L"0.2.2") > 0, L"upd: versao atual > 0.2.2");

        std::wstring st = util::Join(temp, L"upd\\update-state.ini");
        WriteAscii(st,
            "status=ok\r\ntag=v9.9.9\r\nlatest=9.9.9\r\nname=gow3-recomp v9.9.9\r\n"
            "url=https://github.com/paulocesarjesus2016-crypto/GOD-OF-WAR-3-RECOMP/releases/tag/v9.9.9\r\n"
            "asset_exe=https://example.invalid/Gow3Launcher.exe\r\n"
            "asset_sums=https://example.invalid/SHA256SUMS.txt\r\n"
            "checked_utc=2027-01-01T12:00:00Z\r\n");
        upd::Info info = upd::LoadInfo(st);
        R.Check(info.ok && info.HasUpdate() && info.latest == L"9.9.9" && info.tag == L"v9.9.9",
                L"upd: estado ok com versao mais nova marca atualizacao");
        R.Check(!info.asset_exe.empty() && !info.asset_sums.empty() && info.checked_utc == L"2027-01-01T12:00:00Z",
                L"upd: assets e checked_utc lidos");

        std::wstring stSame = util::Join(temp, L"upd\\same.ini");
        WriteAscii(stSame, "status=ok\r\ntag=v" + util::WideToUtf8(upd::CurrentVersion()) +
                           "\r\nlatest=" + util::WideToUtf8(upd::CurrentVersion()) + "\r\n");
        upd::Info same = upd::LoadInfo(stSame);
        R.Check(same.ok && !same.HasUpdate(), L"upd: versao igual a instalada nao marca atualizacao");

        std::wstring stErr = util::Join(temp, L"upd\\error.ini");
        WriteAscii(stErr, "status=error\r\nerror=rate limit\r\n");
        upd::Info bad = upd::LoadInfo(stErr);
        R.Check(!bad.ok && !bad.HasUpdate() && bad.error == L"rate limit", L"upd: estado de erro nao marca atualizacao", bad.error);

        std::wstring dl = util::Join(temp, L"upd\\result.ini");
        WriteAscii(dl, "status=ok\r\nexe=C:\\temp\\Gow3Launcher.exe\r\nsha256=abc\r\nsize=123\r\n");
        upd::DownloadResult dr = upd::LoadDownloadResult(util::Join(temp, L"upd"));
        R.Check(dr.ok && dr.size == 123 && dr.sha256 == L"abc" && !dr.exe.empty(), L"upd: resultado do download lido");

        WriteAscii(dl, "status=error\r\nerror=SHA-256 nao confere\r\n");
        upd::DownloadResult drBad = upd::LoadDownloadResult(util::Join(temp, L"upd"));
        R.Check(!drBad.ok && drBad.error == L"SHA-256 nao confere", L"upd: erro de download lido", drBad.error);

        bool emb = false;
        std::wstring sc = upd::ExtractScript(util::Join(temp, L"proj"), emb);
        std::string body;
        bool hasBody = !sc.empty() && util::ReadFileText(sc, body) &&
                       body.find("-Apply") != std::string::npos &&
                       body.find("SHA256SUMS.txt") != std::string::npos &&
                       body.find("-SelfDelete") != std::string::npos;
        R.Check(emb && hasBody, L"upd: script de atualizacao embutido (RCDATA 103) extraido");
        if (!sc.empty()) DeleteFileW(sc.c_str());
        R.Check(sc.empty() || !util::FileExists(sc), L"upd: copia temporaria do script removida");

        const void* ud = nullptr;
        size_t us = 0;
        R.Check(res::Find(res::kUpdateScriptId, &ud, &us) && us > 1000, L"res: script de atualizacao embutido no EXE");
    }

    // --- shader/pipeline optimization helpers (shaderopt.cpp) ---------------------------
    {
        R.Check(sopt::CacheDir(L"C:\\proj") == L"C:\\proj\\work\\shadercache", L"sopt: CacheDir em work\\shadercache");
        R.Check(sopt::StatePath(L"C:\\proj") == L"C:\\proj\\work\\shader-opt-state.ini", L"sopt: StatePath em work\\shader-opt-state.ini");

        std::wstring cacheDir = sopt::CacheDir(temp);
        R.Check(sopt::EnsureCacheDir(cacheDir) && util::DirExists(cacheDir), L"sopt: EnsureCacheDir cria a pasta");
        R.Check(sopt::ScanCache(cacheDir).files == 0, L"sopt: cache vazio = 0 arquivos");

        WriteBytes(util::Join(cacheDir, L"V_0123456789abcdef_120.bin"), std::vector<uint8_t>(100, 0x56));
        WriteBytes(util::Join(cacheDir, L"P_fedcba9876543210_240.bin"), std::vector<uint8_t>(250, 0x50));
        WriteAscii(util::Join(cacheDir, L"readme.txt"), "nao e shader");
        WriteAscii(util::Join(cacheDir, L"V_.bin"), "curto demais");
        sopt::CacheStats cs = sopt::ScanCache(cacheDir);
        R.Check(cs.files == 2 && cs.vs == 1 && cs.ps == 1 && cs.bytes == 350, L"sopt: ScanCache conta V_/P_*.bin e bytes");
        R.Check(sopt::FormatBytes(512) == L"512 B", L"sopt: FormatBytes bytes");
        R.Check(sopt::FormatBytes(2048) == L"2.0 KB", L"sopt: FormatBytes KB");
        R.Check(sopt::FormatBytes(5ull * 1024 * 1024) == L"5.0 MB", L"sopt: FormatBytes MB");
        std::wstring summ = sopt::SummaryText(cs);
        R.Check(Contains(summ, L"2 shader") && Contains(summ, L"V 1") && Contains(summ, L"P 1"), L"sopt: SummaryText", summ);

        std::wstring stp = sopt::StatePath(temp);
        sopt::State st;
        st.present = true;
        st.ok = true;
        st.status = L"ok";
        st.started_utc = L"2027-01-01T12:00:00Z";
        st.done_utc = L"2027-01-01T12:01:00Z";
        st.elf_sha256 = L"ABCDEF0123456789";
        st.elf_path = L"game\\PS3_GAME\\USRDIR\\EBOOT.ELF";
        st.seconds = 60;
        st.elapsed = 61;
        st.frames = 3600;
        st.cache = cs;
        R.Check(sopt::SaveState(stp, st), L"sopt: SaveState grava shader-opt-state.ini");
        sopt::State ld = sopt::LoadState(stp);
        R.Check(ld.present && ld.ok && !ld.running && ld.status == L"ok", L"sopt: LoadState status");
        R.Check(ld.elf_sha256 == st.elf_sha256 && ld.elapsed == 61 && ld.frames == 3600 && ld.seconds == 60,
                L"sopt: LoadState campos do aquecimento");
        R.Check(ld.cache.files == 2 && ld.cache.vs == 1 && ld.cache.ps == 1 && ld.cache.bytes == 350,
                L"sopt: LoadState estatisticas do cache");
        R.Check(ld.ReadyFor(L"abcdef0123456789"), L"sopt: ReadyFor aceita o mesmo ELF (case-insensitive)");
        R.Check(!ld.ReadyFor(L"outro"), L"sopt: ReadyFor recusa outro ELF");
        R.Check(!ld.ReadyFor(L""), L"sopt: ReadyFor recusa hash vazio");
        st.ok = false;
        st.status = L"error";
        st.error = L"runtime saiu antes";
        R.Check(sopt::SaveState(stp, st) && !sopt::LoadState(stp).ReadyFor(L"abcdef0123456789"), L"sopt: estado com erro nao fica pronto");
        R.Check(sopt::LoadState(stp).error == L"runtime saiu antes", L"sopt: LoadState preserva a mensagem de erro");

        std::wstring log = util::Join(temp, L"logs\\shader-optimize.log");
        WriteAscii(log, "[boot] shader cache: work\\shadercache\\r\\n[rsx] D3D12 backend init OK\\r\\n[warmup] complete seconds=61 frames=3599\\r\\n[quit] requested (warm-up complete)\\r\\n");
        int psec = 0, pfr = 0;
        R.Check(sopt::ParseWarmupComplete(log, psec, pfr) && psec == 61 && pfr == 3599, L"sopt: ParseWarmupComplete le seconds/frames");
        WriteAscii(log, "[boot] sem marcador\\r\\n[rsx] D3D12 backend init FAILED\\r\\n");
        R.Check(!sopt::ParseWarmupComplete(log, psec, pfr), L"sopt: ParseWarmupComplete sem marcador = false");
        R.Check(!sopt::ParseWarmupComplete(util::Join(temp, L"logs\\nao-existe.log"), psec, pfr), L"sopt: ParseWarmupComplete log ausente = false");

        int removed = sopt::ClearCache(cacheDir);
        R.Check(removed == 2 && sopt::ScanCache(cacheDir).files == 0 && util::FileExists(util::Join(cacheDir, L"readme.txt")),
                L"sopt: ClearCache remove so V_/P_*.bin");
        R.Check(sopt::DeleteState(stp) && !util::FileExists(stp), L"sopt: DeleteState apaga o estado");
    }

    // --- report + cleanup ------------------------------------------------------------
    std::wstring report = report_path.empty()
        ? util::Join(util::GetEnvVar(L"TEMP"), L"gow3-launcher-selftest.txt")
        : report_path;
    std::wstring summary = util::Format(L"\nResumo: %d passaram, %d falharam\n", R.passed, R.failed);
    std::wstring full = L"gow3-recomp launcher -- self-test\n" + R.lines + summary;
    util::WriteFileText(report, util::WideToUtf8(full));
    DeleteTree(temp);

    // Also echo to an attached console (self-test is usually run from a terminal).
    HANDLE hOut = INVALID_HANDLE_VALUE;
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        hOut = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    }
    if (hOut != INVALID_HANDLE_VALUE) {
        std::string utf8 = "\r\n" + util::WideToUtf8(full);
        DWORD wr = 0;
        WriteFile(hOut, utf8.data(), (DWORD)utf8.size(), &wr, nullptr);
        CloseHandle(hOut);
        FreeConsole();
    } else if (!report_path.empty()) {
        // No console: nothing else to do, the report file has the details.
    }
    return R.failed == 0 ? 0 : 1;
}
