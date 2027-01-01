#pragma once
#include <string>
#include <vector>
#include "sfo.h"
#include "util.h"

// Result of looking for a God of War III (PS3) dump in a folder / file.
struct GameLocation {
    bool ok = false;             // a decrypted PS3 PPU ELF is ready to lift / run
    bool needs_decrypt = false;  // an EBOOT.BIN SELF was found but no usable ELF
    std::wstring problem;        // why !ok (pt-BR, user facing) -- empty when ok
    std::wstring warning;        // non-fatal caveat (unknown TITLE_ID, layout, ...)
    std::wstring input;          // original input path
    std::wstring elf_path;       // usable decrypted ELF (EBOOT.ELF or ELF-named .BIN)
    std::wstring bin_path;       // EBOOT.BIN found (SELF or already-ELF)
    std::wstring usrdir;         // folder holding the executable
    std::wstring ps3_game_dir;   // folder that plays the PS3_GAME role
    std::wstring vfs_root;       // folder to hand to the runtime as PS3_VFS_ROOT
    std::wstring sfo_path;
    SfoInfo sfo;
    std::wstring title;          // SFO TITLE or "God of War III"
    std::wstring title_id;
    std::wstring region;         // known region description, if known
    bool known_title = false;
    bool standard_layout = false;
    std::wstring sha256;         // of elf_path, lowercase hex
};

// Looks for EBOOT.ELF / EBOOT.BIN (PS3_GAME\USRDIR layout, USRDIR, flat) below
// `input` (a folder or a file: EBOOT.ELF, EBOOT.BIN, PARAM.SFO, *.elf).
bool LocateGame(const std::wstring& input, GameLocation& out);

// State written by scripts\lift.ps1 in work\lift-state.ini.
struct LiftState {
    bool present = false;
    std::wstring elf;
    std::wstring elf_sha256;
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
