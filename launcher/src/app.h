#pragma once
#include <string>
#include "locate.h"
#include "settings.h"
#include "shaderopt.h"
#include "update.h"
#include "util.h"

enum class WorkerKind { None, Lifter, RuntimeBuild, PrepareAll, Decrypt };
enum class UpdatePhase { Idle, Checking, Downloading, Applying };

// Everything the launcher knows at runtime: settings, located game, build
// status and the child processes (runtime / preparation worker).
struct AppState {
    std::wstring root;          // project root (holds scripts\, runtime\, work\, build\)
    std::wstring ini_path;      // <exe dir>\launcher.ini
    std::wstring logs_dir;      // <root>\work\logs
    Settings settings;
    Settings persisted_settings;    // valores do launcher.ini (--game não persiste)
    bool transient_game = false;    // true quando --game está ativo
    GameLocation loc;
    RuntimeStatus status;

    // preparation worker (PowerShell script)
    WorkerKind worker = WorkerKind::None;
    HANDLE worker_proc = nullptr;
    DWORD worker_pid = 0;
    DWORD worker_start_tick = 0;
    DWORD worker_exit_code = 0;
    std::wstring worker_log;
    std::wstring worker_title;

    // game runtime process
    HANDLE runtime_proc = nullptr;
    DWORD runtime_pid = 0;
    DWORD runtime_start_tick = 0;
    DWORD runtime_exit_code = 0;
    std::wstring runtime_log;

    // one-time shader/pipeline warm-up + persistent D3D12 shader cache
    std::wstring shader_cache_dir;   // <root>\work\shadercache
    std::wstring shader_state_path;  // <root>\work\shader-opt-state.ini
    std::wstring shader_opt_log;     // <root>\work\logs\shader-optimize.log
    sopt::State shader_state;        // last recorded warm-up state
    sopt::CacheStats shader_cache;   // live stats of shader_cache_dir
    bool optimizing = false;         // runtime_proc is a warm-up run (GOW3_WARMUP_SECONDS)
    int optimize_seconds = 0;
    DWORD optimize_last_scan_tick = 0;
    bool play_after_optimize = false; // JOGAR disparou a compilação única; abrir o jogo ao terminar
    bool precompile_failed = false;   // a compilação única falhou nesta sessão: JOGAR segue direto
    bool just_launched_game = false;  // a UI minimiza o launcher e para a música após o auto-início

    // self-update (GitHub releases via the embedded update.ps1)
    std::wstring update_state_path; // <root>\work\update-state.ini
    std::wstring update_out_dir;    // <root>\work\update
    std::wstring update_log;        // <root>\work\logs\launcher-update.log
    upd::Info update_info;          // last check result (state file or newest run)
    UpdatePhase update_phase = UpdatePhase::Idle;
    HANDLE update_proc = nullptr;
    DWORD update_exit_code = 0;
    bool update_manual = false;     // true when the current check was requested by the user
    bool update_relaunch = false;   // UI closes the window so update.ps1 -Apply can swap the EXE

    // transient UI message
    std::wstring toast;
    DWORD toast_until = 0;

    int log_scroll = 0;         // legacy: lines scrolled up (no longer used by the UI)
    int start_tab = 0;          // --tab N (0 Jogar, 1 Mods/Dublagem, 2 Configurações, 3 Gráficos, 4 Atualizações)

    bool Init(std::wstring& err);
    void SaveSettingsFile();
    void Refresh();
    void SetGameDir(const std::wstring& dir);
    void SetGameDirTransient(const std::wstring& dir);
    void SetElfOverride(const std::wstring& elf);
    void SetKeysPath(const std::wstring& keys);
    void SetResolution(int w, int h);
    void SetFps(int fps);

    bool Preconditions(std::wstring* why = nullptr) const;
    bool CanPlay(std::wstring* why = nullptr) const;
    bool LaunchRuntime(std::wstring& err);
    bool StartWorker(WorkerKind kind, std::wstring& err);
    void CancelWorker();
    void Poll();

    // shader/pipeline optimization
    bool CanShaderOptimize(std::wstring* why = nullptr) const;
    bool ShaderOptimizeReady() const;
    bool NeedsShaderPrecompile() const;
    bool StartPlay(std::wstring& err);         // JOGAR: compila uma vez (se ligado/pendente) e inicia
    bool StartShaderOptimize(std::wstring& err);
    int  ClearShaderCache(std::wstring& err);   // -1 on error, else removed files
    void FinishShaderOptimize(DWORD exit_code);

    // self-update actions
    bool UpdateBusy() const { return update_phase != UpdatePhase::Idle; }
    bool UpdateAvailable() const { return update_info.HasUpdate(); }
    bool StartUpdateCheck(bool manual);
    bool StartUpdateDownload();
    bool StartUpdateApply(const std::wstring& new_exe);
    void PollUpdate();
    bool SpawnUpdateScript(const std::wstring& extra_args, UpdatePhase phase, std::wstring& err);

    bool WorkerActive() const { return worker != WorkerKind::None; }
    bool RuntimeActive() const { return runtime_proc != nullptr; }
    DWORD ElapsedSeconds(DWORD start_tick) const;
    void ShowToast(const std::wstring& msg, DWORD ms = 4000);
    std::wstring ActiveToast() const;

    std::wstring CurrentLogPath() const;
    std::wstring ReadLogTail(size_t max_lines, size_t max_bytes = 128u * 1024u) const;
    std::wstring RuntimeExePath() const;
    std::wstring LogsDirPath() const { return logs_dir; }
    std::wstring NewestLogFile() const;
    static std::wstring WorkerLabel(WorkerKind k);
    static std::wstring WorkerScript(WorkerKind k);
};
