/*
 * ps3recomp game project -- game-specific hooks and overrides.
 *
 * main.cpp is the runner and is game-agnostic. This file is where a port puts
 * everything that is not: the PRX loading hook it must answer, overrides for
 * firmware functions the HLE library gets wrong for this title, and patches
 * over recompiled code.
 *
 * ---------------------------------------------------------------------------
 * God of War III: SPURS lock-free queue (LFQueue) PPU side.
 *
 * The title wires one CellSpursLFQueue (q=0x7498DA80, buffer=0x7498DB00,
 * entry=32 bytes, depth=12) between the PPU (producer) and a lifted SPU task
 * (consumer, image 4) and asks for ANY2ANY (direction 3). The generic HLE
 * initializer writes a layout the real SPU consumer does not accept and
 * _cellSpursLFQueuePushBody is not implemented at all, so the queue stayed
 * empty, the task sat in WAIT_SIGNAL and the PPU blocked in
 * cellSpursEventFlagWait on flag 0x7498DA00 forever.
 *
 * The guest SPU consumer implements the PPU2SPU half of the CellSyncLFQueue
 * protocol (GETLLAR / PUTLLC on the queue's own 128-byte line, compare
 * push1.m_h5 / pop1.m_h4, DMA-GET the 32-byte slot). So both calls are
 * overridden here as context handlers (registered before ppu_hle_init, which
 * only appends to the same table):
 *
 *   _cellSpursLFQueueInitialize (0x011EE38B): writes the real big-endian
 *     CellSyncLFQueue line with direction forced to PPU2SPU (2).
 *   _cellSpursLFQueuePushBody   (0x8A85674D): GetPushPointer + body copy +
 *     CompletePushPointer exactly as the CellSync protocol specifies for
 *     PPU2SPU (see RPCS3 cellSync.cpp), then wakes the SPU consumer.
 *
 * All queue-line updates run under the runtime lock-line lock and report the
 * write to SPU reservations (spu_coh_notify_write), so an SPU entering a
 * GETLLAR/PUTLLC cycle cannot overwrite a push.
 * ---------------------------------------------------------------------------
 */

#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cstdlib>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <sched.h>
#endif

#include "ps3emu/ps3types.h"
#include "ps3emu/error_codes.h"
#include "ppu_recomp.h"   /* ppu_context, vm_base, vm_read32/write32 */

extern "C" {
void ps3_hle_register_ctx(uint32_t nid, const char* name, void (*fn)(ppu_context*));

/* runtime/spu/spu_coherency.h (lock-line serialization with the SPUs). */
void spu_lockline_lock(void);
void spu_lockline_unlock(void);
int  spu_coh_is_reserved(uint32_t addr);
void spu_coh_notify_write(uint32_t ea);

/* runtime/spu/spu_workload.c (SPU taskset parking / signalling). */
void spu_taskset_signal_task(uint32_t taskset_ea, uint32_t taskId);
int  spu_taskset_signal_parked_obj(uint32_t taskset_ea, uint32_t wait_obj);
int  spu_taskset_signal_parked_obj_any(uint32_t wait_obj);
uint32_t spu_taskset_ts_for_wait_obj(uint32_t wait_obj);
void spu_taskset_latch_wake(uint32_t taskset_ea);

/* libs/spurs/cellSpurs.c: last real taskset EA (set by CreateTaskset/CreateTask). */
extern uint32_t g_ydkj_real_taskset_ea;

/* runtime/syscalls/sys_ppu_thread.c: guest thread snapshot for diagnostics. */
int ppu_prof_snapshot(int idx, unsigned* tid, unsigned* cia, const char** name);
unsigned long long ppu_thread_cpu_us(unsigned tid);

/* runtime/spu/spu_channels.c: bounded streamed-code overlay registry. */
void spu_overlay_register_region(uint32_t content_ea, uint32_t span, int image_id);
}

/* CellSync error codes used by the LFQueue calls (error_codes.h has no sync block). */
static const uint32_t LFQ_ERR_AGAIN = 0x80410101u;  /* CELL_SYNC_ERROR_AGAIN        */
static const uint32_t LFQ_ERR_INVAL = 0x80410102u;  /* CELL_SYNC_ERROR_INVAL        */
static const uint32_t LFQ_ERR_PERM  = 0x80410109u;  /* CELL_SYNC_ERROR_PERM         */
static const uint32_t LFQ_ERR_ALIGN = 0x80410110u;  /* CELL_SYNC_ERROR_ALIGN        */
static const uint32_t LFQ_ERR_NULL  = 0x80410111u;  /* CELL_SYNC_ERROR_NULL_POINTER */

/* CellSyncLFQueue direction values (CellSyncLFQueue.h). */
enum {
    LFQ_DIR_SPU2SPU = 0,
    LFQ_DIR_SPU2PPU = 1,
    LFQ_DIR_PPU2SPU = 2,
    LFQ_DIR_ANY2ANY = 3
};

/* Big-endian field accessors on raw guest-memory byte snapshots. */
static inline uint16_t lfq_r16(const uint8_t* p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}
static inline uint32_t lfq_r32(const uint8_t* p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}
static inline uint64_t lfq_r64(const uint8_t* p)
{
    return ((uint64_t)lfq_r32(p) << 32) | (uint64_t)lfq_r32(p + 4);
}
static inline void lfq_w16(uint8_t* p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}
static inline void lfq_w32(uint8_t* p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}
static inline void lfq_w64(uint8_t* p, uint64_t v)
{
    lfq_w32(p, (uint32_t)(v >> 32));
    lfq_w32(p + 4, (uint32_t)v);
}
static inline int lfq_clz16(uint16_t v)
{
    int n = 0;
    if (!v) return 16;
    while (!(v & 0x8000u)) { n++; v = (uint16_t)(v << 1); }
    return n;
}

/*
 * CellSyncLFQueue line layout (128 bytes, 128-aligned, big-endian):
 *   0x00 pop1 { m_h1, m_h2, m_h3, m_h4 }        (u16 x4)
 *   0x08 push1 { m_h5, m_h6, m_h7, m_h8 }       (u16 x4; push3 {m_h5,m_h6} aliases 0x08)
 *   0x10 m_size (u32)          0x14 m_depth (u32)
 *   0x18 m_buffer (u64)        0x20 m_bs[4] (bytes)
 *   0x24 m_direction (u32)     0x28 m_v1 (u32)    0x2C init (s32)
 *   0x30 push2.pack (u16)      0x32 m_hs1[15] (u16)
 *   0x50 pop2.pack (u16)       0x52 m_hs2[15] (u16)
 *   0x70 m_eaSignal (u64)      0x78 m_v2 (u32)    0x7C m_eq_id (u32)
 */

static void lfq_log_line(const char* tag, uint32_t q, const uint8_t* ln)
{
    fprintf(stderr,
            "[gow3-lfq] %s q=0x%08X pop1={%04X,%04X,%04X,%04X} "
            "push1={%04X,%04X,%04X,%04X} pack30=%04X pack50=%04X "
            "size=%u depth=%u buf=0x%08X dir=%u init=%d eaSig=0x%08X\n",
            tag, q,
            lfq_r16(ln + 0x00), lfq_r16(ln + 0x02), lfq_r16(ln + 0x04), lfq_r16(ln + 0x06),
            lfq_r16(ln + 0x08), lfq_r16(ln + 0x0A), lfq_r16(ln + 0x0C), lfq_r16(ln + 0x0E),
            lfq_r16(ln + 0x30), lfq_r16(ln + 0x50),
            lfq_r32(ln + 0x10), lfq_r32(ln + 0x14),
            (uint32_t)lfq_r64(ln + 0x18), lfq_r32(ln + 0x24),
            (int32_t)lfq_r32(ln + 0x2C), (uint32_t)lfq_r64(ln + 0x70));
}

static void lfq_log_body(const char* tag, uint32_t ea, const uint8_t* b, uint32_t size)
{
    uint32_t n = size < 32u ? size : 32u;
    char buf[160];
    int p = snprintf(buf, sizeof buf, "[gow3-lfq] %s body@0x%08X(%u):", tag, ea, size);
    for (uint32_t i = 0; i + 4 <= n && p + 10 < (int)sizeof buf; i += 4)
        p += snprintf(buf + p, sizeof buf - (size_t)p, " %08X", lfq_r32(b + i));
    if (p + 2 < (int)sizeof buf) snprintf(buf + p, sizeof buf - (size_t)p, "\n");
    fputs(buf, stderr);
}

static void lfq_dump_line(const char* tag, uint32_t q, const uint8_t* ln)
{
    fprintf(stderr, "[gow3-lfq] %s full 128B @0x%08X:\n", tag, q);
    for (int r = 0; r < 8; r++) {
        const uint8_t* p = ln + r * 16;
        fprintf(stderr, "[gow3-lfq]   +%02X: %08X %08X %08X %08X\n",
                r * 16, lfq_r32(p), lfq_r32(p + 4), lfq_r32(p + 8), lfq_r32(p + 12));
    }
    fflush(stderr);
}

static uint64_t lfq_now_ms(void)
{
#ifdef _WIN32
    return (uint64_t)GetTickCount64();
#else
    return 0;
#endif
}

/*
 * Wake the SPU task that consumes this queue.
 *
 * The parked task names the queue EA (aligned down) as its WAIT_SIGNAL wait
 * object, so spu_taskset_signal_parked_obj reaches it directly. When nobody is
 * parked yet (push before the task reaches WAIT_SIGNAL, or between its
 * consume_wake check and parked_add) latch a wakeup and signal task 0 so the
 * signalled bit is already set when the task tests it.
 */
static void lfq_wake_consumer(uint32_t q)
{
    /* The consumer names the queue EA as its WAIT_SIGNAL wait object, and more
     * than one taskset exists by the time the title is in its render loop, so
     * target the task parked on this queue rather than the last created
     * taskset. Only fall back to the latch + task 0 when nobody is parked on
     * the queue yet. */
    int woke = spu_taskset_signal_parked_obj_any(q);
    uint32_t ts = 0;
    if (!woke) {
        ts = spu_taskset_ts_for_wait_obj(q);
        if (!ts) ts = g_ydkj_real_taskset_ea;
        if (ts) {
            spu_taskset_latch_wake(ts);
            spu_taskset_signal_task(ts, 0);
        }
    }
    static int n = 0;
    if (n < 12) {
        n++;
        fprintf(stderr, "[gow3-lfq] wake q=0x%08X parked_woken=%d%s%s\n",
                q, woke, woke ? "" : " (latched + signal task 0",
                woke ? "" : (ts ? ")" : ", no taskset)"));
        fflush(stderr);
    }
}

/* _cellSpursLFQueueInitialize(owner, queue, buffer, size, depth, direction) */
static void hle_lfq_initialize(ppu_context* ctx)
{
    const uint32_t owner = (uint32_t)ctx->gpr[3];
    const uint32_t q     = (uint32_t)ctx->gpr[4];
    const uint32_t buf   = (uint32_t)ctx->gpr[5];
    const uint32_t size  = (uint32_t)ctx->gpr[6];
    const uint32_t depth = (uint32_t)ctx->gpr[7];
    const uint32_t dir_in = (uint32_t)ctx->gpr[8];

    uint32_t ret = 0;
    if (!q || !buf) ret = LFQ_ERR_NULL;
    else if ((size && (size > 0x4000u || (size & 15u))) ||
             !depth || depth > 0x7fffu || dir_in > 3u) ret = LFQ_ERR_INVAL;
    else if ((q & 127u) || (buf & 15u)) ret = LFQ_ERR_ALIGN;

    if (ret) {
        fprintf(stderr, "[gow3-lfq] Init INVALID owner=0x%08X q=0x%08X buf=0x%08X "
                "size=%u depth=%u dir=%u -> 0x%08X\n",
                owner, q, buf, size, depth, dir_in, ret);
        ctx->gpr[3] = (uint64_t)(int64_t)(int32_t)ret;
        return;
    }

    /* Empty the ring (the caller owns the buffer; it is outside the queue line). */
    if (size && depth) {
        const uint64_t span = (uint64_t)size * depth;
        if (span <= 0x1000000ull && buf >= 0x10000u && (uint64_t)buf + span <= 0xFFFF0000ull)
            memset(vm_base + buf, 0, (size_t)span);
    }

    uint8_t line[128];
    memset(line, 0, sizeof line);
    lfq_w32(line + 0x10, size);
    lfq_w32(line + 0x14, depth);
    lfq_w64(line + 0x18, (uint64_t)buf);          /* PPU2SPU: no |1 on the buffer pointer */
    line[0x20] = 0xFF; line[0x21] = 0xFF; line[0x22] = 0xFF; line[0x23] = 0xFF; /* m_bs[] = -1 */
    lfq_w32(line + 0x24, LFQ_DIR_PPU2SPU);        /* forced: the SPU consumer implements PPU2SPU */
    lfq_w32(line + 0x28, 0);                      /* m_v1   */
    lfq_w32(line + 0x2C, 0);                      /* init   */
    lfq_w16(line + 0x30, 0);                      /* push2  */
    lfq_w16(line + 0x50, 0);                      /* pop2   */
    lfq_w64(line + 0x70, (uint64_t)owner);        /* m_eaSignal <- pTasksetOrSpurs */
    lfq_w32(line + 0x78, 0);                      /* m_v2   */
    lfq_w32(line + 0x7C, 0);                      /* m_eq_id */

    spu_lockline_lock();
    memcpy(vm_base + q, line, sizeof line);
    if (spu_coh_is_reserved(q & ~127u)) spu_coh_notify_write(q & ~127u);
    spu_lockline_unlock();

    static int n = 0;
    if (n < 8) {
        n++;
        fprintf(stderr, "[gow3-lfq] Init#%d owner=0x%08X q=0x%08X buf=0x%08X "
                "size=%u depth=%u dir_in=%u -> dir=%u (PPU2SPU)\n",
                n, owner, q, buf, size, depth, dir_in, LFQ_DIR_PPU2SPU);
        lfq_log_line("  line", q, line);
        fflush(stderr);
    }
    ctx->gpr[3] = 0;
}

/* _cellSpursLFQueuePushBody(queue, buffer, isBlocking) */
static void hle_lfq_push_body(ppu_context* ctx)
{
    const uint32_t q  = (uint32_t)ctx->gpr[3];
    const uint32_t body = (uint32_t)ctx->gpr[4];
    const uint32_t is_blocking = (uint32_t)ctx->gpr[5];

    uint32_t ret = 0;
    if (!q || !body) ret = LFQ_ERR_NULL;
    else if ((q & 127u) || (body & 15u)) ret = LFQ_ERR_ALIGN;

    int err_logs = 0;
    int wait_logs = 0;
    uint64_t spins = 0;
    uint64_t wait_t0 = 0, wait_last_log = 0;
    static uint32_t push_no = 0;

    while (!ret) {
        spu_lockline_lock();
        uint8_t line[128];
        memcpy(line, vm_base + q, sizeof line);

        const uint32_t size    = lfq_r32(line + 0x10);
        const uint32_t depth   = lfq_r32(line + 0x14);
        const uint64_t buf64   = lfq_r64(line + 0x18);
        const uint32_t dir     = lfq_r32(line + 0x24);

        if (dir != LFQ_DIR_PPU2SPU) {
            spu_lockline_unlock();
            ret = LFQ_ERR_PERM;
            break;
        }
        if (!size || size > 0x4000u || (size & 15u) ||
            !depth || depth > 0x7fffu || !buf64) {
            spu_lockline_unlock();
            ret = LFQ_ERR_INVAL;
            break;
        }

        const uint32_t buf = (uint32_t)(buf64 & ~1ull);
        const int32_t h1 = (int16_t)lfq_r16(line + 0x00);
        const int32_t h4 = (int16_t)lfq_r16(line + 0x06);
        const int32_t pos = (int16_t)lfq_r16(line + 0x0E);
        const int32_t mod = (int32_t)depth * 2;

        int32_t used = pos - h1;
        if (used < 0) used += mod;

        if (used >= (int32_t)depth) {
            /* Queue full: GetPushPointer with useEventQueue=0 spins (blocking)
             * or reports CELL_SYNC_ERROR_AGAIN (non-blocking). */
            spu_lockline_unlock();
            if (!is_blocking) {
                ret = LFQ_ERR_AGAIN;
                break;
            }
            const uint64_t now = lfq_now_ms();
            if (wait_logs == 0) {
                wait_logs = 1;
                wait_t0 = wait_last_log = now;
                fprintf(stderr, "[gow3-lfq] Push blocking-wait ENTER q=0x%08X body=0x%08X "
                        "h8=%d h1=%d h4=%d depth=%u use=%d total_pushes=%u\n",
                        q, body, (int)pos, (int)h1, (int)h4, depth, (int)used, push_no);
                lfq_dump_line("wait", q, line);
            } else if (now - wait_last_log >= 2000u) {
                wait_last_log = now;
                fprintf(stderr, "[gow3-lfq] Push blocking-wait STILL q=0x%08X waited=%llums "
                        "spins=%llu total_pushes=%u: pop1={%04X,%04X,%04X,%04X} "
                        "push1={%04X,%04X,%04X,%04X} hs1[0..3]=%04X,%04X,%04X,%04X "
                        "hs2[0..3]=%04X,%04X,%04X,%04X\n",
                        q, (unsigned long long)(now - wait_t0), (unsigned long long)spins,
                        push_no,
                        lfq_r16(line + 0x00), lfq_r16(line + 0x02), lfq_r16(line + 0x04), lfq_r16(line + 0x06),
                        lfq_r16(line + 0x08), lfq_r16(line + 0x0A), lfq_r16(line + 0x0C), lfq_r16(line + 0x0E),
                        lfq_r16(line + 0x32), lfq_r16(line + 0x34), lfq_r16(line + 0x36), lfq_r16(line + 0x38),
                        lfq_r16(line + 0x52), lfq_r16(line + 0x54), lfq_r16(line + 0x56), lfq_r16(line + 0x58));
                fflush(stderr);
            }
            spins++;
            if ((spins & 63ull) == 0) lfq_wake_consumer(q);
#ifdef _WIN32
            if ((spins & 63ull) == 0) Sleep(1); else SwitchToThread();
#else
            if ((spins & 63ull) == 0) usleep(1000); else sched_yield();
#endif
            continue;
        }

        /* GetPushPointer: reserve slot `pos` and advance push1.m_h8. */
        const int32_t pointer = pos;
        const uint16_t new_h8 = (uint16_t)((pointer + 1 >= mod) ? 0 : pointer + 1);
        const int32_t slot = (pointer >= (int32_t)depth) ? pointer - (int32_t)depth : pointer;
        const uint32_t dst = buf + (uint32_t)slot * size;
        if (dst < 0x10000u || (uint64_t)dst + size > 0xFFFF0000ull) {
            spu_lockline_unlock();
            ret = LFQ_ERR_INVAL;
            break;
        }

        /* Body copy (before CompletePushPointer publishes the slot). */
        uint8_t body_copy[0x4000];
        memcpy(body_copy, vm_base + body, size);
        memcpy(vm_base + dst, body_copy, size);
        if (spu_coh_is_reserved(dst & ~127u)) spu_coh_notify_write(dst & ~127u);

        /* CompletePushPointer(queue, pointer, NULL), from RPCS3 cellSync.cpp:
         * the PPU2SPU side with push2.pack == 0 for the plain (non-hole) case;
         * the pack/hs1 branch is kept for completeness. */
        const uint16_t pack  = lfq_r16(line + 0x30);
        const uint16_t p3_h5 = lfq_r16(line + 0x08);
        const uint16_t p3_h6 = lfq_r16(line + 0x0A);

        int32_t var1 = pointer - (int32_t)p3_h5;
        if (var1 < 0) var1 += mod;
        int32_t var2 = h4 - h1;
        if (var2 < 0) var2 += mod;

        int32_t shift = 15 - var1;
        uint16_t bit;
        if ((shift & 0x30) != 0) bit = 0;
        else bit = (uint16_t)(1u << (shift & 31));

        const int32_t n9 = lfq_clz16((uint16_t)~(uint16_t)(bit | p3_h6));
        const uint16_t raw5 = (uint16_t)(p3_h6 | bit);
        const uint16_t v5 = ((n9 & 0x30) != 0) ? 0 : (uint16_t)((uint32_t)raw5 << n9);
        int32_t var3 = (int32_t)p3_h5 + n9;
        if (var3 >= mod) var3 -= mod;

        int32_t var4 = (int32_t)((pack >> 10) & 0x1f) - (int32_t)((pack >> 5) & 0x1f);
        if (var4 < 0) var4 += 0x1e;

        uint16_t new_pack = pack;
        uint32_t var6 = 0xFFFFFFFFu;
        if (var2 + var4 <= 15 && (((pack >> 10) & 0x1f) != (pack & 0x1f))) {
            int32_t var11 = (int32_t)((pack >> 10) & 0x1f);
            if (var11 >= 15) var11 -= 15;
            uint32_t f12 = (pack >> 10) & 0x1f;
            if (f12 == 0x1du) f12 = 0;
            else f12 = (f12 + 1u) << 10;
            new_pack = (uint16_t)(((uint32_t)pack & 0x83ffu) | f12);
            var6 = lfq_r16(line + 0x32 + 2u * ((uint32_t)var11 & 15u));
        }

        lfq_w16(line + 0x08, (uint16_t)var3);
        lfq_w16(line + 0x0A, v5);
        lfq_w16(line + 0x30, new_pack);
        lfq_w16(line + 0x0E, new_h8);

        memcpy(vm_base + q, line, sizeof line);
        if (spu_coh_is_reserved(q & ~127u)) spu_coh_notify_write(q & ~127u);
        spu_lockline_unlock();

        /* The new slot is visible: wake the SPU consumer. */
        lfq_wake_consumer(q);

        push_no++;
        if (push_no <= 12 || (push_no % 256u) == 0) {
            fprintf(stderr, "[gow3-lfq] Push#%u tid=%llu q=0x%08X body=0x%08X blocking=%u "
                    "-> pos=%d slot=%d dst=0x%08X size=%u depth=%u pack=%04X->%04X var6=0x%X\n",
                    push_no, (unsigned long long)ctx->thread_id, q, body, is_blocking,
                    (int)pointer, (int)slot, dst,
                    size, depth, pack, new_pack, var6);
            if (push_no <= 12) lfq_log_body("  in", body, body_copy, size);
            lfq_log_line("  line", q, line);
            fflush(stderr);
        }
        if (var6 != 0xFFFFFFFFu) {
            static int sn = 0;
            if (sn < 8) {
                sn++;
                fprintf(stderr, "[gow3-lfq] Push complete-signal var6=0x%04X q=0x%08X\n",
                        var6, q);
                fflush(stderr);
            }
        }
        ret = 0;
        break;
    }

    if (ret && err_logs < 8) {
        err_logs++;
        fprintf(stderr, "[gow3-lfq] Push q=0x%08X body=0x%08X blocking=%u -> error 0x%08X\n",
                q, body, is_blocking, ret);
        fflush(stderr);
    }
    ctx->gpr[3] = (uint64_t)(int64_t)(int32_t)ret;
}

/*
 * TEMP diagnostic: cellSpursReadyCountStore (0xF843818D).
 * Logs every call (lr = return address in the caller, wid, value) to stderr
 * and forwards to the SDK implementation. GOW3_RCS_LOG=1 enables the log.
 */
extern "C" int cellSpursReadyCountStore(void* spurs, uint32_t wid, uint32_t value);
static volatile long g_rcs_total = 0;
static volatile long g_rcs_wid[16];
static volatile uint32_t g_rcs_last[16];
static void hle_spurs_ready_count_store(ppu_context* ctx)
{
    const uint32_t spurs = (uint32_t)ctx->gpr[3];
    const uint32_t wid   = (uint32_t)ctx->gpr[4];
    const uint32_t value = (uint32_t)ctx->gpr[5];
    const uint32_t lr    = (uint32_t)ctx->lr;
    int rc = cellSpursReadyCountStore((void*)(uintptr_t)spurs, wid, value);
    static volatile long total = 0, logged = 0;
    long n = ++total;
    g_rcs_total = n;
    if (wid < 16) { g_rcs_wid[wid]++; g_rcs_last[wid] = value; }
    static int on = -1;
    if (on < 0) on = getenv("GOW3_RCS_LOG") ? 1 : 0;
    if (on && spurs != 0x70039C80u && (logged < 3000 || (n & 511) == 0)) {
        logged++;
        fprintf(stderr, "[gow3-rcs] #%ld lr=0x%08X spurs=0x%08X wid=%u val=%u rc=%d\n",
                n, lr, spurs, wid, value, rc);
        if (logged == 3000) fprintf(stderr, "[gow3-rcs] per-call log capped at 3000 (total keeps counting)\n");
        fflush(stderr);
    }
    ctx->gpr[3] = (uint64_t)(int64_t)(int32_t)rc;
}

void ps3_sampler_start(void);

#ifdef _WIN32
/* Diagnostic mirror of ppu_thread_info (runtime/syscalls/sys_ppu_thread.h).
 * Included without pulling the SDK header in so ppu_context keeps using the
 * generated ppu_recomp.h definition. Field order/types must match the SDK. */
struct Gow3ThreadInfoMirror {
    int          state;
    ppu_context  ctx;
    char         name[64];
    int32_t      priority;
    int64_t      exit_status;
    int          joinable;
    int          joining;
    uint32_t     stack_addr;
    uint32_t     stack_size;
    uint64_t     entry_addr;
    uint64_t     tls_addr;
    uint32_t     prof_pc;
    int          blocked;
    HANDLE       host_thread;
    DWORD        host_tid;
    HANDLE       finish_event;
};
extern "C" Gow3ThreadInfoMirror g_ppu_threads[64];
extern "C" ppu_context* volatile g_ppu_main_ctx;

static HANDLE g_main_host_handle = NULL;

static unsigned long long thread_cpu_us(HANDLE h)
{
    if (!h) return 0;
    FILETIME c, e, k, u;
    if (!GetThreadTimes(h, &c, &e, &k, &u)) return 0;
    ULARGE_INTEGER ku, uu;
    ku.LowPart = k.dwLowDateTime; ku.HighPart = k.dwHighDateTime;
    uu.LowPart = u.dwLowDateTime; uu.HighPart = u.dwHighDateTime;
    return (ku.QuadPart + uu.QuadPart) / 10ull;
}

static DWORD WINAPI thread_dump_thread(LPVOID)
{
    int raw = 0;
    for (;;) {
        Sleep(2500);
        raw = 0;
        fprintf(stderr, "[tdump] ----------------\n");
        if (const char* e = getenv("GOW3_TDUMP_RAW")) raw = atoi(e);
        /* Main thread context lives on ppu_run's stack (g_ppu_main_ctx). */
        if (g_ppu_main_ctx) {
            ppu_context* mc = (ppu_context*)g_ppu_main_ctx;
            unsigned long long cpu = thread_cpu_us(g_main_host_handle);
            fprintf(stderr, "[tdump] main cpu=%llums cia=0x%08X lr=0x%08X r1=0x%08X r3=0x%08X r11=0x%08X r12=0x%08X%s",
                    cpu / 1000ull, (unsigned)mc->cia, (unsigned)mc->lr,
                    (unsigned)mc->gpr[1], (unsigned)mc->gpr[3],
                    (unsigned)mc->gpr[11], (unsigned)mc->gpr[12], "\n");
            if (raw) {
                fprintf(stderr, "[tdump] main gprs r0=%08X r2=%08X r4=%08X r5=%08X r6=%08X r7=%08X r8=%08X r9=%08X r10=%08X r28=%08X r29=%08X r30=%08X r31=%08X\n",
                        (unsigned)mc->gpr[0], (unsigned)mc->gpr[2], (unsigned)mc->gpr[4],
                        (unsigned)mc->gpr[5], (unsigned)mc->gpr[6], (unsigned)mc->gpr[7],
                        (unsigned)mc->gpr[8], (unsigned)mc->gpr[9], (unsigned)mc->gpr[10],
                        (unsigned)mc->gpr[28], (unsigned)mc->gpr[29], (unsigned)mc->gpr[30],
                        (unsigned)mc->gpr[31]);
            }
        }
        for (int i = 0; i < 64; i++) {
            unsigned tid = 0, cia = 0;
            const char* name = NULL;
            if (!ppu_prof_snapshot(i, &tid, &cia, &name)) continue;
            unsigned long long cpu = i == 0 ? thread_cpu_us(g_main_host_handle) : ppu_thread_cpu_us(tid);
            if (i == 0) continue;  /* main printed above with real host CPU */
            Gow3ThreadInfoMirror* t = &g_ppu_threads[i];
            int ok = (t->state != 0 && t->ctx.thread_id == tid);
            fprintf(stderr, "[tdump] slot=%d tid=%u cia=0x%08X cpu=%llums name=%s raw=%d state=%d blk=%d prof=0x%08X ctxcia=0x%08X lr=0x%08X htid=%u%s",
                    i, tid, cia, cpu / 1000ull, name ? name : "",
                    ok, t->state, t->blocked, t->prof_pc, (unsigned)t->ctx.cia,
                    (unsigned)t->ctx.lr, (unsigned)t->host_tid, "\n");
            if (raw && ok) {
                ppu_context* c = &t->ctx;
                fprintf(stderr, "[tdump]   r1=%08X r3=%08X r4=%08X r7=%08X r8=%08X r9=%08X r10=%08X r11=%08X r28=%08X r29=%08X r30=%08X r31=%08X\n",
                        (unsigned)c->gpr[1], (unsigned)c->gpr[3], (unsigned)c->gpr[4],
                        (unsigned)c->gpr[7], (unsigned)c->gpr[8], (unsigned)c->gpr[9],
                        (unsigned)c->gpr[10], (unsigned)c->gpr[11], (unsigned)c->gpr[28],
                        (unsigned)c->gpr[29], (unsigned)c->gpr[30], (unsigned)c->gpr[31]);
            }
            if (ok && tid == 11 && getenv("GOW3_T11_DUMP")) {
                ppu_context* c = &t->ctx;
                uint32_t sp = (uint32_t)c->gpr[1], st = (uint32_t)c->gpr[31];
                /* Outer func_001E66FC frame: func_001E59C8 does r1 -= 0xB0.
                 * r31 points at the stream descriptor; the loader state
                 * struct sits at outer_sp + 0x98 (right after it). */
                uint32_t outer = sp + 0xB0u;
                fprintf(stderr, "[tdump] t11 desc[%08X]=", st);
                for (int k = 0; k < 8; k++) fprintf(stderr, "%08X ", vm_read32(st + (uint32_t)(k * 4)));
                fprintf(stderr, "\n[tdump] t11 anim[%08X]=", outer + 0x98u);
                for (int k = 0; k < 16; k++) fprintf(stderr, "%08X ", vm_read32(outer + 0x98u + (uint32_t)(k * 4)));
                fprintf(stderr, "\n[tdump] t11 g+0x398=%08X g+0x39C=%08X g+0x158=%08X g+0x1=%02X g+0x0=%08X\n",
                        vm_read32(0x588E50u + 0x398u), vm_read32(0x588E50u + 0x39Cu),
                        vm_read32(0x588E50u + 0x158u), vm_read32(0x588E50u) >> 8 & 0xFFu,
                        vm_read32(0x588E50u));
            }
        }
        if (getenv("GOW3_GCM_SAMPLE")) {
            LARGE_INTEGER fq, t0, tn;
            QueryPerformanceFrequency(&fq);
            QueryPerformanceCounter(&t0);
            Gow3ThreadInfoMirror* t11 = NULL;
            for (int i = 0; i < 64; i++)
                if (g_ppu_threads[i].state && g_ppu_threads[i].ctx.thread_id == 11) { t11 = &g_ppu_threads[i]; break; }
            uint32_t lp = 0xFFFFFFFFu, lg = 0xFFFFFFFFu;
            int nt = 0;
            for (long k = 0; k < 6000000L && nt < 48; k++) {
                uint32_t put = vm_read32(0x20002000u), get = vm_read32(0x20002004u);
                if (put != lp || get != lg) {
                    QueryPerformanceCounter(&tn);
                    double ms = (double)(tn.QuadPart - t0.QuadPart) * 1000.0 / (double)fq.QuadPart;
                    fprintf(stderr, "[tdump] gcmt %7.1fms put=0x%08X get=0x%08X delta=%d", ms, put, get, (int)(put - get));
                    if (t11) {
                        ppu_context* c11 = &t11->ctx;
                        fprintf(stderr, " | t11 cia=%08X lr=%08X r3=%08X r7=%08X r8=%08X r10=%08X r30=%08X r31=%08X",
                                (unsigned)c11->cia, (unsigned)c11->lr, (unsigned)c11->gpr[3],
                                (unsigned)c11->gpr[7], (unsigned)c11->gpr[8], (unsigned)c11->gpr[10],
                                (unsigned)c11->gpr[30], (unsigned)c11->gpr[31]);
                    }
                    fprintf(stderr, "\n");
                    lp = put; lg = get; nt++;
                }
                if ((k & 0x3FF) == 0) Sleep(0);
            }
            QueryPerformanceCounter(&tn);
            fprintf(stderr, "[tdump] gcmt end after %.1fms transitions=%d\n",
                    (double)(tn.QuadPart - t0.QuadPart) * 1000.0 / (double)fq.QuadPart, nt);
        }
        if (const char* ml = getenv("GOW3_DUMP_MEM")) {
            const char* p = ml;
            while (*p) {
                while (*p == ',' || *p == ' ') p++;
                if (!*p) break;
                char* end = NULL;
                unsigned long a = strtoul(p, &end, 16);
                if (end == p) break;
                p = end;
                fprintf(stderr, "[tdump] mem[0x%08lX] = %08X %08X %08X %08X\n",
                        a, vm_read32((uint32_t)a), vm_read32((uint32_t)a + 4),
                        vm_read32((uint32_t)a + 8), vm_read32((uint32_t)a + 12));
            }
        }
        fflush(stderr);
    }
    return 0;
}

/* TEMP diagnostic: periodic snapshot of the GOW3 WwsJob / Big SPURS state,
 * printed only when something changes (GOW3_SPURS_MON=<ms>, default 100). */
struct Gow3SpursMonSnap {
    uint32_t gates[3];
    uint32_t g58, g18, g6c, enabled, flagw, sig;
    uint8_t busy[3], ready[16], cont[16], state[16];
    uint32_t ring[4][3];
    long rcs_total;
    long rcs_wid[12];
    uint32_t rcs_last[12];
};
static DWORD WINAPI spurs_mon_thread(LPVOID)
{
    int ms = 100;
    if (const char* e = getenv("GOW3_SPURS_MON")) { int v = atoi(e); if (v > 0) ms = v; }
    struct Gow3SpursMonSnap prev, cur;
    memset(&prev, 0, sizeof prev);
    int have = 0, prints = 0;
    for (;;) {
        Sleep((DWORD)ms);
        memset(&cur, 0, sizeof cur);
        const uint32_t g = 0x649E80u, sp = 0x70038C80u;
        for (int i = 0; i < 3; i++) cur.gates[i] = vm_read32(g + 0x40u + 4u * (uint32_t)i);
        cur.g58 = vm_read32(g + 0x58u);
        cur.g18 = vm_read32(g + 0x18u);
        cur.g6c = vm_read32(g + 0x6Cu);
        for (int i = 0; i < 3; i++) cur.busy[i] = vm_read8(g + 0x30u + (uint32_t)i);
        for (int i = 0; i < 16; i++) {
            cur.ready[i] = vm_read8(sp + (uint32_t)i);
            cur.cont[i]  = vm_read8(sp + 0x20u + (uint32_t)i);
            cur.state[i] = vm_read8(sp + 0x80u + (uint32_t)i);
        }
        cur.enabled = vm_read32(sp + 0xB0u);
        cur.flagw   = vm_read32(sp + 0x6Cu);
        cur.sig     = vm_read16(sp + 0x70u);
        static const uint32_t rb[4] = { 0x73AC2620u, 0x73AD68A0u, 0x73AEAB20u, 0x7150D750u };
        for (int i = 0; i < 4; i++) {
            cur.ring[i][0] = vm_read32(rb[i] + 0u);
            cur.ring[i][1] = vm_read32(rb[i] + 4u);
            cur.ring[i][2] = vm_read32(rb[i] + 8u);
        }
        cur.rcs_total = g_rcs_total;
        for (int i = 0; i < 12; i++) { cur.rcs_wid[i] = g_rcs_wid[i]; cur.rcs_last[i] = g_rcs_last[i]; }
        if (have && memcmp(&prev, &cur, sizeof cur) == 0) continue;
        if (prints >= 1500) continue;
        prints++;
        prev = cur; have = 1;
        {
            char lb[512]; int lp = 0;
            lp += snprintf(lb + lp, sizeof lb - (size_t)lp,
                "[spurs-mon] #%d t=%llu gates=%08X,%08X,%08X busy=%u%u%u g58=%u g18=%u g6c=%08X ready=",
                prints, (unsigned long long)GetTickCount64(), cur.gates[0], cur.gates[1], cur.gates[2],
                cur.busy[0], cur.busy[1], cur.busy[2], cur.g58, cur.g18, cur.g6c);
            for (int i = 0; i < 12; i++) lp += snprintf(lb + lp, sizeof lb - (size_t)lp, "%02X", cur.ready[i]);
            lp += snprintf(lb + lp, sizeof lb - (size_t)lp, " cont=");
            for (int i = 0; i < 12; i++) lp += snprintf(lb + lp, sizeof lb - (size_t)lp, "%02X", cur.cont[i]);
            lp += snprintf(lb + lp, sizeof lb - (size_t)lp, " state=");
            for (int i = 0; i < 12; i++) lp += snprintf(lb + lp, sizeof lb - (size_t)lp, "%02X", cur.state[i]);
            lp += snprintf(lb + lp, sizeof lb - (size_t)lp,
                " ring0=%08X/%u ring1=%08X/%u ring2=%08X/%u ringM=%08X/%u rcs=%ld[6=%ld,7=%ld,8=%ld,9=%ld,10=%ld,11=%ld last7=%u,8=%u,9=%u,10=%u,11=%u] en=%08X fw=%08X sig=%04X\n",
                cur.ring[0][0], cur.ring[0][2], cur.ring[1][0], cur.ring[1][2],
                cur.ring[2][0], cur.ring[2][2], cur.ring[3][0], cur.ring[3][2],
                cur.rcs_total, cur.rcs_wid[6], cur.rcs_wid[7], cur.rcs_wid[8], cur.rcs_wid[9], cur.rcs_wid[10], cur.rcs_wid[11],
                cur.rcs_last[7], cur.rcs_last[8], cur.rcs_last[9], cur.rcs_last[10], cur.rcs_last[11],
                cur.enabled, cur.flagw, cur.sig);
            fputs(lb, stderr);
            fflush(stderr);
        }
    }
    return 0;
}
#endif

extern "C" void ps3_load_prx_modules(void)
{
    /* Context overrides take priority over the generic NID table. */
    ps3_hle_register_ctx(0x011EE38Bu, "_cellSpursLFQueueInitialize", hle_lfq_initialize);
    ps3_hle_register_ctx(0x8A85674Du, "_cellSpursLFQueuePushBody", hle_lfq_push_body);
    ps3_hle_register_ctx(0xF843818Du, "cellSpursReadyCountStore", hle_spurs_ready_count_store);
    fprintf(stderr, "[gow3-lfq] HLE overrides registered: "
            "_cellSpursLFQueueInitialize(0x011EE38B), _cellSpursLFQueuePushBody(0x8A85674D), "
            "cellSpursReadyCountStore(0xF843818D)\n");
    /* SPU job-module overlays.
     *
     * The WwsJob policy module (image 90) streams each job module from the
     * EBOOT into local store at 0x4000 with plain MFC GETs (0x4000-byte
     * chunks) and branches into it. Those modules are the four EBOOT SPU
     * images lifted as ids 5..8; without a registered overlay the PM context
     * only knows image 90, every branch into 0x4000+ misses, and the job runs
     * in the SPU interpreter. Register each EBOOT source span as resident
     * code so spu_overlay_note_get marks the PM context and indirect dispatch
     * resolves the branches to the lifted functions. content_ea is the first
     * GET source (EBOOT vaddr = file offset + 0x10000; PT_LOAD at ELF +0x80);
     * span is the PT_LOAD p_filesz, the code range covered by the lifted
     * function table (load_lsa 0x4000 is the modules' link address). Data
     * GETs above the span do not disturb residency.
     *   image 5 spu_0004_at_00493700: EA 0x004A3780, span 0x12160
     *   image 6 spu_0005_at_004A6180: EA 0x004B6200, span 0x22580
     *   image 7 spu_0006_at_004C9080: EA 0x004D9100, span 0x16950
     *   image 8 spu_0007_at_004E0000: EA 0x004F0080, span 0x076A0
     * GOW3_SPU_OVERLAYS=0 keeps the old interpreter fallback for A/B. */
    {
        const char* ovl = getenv("GOW3_SPU_OVERLAYS");
        if (!ovl || strcmp(ovl, "0") != 0) {
            static const struct { uint32_t ea, span; int image; } job_ovl[4] = {
                { 0x004A3780u, 0x12160u, 5 },
                { 0x004B6200u, 0x22580u, 6 },
                { 0x004D9100u, 0x16950u, 7 },
                { 0x004F0080u, 0x076A0u, 8 },
            };
            for (int i = 0; i < 4; i++)
                spu_overlay_register_region(job_ovl[i].ea, job_ovl[i].span, job_ovl[i].image);
            fprintf(stderr, "[gow3-ovl] SPU job-module overlays registered: "
                    "img5@0x004A3780+0x12160 img6@0x004B6200+0x22580 "
                    "img7@0x004D9100+0x16950 img8@0x004F0080+0x076A0\n");
        } else {
            fprintf(stderr, "[gow3-ovl] SPU job-module overlays disabled (GOW3_SPU_OVERLAYS=0)\n");
        }
    }
    /* Make the SDK sampler (PS3_SAMPLE=<ms>) reachable from this port. */
    ps3_sampler_start();
#ifdef _WIN32
    if (getenv("GOW3_THREAD_DUMP")) {
        DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(),
                        &g_main_host_handle, 0, FALSE, DUPLICATE_SAME_ACCESS);
        CreateThread(NULL, 0, thread_dump_thread, NULL, 0, NULL);
        fprintf(stderr, "[tdump] thread state dump every 2.5 s enabled\n");
        fflush(stderr);
    }
    if (getenv("GOW3_SPURS_MON"))
        CreateThread(NULL, 0, spurs_mon_thread, NULL, 0, NULL);
#endif
}
