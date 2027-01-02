#include "app.h"
#include <vector>
#include <utility>

namespace {

HANDLE CreateInheritableLog(const std::wstring& path)
{
    util::EnsureParentDir(path);
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    return CreateFileW(path.c_str(), GENERIC_WRITE,
                       FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                       &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
}

HANDLE OpenInheritableNul()
{
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    return CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
}

// Merges overrides into the current process environment (case-insensitive
// names) and returns a CREATE_UNICODE_ENVIRONMENT block.
std::vector<wchar_t> BuildEnvironment(const std::vector<std::pair<std::wstring, std::wstring>>& overrides)
{
    std::vector<std::wstring> entries;
    LPWCH env = GetEnvironmentStringsW();
    if (env) {
        for (const wchar_t* p = env; *p; p += wcslen(p) + 1) {
            std::wstring e(p);
            size_t eq = e.find(L'=');
            if (eq == std::wstring::npos) continue;
            std::wstring name = e.substr(0, eq);
            bool over = false;
            for (const auto& o : overrides) {
                if (util::EqualsNoCase(name, o.first)) { over = true; break; }
            }
            if (!over) entries.push_back(e);
        }
        FreeEnvironmentStringsW(env);
    }
    for (const auto& o : overrides) entries.push_back(o.first + L"=" + o.second);
    std::vector<wchar_t> block;
    for (const auto& e : entries) {
        block.insert(block.end(), e.begin(), e.end());
        block.push_back(L'\0');
    }
    block.push_back(L'\0');
    return block;
}

// Compatibility knobs of the RSX backend (rsx_d3d12_backend.c) are tested by
// presence (getenv("CULL_OFF") != NULL), so they are only exported when the
// launcher toggle is on -- never as "0".
void AddVisualCompatOverrides(const Settings& s,
                              std::vector<std::pair<std::wstring, std::wstring>>& overrides)
{
    if (s.vis_cull_off) overrides.push_back({ L"CULL_OFF", L"1" });
    if (s.vis_cull_flip) overrides.push_back({ L"CULL_FLIP", L"1" });
    if (s.vis_force_rgba8) overrides.push_back({ L"RT_FORCE_RGBA8", L"1" });
}

bool SpawnLogged(const std::wstring& application, std::wstring& cmdline, const std::wstring& cwd,
                 const std::wstring& log_path, const wchar_t* env_block, DWORD flags,
                 PROCESS_INFORMATION& pi, std::wstring& err, WORD show_window = SW_HIDE)
{
    HANDLE hLog = CreateInheritableLog(log_path);
    if (hLog == INVALID_HANDLE_VALUE) {
        err = util::Format(L"Não foi possível criar o log \"%s\" (erro %lu).", log_path.c_str(), (unsigned long)GetLastError());
        return false;
    }
    HANDLE hNul = OpenInheritableNul();
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = show_window;
    si.hStdOutput = hLog;
    si.hStdError = hLog;
    si.hStdInput = hNul;

    std::vector<wchar_t> cmd(cmdline.begin(), cmdline.end());
    cmd.push_back(L'\0');
    BOOL ok = CreateProcessW(application.empty() ? nullptr : application.c_str(), cmd.data(),
                             nullptr, nullptr, TRUE, flags, const_cast<wchar_t*>(env_block), cwd.c_str(), &si, &pi);
    DWORD e = GetLastError();
    CloseHandle(hLog);
    if (hNul != INVALID_HANDLE_VALUE) CloseHandle(hNul);
    if (!ok) {
        err = util::Format(L"Falha ao iniciar o processo (erro %lu).", (unsigned long)e);
        return false;
    }
    return true;
}

std::wstring SystemExe(const wchar_t* relative)
{
    wchar_t buf[MAX_PATH];
    UINT n = GetSystemDirectoryW(buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return relative;
    return util::Join(std::wstring(buf, n), relative);
}

}  // namespace

// ---------------------------------------------------------------------------
// state
// ---------------------------------------------------------------------------

bool AppState::Init(std::wstring& err)
{
    err.clear();
    root = util::ProjectRoot();
    ini_path = util::Join(util::ExeDir(), L"launcher.ini");
    logs_dir = util::Join(util::Join(root, L"work"), L"logs");
    util::EnsureDir(logs_dir);
    std::wstring work = util::Join(root, L"work");
    update_state_path = util::Join(work, L"update-state.ini");
    update_out_dir = util::Join(work, L"update");
    update_log = util::Join(logs_dir, L"launcher-update.log");
    if (util::FileExists(update_state_path)) update_info = upd::LoadInfo(update_state_path);
    shader_cache_dir = sopt::CacheDir(root);
    shader_state_path = sopt::StatePath(root);
    shader_opt_log = util::Join(logs_dir, L"shader-optimize.log");
    settings = LoadSettings(ini_path, root);
    Refresh();
    return true;
}

void AppState::SaveSettingsFile()
{
    util::EnsureParentDir(ini_path);
    if (transient_game) {
        // --game vale só para esta execução: grava os valores persistidos,
        // mantendo apenas o que não veio do override transitório.
        Settings saved = settings;
        saved.game_dir = persisted_settings.game_dir;
        saved.elf_override = persisted_settings.elf_override;
        SaveSettings(ini_path, saved);
        return;
    }
    SaveSettings(ini_path, settings);
}

void AppState::Refresh()
{
    std::wstring input = settings.game_dir;
    if (!settings.elf_override.empty()) input = settings.elf_override;
    GameLocation l;
    LocateGame(input, l);
    loc = l;
    status = QueryRuntimeStatus(root, loc.ok ? loc.sha256 : L"");
    shader_cache = sopt::ScanCache(shader_cache_dir);
    shader_state = util::FileExists(shader_state_path) ? sopt::LoadState(shader_state_path) : sopt::State{};
}

void AppState::SetGameDir(const std::wstring& dir)
{
    transient_game = false;
    settings.game_dir = util::FullPath(util::Trim(dir));
    settings.elf_override.clear();
    SaveSettingsFile();
    Refresh();
}

void AppState::SetGameDirTransient(const std::wstring& dir)
{
    if (!transient_game) persisted_settings = settings;
    transient_game = true;
    settings.game_dir = util::FullPath(util::Trim(dir));
    settings.elf_override.clear();
    Refresh();
}

void AppState::SetElfOverride(const std::wstring& elf)
{
    settings.elf_override = elf.empty() ? L"" : util::FullPath(elf);
    SaveSettingsFile();
    Refresh();
}

void AppState::SetKeysPath(const std::wstring& keys)
{
    settings.keys_path = keys.empty() ? L"" : util::FullPath(keys);
    SaveSettingsFile();
}

void AppState::SetResolution(int w, int h)
{
    if (w < 320 || w > 7680 || h < 240 || h > 4320) return;
    settings.width = w;
    settings.height = h;
    SaveSettingsFile();
}

void AppState::SetFps(int fps)
{
    if (fps < 60 || fps > 240) return;
    settings.fps = fps;
    SaveSettingsFile();
}

bool AppState::Preconditions(std::wstring* why) const
{
    std::wstring w;
    if (!loc.ok) {
        w = loc.needs_decrypt ? L"EBOOT.BIN protegido — use a decriptação em Mods / Dublagem."
                              : (loc.problem.empty() ? L"Jogo não localizado." : loc.problem);
    } else if (!status.runtime_exe) {
        w = L"Runtime não compilado (build\\runtime\\Gow3Recomp.exe). Use Mods / Dublagem.";
    } else if (!status.lift_header) {
        w = L"Lift ausente (work\\recomp\\ppu_recomp.h). Use Mods / Dublagem.";
    } else if (status.lift.present && !status.lift_matches) {
        w = L"O lift em work\\recomp foi gerado para outro EBOOT.ELF (SHA-256 diferente). Refaça o lift.";
    }
    if (why) *why = w;
    return w.empty();
}

bool AppState::CanPlay(std::wstring* why) const
{
    if (!Preconditions(why)) return false;
    if (WorkerActive()) { if (why) *why = L"Preparação em andamento — aguarde terminar."; return false; }
    if (RuntimeActive()) { if (why) *why = L"O jogo já está em execução."; return false; }
    return true;
}

std::wstring AppState::RuntimeExePath() const
{
    return util::Join(root, L"build\\runtime\\Gow3Recomp.exe");
}

bool AppState::LaunchRuntime(std::wstring& err)
{
    err.clear();
    std::wstring why;
    if (!Preconditions(&why)) { err = why; return false; }
    if (WorkerActive()) { err = L"Aguarde a preparação terminar (ou cancele)."; return false; }
    if (RuntimeActive()) { err = L"O jogo já está em execução."; return false; }

    std::wstring exe = RuntimeExePath();
    std::wstring cmd = util::QuoteArg(exe) + L" " + util::QuoteArg(loc.elf_path) + L" " + util::QuoteArg(loc.vfs_root);
    std::wstring log = util::Join(logs_dir, L"runtime-" + util::TimestampCompact() + L".log");

    std::vector<std::pair<std::wstring, std::wstring>> overrides = {
        { L"GOW3_WIDTH", std::to_wstring(settings.width) },
        { L"GOW3_HEIGHT", std::to_wstring(settings.height) },
        { L"GOW3_FPS", std::to_wstring(settings.fps) },
        { L"PS3_TITLE", L"God of War III" },
        { L"PS3_VFS_ROOT", loc.vfs_root },
        { L"GOW3_ELF", loc.elf_path },
        { L"GOW3_PATCH_DOF", settings.patch_dof ? L"1" : L"0" },
        { L"GOW3_PATCH_MLAA", settings.patch_mlaa ? L"1" : L"0" },
        { L"GOW3_PATCH_MB", settings.patch_mb ? L"1" : L"0" },
    };
    if (loc.pc_layout) overrides.push_back({ L"PS3_SAVES_ROOT", loc.saves_dir });
    AddVisualCompatOverrides(settings, overrides);
    if (settings.shader_cache != 0) {
        sopt::EnsureCacheDir(shader_cache_dir);
        overrides.push_back({ L"GOW3_SHADER_CACHE_DIR", shader_cache_dir });
    } else {
        overrides.push_back({ L"RSX_NO_SHADER_DISK_CACHE", L"1" });
        overrides.push_back({ L"GOW3_SHADER_CACHE_DIR", L"" });
    }
    std::vector<wchar_t> env = BuildEnvironment(overrides);

    PROCESS_INFORMATION pi{};
    // The game creates its own D3D12 window with the runtime's STARTUPINFO
    // show state: spawn it with SW_SHOWNORMAL so the window appears at once
    // (SW_HIDE, used for the PowerShell workers, would leave it hidden).
    if (!SpawnLogged(exe, cmd, util::Parent(exe), log, env.data(),
                     CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, pi, err, SW_SHOWNORMAL)) {
        return false;
    }
    CloseHandle(pi.hThread);
    runtime_proc = pi.hProcess;
    runtime_pid = pi.dwProcessId;
    runtime_start_tick = util::TickNow();
    runtime_exit_code = 0;
    runtime_log = log;
    log_scroll = 0;
    // Remember when the game was last launched (shown in the left panel).
    settings.last_play_utc = util::UnixNow();
    SaveSettingsFile();
    return true;
}

bool AppState::CanShaderOptimize(std::wstring* why) const
{
    std::wstring w;
    if (!Preconditions(&w)) {
    } else if (WorkerActive()) {
        w = L"Aguarde a preparação terminar (ou cancele).";
    } else if (RuntimeActive()) {
        w = optimizing ? L"Otimização em andamento — aguarde terminar."
                       : L"Feche o jogo antes de otimizar os shaders.";
    } else if (UpdateBusy()) {
        w = L"Aguarde a atualização do launcher terminar.";
    } else if (settings.shader_cache == 0) {
        w = L"Ative o cache de shaders (CACHE LIGADO) para otimizar.";
    }
    if (why) *why = w;
    return w.empty();
}

bool AppState::ShaderOptimizeReady() const
{
    return shader_state.ReadyFor(loc.sha256);
}

// "Compilar shaders antes de jogar (uma vez)": com o cache ligado e o
// aquecimento ainda não concluído para este ELF, o primeiro JOGAR roda a
// compilação única (GOW3_WARMUP_SECONDS) e só então abre o jogo. Depois o
// estado fica PRONTA e as próximas execuções vão direto para o jogo.
bool AppState::NeedsShaderPrecompile() const
{
    return settings.precompile != 0 && settings.shader_cache != 0 &&
           !precompile_failed && !ShaderOptimizeReady();
}

bool AppState::StartPlay(std::wstring& err)
{
    err.clear();
    std::wstring why;
    if (!CanPlay(&why)) { err = why; return false; }
    if (NeedsShaderPrecompile()) {
        std::wstring opt_err;
        if (StartShaderOptimize(opt_err)) {
            play_after_optimize = true;
            just_launched_game = false;
            ShowToast(L"Compilação única de shaders antes de jogar: aguarde o aquecimento "
                      L"terminar — o jogo inicia em seguida.", 8000);
            return true;
        }
        // Sem cache persistente ou sem como criar work\shadercache: inicia direto.
    }
    play_after_optimize = false;
    just_launched_game = false;
    return LaunchRuntime(err);
}

bool AppState::StartShaderOptimize(std::wstring& err)
{
    err.clear();
    std::wstring why;
    if (!CanShaderOptimize(&why)) { err = why; return false; }
    if (!sopt::EnsureCacheDir(shader_cache_dir)) {
        err = L"Não foi possível criar work\\shadercache.";
        return false;
    }
    int seconds = settings.shader_opt_seconds;
    if (seconds < sopt::kMinWarmupSeconds || seconds > sopt::kMaxWarmupSeconds)
        seconds = sopt::kDefaultWarmupSeconds;

    std::wstring exe = RuntimeExePath();
    std::wstring cmd = util::QuoteArg(exe) + L" " + util::QuoteArg(loc.elf_path) + L" " + util::QuoteArg(loc.vfs_root);
    sopt::CacheStats before = sopt::ScanCache(shader_cache_dir);

    std::vector<std::pair<std::wstring, std::wstring>> overrides = {
        { L"GOW3_WIDTH", std::to_wstring(settings.width) },
        { L"GOW3_HEIGHT", std::to_wstring(settings.height) },
        { L"GOW3_FPS", std::to_wstring(settings.fps) },
        { L"PS3_TITLE", L"God of War III (otimizando shaders)" },
        { L"PS3_VFS_ROOT", loc.vfs_root },
        { L"GOW3_ELF", loc.elf_path },
        { L"GOW3_SHADER_CACHE_DIR", shader_cache_dir },
        { L"GOW3_WARMUP_SECONDS", std::to_wstring(seconds) },
        { L"GOW3_PATCH_DOF", settings.patch_dof ? L"1" : L"0" },
        { L"GOW3_PATCH_MLAA", settings.patch_mlaa ? L"1" : L"0" },
        { L"GOW3_PATCH_MB", settings.patch_mb ? L"1" : L"0" },
    };
    if (loc.pc_layout) overrides.push_back({ L"PS3_SAVES_ROOT", loc.saves_dir });
    AddVisualCompatOverrides(settings, overrides);
    std::vector<wchar_t> env = BuildEnvironment(overrides);

    PROCESS_INFORMATION pi{};
    if (!SpawnLogged(exe, cmd, util::Parent(exe), shader_opt_log, env.data(),
                     CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, pi, err)) {
        return false;
    }
    CloseHandle(pi.hThread);
    runtime_proc = pi.hProcess;
    runtime_pid = pi.dwProcessId;
    runtime_start_tick = util::TickNow();
    runtime_exit_code = 0;
    runtime_log = shader_opt_log;
    log_scroll = 0;
    optimizing = true;
    optimize_seconds = seconds;
    optimize_last_scan_tick = runtime_start_tick;
    shader_cache = before;

    sopt::State st;
    st.present = true;
    st.status = L"running";
    st.running = true;
    st.started_utc = util::TimestampUtcIso();
    st.elf_sha256 = loc.sha256;
    st.elf_path = loc.elf_path;
    st.seconds = seconds;
    st.cache = before;
    sopt::SaveState(shader_state_path, st);
    shader_state = st;
    return true;
}

int AppState::ClearShaderCache(std::wstring& err)
{
    err.clear();
    if (RuntimeActive()) {
        err = L"Feche o jogo (ou aguarde a otimização terminar) antes de limpar o cache.";
        return -1;
    }
    int removed = sopt::ClearCache(shader_cache_dir);
    if (!sopt::DeleteState(shader_state_path)) {
        err = L"Não foi possível apagar work\\shader-opt-state.ini.";
        return -1;
    }
    shader_state = sopt::State{};
    shader_cache = sopt::ScanCache(shader_cache_dir);
    precompile_failed = false;
    play_after_optimize = false;
    return removed;
}

void AppState::FinishShaderOptimize(DWORD exit_code)
{
    const bool auto_play = play_after_optimize;
    play_after_optimize = false;
    optimizing = false;
    int elapsed = (int)ElapsedSeconds(runtime_start_tick);
    int marker_seconds = 0, frames = 0;
    bool marker = sopt::ParseWarmupComplete(shader_opt_log, marker_seconds, frames);
    sopt::CacheStats cs = sopt::ScanCache(shader_cache_dir);

    sopt::State st;
    st.present = true;
    st.ok = marker && exit_code == 0;
    st.status = st.ok ? L"ok" : L"error";
    st.running = false;
    st.started_utc = shader_state.started_utc;
    st.done_utc = util::TimestampUtcIso();
    st.elf_sha256 = loc.sha256;
    st.elf_path = loc.elf_path;
    st.seconds = optimize_seconds;
    st.elapsed = elapsed;
    st.frames = frames;
    st.cache = cs;
    if (!st.ok) {
        if (!marker)
            st.error = util::Format(L"o runtime encerrou antes de concluir o aquecimento (código %lu)", (unsigned long)exit_code);
        else
            st.error = util::Format(L"o runtime encerrou com código %lu", (unsigned long)exit_code);
    }
    sopt::SaveState(shader_state_path, st);
    shader_state = st;
    shader_cache = cs;

    if (st.ok) {
        precompile_failed = false;
        if (auto_play) {
            std::wstring launch_err;
            if (LaunchRuntime(launch_err)) {
                just_launched_game = true;
                ShowToast(util::Format(L"Shaders compilados uma vez (%d no cache). Iniciando God of War III…",
                                       cs.files), 7000);
            } else {
                ShowToast(L"Shaders compilados, mas o jogo não iniciou: " + launch_err, 10000);
            }
            return;
        }
        if (cs.files > 0) {
            ShowToast(util::Format(L"Otimização concluída: %d shaders no cache (%s).",
                                   cs.files, sopt::FormatBytes(cs.bytes).c_str()), 8000);
        } else {
            ShowToast(L"Otimização concluída, mas nenhum shader foi compilado (o jogo chegou a renderizar?).", 9000);
        }
    } else {
        if (auto_play) {
            precompile_failed = true;
            ShowToast(L"Compilação única não concluída: " + st.error +
                      L". Pressione JOGAR para iniciar sem ela (os shaders restantes são compilados durante o jogo).",
                      12000);
        } else {
            ShowToast(L"Otimização não concluída: " + st.error + L". Veja work\\logs\\shader-optimize.log.", 10000);
        }
    }
}

std::wstring AppState::WorkerLabel(WorkerKind k)
{
    switch (k) {
        case WorkerKind::Lifter:       return L"Lift PPU + SPU";
        case WorkerKind::RuntimeBuild: return L"Compilação do runtime";
        case WorkerKind::PrepareAll:   return L"Preparação completa";
        case WorkerKind::Decrypt:      return L"Decriptação do EBOOT.BIN";
        default:                       return L"";
    }
}

std::wstring AppState::WorkerScript(WorkerKind k)
{
    switch (k) {
        case WorkerKind::Lifter:       return L"lift.ps1";
        case WorkerKind::RuntimeBuild: return L"build-runtime.ps1";
        case WorkerKind::PrepareAll:   return L"prepare.ps1";
        case WorkerKind::Decrypt:      return L"decrypt-eboot.ps1";
        default:                       return L"";
    }
}

bool AppState::StartWorker(WorkerKind kind, std::wstring& err)
{
    err.clear();
    if (WorkerActive()) { err = L"Já existe uma tarefa em andamento."; return false; }
    if (RuntimeActive()) { err = L"Feche o jogo antes de preparar."; return false; }

    std::wstring script_dir = util::Join(root, L"scripts");
    std::wstring script, args, log_name;
    switch (kind) {
        case WorkerKind::Lifter:
            if (!loc.ok) { err = L"Localize o EBOOT.ELF antes do lift."; return false; }
            script = util::Join(script_dir, L"lift.ps1");
            args = L" -Elf " + util::QuoteArg(loc.elf_path);
            log_name = L"launcher-lift.log";
            break;
        case WorkerKind::RuntimeBuild:
            if (!status.lift_header) { err = L"Faça o lift primeiro (work\\recomp\\ppu_recomp.h ausente)."; return false; }
            script = util::Join(script_dir, L"build-runtime.ps1");
            log_name = L"launcher-build.log";
            break;
        case WorkerKind::PrepareAll:
            if (!loc.ok) { err = L"Localize o EBOOT.ELF antes de preparar."; return false; }
            script = util::Join(script_dir, L"prepare.ps1");
            args = L" -Elf " + util::QuoteArg(loc.elf_path);
            if (status.lift_header && status.lift.present && !status.lift_matches) args += L" -Relift";
            log_name = L"launcher-prepare.log";
            break;
        case WorkerKind::Decrypt: {
            if (loc.bin_path.empty()) { err = L"Nenhum EBOOT.BIN encontrado para decriptar."; return false; }
            if (loc.ok) { err = L"O EBOOT.ELF já está pronto — não é preciso decriptar."; return false; }
            if (settings.keys_path.empty() || !util::FileExists(settings.keys_path)) {
                err = L"Escolha o arquivo de chaves (formato scetool) nas Configurações.";
                return false;
            }
            script = util::Join(script_dir, L"decrypt-eboot.ps1");
            std::wstring out_elf = util::Join(util::Parent(loc.bin_path), L"EBOOT.ELF");
            args = L" -Keys " + util::QuoteArg(settings.keys_path) +
                   L" -EbootBin " + util::QuoteArg(loc.bin_path) +
                   L" -Out " + util::QuoteArg(out_elf);
            log_name = L"launcher-decrypt.log";
            break;
        }
        default:
            err = L"Tarefa inválida.";
            return false;
    }
    if (!util::FileExists(script)) {
        err = util::Format(L"Script ausente: %s", script.c_str());
        return false;
    }

    std::wstring powershell = SystemExe(L"WindowsPowerShell\\v1.0\\powershell.exe");
    if (!util::FileExists(powershell)) powershell = L"powershell.exe";
    std::wstring cmd = util::QuoteArg(powershell) +
                       L" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File " +
                       util::QuoteArg(script) + args;
    std::wstring log = util::Join(logs_dir, log_name);

    PROCESS_INFORMATION pi{};
    if (!SpawnLogged(powershell, cmd, root, log, nullptr, CREATE_NO_WINDOW, pi, err)) {
        return false;
    }
    CloseHandle(pi.hThread);
    worker = kind;
    worker_proc = pi.hProcess;
    worker_pid = pi.dwProcessId;
    worker_start_tick = util::TickNow();
    worker_exit_code = 0;
    worker_log = log;
    worker_title = WorkerLabel(kind);
    log_scroll = 0;
    return true;
}

void AppState::CancelWorker()
{
    if (!WorkerActive() || !worker_proc) return;
    std::wstring taskkill = SystemExe(L"taskkill.exe");
    if (!util::FileExists(taskkill)) taskkill = L"taskkill.exe";
    std::wstring cmd = util::QuoteArg(taskkill) + L" /PID " + std::to_wstring(worker_pid) + L" /T /F";
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(taskkill.find(L'\\') != std::wstring::npos ? taskkill.c_str() : nullptr, buf.data(),
                       nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 5000);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    if (worker_proc) WaitForSingleObject(worker_proc, 3000);
    Poll();
    ShowToast(L"Preparação cancelada.");
}

// ---------------------------------------------------------------------------
// self-update (scripts/update.ps1 embedded as RCDATA 103)
// ---------------------------------------------------------------------------

bool AppState::SpawnUpdateScript(const std::wstring& extra_args, UpdatePhase phase, std::wstring& err)
{
    bool embedded = false;
    std::wstring script = upd::ExtractScript(root, embedded);
    if (script.empty()) {
        err = L"Atualizador indisponível: recurso de atualização ausente no EXE e scripts\\update.ps1 não encontrado.";
        return false;
    }
    std::wstring powershell = SystemExe(L"WindowsPowerShell\\v1.0\\powershell.exe");
    if (!util::FileExists(powershell)) powershell = L"powershell.exe";
    std::wstring api = util::GetEnvVar(L"GOW3_UPDATE_API");   // override opcional (testes/espelhos)
    std::wstring cmd = util::QuoteArg(powershell) +
                       L" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File " +
                       util::QuoteArg(script) + extra_args;
    if (!api.empty()) cmd += L" -ApiUrl " + util::QuoteArg(api);
    cmd += L" -State " + util::QuoteArg(update_state_path) +
           L" -OutDir " + util::QuoteArg(update_out_dir);
    if (embedded) cmd += L" -SelfDelete";
    util::EnsureParentDir(update_log);
    PROCESS_INFORMATION pi{};
    if (!SpawnLogged(powershell, cmd, root, update_log, nullptr, CREATE_NO_WINDOW, pi, err)) {
        if (embedded) DeleteFileW(script.c_str());
        return false;
    }
    CloseHandle(pi.hThread);
    update_proc = pi.hProcess;
    update_exit_code = 0;
    update_phase = phase;
    return true;
}

bool AppState::StartUpdateCheck(bool manual)
{
    if (UpdateBusy()) return false;
    std::wstring err;
    if (!SpawnUpdateScript(L" -Check", UpdatePhase::Checking, err)) {
        ShowToast(err, 6500);
        return false;
    }
    update_manual = manual;
    return true;
}

bool AppState::StartUpdateDownload()
{
    if (UpdateBusy()) return false;
    if (!update_info.ok || !update_info.HasUpdate()) {
        ShowToast(L"Não há atualização disponível para baixar. Use Verificar agora.", 4500);
        return false;
    }
    std::wstring err;
    if (!SpawnUpdateScript(L" -Download", UpdatePhase::Downloading, err)) {
        ShowToast(err, 6500);
        return false;
    }
    update_manual = true;
    ShowToast(L"Baixando atualização " + (update_info.tag.empty() ? L"v" + update_info.latest : update_info.tag) + L"…", 5000);
    return true;
}

bool AppState::StartUpdateApply(const std::wstring& new_exe)
{
    std::wstring extra = L" -Apply -NewExe " + util::QuoteArg(new_exe) +
                         L" -TargetExe " + util::QuoteArg(util::ExePath()) +
                         L" -ParentPid " + std::to_wstring(GetCurrentProcessId());
    std::wstring err;
    if (!SpawnUpdateScript(extra, UpdatePhase::Applying, err)) {
        ShowToast(L"Falha ao iniciar a atualização: " + err, 7500);
        return false;
    }
    update_relaunch = true;
    return true;
}

void AppState::PollUpdate()
{
    if (!update_proc || WaitForSingleObject(update_proc, 0) != WAIT_OBJECT_0) return;
    DWORD code = 0;
    GetExitCodeProcess(update_proc, &code);
    CloseHandle(update_proc);
    update_proc = nullptr;
    update_exit_code = code;
    UpdatePhase phase = update_phase;
    update_phase = UpdatePhase::Idle;

    if (phase == UpdatePhase::Checking) {
        update_info = upd::LoadInfo(update_state_path);
        bool manual = update_manual;
        update_manual = false;
        if (!update_info.ok) {
            if (manual) ShowToast(util::Format(L"Não foi possível verificar atualizações: %s", update_info.error.c_str()), 7500);
        } else if (update_info.HasUpdate()) {
            ShowToast(L"Atualização disponível: " +
                          (update_info.tag.empty() ? L"v" + update_info.latest : update_info.tag) +
                          L" — abra ATUALIZAÇÕES.", 8000);
        } else if (manual) {
            ShowToast(util::Format(L"Você está na versão mais recente (v%s).", upd::CurrentVersion()), 4500);
        }
    } else if (phase == UpdatePhase::Downloading) {
        upd::DownloadResult r = upd::LoadDownloadResult(update_out_dir);
        if (code == 0 && r.ok && !r.exe.empty() && util::FileExists(r.exe)) {
            if (StartUpdateApply(r.exe)) {
                ShowToast(L"Atualização baixada e conferida (SHA-256). Reiniciando para aplicar…", 5000);
            }
        } else {
            std::wstring why = !r.error.empty() ? r.error : util::Format(L"o atualizador terminou com código %lu", (unsigned long)code);
            ShowToast(L"Falha ao baixar a atualização: " + why, 8000);
        }
    } else if (phase == UpdatePhase::Applying) {
        ShowToast(L"Não foi possível aplicar a atualização. Veja work\\update\\apply.log.", 8000);
    }
}

void AppState::Poll()
{
    PollUpdate();
    if (worker_proc && WaitForSingleObject(worker_proc, 0) == WAIT_OBJECT_0) {
        DWORD code = 0;
        GetExitCodeProcess(worker_proc, &code);
        CloseHandle(worker_proc);
        worker_proc = nullptr;
        WorkerKind kind = worker;
        worker = WorkerKind::None;
        worker_exit_code = code;
        Refresh();
        if (code == 0) {
            switch (kind) {
                case WorkerKind::Lifter:       ShowToast(L"Lift concluído (work\\recomp)."); break;
                case WorkerKind::RuntimeBuild: ShowToast(L"Runtime compilado (build\\runtime\\Gow3Recomp.exe)."); break;
                case WorkerKind::Decrypt:      ShowToast(L"EBOOT.ELF decriptado com sucesso."); break;
                default:                       ShowToast(L"Preparação concluída."); break;
            }
        } else {
            ShowToast(util::Format(L"%s falhou (código %lu). Veja a saída em Mods / Dublagem.", WorkerLabel(kind).c_str(), (unsigned long)code), 7000);
        }
    }
    if (runtime_proc) {
        if (WaitForSingleObject(runtime_proc, 0) == WAIT_OBJECT_0) {
            DWORD code = 0;
            GetExitCodeProcess(runtime_proc, &code);
            CloseHandle(runtime_proc);
            runtime_proc = nullptr;
            runtime_exit_code = code;
            if (optimizing) {
                FinishShaderOptimize(code);
            } else {
                // Accumulate play time (shown in the left panel and persisted in launcher.ini).
                settings.played_seconds += ElapsedSeconds(runtime_start_tick);
                SaveSettingsFile();
                ShowToast(util::Format(L"Runtime encerrado (código %lu) • %s. Log em work\\logs.", (unsigned long)code,
                                       util::FormatPlaytime(settings.played_seconds).c_str()), 6000);
            }
        } else if (optimizing) {
            DWORD tick = util::TickNow();
            if (tick - optimize_last_scan_tick >= 1000u) {
                optimize_last_scan_tick = tick;
                shader_cache = sopt::ScanCache(shader_cache_dir);
            }
        }
    }
}

DWORD AppState::ElapsedSeconds(DWORD start_tick) const
{
    return (util::TickNow() - start_tick) / 1000u;
}

void AppState::ShowToast(const std::wstring& msg, DWORD ms)
{
    toast = msg;
    toast_until = util::TickNow() + ms;
}

std::wstring AppState::ActiveToast() const
{
    return util::TickNow() < toast_until ? toast : std::wstring();
}

std::wstring AppState::NewestLogFile() const
{
    WIN32_FIND_DATAW fd{};
    HANDLE hf = FindFirstFileW(util::Join(logs_dir, L"*.log").c_str(), &fd);
    if (hf == INVALID_HANDLE_VALUE) return {};
    std::wstring best;
    ULARGE_INTEGER bestTime{};
    bestTime.QuadPart = 0;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        ULARGE_INTEGER t{};
        t.LowPart = fd.ftLastWriteTime.dwLowDateTime;
        t.HighPart = fd.ftLastWriteTime.dwHighDateTime;
        if (t.QuadPart >= bestTime.QuadPart) {
            bestTime = t;
            best = util::Join(logs_dir, fd.cFileName);
        }
    } while (FindNextFileW(hf, &fd));
    FindClose(hf);
    return best;
}

std::wstring AppState::CurrentLogPath() const
{
    if (WorkerActive() && !worker_log.empty()) return worker_log;
    if (RuntimeActive() && !runtime_log.empty()) return runtime_log;
    return NewestLogFile();
}

std::wstring AppState::ReadLogTail(size_t max_lines, size_t max_bytes) const
{
    std::wstring path = CurrentLogPath();
    if (path.empty()) return {};
    return util::ReadTailText(path, max_lines, max_bytes);
}
