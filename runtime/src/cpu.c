/* CPU-side runtime for recompiled code: dispatch, supervisor state, timebase, diagnostics. */
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "recomp_table.h"
#include "runtime.h"

int g_ppc_trace;
volatile int g_ppc_count_on;
unsigned long long g_ppc_calls;
/* SR_BEAT_WIN=<lo>-<hi> (hex): a second counter for one address range ([beat]: does a module run?) */
uint32_t g_ppc_win_lo, g_ppc_win_hi;
unsigned long long g_ppc_win_calls;
volatile uint32_t g_ppc_cur_fn, g_ppc_cur_lr;
/* the Cpu the calling host thread is running guest code on: the crash handler dumps it */
_Thread_local Cpu* g_running_cpu;
void cpu_dump_regs(void) {
    Cpu* c = g_running_cpu;
    if (!c) { rt_log("[regs] no guest context on this thread"); return; }
    rt_log("[regs] fn %08X pc %08X lr %08X ctr %08X msr %08X xer %c%c%c cr %08X", g_ppc_cur_fn, c->pc, c->lr,
           c->ctr, c->msr, c->xer_so ? 'S' : '-', c->xer_ov ? 'O' : '-', c->xer_ca ? 'C' : '-',
           (uint32_t)(c->cr[0] << 28 | c->cr[1] << 29 | c->cr[2] << 30 | c->cr[3] << 31));
    for (int i = 0; i < 32; i += 8)
        rt_log("[regs] r%02d %08X %08X %08X %08X %08X %08X %08X %08X", i, c->r[i], c->r[i+1], c->r[i+2], c->r[i+3],
               c->r[i+4], c->r[i+5], c->r[i+6], c->r[i+7]);
    rt_log("[regs] r1 %08X: %08X %08X %08X %08X", c->r[1], ld32(c->r[1]), ld32(c->r[1]+4), ld32(c->r[1]+8), ld32(c->r[1]+12));
}
uint8_t* g_mod_hook_flags;

/* ---- dispatch: guest address -> recompiled function ---- */
static unsigned entry_index(uint32_t a) {
    unsigned lo = 0, hi = g_recomp_func_count;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (g_recomp_funcs[mid].addr < a) lo = mid + 1; else hi = mid;
    }
    return lo;
}
int ppc_is_entry(uint32_t a) {
    unsigned i = entry_index(a);
    return i < g_recomp_func_count && g_recomp_funcs[i].addr == a;
}
/* the entry of the function that contains an address (the diagnostics: which function drew) */
uint32_t ppc_function_at(uint32_t a) {
    unsigned lo = 0, hi = g_recomp_func_count;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (g_recomp_funcs[mid].addr <= a) lo = mid + 1; else hi = mid;
    }
    return lo ? g_recomp_funcs[lo - 1].addr : 0;
}
void ppc_dispatch(Cpu* c) {
    uint32_t a = c->pc;
    unsigned lo = entry_index(a);
    if (lo < g_recomp_func_count && g_recomp_funcs[lo].addr == a) {
        g_recomp_funcs[lo].fn(c);
        return;
    }
    rt_fatal("dispatch to %08X: not a function entry (lr %08X)", a, c->lr);
}

void ppc_host_call(Cpu* c, PpcFunc fn) { fn(c); }
void ppc_mod_run(Cpu* c) { ppc_dispatch(c); }

void ppc_unimplemented(Cpu* c, uint32_t addr, uint32_t insn) {
    rt_fatal("unimplemented instruction %08X at %08X (lr %08X)", insn, addr, c->lr);
}
void ppc_trap(Cpu* c, uint32_t addr) { rt_fatal("trap at %08X (lr %08X)", addr, c->lr); }
/* function-entry ring buffer (SR_WATCHDOG=seconds turns it on; dumped by the watchdog) */
#define TRACE_RING 4096
static volatile uint32_t g_trace_ring[TRACE_RING];
static volatile unsigned g_trace_pos;
void ppc_trace_enter(uint32_t addr) { g_trace_ring[g_trace_pos++ % TRACE_RING] = addr; }

void ppc_float_report(uint32_t addr, double ref, double got) {
    static int n;
    if (n++ < 20) rt_log("[floatcheck] %08X: double-then-single %.9g, single %.9g", addr, ref, got);
}

void ppc_sum_report(uint32_t site, int reg) {
    static int n;
    if (n++ < 20) rt_log("[sumcheck] the call at %08X changed %s%d outside its register summary", site, reg < 32 ? "r" : "f",
                         reg & 31);
}
void cpu_dump_trace(void) {
    unsigned p = g_trace_pos;
    enum { SHOW = 256 };
    rt_log("[trace] last %u function entries (oldest first):", SHOW);
    for (unsigned i = TRACE_RING - SHOW; i < TRACE_RING; i++) {
        uint32_t a = g_trace_ring[(p + i) % TRACE_RING];
        if (a) rt_log("[trace]   %08X", a);
    }
}
void ppc_cr_poisoned(Cpu* c, int bit, uint32_t addr) { rt_fatal("CR bit %d read after it was dropped, at %08X", bit, addr); (void)c; }

/* ---- timebase: 40.5 MHz (bus clock / 4) ---- */
static _Atomic uint64_t g_t0;
/* a cheap monotonic clock (platform_now_ns): the game reads the time base constantly (mftb, OSGetTime)
 * and the renderer times its work; on the Switch, CLOCK_REALTIME went through the time service */
static uint64_t host_ns(void) { return platform_now_ns(); }
/* rt_clock_hold: while the host pauses the game (iOS background, lock screen) the time base stands still
 * and carries on from the same value afterwards. A running clock made the pause look like a stalled disc
 * read: the SDK's drive timeout alarm fired on waking and the game showed its "An error has occurred" screen. */
static _Atomic int g_clock_held;
static _Atomic uint64_t g_clock_held_ns;  /* time since boot when held */
uint64_t rt_ticks(void) {
    if (atomic_load(&g_clock_held)) return atomic_load(&g_clock_held_ns) * 81 / 2000;
    return (host_ns() - atomic_load(&g_t0)) * 81 / 2000;  /* ns * 40.5e6 / 1e9 */
}
void rt_clock_hold(int on) {
    if (on == atomic_load(&g_clock_held)) return;
    if (on) {
        atomic_store(&g_clock_held_ns, host_ns() - atomic_load(&g_t0));
        atomic_store(&g_clock_held, 1);
    } else {
        atomic_store(&g_t0, host_ns() - atomic_load(&g_clock_held_ns));  /* before the flag clears */
        atomic_store(&g_clock_held, 0);
    }
}
/* SR_DETCLOCK=1 (online play groundwork, docs/ONLINE.md): the time the game reads follows the game, not
 * the host clock. Each game frame end (frame_pacing.c) moves it on by one 60 Hz frame; within a frame,
 * each guest thread has its own count that moves on one tick per read, so a thread's readings depend
 * only on what it ran, and loops that wait for time to pass still see it pass. (The runtime's own
 * timing, rt_ticks(), stays on the host clock.) */
#define DET_TICKS_PER_STEP 675000u  /* 40.5 MHz / 60 */
static int g_detclock = -1;
static uint32_t g_det_step;
typedef struct { uint32_t ctx, step; uint64_t reads; } DetThread;
static DetThread g_det_threads[32];
int ppc_detclock(void) {
    if (g_detclock < 0) { const char* e = getenv("SR_DETCLOCK"); g_detclock = e && atoi(e) != 0; }
    return g_detclock;
}
void ppc_detclock_force(void) { g_detclock = 1; }  /* netplay.c: recording, replay and online play need it */
void ppc_detclock_step(void) { g_det_step++; }
uint32_t ppc_detclock_steps(void) { return g_det_step; }
uint64_t ppc_detclock_base(void) { return 40500000ull * 60 + (uint64_t)g_det_step * DET_TICKS_PER_STEP; }  /* this frame's start */
uint64_t ppc_timebase(void) {
    if (!ppc_detclock()) return rt_ticks();
    const uint8_t* cp = mem_phys(0x800000D4u);  /* OS_CURRENT_CONTEXT: the running guest thread */
    uint32_t ctx = (uint32_t)cp[0] << 24 | (uint32_t)cp[1] << 16 | (uint32_t)cp[2] << 8 | cp[3];
    DetThread* t = NULL;
    for (int i = 0; i < 32 && !t; i++)
        if (g_det_threads[i].ctx == ctx || g_det_threads[i].ctx == 0) t = &g_det_threads[i];
    if (!t) t = &g_det_threads[31];
    if (t->ctx != ctx || t->step != g_det_step) { t->ctx = ctx; t->step = g_det_step; t->reads = 0; }
    /* a fixed start (a minute in), then one frame per step; a thread reading more than a frame's worth
     * of ticks in one step (a long wait loop) runs into the next frame's time, which is harmless */
    return 40500000ull * 60 + (uint64_t)g_det_step * DET_TICKS_PER_STEP + t->reads++;
}

/* ---- supervisor state ---- */
static uint32_t g_spr[1024];

uint32_t ppc_mfmsr(Cpu* c) { return c->msr; }
void ppc_mtmsr(Cpu* c, uint32_t v) {
    uint32_t old = c->msr;
    c->msr = v;
    if (!(old & 0x8000u) && (v & 0x8000u)) sched_interrupts_enabled(c);
}
uint32_t ppc_mfspr(Cpu* c, int spr) {
    (void)c;
    if (spr == 287) return 0x00083214;  /* PVR: Gekko */
    if (spr == 22) return sched_get_decrementer();
    return g_spr[spr & 1023];
}
void ppc_mtspr(Cpu* c, int spr, uint32_t v) {
    (void)c;
    if (spr == 22) sched_set_decrementer(v);  /* DEC: OSAlarm's timer */
    g_spr[spr & 1023] = v;
}
void ppc_rfi(Cpu* c, uint32_t addr) {
    /* Gekko `rfi`: MSR <- SRR1, PC <- SRR0. In this game the guest code that reaches one is the SDK's
     * real-mode machinery (Config24MB's BAT set-up, the SDR1 helpers at 0x8016535C/0x80165374, the TRK
     * prologue): they change MSR and continue at a known address.
     *   - SRR0 a function entry: run it here and return the way the helper would.
     *   - SRR0 anywhere else: it is either the helper's own continuation (the instruction after the
     *     rfi, which ends in blr) or the caller's LR (Config24MB rfis straight back to its caller);
     *     both mean "return to the caller", so returning from this function is correct.
     * A genuine exception return never gets here: the runtime delivers every exception it raises
     * natively (sched.c), and OSLoadContext, which ends the OS's own handlers, is native too. */
    uint32_t srr0 = ppc_mfspr(c, 26), srr1 = ppc_mfspr(c, 27);
    c->msr = srr1;
    if (srr0 >= 0x80000000u && srr0 < 0x80000000u + GUEST_RAM_SIZE && ppc_is_entry(srr0)) {
        c->pc = srr0;
        ppc_dispatch(c);
    }
    (void)addr;
}
void ppc_sc(Cpu* c, uint32_t addr) { (void)c; (void)addr; }  /* __OSSystemCall: sync + isync, nothing to do */

void cpu_init(Cpu* c) {
    memset(c, 0, sizeof *c);
    c->msr = 0x00002032;  /* FP, IR, DR set; EE clear (as at boot) */
    g_t0 = host_ns();
}

/* the single-precision tracking's checking build (ppc.h ppc_single_chk): log the first reports */
void ppc_single_report(uint32_t addr, double v) {
    static int n;
    if (n < 50) {
        n++;
        uint64_t b;
        memcpy(&b, &v, 8);
        rt_log("[recomp] operand at %08X is not single precision (%016llX): singleflow.py is wrong here", addr,
               (unsigned long long)b);
    }
}
