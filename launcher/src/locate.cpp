#include "locate.h"
#include "settings.h"
#include <algorithm>
#include <deque>

namespace {

enum class HeadKind { Invalid, Ps3Ppu, Self, Other };

HeadKind ClassifyHeader(const uint8_t* h, size_t n, std::wstring& why)
{
    why.clear();
    if (n >= 4 && h[0] == 'S' && h[1] == 'C' && h[2] == 'E' && h[3] == 0) {
        why = L"o arquivo está protegido (assinatura SCE), não é um ELF legível";
        return HeadKind::Self;
    }
    if (n < 64 || !(h[0] == 0x7F && h[1] == 'E' && h[2] == 'L' && h[3] == 'F')) {
        why = L"o arquivo não é um ELF (magic ausente)";
        return HeadKind::Invalid;
    }
    const uint8_t cls = h[4];
    const uint8_t data = h[5];
    const uint16_t machine = (data == 2) ? (uint16_t)((h[18] << 8) | h[19]) : (uint16_t)(h[18] | (h[19] << 8));
    if (cls == 2 && data == 2 && machine == 0x15) {
        return HeadKind::Ps3Ppu;   // ELF64, big-endian, EM_PPC64 (PS3 PPU)
    }
    if (cls == 2 && data == 1 && machine == 0x3E) {
        why = L"ELF x86-64 (PS4) — provavelmente o remaster God of War III Remastered, não a versão original";
    } else {
        why = util::Format(L"ELF não é compatível com o jogo (classe=%u, dados=%s, máquina=0x%X)",
                           (unsigned)cls, data == 2 ? L"big-endian" : (data == 1 ? L"little-endian" : L"?"),
                           (unsigned)machine);
    }
    return HeadKind::Other;
}

bool IsSkippedDirName(const std::wstring& name)
{
    static const wchar_t* kSkip[] = {
        L"work", L"build", L"sdk", L".venv", L".git", L"scripts", L"tools", L"docs",
        L"logs", L"node_modules", L"__pycache__", L"ps3_update", L"ps3_cache",
    };
    for (const wchar_t* s : kSkip) {
        if (util::EqualsNoCase(name, s)) return true;
    }
    return false;
}

int CandidateScore(const std::wstring& p)
{
    int score = 0;
    std::wstring dir = util::Parent(p);
    if (util::EqualsNoCase(util::FileName(dir), L"data")) return 0;   // PC layout
    bool usrdir = util::EqualsNoCase(util::FileName(dir), L"USRDIR");
    if (!usrdir) score += 2;
    std::wstring content = usrdir ? util::Parent(dir) : dir;
    bool ps3game = util::EqualsNoCase(util::FileName(content), L"PS3_GAME") ||
                   util::DirExists(util::Join(content, L"PS3_GAME"));
    if (!ps3game) score += 1;
    return score;
}

void AddUnique(std::vector<std::wstring>& v, const std::wstring& p)
{
    std::wstring full = util::FullPath(p);
    for (const auto& e : v) {
        if (util::EqualsNoCase(e, full)) return;
    }
    v.push_back(full);
}

// Breadth-first walk below base: shallowest EBOOT.* first, then by layout score.
void CollectCandidates(const std::wstring& base, std::vector<std::wstring>& elfCands, std::vector<std::wstring>& binCands)
{
    struct Node { std::wstring dir; int depth; };
    std::deque<Node> q;
    q.push_back({ base, 0 });
    while (!q.empty()) {
        Node node = q.front();
        q.pop_front();
        if (node.depth > 4) continue;

        std::wstring e = util::Join(node.dir, L"EBOOT.ELF");
        std::wstring b = util::Join(node.dir, L"EBOOT.BIN");
        if (util::FileExists(e)) AddUnique(elfCands, e);
        if (util::FileExists(b)) AddUnique(binCands, b);
        if (node.depth == 4) continue;

        std::vector<std::wstring> subs;
        WIN32_FIND_DATAW fd{};
        HANDLE hf = FindFirstFileW(util::Join(node.dir, L"*").c_str(), &fd);
        if (hf != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
                if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
                if (IsSkippedDirName(fd.cFileName)) continue;
                subs.emplace_back(fd.cFileName);
            } while (FindNextFileW(hf, &fd));
            FindClose(hf);
        }
        std::sort(subs.begin(), subs.end());
        for (const auto& s : subs) q.push_back({ util::Join(node.dir, s), node.depth + 1 });
    }
    std::stable_sort(elfCands.begin(), elfCands.end(), [](const std::wstring& a, const std::wstring& b) {
        return CandidateScore(a) < CandidateScore(b);
    });
    std::stable_sort(binCands.begin(), binCands.end(), [](const std::wstring& a, const std::wstring& b) {
        return CandidateScore(a) < CandidateScore(b);
    });
}

void AppendWarning(std::wstring& warn, const std::wstring& msg)
{
    if (msg.empty()) return;
    if (!warn.empty()) warn += L" ";
    warn += msg;
}

// Fills layout + metadata fields from the chosen executable path.
void FillLayoutAndSfo(const std::wstring& chosenPath, GameLocation& out)
{
    std::wstring exeDir = util::Parent(chosenPath);
    bool isData = util::EqualsNoCase(util::FileName(exeDir), L"data");

    // PC layout: <root>\data\EBOOT.ELF (+ .PSARC/CINEMATICS/SOUNDS) and
    // <root>\saves\. Metadata file is optional (data\PARAM.SFO or root\PARAM.SFO).
    if (isData) {
        out.pc_layout = true;
        out.usrdir = exeDir;
        out.data_dir = exeDir;
        out.vfs_root = util::Parent(exeDir);
        out.saves_dir = util::Join(out.vfs_root, L"saves");
        out.ps3_game_dir.clear();
        out.standard_layout = false;
        const std::wstring sfoCandidates[] = {
            util::Join(exeDir, L"PARAM.SFO"),
            util::Join(out.vfs_root, L"PARAM.SFO"),
        };
        for (const auto& c : sfoCandidates) {
            if (util::FileExists(c)) { out.sfo_path = c; break; }
        }
        if (!out.sfo_path.empty()) {
            SfoInfo info;
            LoadSfo(out.sfo_path, info);   // fills info.error when invalid
            out.sfo = info;
        }
        out.title = (out.sfo.valid && !out.sfo.title.empty()) ? out.sfo.title : L"God of War III";
        out.title_id = out.sfo.valid ? out.sfo.title_id : L"";
        out.known_title = out.sfo.valid && IsKnownGotTitleId(out.title_id, &out.region);
        if (!out.sfo_path.empty() && !out.sfo.valid) {
            AppendWarning(out.warning, L"Arquivo de identificação do jogo inválido (" + util::Utf8ToWide(out.sfo.error) +
                                       L") — usando os padrões do port.");
        }
        return;
    }

    bool isUsrdir = util::EqualsNoCase(util::FileName(exeDir), L"USRDIR");
    std::wstring contentDir = isUsrdir ? util::Parent(exeDir) : exeDir;

    std::wstring ps3GameDir;
    if (util::EqualsNoCase(util::FileName(contentDir), L"PS3_GAME")) ps3GameDir = contentDir;
    else if (util::DirExists(util::Join(contentDir, L"PS3_GAME"))) ps3GameDir = util::Join(contentDir, L"PS3_GAME");
    else ps3GameDir = contentDir;

    out.usrdir = exeDir;
    out.ps3_game_dir = ps3GameDir;
    out.standard_layout = util::EqualsNoCase(util::FileName(ps3GameDir), L"PS3_GAME");
    out.vfs_root = out.standard_layout ? util::Parent(ps3GameDir) : util::Parent(contentDir);

    const std::wstring sfoCandidates[] = {
        util::Join(ps3GameDir, L"PARAM.SFO"),
        util::Join(contentDir, L"PARAM.SFO"),
        util::Join(exeDir, L"PARAM.SFO"),
        util::Join(out.vfs_root, L"PS3_GAME\\PARAM.SFO"),
    };
    for (const auto& c : sfoCandidates) {
        if (util::FileExists(c)) { out.sfo_path = c; break; }
    }
    if (!out.sfo_path.empty()) {
        SfoInfo info;
        LoadSfo(out.sfo_path, info);   // fills info.error when invalid
        out.sfo = info;
    }
    out.title = (out.sfo.valid && !out.sfo.title.empty()) ? out.sfo.title : L"God of War III";
    out.title_id = out.sfo.valid ? out.sfo.title_id : L"";
    out.known_title = out.sfo.valid && IsKnownGotTitleId(out.title_id, &out.region);

    if (!out.standard_layout) {
        AppendWarning(out.warning, L"Layout alternativo detectado (sem a pasta data\\): o padrão PC é <pasta>\\data\\EBOOT.ELF + <pasta>\\saves\\; o runtime também aceita este layout.");
    }
    if (out.sfo_path.empty()) {
        AppendWarning(out.warning, L"Arquivo de identificação do jogo ausente — usando os padrões do port.");
    } else if (!out.sfo.valid) {
        AppendWarning(out.warning, L"Arquivo de identificação do jogo inválido (" + util::Utf8ToWide(out.sfo.error) + L") — usando os padrões do port.");
    } else if (!out.title_id.empty() && !out.known_title) {
        AppendWarning(out.warning, util::Format(L"Versão do jogo não reconhecida (%s) — confira se os arquivos são de God of War III.", out.title_id.c_str()));
    }
}

int CountGlob(const std::wstring& dir, const wchar_t* pattern)
{
    WIN32_FIND_DATAW fd{};
    HANDLE hf = FindFirstFileW(util::Join(dir, pattern).c_str(), &fd);
    if (hf == INVALID_HANDLE_VALUE) return 0;
    int n = 0;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) ++n;
    } while (FindNextFileW(hf, &fd));
    FindClose(hf);
    return n;
}

}  // namespace

bool LocateGame(const std::wstring& input, GameLocation& out)
{
    out = GameLocation{};
    out.input = input;
    if (input.empty() || (!util::DirExists(input) && !util::FileExists(input))) {
        out.problem = util::Format(L"Pasta do jogo não encontrada: %s", input.empty() ? L"(não definida)" : input.c_str());
        return false;
    }

    std::vector<std::wstring> elfCands, binCands;
    std::wstring explicitElf;       // user picked an .elf file directly
    std::wstring baseDir;

    if (util::FileExists(input)) {
        std::wstring full = util::FullPath(input);
        std::wstring name = util::FileName(full);
        std::wstring low = util::Lower(name);
        if (low.size() >= 4 && low.compare(low.size() - 4, 4, L".elf") == 0) {
            explicitElf = full;
        } else if (low == L"eboot.bin" || (low.size() >= 4 && low.compare(low.size() - 4, 4, L".bin") == 0)) {
            AddUnique(binCands, full);
        } else if (low == L"param.sfo" || low == L"ps3_disc.sfb") {
            // base = parent folder, discovery below
        } else {
            out.problem = util::Format(L"Arquivo não reconhecido: %s (esperado EBOOT.ELF, EBOOT.BIN, arquivo de metadados ou *.elf)", full.c_str());
            return false;
        }
        baseDir = util::Parent(full);
    } else {
        baseDir = util::FullPath(input);
    }

    if (explicitElf.empty()) {
        CollectCandidates(baseDir, elfCands, binCands);
    }

    uint8_t hdr[64]{};
    size_t got = 0;
    std::wstring chosenElf;          // usable decrypted ELF
    std::wstring chosenBinSelf;      // SELF that needs decryption
    std::wstring firstElfFail, firstBinFail;
    std::wstring failPath;

    // 1. Explicit ELF picked by the user.
    if (!explicitElf.empty()) {
        std::wstring why;
        HeadKind k = HeadKind::Invalid;
        if (util::ReadFileHead(explicitElf, hdr, sizeof(hdr), got)) k = ClassifyHeader(hdr, got, why);
        else why = L"não foi possível ler o arquivo";
        if (k == HeadKind::Ps3Ppu) {
            chosenElf = explicitElf;
        } else {
            out.problem = util::Format(L"O ELF escolhido não serve para o jogo: %s", why.c_str());
            out.elf_path = explicitElf;
            return false;
        }
    }

    // 2. EBOOT.ELF candidates.
    if (chosenElf.empty()) {
        for (const auto& c : elfCands) {
            std::wstring why;
            HeadKind k = HeadKind::Invalid;
            if (util::ReadFileHead(c, hdr, sizeof(hdr), got)) k = ClassifyHeader(hdr, got, why);
            else why = L"não foi possível ler o arquivo";
            if (k == HeadKind::Ps3Ppu) { chosenElf = c; break; }
            if (firstElfFail.empty()) { firstElfFail = why; failPath = c; }
        }
    }

    // 3. EBOOT.BIN candidates: an already-decrypted ELF under the .BIN name is
    //    usable; a SELF needs decryption.
    if (chosenElf.empty()) {
        for (const auto& c : binCands) {
            std::wstring why;
            HeadKind k = HeadKind::Invalid;
            if (util::ReadFileHead(c, hdr, sizeof(hdr), got)) k = ClassifyHeader(hdr, got, why);
            else why = L"não foi possível ler o arquivo";
            if (k == HeadKind::Ps3Ppu) { chosenElf = c; out.bin_path = c; break; }
            if (k == HeadKind::Self) { if (chosenBinSelf.empty()) chosenBinSelf = c; }
            else if (firstBinFail.empty()) { firstBinFail = why; }
        }
    }
    // Record the BIN path when one was found, regardless of which one won.
    if (out.bin_path.empty() && !binCands.empty()) {
        for (const auto& c : binCands) {
            std::wstring why;
            HeadKind k = HeadKind::Invalid;
            if (util::ReadFileHead(c, hdr, sizeof(hdr), got)) k = ClassifyHeader(hdr, got, why);
            if (k == HeadKind::Self || k == HeadKind::Ps3Ppu) { out.bin_path = c; break; }
        }
    }

    if (!chosenElf.empty()) {
        out.ok = true;
        out.elf_path = chosenElf;
        FillLayoutAndSfo(out.elf_path, out);
        out.sha256 = util::Sha256File(out.elf_path);
        return true;
    }

    if (!chosenBinSelf.empty()) {
        out.ok = false;
        out.needs_decrypt = true;
        out.bin_path = chosenBinSelf;
        out.problem = L"EBOOT.BIN protegido. Use a decriptação com o seu arquivo de chaves (Mods / Dublagem) ou coloque o EBOOT.ELF em data\\.";
        FillLayoutAndSfo(out.bin_path, out);
        return false;
    }

    if (!firstElfFail.empty()) {
        out.ok = false;
        out.problem = util::Format(L"%s não serve: %s", util::FileName(failPath).c_str(), firstElfFail.c_str());
        out.elf_path = failPath;
        return false;
    }
    if (!firstBinFail.empty()) {
        out.ok = false;
        out.problem = util::Format(L"EBOOT.BIN inválido: %s", firstBinFail.c_str());
        return false;
    }
    out.ok = false;
    out.problem = util::Format(L"Nenhum EBOOT.ELF ou EBOOT.BIN encontrado em \"%s\". Coloque os arquivos do jogo em game\\data\\ (game\\data\\EBOOT.ELF + conteúdo) ou selecione a pasta do jogo.", baseDir.c_str());
    return false;
}

RuntimeStatus QueryRuntimeStatus(const std::wstring& root, const std::wstring& elf_sha256)
{
    RuntimeStatus s;
    s.runtime_exe_path = util::Join(root, L"build\\runtime\\Gow3Recomp.exe");
    s.runtime_exe = util::FileExists(s.runtime_exe_path);
    if (s.runtime_exe) {
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExW(s.runtime_exe_path.c_str(), GetFileExInfoStandard, &fad)) {
            s.runtime_exe_time = util::FormatFileTime(fad.ftLastWriteTime);
            s.runtime_exe_size = ((uint64_t)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
        }
    }

    std::wstring recomp = util::Join(root, L"work\\recomp");
    s.lift_header = util::FileExists(util::Join(recomp, L"ppu_recomp.h"));
    s.ppu_sources = CountGlob(recomp, L"ppu_recomp_*.cpp") + CountGlob(recomp, L"ppu_recomp_*.c");
    if (util::FileExists(util::Join(recomp, L"ppu_recomp.c"))) s.ppu_sources += 1;

    std::map<std::wstring, std::wstring> kv;
    if (LoadKeyValues(util::Join(root, L"work\\lift-state.ini"), kv)) {
        s.lift.present = true;
        auto get = [&](const wchar_t* k) -> std::wstring {
            auto it = kv.find(k);
            return it == kv.end() ? std::wstring() : it->second;
        };
        s.lift.elf = get(L"elf");
        s.lift.elf_sha256 = util::Lower(get(L"elf_sha256"));
        s.lift.ppu_hash = get(L"ppu_hash");
        s.lift.patches = _wtoi(get(L"patches").c_str());
        s.lift.finished_utc = get(L"finished_utc");
        s.lift.ppu_chunks = _wtoi(get(L"ppu_chunks").c_str());
        s.lift.spu_images = _wtoi(get(L"spu_images").c_str());
        s.lift.elapsed_seconds = _wtoi(get(L"elapsed_seconds").c_str());
        s.lift_matches = !s.lift.elf_sha256.empty() && !elf_sha256.empty() &&
                         util::EqualsNoCase(s.lift.elf_sha256, elf_sha256);
    }
    return s;
}
