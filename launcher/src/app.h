#pragma once
#include <string>
#include "locate.h"
#include "settings.h"
#include "util.h"

enum class WorkerKind { None, Lifter, RuntimeBuild, PrepareAll, Decrypt };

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

    // transient UI message
    std::wstring toast;
    DWORD toast_until = 0;

    int log_scroll = 0;         // legacy: lines scrolled up (no longer used by the UI)
    int start_tab = 0;          // --tab N (0 Jogar, 1 Mods/Dublagem, 2 Configurações, 3 Gráficos)

    bool Init(std::wstring& err);
    void SaveSettingsFile();
    void Refresh();
    void SetGameDir(const std::wstring& dir);
    void SetGameDirTransient(const std::wstring& dir);
    void SetElfOverride(const std::wstring& elf);
    void SetKeysPath(const std::wstring& keys);
    void SetResolution(int w, int h);

    bool Preconditions(std::wstring* why = nullptr) const;
    bool CanPlay(std::wstring* why = nullptr) const;
    bool LaunchRuntime(std::wstring& err);
    bool StartWorker(WorkerKind kind, std::wstring& err);
    void CancelWorker();
    void Poll();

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
