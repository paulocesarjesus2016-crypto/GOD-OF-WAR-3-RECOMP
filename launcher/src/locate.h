#pragma once
#include <string>
#include <vector>
#include "sfo.h"
#include "util.h"

// Result of looking for a God of War III game folder / file.
struct GameLocation {
    bool ok = false;             // a playable ELF is ready to lift / run
    bool needs_decrypt = false;  // a protected EBOOT.BIN was found but no usable ELF
    std::wstring problem;        // why !ok (pt-BR, user facing) -- empty when ok
    std::wstring warning;        // non-fatal caveat (layout, metadata, ...)
    std::wstring input;          // original input path
    std::wstring elf_path;       // usable ELF (EBOOT.ELF or ELF-named .BIN)
    std::wstring bin_path;       // EBOOT.BIN found (protected or already-ELF)
    std::wstring usrdir;         // folder holding the executable
    std::wstring ps3_game_dir;   // legacy layout: folder that plays the PS3_GAME role
    std::wstring vfs_root;       // folder to hand to the runtime (parent of data\ or legacy root)
    bool pc_layout = false;      // PC layout: <root>/data/EBOOT.ELF + <root>/saves
    std::wstring data_dir;       // PC layout: <root>/data
    std::wstring saves_dir;      // PC layout: <root>/saves
    std::wstring sfo_path;
    SfoInfo sfo;
    std::wstring title;          // SFO TITLE or "God of War III"
    std::wstring title_id;
    std::wstring region;         // known region description, if known
    bool known_title = false;
    bool standard_layout = false; // legacy PS3_GAME\USRDIR layout
    std::wstring sha256;         // of elf_path, lowercase hex
};

// Looks for EBOOT.ELF / EBOOT.BIN below `input` (a folder or a file):
// PC layout (<root>\data\EBOOT.ELF) and legacy layouts are both accepted.
bool LocateGame(const std::wstring& input, GameLocation& out);

// State written by scripts\lift.ps1 in work\lift-state.ini.
struct LiftState {
    bool present = false;
    std::wstring elf;
    std::wstring elf_sha256;
    std::wstring ppu_hash;
    int patches = 0;             // 1 when lifted with the verified instruction patch set
    std::wstring finished_utc;
    int ppu_chunks = 0;
    int spu_images = 0;
    int elapsed_seconds = 0;
};

struct RuntimeStatus {
    bool runtime_exe = false;
    std::wstring runtime_exe_path;
    std::wstring runtime_exe_time;
    uint64_t runtime_exe_size = 0;
    bool lift_header = false;     // work\recomp\ppu_recomp.h
    int ppu_sources = 0;          // lifted .cpp/.c files beside the header
    LiftState lift;               // work\lift-state.ini
    bool lift_matches = false;    // lift-state's ELF hash equals the located ELF
};

RuntimeStatus QueryRuntimeStatus(const std::wstring& root, const std::wstring& elf_sha256);
