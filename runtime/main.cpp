/*
 * ps3recomp game project -- entry point template.
 *
 * This is the runner. It boots a lifted title through the toolkit's PPU
 * scaffold: allocate the flat guest VM, load the PPU ELF named on the command
 * line, register the lifted function table and the HLE NID handlers, start a
 * frame clock, and dispatch the entry OPD.
 *
 * The scaffold does the work; nothing below reimplements it. ppu_load_elf,
 * ppu_recomp_register, ppu_hle_init, ppu_sysprx_register, ppu_fs_register,
 * lv2_init_syscalls and ppu_run all come from the toolkit, compiled into this
 * project from PS3RECOMP_DIR (see CMakeLists.txt). What is left here is the
 * part a port owns: which backend to present through, how the frame clock is
 * paced, and whatever diagnostics the title turns out to need.
 *
 * runtime/ppu/tests/boot_main.cpp in the toolkit is the same boot in its
 * fully-instrumented form -- crash filter, hang watchdog, guest-PC sampling
 * profiler. Read it when a boot goes wrong; copy from it what the title
 * needs. It is deliberately not what a fresh project starts with.
 *
 * The one part that IS duplicated from it is the frame clock below, because a
 * port is expected to change its pacing and a shared one would be the wrong
 * shape for that. It was copied faithfully, comments and all. If a pacing bug
 * is fixed in one of the two, look at the other.
 *
 * This builds on Windows, macOS and Linux. CI builds and runs it against the
 * boot smoke title on the last two, and compile-checks it against clang-cl on
 * the first (tools/check_ppu_scaffold.py).
 */

/* The lifter's generated header, which declares ppu_context and the function
 * table. It comes first: everything below is written against that struct. */
#include "ppu_recomp.h"

/* The Win32 names -- Sleep, GetTickCount64, CreateThread, InterlockedIncrement,
 * VirtualAlloc, the scalar typedefs -- from one place. On Windows this is a
 * passthrough to <windows.h>; off Windows the toolkit's shim supplies the same
 * names over pthreads and mmap, so the call sites below are written once. */
#include "win32_compat.h"

#include "port_extension.h"   /* optional build extensions (PORT_EXTENSIONS) */

#include <atomic>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include "guest_arena.h"   /* the 4 GB aligned guest arena, see alloc_guest_vm */
#include <time.h>          /* clock_gettime for the sub-ms frame clock */
#include <sys/stat.h>      /* stat/mkdir for the PC layout probe */
#include <strings.h>       /* strcasecmp */
#endif

#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>   /* the main thread's run loop, see run_guest */
#include <pthread.h>
#endif

#ifdef _WIN32
/* timeBeginPeriod: <windows.h> arrives with WIN32_LEAN_AND_MEAN set, which
 * excludes the multimedia timer API, so it is asked for by name -- and after
 * windows.h, since timeapi.h uses UINT. No shim exists off Windows because
 * there is nothing to shim: the 15.6 ms default timer granularity this works
 * around is a Windows problem. */
#include <timeapi.h>
#endif

/* ---------------------------------------------------------------------------
 * What the scaffold gives this file
 * -----------------------------------------------------------------------*/
extern "C" {
uint32_t ppu_load_elf(const char* path);      /* ELF -> guest RAM, returns entry OPD */
void     ppu_recomp_register(void);           /* generated: lifted table -> address map */
void     ppu_hle_init(void);                  /* firmware import NID -> HLE handler */
void     ppu_sysprx_register(void);           /* boot-critical CRT (sys_initialize_tls, ...) */
void     ppu_fs_register(void);               /* cellFs over the real game directory */
void     lv2_init_syscalls(void);             /* the lv2 syscall table */
int      ppu_run(uint32_t entry_opd, uint32_t stack_top);

/* This project's own: load whatever real system PRX modules the title needs
 * into guest RAM and register their exports. stubs.cpp has the empty version
 * a game with no lifted PRX wants. */
void     ps3_load_prx_modules(void);

/* libs/system/cellGame.c: read TITLE_ID/TITLE/CATEGORY from PARAM.SFO. */
void     cellGame_init_from_paramsfo(const char* sfo_path);
void     cellGame_set_title_id(const char* title_id);
void     cellGame_set_title(const char* title);

extern const char* ppu_vfs_root;              /* host dir the PS3 mount points map into */
void     ps3_host_quit(const char* why);      /* cellSysutil.c: REQUEST_EXITGAME, then exit 0 */

/* sys_ppu_thread.c: the main thread's stack, as sys_ppu_thread_get_stack_information
 * reports it. Left at 0 it names VM_STACK_BASE, the first created thread's stack. */
extern uint32_t g_ppu_main_stack_addr;
extern uint32_t g_ppu_main_stack_size;

/* The status the guest handed to sys_process_exit. A title that exits that way
 * never returns through ppu_run, so this is only read on the path where the
 * entry function unwound instead. */
extern int     g_sys_process_exit_called;
extern int32_t g_sys_process_exit_code;

/* Host-provided symbols the runtime and the HLE libraries link against. */
uint8_t* vm_base = nullptr;
extern uint32_t ppu_vm_size;                  /* ppu_loader.cpp: the OOB guard */

/* Guest-callback dispatch. g_ps3_guest_caller is the hook the HLE runtime
 * calls back into recompiled code through -- cellSysutil events and the GCM
 * vblank/flip handlers. ppu_guest_call does the OPD -> dispatch. */
typedef void (*ps3_guest_caller_fn)(uint32_t, uint64_t, uint64_t, uint64_t, uint64_t,
                                    uint64_t, uint64_t, uint64_t, uint64_t);
extern ps3_guest_caller_fn g_ps3_guest_caller;
uint64_t ppu_guest_call(uint32_t, uint64_t, uint64_t, uint64_t, uint64_t,
                        uint64_t, uint64_t, uint64_t, uint64_t);

/* The GCM half of the frame clock. */
void     cellGcmTickVBlank(void);
void     cellGcmTickFlip(void);
int      cellGcm_take_flip_pending(void);
void     cellGcm_rsx_process_fifo(void);      /* drain get -> put */
void     cellGcm_fifo_kick_wait(unsigned ms); /* idle wait, woken by a kick */
void*    cellGcm_fifo_kick_event(void);       /* auto-reset event the kick signals */
unsigned cellGcm_flip_request_count(void);
}

/* ---------------------------------------------------------------------------
 * RSX present backend
 * -----------------------------------------------------------------------*/
/* D3D12 on Windows, Metal on Apple, and the null backend's headless software
 * path anywhere else -- the same selection runtime/host/host_posix.c and the
 * toolkit's boot harness make. All three expose the same three entry points,
 * so the frame clock below is backend-agnostic. */
#if defined(_WIN32)
extern "C" int  rsx_d3d12_backend_init(uint32_t w, uint32_t h, const char* title);
extern "C" void rsx_d3d12_backend_present(void);
extern "C" int  rsx_d3d12_backend_pump_messages(void);
#  define rsx_backend_init    rsx_d3d12_backend_init
#  define rsx_backend_present rsx_d3d12_backend_present
#  define rsx_backend_pump    rsx_d3d12_backend_pump_messages
#  define RSX_BACKEND_NAME    "D3D12"
#elif defined(__APPLE__)
extern "C" int  rsx_metal_backend_init(uint32_t w, uint32_t h, const char* title);
extern "C" void rsx_metal_backend_present(void);
extern "C" int  rsx_metal_backend_pump_messages(void);
#  define rsx_backend_init    rsx_metal_backend_init
#  define rsx_backend_present rsx_metal_backend_present
#  define rsx_backend_pump    rsx_metal_backend_pump_messages
#  define RSX_BACKEND_NAME    "Metal"
#elif defined(PS3RECOMP_RSX_VULKAN)
extern "C" int  rsx_vulkan_backend_init(uint32_t w, uint32_t h, const char* title);
extern "C" void rsx_vulkan_backend_present(void);
extern "C" int  rsx_vulkan_backend_pump_messages(void);
#  define rsx_backend_init    rsx_vulkan_backend_init
#  define rsx_backend_present rsx_vulkan_backend_present
#  define rsx_backend_pump    rsx_vulkan_backend_pump_messages
#  define RSX_BACKEND_NAME    "Vulkan"
#else
extern "C" int  rsx_null_backend_init(uint32_t w, uint32_t h, const char* title);
extern "C" void rsx_null_backend_present(void);
extern "C" int  rsx_null_backend_pump_messages(void);
#  define rsx_backend_init    rsx_null_backend_init
#  define rsx_backend_present rsx_null_backend_present
#  define rsx_backend_pump    rsx_null_backend_pump_messages
#  define RSX_BACKEND_NAME    "null (headless software)"
#endif

/* ---------------------------------------------------------------------------
 * Configuration
 * -----------------------------------------------------------------------*/
/* The flat VM must span every region the PS3 memory map uses, not just the
 * game image: sys_ppu_thread_create puts thread stacks at 0xD0000000, so a
 * smaller arena makes every spawned thread's stack access out of bounds. */
#define VM_SIZE       0x100010000ull   /* the full 32-bit guest space + a 64K guard */
#define STACK_TOP     0x0FF00000u      /* main-thread stack, below the 0x10000000 segment */
#define STACK_SIZE    0x00100000u      /* what the main thread is told it has */
#define DEFAULT_WINDOW_WIDTH  1280
#define DEFAULT_WINDOW_HEIGHT 720

/* Window size comes from the launcher (GOW3_WIDTH / GOW3_HEIGHT); the defaults
 * are the 720p the toolkit template used. The values only size the host
 * surface the RSX backend presents into. */
static uint32_t g_window_width  = DEFAULT_WINDOW_WIDTH;
static uint32_t g_window_height = DEFAULT_WINDOW_HEIGHT;
/* GOW3_WARMUP_SECONDS: shader/pipeline warm-up pass driven by the launcher.
 * When > 0 the frame clock asks the host to quit after that many seconds so
 * the persistent shader cache written during the run can be reused later. */
static uint32_t g_warmup_seconds = 0;
/* GOW3_FPS: frame clock target, 60..240 (default 60 = the original 60 Hz
 * vblank beat). Drives cellGcmTickVBlank/TickFlip at the chosen rate. */
static uint32_t g_target_fps = 60;

static uint32_t env_u32(const char* name, uint32_t fallback, uint32_t lo, uint32_t hi)
{
    const char* s = getenv(name);
    if (!s || !*s) return fallback;
    char* end = nullptr;
    unsigned long v = strtoul(s, &end, 10);
    if (end == s || v < lo || v > hi) return fallback;
    return (uint32_t)v;
}

/* ---------------------------------------------------------------------------
 * Frame clock
 * -----------------------------------------------------------------------*/
/* On real hardware the RSX raises a vblank interrupt about 60 times a second
 * and that is what drives the game's frame loop. With no RSX it is synthesized
 * here: a host thread calls cellGcmTickVBlank/TickFlip, which invoke the
 * handlers the guest registered, and drains the GCM FIFO. Without this the
 * title initialises, registers its handlers and then waits forever.
 *
 * The ticks are driven off real elapsed time rather than off how long present()
 * took. A hidden or occluded window makes present block hard, and pacing the
 * ticks behind it paces the whole game behind it. */
static volatile LONG g_frames_presented = 0;

/* Frames handed to the backend at a guest FLIP boundary -- one per frame the
 * guest actually finished. The presents made before the guest's first flip, so
 * a fresh window is not left blank through a long boot, carry no guest frame
 * and are deliberately not counted. */
extern "C" unsigned ppu_boot_frames_presented(void)
{
    return (unsigned)g_frames_presented;
}

static void present_guest_frame(void)
{
    rsx_backend_present();
    /* This thread increments and guest threads read, so interlocked rather
     * than a volatile ++, which on arm64 is neither atomic nor a fence. */
    InterlockedIncrement(&g_frames_presented);
}

/* Monotonic clock in microseconds: QueryPerformanceCounter on Windows (needed
 * for sub-millisecond pacing above 60 FPS), clock_gettime elsewhere. */
static uint64_t clock_us_now(void)
{
#ifdef _WIN32
    static LARGE_INTEGER freq = {};
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    const uint64_t f = (uint64_t)freq.QuadPart;
    const uint64_t t = (uint64_t)c.QuadPart;
    return (t / f) * 1000000ull + ((t % f) * 1000000ull) / f;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ull + (uint64_t)ts.tv_nsec / 1000ull;
#endif
}

/* Wait for the next frame-clock wake-up (or a FIFO kick), at most 4 ms ahead
 * so the window message pump and the FIFO drain keep their existing cadence.
 * On Windows a high-resolution waitable timer avoids the ~1 ms quantization of
 * Sleep/WaitForSingleObject timeouts, which matters at 120..240 FPS. */
#ifdef _WIN32
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002u
#endif
static HANDLE g_frame_timer = NULL;
static void frame_wait_until(uint64_t deadline_us)
{
    uint64_t now = clock_us_now();
    if (deadline_us <= now) return;
    uint64_t wait_us = deadline_us - now;
    if (wait_us > 4000ull) wait_us = 4000ull;
    if (!g_frame_timer) {
        /* Resolve dynamically so older SDK headers / pre-1803 Windows keep
         * compiling and fall back to a regular waitable timer. */
        typedef HANDLE (WINAPI *CreateWaitableTimerExWFn)(LPSECURITY_ATTRIBUTES, LPCWSTR, DWORD, DWORD);
        static CreateWaitableTimerExWFn pCreate = NULL;
        static int resolved = 0;
        if (!resolved) {
            resolved = 1;
            HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
            if (k32) pCreate = reinterpret_cast<CreateWaitableTimerExWFn>(
                GetProcAddress(k32, "CreateWaitableTimerExW"));
        }
        if (pCreate) {
            g_frame_timer = pCreate(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
            if (!g_frame_timer) g_frame_timer = pCreate(NULL, NULL, 0, TIMER_ALL_ACCESS);
        }
    }
    if (!g_frame_timer) {
        cellGcm_fifo_kick_wait((unsigned)((wait_us + 999ull) / 1000ull));
        return;
    }
    LARGE_INTEGER due;
    due.QuadPart = -(LONGLONG)(wait_us * 10ull);   /* relative, 100 ns units */
    if (!SetWaitableTimer(g_frame_timer, &due, 0, NULL, NULL, FALSE)) {
        cellGcm_fifo_kick_wait((unsigned)((wait_us + 999ull) / 1000ull));
        return;
    }
    HANDLE kick = (HANDLE)cellGcm_fifo_kick_event();
    if (kick) {
        HANDLE waits[2] = { kick, g_frame_timer };
        WaitForMultipleObjects(2, waits, FALSE, INFINITE);
    } else {
        WaitForSingleObject(g_frame_timer, INFINITE);
    }
}
#else
static void frame_wait_until(uint64_t deadline_us)
{
    uint64_t now = clock_us_now();
    if (deadline_us <= now) return;
    uint64_t wait_us = deadline_us - now;
    if (wait_us > 4000ull) wait_us = 4000ull;
    unsigned wait_ms = (unsigned)(wait_us / 1000ull);
    if (wait_ms == 0) { Sleep(0); return; }
    cellGcm_fifo_kick_wait(wait_ms);
}
#endif

static DWORD WINAPI frame_clock(LPVOID)
{
    const char* title = getenv("PS3_TITLE");
    if (!title || !*title) title = "ps3recomp";

    int rsx_ok = (rsx_backend_init(g_window_width, g_window_height, title) == 0);
    fprintf(stderr, "[rsx] %s backend init %s\n", RSX_BACKEND_NAME,
            rsx_ok ? "OK -- window open" : "FAILED");

    const uint32_t fps = g_target_fps ? g_target_fps : 60u;
    const uint64_t tick_whole_us = 1000000ull / fps;
    const uint64_t tick_rem_us = 1000000ull % fps;
    uint64_t rem_acc = 0;

    unsigned last_flip = 0;
    uint64_t now_us = clock_us_now();
    uint64_t next_tick_us = now_us;
    const uint64_t warmup_start_us = now_us;
    int warmup_done = 0;

    for (;;) {
        /* Wait on the FIFO kick event (the runtime signals it when the guest
         * needs the walker now: dry fence queue, ring recycle, ...) or on the
         * next frame tick, whichever comes first. Nothing kicks: at most the
         * old 4 ms cadence. GCM_FIFO_KICK=0 restores the plain timeout. */
        frame_wait_until(next_tick_us);
        now_us = clock_us_now();

        int fired = 0;
        while ((int64_t)(now_us - next_tick_us) >= 0 && fired < 240) {
            cellGcmTickVBlank();
            cellGcmTickFlip();
            /* Present a pending flip BEFORE draining any further. The flip
             * fires at a get==put frame boundary on the guest thread, so the
             * batch held right now is exactly the completed frame; presenting
             * after the drain races the guest's next-frame writes and shows a
             * mixed one. */
            if (rsx_ok && cellGcm_take_flip_pending()) {
                present_guest_frame();
                last_flip = cellGcm_flip_request_count();
            }
            /* Drain the FIFO every tick. This is what writes the RSX sync-fence
             * labels the game's per-frame logic blocks on, so it has to keep
             * advancing at the frame-clock rate even while present() throttles. */
            if (rsx_ok) cellGcm_rsx_process_fifo();
            /* Exact average period: 1e6/fps us, fractional remainder carried. */
            next_tick_us += tick_whole_us;
            rem_acc += tick_rem_us;
            if (rem_acc >= fps) { rem_acc -= fps; next_tick_us += 1; }
            fired++;
        }
        if (fired >= 240) next_tick_us = now_us;   /* fell too far behind -- resync */
        if (g_warmup_seconds && !warmup_done) {
            const uint64_t elapsed_us = clock_us_now() - warmup_start_us;
            if (elapsed_us >= (uint64_t)g_warmup_seconds * 1000000ull) {
                warmup_done = 1;
                printf("[warmup] complete seconds=%u frames=%u\n",
                       (unsigned)(elapsed_us / 1000000ull), (unsigned)g_frames_presented);
                fflush(stdout);
                fflush(stderr);
                ps3_host_quit("warm-up complete");
                return 0;
            }
        }
        if (auto poll = port_extension()->frame_poll) poll();

        /* Drain at the outer cadence too, not only on the 16 ms tick: titles
         * fence every render pass on a label the drain writes, and one wave of
         * those at 16 ms apiece paces the guest into single-figure frame rates.
         * The real RSX writes them in microseconds. */
        if (rsx_ok) {
            if (cellGcm_take_flip_pending()) {
                present_guest_frame();
                last_flip = cellGcm_flip_request_count();
            }
            cellGcm_rsx_process_fifo();

            if (rsx_backend_pump() != 0) {
                rsx_ok = 0;              /* window closed */
                /* ...so quit, as the console's Quit Game does, instead of
                 * leaving the game running with no window. */
                ps3_host_quit("window closed");
                continue;
            }
            /* Present on a guest flip. A present on a fixed clock can catch the
             * drain mid-frame and flash a partial one. Before the first flip
             * present freely, so the window is not blank during boot. */
            unsigned fc = cellGcm_flip_request_count();
            if (fc != last_flip) {
                present_guest_frame();
                last_flip = fc;
            } else if (fc == 0) {
                rsx_backend_present();
            }
        }
    }
    return 0;
}

/* ---------------------------------------------------------------------------
 * VFS root and PC layout
 * -----------------------------------------------------------------------*/
/* PC layout: <root>/data/ holds what USRDIR used to hold (EBOOT.elf, .PSARC,
 * CINEMATICS, SOUNDS, ...), <root>/saves/ holds save data and trophies.
 * Legacy PS3 disc layout (<root>/PS3_GAME/USRDIR/...) keeps working. */
static char s_vfs_root[1024];
static int  s_pc_layout = 0;

static int g3_is_dir(const char* path)
{
#ifdef _WIN32
    DWORD a = GetFileAttributesA(path);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

static int g3_eq_ci(const char* a, const char* b)
{
#ifdef _WIN32
    return _stricmp(a, b) == 0;
#else
    return strcasecmp(a, b) == 0;
#endif
}

/* Derive the VFS root from the EBOOT path:
 *   PC layout:     <root>/data/EBOOT.elf            -> <root>
 *   legacy layout: <root>/PS3_GAME/USRDIR/EBOOT.elf -> <root>
 * $PS3_VFS_ROOT overrides the path; the PC layout marker (<root>/data without
 * <root>/PS3_GAME) still switches saves/trophies to <root>/saves. */
static void derive_vfs_root(const char* eboot)
{
    char norm[1024];
    strncpy(norm, eboot, sizeof norm - 1);
    norm[sizeof norm - 1] = 0;
    for (char* p = norm; *p; p++) if (*p == '\\') *p = '/';

    int in_data = 0;
    char* slash = strrchr(norm, '/');
    if (slash) {
        *slash = 0;
        const char* base = strrchr(norm, '/');
        base = base ? base + 1 : norm;
        in_data = g3_eq_ci(base, "data");
    }

    const char* env = getenv("PS3_VFS_ROOT");
    if (env && *env) {
        snprintf(s_vfs_root, sizeof s_vfs_root, "%s", env);
    } else if (in_data && slash) {
        /* <root>/data/EBOOT.elf -> <root> */
        snprintf(s_vfs_root, sizeof s_vfs_root, "%s", norm);
    } else {
        snprintf(s_vfs_root, sizeof s_vfs_root, "%s", norm);
        /* legacy: strip EBOOT.elf, USRDIR and PS3_GAME */
        for (int i = 0; i < 3; i++) { char* s = strrchr(s_vfs_root, '/'); if (s) *s = 0; }
    }
    if (!s_vfs_root[0]) strcpy(s_vfs_root, ".");
    for (char* p = s_vfs_root; *p; p++) if (*p == '\\') *p = '/';
    ppu_vfs_root = s_vfs_root;

    char data_probe[1100], ps3game_probe[1100], saves[1100], trophies[1100];
    snprintf(data_probe, sizeof data_probe, "%s/data", s_vfs_root);
    snprintf(ps3game_probe, sizeof ps3game_probe, "%s/PS3_GAME", s_vfs_root);
    s_pc_layout = (in_data && !(env && *env)) ||
                  (g3_is_dir(data_probe) && !g3_is_dir(ps3game_probe));
    if (!s_pc_layout) return;

    snprintf(saves, sizeof saves, "%s/saves", s_vfs_root);
    snprintf(trophies, sizeof trophies, "%s/saves/trophies", s_vfs_root);
#ifdef _WIN32
    if (!g3_is_dir(saves)) CreateDirectoryA(saves, NULL);
    if (g3_is_dir(saves) && !g3_is_dir(trophies)) CreateDirectoryA(trophies, NULL);
    _putenv_s("PS3_SAVES_ROOT", saves);
#else
    if (!g3_is_dir(saves)) mkdir(saves, 0755);
    if (g3_is_dir(saves) && !g3_is_dir(trophies)) mkdir(trophies, 0755);
    setenv("PS3_SAVES_ROOT", saves, 1);
#endif
    printf("[boot] PC layout: data=%s/data saves=%s\n", s_vfs_root, saves);
}

/* ---------------------------------------------------------------------------
 * Optional instruction patches (scripts/patches/ppu-insn-patches-1.03.json)
 * -----------------------------------------------------------------------*/
/* Guards referenced by the lifted code: 0 = original instruction, 1 = patched.
 * They are only emitted into a lift generated from the 1.03 EBOOT that the
 * patch set was verified against. */
extern "C" int g_port_patch_dof = 0;
extern "C" int g_port_patch_mlaa = 0;
extern "C" int g_port_patch_mb = 0;

static uint32_t g3_vm_read32_be(uint32_t addr)
{
    uint32_t raw = 0;
    memcpy(&raw, vm_base + addr, 4);
    return ((raw & 0x000000FFu) << 24) | ((raw & 0x0000FF00u) << 8) |
           ((raw & 0x00FF0000u) >> 8)  | ((raw & 0xFF000000u) >> 24);
}

static void g3_vm_write32_be(uint32_t addr, uint32_t val)
{
    uint32_t raw = ((val & 0x000000FFu) << 24) | ((val & 0x0000FF00u) << 8) |
                   ((val & 0x00FF0000u) >> 8)  | ((val & 0xFF000000u) >> 24);
    memcpy(vm_base + addr, &raw, 4);
}

static void apply_port_patches(void)
{
    if (!g_port_patch_dof && !g_port_patch_mlaa && !g_port_patch_mb) {
        printf("[boot] patches: desativados (DoF=0 MLAA=0 MotionBlur=0)\n");
        return;
    }
    /* The patch addresses belong to the 1.03 EBOOT. Verify the original words
     * before trusting them on whatever ELF was loaded. */
    if (!vm_base ||
        g3_vm_read32_be(0x001C14ACu) != 0x801D0010u ||
        g3_vm_read32_be(0x001C57E4u) != 0x801F0010u ||
        g3_vm_read32_be(0x0023137Cu) != 0x4BFFF8D1u ||
        g3_vm_read32_be(0x0052BF2Cu) != 0x00000001u) {
        printf("[boot] patches: EBOOT nao e a versao 1.03 esperada - patches desativados\n");
        g_port_patch_dof = g_port_patch_mlaa = g_port_patch_mb = 0;
        return;
    }
    if (g_port_patch_mlaa) {
        /* The MLAA skip is gated by a data byte at 0x0052BF2F (word at
         * 0x0052BF2C, big-endian 1): clearing it disables the MLAA pass. */
        g3_vm_write32_be(0x0052BF2Cu, 0u);
    }
    printf("[boot] patches: DoF=%d MLAA=%d MotionBlur=%d\n",
           g_port_patch_dof, g_port_patch_mlaa, g_port_patch_mb);
}

/* ---------------------------------------------------------------------------
 * Guest VM
 * -----------------------------------------------------------------------*/
#ifdef _WIN32
/* Demand-paging for the flat VM: reserve the whole 4 GB guest space, which
 * costs no commit, and commit each 64 KB page on first access. Every 32-bit
 * guest offset is then valid, so a garbage guest pointer reads zero instead of
 * killing the process. Faults outside the arena fall through untouched. */
static LONG WINAPI vm_commit_veh(EXCEPTION_POINTERS* ep)
{
    if (ep->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
        ULONG_PTR fault = ep->ExceptionRecord->ExceptionInformation[1];
        uintptr_t base  = (uintptr_t)vm_base;
        if (vm_base && fault >= base && fault < base + VM_SIZE) {
            void* page = (void*)(fault & ~(uintptr_t)0xFFFF);
            if (VirtualAlloc(page, 0x10000, MEM_COMMIT, PAGE_READWRITE))
                return EXCEPTION_CONTINUE_EXECUTION;
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

static bool alloc_guest_vm(void)
{
#ifdef _WIN32
    AddVectoredExceptionHandler(1, vm_commit_veh);
    vm_base = (uint8_t*)VirtualAlloc(NULL, VM_SIZE, MEM_RESERVE, PAGE_READWRITE);
    ppu_vm_size = 0;              /* the whole space is backed; no OOB guard needed */
#else
    /* No vectored exception handlers off Windows, so the arena is mapped up
     * front and lazily backed by the OS: only pages the title touches cost
     * anything. It spans the whole 32-bit space plus the guard, as on Windows.
     * It used to stop below 0xE0000000, but the raw SPU windows (local store
     * and problem-state registers, runtime/spu/spu_raw.c) live from there up.
     * Every load and store a title made into one was reported as an
     * out-of-bounds access and dropped, so a raw SPU was never loaded or
     * started, and sys_raw_spu_create, which clears the registers through
     * vm_base directly, wrote past the end of the mapping. With the whole
     * space backed, ppu_vm_size 0 also gives the loader's bounds check the
     * one-compare fast path Windows already has.
     *
     * mmap, not calloc: vm_commit() hands vm_base + addr to mprotect, which
     * takes page-aligned addresses only. glibc serves an allocation this big
     * from its own mmap chunk and returns a pointer 16 bytes past the page
     * start, so every commit failed with EINVAL and sys_memory_allocate
     * answered ENOMEM to every call. And 4 GB aligned, not merely page
     * aligned: the HLE recovers guest addresses by truncating host pointers
     * to 32 bits, as vm_init() guarantees for the toolkit's own arena (see
     * guest_arena.h). */
    vm_base = guest_arena_map(VM_SIZE);
    ppu_vm_size = 0;              /* the whole space is backed; no OOB guard needed */
    if (vm_base && ((uintptr_t)vm_base & 0xFFFFFFFFu)) {
        fprintf(stderr, "guest arena at %p is not 4 GB aligned\n", (void*)vm_base);
        guest_arena_unmap(vm_base, VM_SIZE);
        vm_base = nullptr;
    }
#endif
    return vm_base != nullptr;
}

/* ---------------------------------------------------------------------------
 * Main
 * -----------------------------------------------------------------------*/
static void harness_guest_caller(uint32_t opd, uint64_t a0, uint64_t a1,
                                 uint64_t a2, uint64_t a3, uint64_t a4,
                                 uint64_t a5, uint64_t a6, uint64_t a7)
{
    ppu_guest_call(opd, a0, a1, a2, a3, a4, a5, a6, a7);
}

/* ---------------------------------------------------------------------------
 * Running the guest
 * -----------------------------------------------------------------------*/
#if defined(__APPLE__)
/* AppKit only runs on the process's main thread. The Metal backend creates
 * its window and pumps its events with dispatch_sync onto the main queue
 * when it is called from any other thread, as it is from the frame clock.
 * With the guest on the main thread nothing ever serviced that queue: the
 * frame clock blocked in its first rsx_backend_init, no vblank or flip was
 * ever delivered and the FIFO never drained. A title that waits for a flip
 * hangs there. So the guest runs on a thread of its own, with the same
 * 256 MB host stack every guest thread gets (sys_ppu_thread.c), and the
 * main thread turns the run loop until ppu_run returns. Headless runs never
 * touch the main queue, which is why CI does not see the difference. */
struct guest_run { uint32_t entry, stack_top; int rc; volatile int done; };

static void* guest_thread(void* arg)
{
    guest_run* g = (guest_run*)arg;
    g->rc = ppu_run(g->entry, g->stack_top);
    __atomic_store_n(&g->done, 1, __ATOMIC_RELEASE);
    CFRunLoopStop(CFRunLoopGetMain());
    return nullptr;
}

static int run_guest(uint32_t entry, uint32_t stack_top)
{
    static guest_run g;
    g.entry = entry; g.stack_top = stack_top; g.rc = 0; g.done = 0;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 256u * 1024u * 1024u);
    pthread_t th;
    int err = pthread_create(&th, &attr, guest_thread, &g);
    pthread_attr_destroy(&attr);
    if (err != 0) {
        fprintf(stderr, "[boot] could not start the guest thread (%d)\n", err);
        return -1;
    }
    /* Short slices: CFRunLoopStop only ends a run that is already going. */
    while (!__atomic_load_n(&g.done, __ATOMIC_ACQUIRE))
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    pthread_join(th, nullptr);
    return g.rc;
}
#else
static int run_guest(uint32_t entry, uint32_t stack_top) { return ppu_run(entry, stack_top); }
#endif

/* Registered with atexit when an extension has a stop callback; the flag keeps
 * it to one call even if exit is reached twice. */
static void port_extension_stop_once(void)
{
    static std::atomic<bool> stopped{false};
    if (stopped.exchange(true)) return;
    if (auto stop = port_extension()->stop) stop();
}

extern "C" uint32_t g_barrier_sync_watch;

#ifdef _WIN32
/* FFmpeg (LGPL, shared) is loaded at run time by the SDK codec module through
 * LoadLibraryA("avcodec-<major>.dll"). avcodec also imports avutil and
 * swresample from its own folder, which a plain LoadLibraryA does not search;
 * preloading the codec with LOAD_WITH_ALTERED_SEARCH_PATH resolves every
 * dependency beside it first. Looks at PS3RECOMP_FFMPEG_AVCODEC, then next to
 * the executable (build\runtime, where build-runtime.ps1 copies the DLLs). */
static void ffmpeg_preload_one(const char* path)
{
    if (path && *path) LoadLibraryExA(path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
}
static void ffmpeg_preload_dir(const char* dir)
{
    char pat[1200], full[1400];
    WIN32_FIND_DATAA fd;
    snprintf(pat, sizeof pat, "%s\\avcodec-*.dll", dir);
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    snprintf(full, sizeof full, "%s\\%s", dir, fd.cFileName);
    FindClose(h);
    ffmpeg_preload_one(full);
}
static void ffmpeg_preload(void)
{
    const char* codec = getenv("PS3RECOMP_FFMPEG_AVCODEC");
    if (codec && *codec) { ffmpeg_preload_one(codec); return; }
    char exe[1024];
    DWORD n = GetModuleFileNameA(NULL, exe, sizeof exe);
    if (!n || n >= sizeof exe) return;
    char* sl = strrchr(exe, '\\');
    if (sl) *sl = 0;
    ffmpeg_preload_dir(exe);
}
#endif

int main(int argc, char** argv)
{
    /* God of War III port arguments:
     *   Gow3Recomp.exe [EBOOT.ELF] [vfs-root]
     * The launcher passes both; GOW3_ELF covers a double-click on the exe.
     * vfs-root is the folder that holds PS3_GAME (or the PS3_GAME folder
     * itself is NOT passed here -- the runtime mounts the disc root). */
    const char* elf_arg = argc >= 2 ? argv[1] : getenv("GOW3_ELF");
    if (argc >= 3 && argv[2] && argv[2][0]) {
#ifdef _WIN32
        _putenv_s("PS3_VFS_ROOT", argv[2]);
#else
        setenv("PS3_VFS_ROOT", argv[2], 1);
#endif
    }

    if (!elf_arg || !*elf_arg) {
        printf("usage: %s <EBOOT.ELF> [vfs-root]\n"
               "       (or set GOW3_ELF; vfs-root may also come from PS3_VFS_ROOT)\n", argv[0]);
        return 2;
    }

#ifdef _WIN32
#pragma comment(lib, "winmm.lib")
    /* 1 ms timer resolution. The default granularity is about 15.6 ms, which
     * inflates every shorter wait the title makes and throttles the whole
     * thing. POSIX timers are already fine-grained. */
    timeBeginPeriod(1);
    setvbuf(stdout, NULL, _IONBF, 0);   /* unbuffered: do not lose prints on a kill */
    ffmpeg_preload();                   /* verify/load FFmpeg DLLs before the codec opens */
#endif

    g_window_width  = env_u32("GOW3_WIDTH",  DEFAULT_WINDOW_WIDTH,  320, 7680);
    g_window_height = env_u32("GOW3_HEIGHT", DEFAULT_WINDOW_HEIGHT, 240, 4320);
    g_warmup_seconds = env_u32("GOW3_WARMUP_SECONDS", 0, 0, 3600);
    g_target_fps = env_u32("GOW3_FPS", 60, 60, 240);
    g_port_patch_dof  = (int)env_u32("GOW3_PATCH_DOF",  0, 0, 1);
    g_port_patch_mlaa = (int)env_u32("GOW3_PATCH_MLAA", 0, 0, 1);
    g_port_patch_mb   = (int)env_u32("GOW3_PATCH_MB",   0, 0, 1);

    /* Above 60 FPS Present(1,0) would cap the swap chain at the display
     * refresh; let the D3D12 backend present unthrottled so the frame clock
     * target can be reached (tearing is allowed where DXGI supports it). An
     * explicit D3D12_VSYNC in the environment always wins. */
    if (g_target_fps > 60 && !getenv("D3D12_VSYNC")) {
#ifdef _WIN32
        _putenv_s("D3D12_VSYNC", "0");
#else
        setenv("D3D12_VSYNC", "0", 1);
#endif
    }

    /* GCM: God of War III needs 3 s of grace before the RSX resyncs past a
     * parked PPU ring buffer (the SDK default of 50 ms is too short). An
     * explicit GCM_PARK_GRACE_MS in the environment always wins. */
    if (!getenv("GCM_PARK_GRACE_MS")) {
#ifdef _WIN32
        _putenv_s("GCM_PARK_GRACE_MS", "3000");
#else
        setenv("GCM_PARK_GRACE_MS", "3000", 1);
#endif
    }

    /* SPU: the launcher lift extracts and lifts every embedded SPU image and
     * the runtime build links them (PORT_ENABLE_SPU=ON). The SDK keeps a small
     * micro-interpreter only for runtime-generated SMC stubs; the opt-in
     * fallback that interprets unlifted SPU code (SPU_INTERP_UNLIFTED) is
     * forced off unless GOW3_ALLOW_SPU_INTERP=1 is set for diagnostics. */
    if (!getenv("GOW3_ALLOW_SPU_INTERP") && getenv("SPU_INTERP_UNLIFTED")) {
        printf("[boot] SPU: SPU_INTERP_UNLIFTED desativado (use GOW3_ALLOW_SPU_INTERP=1 para depurar)\n");
#ifdef _WIN32
        _putenv_s("SPU_INTERP_UNLIFTED", "");
#else
        unsetenv("SPU_INTERP_UNLIFTED");
#endif
    }

    /* Persistent shader disk cache (rsx_live_draw.c reads RSX_SHADER_CACHE_DIR
     * and RSX_NO_SHADER_DISK_CACHE). GOW3_SHADER_CACHE_DIR is the launcher's
     * project-local cache; map it before the backend initializes. */
    if (const char* cache_dir = getenv("GOW3_SHADER_CACHE_DIR"); cache_dir && *cache_dir) {
#ifdef _WIN32
        _putenv_s("RSX_SHADER_CACHE_DIR", cache_dir);
        _putenv_s("RSX_NO_SHADER_DISK_CACHE", "");   /* empty value removes the name */
#else
        setenv("RSX_SHADER_CACHE_DIR", cache_dir, 1);
        unsetenv("RSX_NO_SHADER_DISK_CACHE");
#endif
    }
    if (const char* sc = getenv("RSX_SHADER_CACHE_DIR"); sc && *sc)
        printf("[boot] shader cache: %s\n", sc);
    if (getenv("RSX_NO_SHADER_DISK_CACHE"))
        printf("[boot] shader cache: disabled\n");
    if (g_warmup_seconds)
        printf("[boot] warm-up: %u s\n", g_warmup_seconds);
    if (!getenv("PS3_TITLE") || !*getenv("PS3_TITLE")) {
#ifdef _WIN32
        _putenv_s("PS3_TITLE", "God of War III");
#endif
    }

    if (getenv("GOW3_ALL_STORES_EXT")) {
        g_barrier_sync_watch = 0xFF000000u;
        printf("[boot] GOW3_ALL_STORES_EXT: forced external stores (watch active)\n");
    }

    printf("=== ps3recomp game runner - God of War III ===\n");
    printf("[boot] window %ux%u\n", g_window_width, g_window_height);
    printf("[boot] fps limit: %u (frame clock %.3f ms)\n", g_target_fps, 1000.0 / (double)g_target_fps);
    if (const char* vs = getenv("D3D12_VSYNC"); vs && vs[0] == '0')
        printf("[boot] D3D12_VSYNC=0 (present sem vsync)\n");

    /* Build extensions (port_extension.h): null unless one is registered. */
    if (auto prepare = port_extension()->prepare) prepare(elf_arg);

    if (!alloc_guest_vm()) {
        fprintf(stderr, "ERROR: could not allocate the guest address space\n");
        return 1;
    }

    uint32_t entry = ppu_load_elf(elf_arg);
    if (!entry) {
        fprintf(stderr, "ERROR: could not load %s\n", elf_arg);
        return 1;
    }

    derive_vfs_root(elf_arg);
    printf("[boot] VFS root: %s\n", ppu_vfs_root);
    printf("[boot] layout: %s\n", s_pc_layout ? "PC (data/ + saves/)" : "PS3 legado (PS3_GAME/USRDIR)");
    apply_port_patches();

    /* Title id / title / category from the game's own PARAM.SFO, before
     * cellGame is called. Without this cellGame keeps its BLES00000
     * placeholder and the title looks for region-tagged files (e.g.
     * INTRO/BOOT0_<id>.GTF, WAD/.../LANGS_<id>.TXT) that do not exist. */
    {
        static const char* const kSfoLayouts[] = {
            "%s/PS3_GAME/PARAM.SFO",   /* legacy: vfs root = disc root   */
            "%s/data/PARAM.SFO",       /* PC layout: <root>/data/        */
            "%s/PARAM.SFO",            /* vfs root = the game dir / PC   */
            "%s/../PARAM.SFO",         /* vfs root = .../USRDIR          */
        };
        char sfo[1100];
        int found = 0;
        for (size_t i = 0; i < sizeof kSfoLayouts / sizeof kSfoLayouts[0]; i++) {
            snprintf(sfo, sizeof sfo, kSfoLayouts[i], ppu_vfs_root);
            FILE* f = fopen(sfo, "rb");
            if (f) { fclose(f); found = 1; break; }
        }
        if (!found) {
            snprintf(sfo, sizeof sfo, "%s/PS3_GAME/PARAM.SFO", ppu_vfs_root);
            printf("[boot] PARAM.SFO nao encontrado; usando TITLE_ID BCUS98111\n");
            cellGame_set_title_id("BCUS98111");
            cellGame_set_title("God of War III");
        } else {
            cellGame_init_from_paramsfo(sfo);
        }
    }

    ppu_recomp_register();   /* lifted function table -> address map */
    ps3_load_prx_modules();  /* this game's lifted system PRX, if it has any */
    ppu_hle_init();          /* firmware import NID -> HLE handlers */
    ppu_sysprx_register();   /* boot-critical CRT */
    ppu_fs_register();       /* cellFs over the game directory */
    lv2_init_syscalls();     /* the lv2 syscall table */

    /* Install the guest-callback hook, then start the frame clock. It no-ops
     * until the title registers its vblank and flip handlers during init. */
    g_ps3_guest_caller = harness_guest_caller;
    if (auto start = port_extension()->start) start(elf_arg);
    /* stop runs once at process exit, whichever path ends the run. */
    if (port_extension()->stop) std::atexit(port_extension_stop_once);
    CreateThread(NULL, 4u * 1024 * 1024, frame_clock, NULL, 0, NULL);

    printf("\n[boot] dispatching entry OPD 0x%08X (stack top 0x%08X)\n\n",
           entry, STACK_TOP);

    /* A title that reads its own stack bounds (to find data its parent left
     * below the top, say) gets the stack it really runs on. */
    g_ppu_main_stack_addr = STACK_TOP - STACK_SIZE;
    g_ppu_main_stack_size = STACK_SIZE;

    int rc = run_guest(entry, STACK_TOP);
    printf("\n[boot] ppu_run returned %d (entry function unwound)\n", rc);

    /* A title that called sys_process_exit never reaches this line: that path
     * ends in the host exit(). Getting here means the entry function returned
     * instead, so hand back the status the guest published if it published
     * one. Returning a hardcoded 0 would report success for a run that never
     * got anywhere. */
    return g_sys_process_exit_called ? (int)g_sys_process_exit_code : 0;
}
