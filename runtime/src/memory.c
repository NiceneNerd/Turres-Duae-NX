/* Guest memory: a reserved window indexed by guest physical address (ppc.h). Only MEM1 and the
 * locked cache are backed. Host: VirtualAlloc / mmap. Switch: the platform layer will map heap pages
 * into a code-memory reservation, as SwitchWakerHD does (platform/switch). */
#include <string.h>

#include "runtime.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif !defined(__SWITCH__)
#include <sys/mman.h>
#endif

uint8_t* ppc_mem_base_var;
uint8_t* g_aram_base;

/* The CPU's effective-address space below 0x80000000 is KUSER: every effective address up to
 * 0x7FFFFFFF is *its own* physical address (ppc.h's ppc_phys). Hardware decodes only MEM1 there; the
 * rest reads as 0, and games rely on that (ROTK reads a not-yet-initialised pointer during the big
 * scene load, and reads a type word through a 0x7E00xxxx LL handle). A 2 GiB reservation covers all
 * of it: the pages are anonymous zero pages, committed lazily on first touch, so this costs address
 * space, not RAM. ARAM is separate (g_aram_base) because the GameCube's CPU cannot reach it.
 *
 * The reservation has one guard page past 0x7FFFFFFF: an unaligned 4- or 8-byte access at the very
 * top of KUSER (0x7FFFFFFD..) straddles the end, and hardware simply ignores those bytes, so the
 * extra page keeps such an access harmless instead of a host fault (found by the HLE fuzz harness,
 * whose wild pointer walks reach the top of the address space; real games never read there). */
#define WINDOW_SIZE 0x80000000u
#define WINDOW_GUARD 0x1000u

#ifndef __SWITCH__
/* Windows: reserve *and* commit (the secondary platform; the commit charge for 2 GiB is only a
 * problem on machines with a tiny page file). ELF hosts: PROT_READ|PROT_WRITE with MAP_NORESERVE,
 * which is lazy: untouched pages cost nothing. */
static void* reserve(size_t n) {
#ifdef _WIN32
    return VirtualAlloc(NULL, n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
    void* p = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    return p == MAP_FAILED ? NULL : p;
#endif
}

void mem_init(void) {
    uint8_t* w = reserve(WINDOW_SIZE + WINDOW_GUARD);
    if (!w) rt_fatal("cannot reserve the guest window");
    uint8_t* a = reserve(ARAM_SIZE);
    if (!a) rt_fatal("cannot reserve ARAM");
    ppc_mem_base_var = w;
    g_aram_base = a;
    rt_log("[mem] guest window at %p (MEM1 %u MiB, locked cache, KUSER zero pages), ARAM %u MiB at %p",
           (void*)w, MEM1_SIZE >> 20, ARAM_SIZE >> 20, (void*)a);
}
#endif

void mem_write_bytes(uint32_t ea, const void* src, size_t n) { memcpy(mem_phys(ea), src, n); }
void mem_read_bytes(uint32_t ea, void* dst, size_t n) { memcpy(dst, mem_phys(ea), n); }
