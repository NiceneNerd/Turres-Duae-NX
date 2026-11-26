/* Addresses in The Lord of the Rings: The Two Towers (GameCube, GLOE69) main.dol that the native
 * runtime uses. Forked from the ROTK port's runtime/src/game_addrs.h (MPL-2.0, see
 * docs/PROVENANCE.md); every value below was read out of *this* game's binary
 * (config/GLOE69/symbols.txt and dtk's disassembly under build/GLOE69/asm), never copied from
 * another game.
 *
 * Low-memory OS globals are the Dolphin OS ABI and are the same in every GameCube game; the statics
 * that follow them are this binary's.
 */
#pragma once

/* OS globals (low memory, fixed by the Dolphin OS ABI) */
#define OS_CURRENT_CONTEXT  0x800000D4u  /* OSContext* (__OSCurrentContext) */
#define OS_CURRENT_THREAD   0x800000E4u  /* OSThread*  (__OSCurrentThread) */
#define OS_INTERRUPT_MASK   0x800000C4u  /* __OSInterruptMask (OS) */
#define OS_USER_MASK        0x800000C8u  /* __OSUserInterruptMask */

/* __OSInterruptHandlerTable: a pointer in .sdata/.sbss, not a low-memory global (the SDK assigns it
 * in __OSInterruptInit). __OSSetInterruptHandler at 0x8012BB68 loads it from here:
 *   lwz r3, InterruptHandlerTable_804B3E20@sda21(r0) */
#define OS_INTERRUPT_TABLE_PTR 0x804B3E20u

/* OSThread.c statics, from __OSThreadInit (0x8012D9E4):
 *   lis r3, RunQueue_80492DD8@ha ; addi r28, r3, RunQueue_80492DD8@l
 *   addi r31, r28, 0x418        -> __OSDefaultThread (an OSThread)
 *   addi r3, r28, 0x730         -> __OSIdleContext (an OSContext), cleared by OSClearContext
 * The offsets are the SDK's struct layout and match the OSThread fields the runtime reads
 * (state +0x2C8, suspend +0x2CC, priority +0x2D0, queue +0x2DC). */
#define OS_RUNQUEUE         0x80492DD8u
#define OS_IDLE_CONTEXT     (OS_RUNQUEUE + 0x730)
#define OS_DEFAULT_THREAD   (OS_RUNQUEUE + 0x418)
#define OS_RUNQUEUE_BITS    0x804B3E70u
#define OS_RUNQUEUE_HINT    0x804B3E74u
#define OS_RESCHEDULE       0x804B3E78u

/* dvd.c statics: hang dumps only (di.c's di_dump). Not needed for emulation. */
#define DVD_EXECUTING        0u
#define DVD_PAUSE_FLAG       0u
#define DVD_PAUSING_FLAG     0u
#define DVD_FATAL_ERROR_FLAG 0u
#define DVD_CURR_COMMAND     0u
#define DVD_RESUME_FROM_HERE 0u
#define DVD_DUMMY_BLOCK      0u

/* functions */
#define FN_OSSaveContext                 0x8012AF20u  /* dtk does not name it; it is the SDK's
                                                        OSSaveContext: 0x80 bytes, directly before
                                                        OSLoadContext, as in every GC game */
#define FN_OSLoadContext                 0x8012AFA0u
#define FN_DecrementerExceptionCallback  0x80129FE8u
#define FN_OSReschedule                  0x8012E064u

/* OSContext layout (the SDK's; OSContext is the first member of OSThread) */
#define CTX_GPR   0x000
#define CTX_CR    0x080
#define CTX_LR    0x084
#define CTX_CTR   0x088
#define CTX_XER   0x08C
#define CTX_FPR   0x090
#define CTX_FPSCR 0x194
#define CTX_SRR0  0x198
#define CTX_SRR1  0x19C
#define CTX_STATE 0x1A2
#define CTX_GQR   0x1A4

#define MSR_EE 0x8000u

/* ---- TODO (T1): addresses still to be read out of this game's binary ------------------
 *
 * - The SOUND/DSP audio task's mailbox and the AI/DSP handshake addresses (ROTK's runtime has
 *   them in runtime/src/dsp.c as literals; find this game's).
 * - The game's own state words (widescreen anchoring currently uses no game state at all).
 * - The Bink decoder entry points (see docs/PORTING_REFERENCE.md §5.1).
 */
