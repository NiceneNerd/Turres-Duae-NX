/* Raise a Dolphin OS interrupt (__OS_INTERRUPT_*) the way __OSDispatchInterrupt would: unless the OS
 * or user mask has it masked, call the handler the game registered with __OSSetInterruptHandler
 * (InterruptHandlerTable at 0x80003040) with (interrupt, current context), in interrupt context.
 * Pending interrupts are latched one bit per source, as in the PI cause register: a source that
 * fires repeatedly while interrupts are disabled is delivered once when they are enabled again, and
 * a masked one stays pending until it is unmasked. */
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>

#include "game_addrs.h"
#include "runtime.h"

/* ROTK (and the SDK generally) keeps the handler table in .sdata behind a pointer; game_addrs.h names
 * that pointer. sonic-riders-recomp read a fixed low-memory address instead. */
static uint32_t interrupt_table(void) { return ld32(OS_INTERRUPT_TABLE_PTR); }

int dsp_irq_asserted(int id);  /* dsp.c */
int gx_cp_irq_asserted(void); /* gx_fifo.c */

static _Atomic uint32_t g_pending;  /* bit (0x80000000 >> id): raised, not delivered yet */
static _Atomic int g_posted;        /* a delivery item is queued */

/* SR_DETTRACE=1 (determinism tests): one line per interrupt handed to the game and per disc command,
 * with the game frame, the running thread and the function it is in; two machines' traces show the
 * first event that lands at a different point */
void det_trace(char type, uint32_t what) {
    static int on = -1;
    if (on < 0) on = getenv("SR_DETTRACE") != NULL;
    if (!on) return;
    uint32_t ppc_detclock_steps(void); int sched_on_guest_thread(void);
    rt_log("[dtr] %u %c%c %X cur %08X ctx %08X fn %08X lr %08X", ppc_detclock_steps(), type, sched_on_guest_thread() ? 'g' : 'h', what, ld32(OS_CURRENT_THREAD),
           ld32(OS_CURRENT_CONTEXT), g_ppc_cur_fn, g_ppc_cur_lr);
}

unsigned long long g_irq_delivered[32]; /* [beat]: how often each handler actually ran */
unsigned long long os_irq_delivered(int id) { return g_irq_delivered[id & 31]; }

static void dispatch_all(Cpu* ic, void* arg) {
    (void)arg;
    atomic_store(&g_posted, 0);
    uint32_t bits = atomic_exchange(&g_pending, 0);
    uint32_t table = interrupt_table();
    Cpu base = *ic;
    for (int id = 0; id < 32; id++) {
        uint32_t bit = 0x80000000u >> id;
        if (!(bits & bit)) continue;
        uint32_t mask = ld32(OS_INTERRUPT_MASK) | ld32(OS_USER_MASK);
        if (mask & bit) {
            atomic_fetch_or(&g_pending, bit);
            continue;
        }
        if (id >= 5 && id <= 7 && !dsp_irq_asserted(id)) {  /* acknowledged meanwhile: not pending any more */
            static unsigned long long dsp_skip;
            if (++dsp_skip < 8 || dsp_skip % 1000 == 0)
                rt_log("[irq] id %d raised but not asserted any more (skip %llu)", id, dsp_skip);
            continue;
        }
        if (id == 17 && !gx_cp_irq_asserted()) continue;
        uint32_t handler = table ? ld32(table + 4 * (uint32_t)id) : 0;
        if (id == 21) dbg_event(5, 0, 0);  /* DVD */
        if (!handler) continue;
        g_irq_delivered[id & 31]++;
        if (id == 24 && g_irq_delivered[id] <= 3)
            rt_log("[irq] VI handler %08X (thread %08X fn %08X lr %08X)", handler, ld32(OS_CURRENT_THREAD), g_ppc_cur_fn, g_ppc_cur_lr);
        det_trace('I', (uint32_t)id);
        *ic = base;
        ic->r[3] = (uint32_t)id;
        ic->r[4] = ld32(OS_CURRENT_CONTEXT);
        guest_call(ic, handler);
    }
}

unsigned long long g_irq_raised[32];   /* [beat]: how often each interrupt was raised */
unsigned long long os_irq_raised(int id) { return g_irq_raised[id]; }
void os_raise_interrupt(int id) {
    g_irq_raised[id & 31]++;
    if (id != 24) det_trace('R', (uint32_t)id);
    atomic_fetch_or(&g_pending, 0x80000000u >> id);
    if (!atomic_exchange(&g_posted, 1)) rt_irq_post(dispatch_all, NULL);
}

void os_irq_dump(void) {
    rt_log("[irq] pending %08X posted %d, OS mask %08X user mask %08X", atomic_load(&g_pending), atomic_load(&g_posted),
           ld32(OS_INTERRUPT_MASK), ld32(OS_USER_MASK));
}

/* latched interrupts that were masked: try again (called when interrupts are re-enabled) */
void os_irq_retry(void) {
    uint32_t mask = ld32(OS_INTERRUPT_MASK) | ld32(OS_USER_MASK);
    if ((atomic_load(&g_pending) & ~mask) && !atomic_exchange(&g_posted, 1)) rt_irq_post(dispatch_all, NULL);
}
