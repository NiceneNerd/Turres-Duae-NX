/* Small native replacements shared by several SDK functions (config/GLOE69/hle.txt). Forked from the
 * ROTK port (MPL-2.0, see docs/PROVENANCE.md); the addresses are this game's own. */
#include "runtime.h"

/* hardware set-up/tear-down that has nothing to do natively; returns 0 */
void hle_nop(Cpu* c) { c->r[3] = 0; }

/* The SDK's memcpy (overlap-safe, byte at a time) and memset. Natively when both ranges lie inside
 * MEM1 or the locked cache; anything else (hardware registers, odd addresses) runs the game's own
 * code. Only r3 (the destination) is meaningful on return. */
void f_8000551C_orig(Cpu* c);  /* the game's own code (generated): memcpy at 0x8000551C */
void f_80005434_orig(Cpu* c);  /* memset at 0x80005434 */

static int plain_range(uint32_t ea, uint32_t n) {
    uint32_t pa = ppc_phys(ea);
    if (PPC_IS_MMIO(ea)) return 0;
    if (pa < 0x01800000u) return n <= 0x01800000u - pa;
    if (pa >= 0x20000000u && pa < 0x20004000u) return n <= 0x20004000u - pa;
    return 0;
}

static void hle_move(Cpu* c, void (*orig)(Cpu*)) {
    uint32_t d = c->r[3], s = c->r[4], n = c->r[5];
    if (!plain_range(d, n) || !plain_range(s, n)) { orig(c); return; }
    memmove(ppc_ptr(d), ppc_ptr(s), n);
}
void hle_memcpy(Cpu* c) { hle_move(c, f_8000551C_orig); }

void hle_memset(Cpu* c) {
    uint32_t d = c->r[3], n = c->r[5];
    if (!plain_range(d, n)) { f_80005434_orig(c); return; }
    memset(ppc_ptr(d), (int)(c->r[4] & 0xFF), n);
}

/* memmove: this game does not import one (no memmove symbol in the dtk analysis). If a call site
 * turns up, add it to config/GLOE69/hle.txt and add hle_memmove here, with the game's own address
 * as f_<addr>_orig. */

/* The ROTK port also replaces two movie-skip policy lookups here (ROTK addresses 0x800CC498 and
 * 0x800CC580). Two Towers' equivalents have not been found yet: search its own code for the
 * skip-button decision and add them here when they are (docs/PORTING_REFERENCE.md §5.6). */
