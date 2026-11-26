#!/usr/bin/env python3
"""Run the translator census on the player's own disc.

usage: tools/census.py [DISC_IMAGE]

Steps (all outputs are derived from the game and land under build/):
  1. build/tools/dtk               pinned dtk 1.9.1 (tools/fetch_dtk.py)
  2. orig/GLOE69/sys/main.dol      extracted from the disc (tools/extract_dol.py)
  3. config/GLOE69/symbols.txt     dtk dol split (gitignored)
  4. build/gen/*.c                 tools/recomp/gcrecomp.py
  5. a pass/fail summary of the translator report

Exit code 0 means no *executed* instruction is unhandled. The known-benign cases
are dtk's `/* invalid */` data words inside gap ranges (they are in the report,
they are not code) and the SDK's two mffs instructions (FPSCR.FPCC caveat).

Measured 2026-11-26: 5,635 functions, 20 files, 79 jump tables; every unhandled
non-zero word is data (the TRK interrupt vector table and the _rom_copy_info /
_bss_init_info tables). See docs/PORTING_REFERENCE.md §2.
"""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DOL = os.path.join(ROOT, "orig", "GLOE69", "sys", "main.dol")
GEN = os.path.join(ROOT, "build", "gen")
REPORT = os.path.join(GEN, "report.txt")


def run(cmd):
    print("$ " + " ".join(cmd))
    subprocess.check_call(cmd, cwd=ROOT)


def main():
    disc = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else None
    if not os.path.exists(os.path.join(ROOT, "build", "tools", "dtk")):
        run([sys.executable, "tools/fetch_dtk.py"])
    if not os.path.exists(DOL):
        if disc is None:
            raise SystemExit("no %s — pass the disc image: tools/census.py GAME.iso|GAME.rvz" % DOL)
        run([sys.executable, "tools/extract_dol.py", disc])
    run([os.path.join("build", "tools", "dtk"), "dol", "split",
         "config/GLOE69/config.yml", "build/GLOE69"])
    run([sys.executable, "tools/recomp/gcrecomp.py", "config/GLOE69", "baserom", GEN])

    text = open(REPORT).read()
    print()
    print(text)
    # A non-zero word that the translator could not handle is only acceptable when
    # dtk marked it invalid inside a gap; list every one so the claim is checkable.
    bad = []
    pattern = re.compile(r"ppc_unimplemented\(c, 0x([0-9A-F]+)u, 0x([0-9A-F]+)u\)")
    for name in sorted(os.listdir(GEN)):
        if not name.endswith(".c"):
            continue
        for m in pattern.finditer(open(os.path.join(GEN, name)).read()):
            addr, word = int(m.group(1), 16), int(m.group(2), 16)
            if word:
                bad.append((addr, word))
    print("unhandled non-zero words: %d" % len(bad))
    fails = 0
    syms = load_symbols(os.path.join(ROOT, "config", "GLOE69", "symbols.txt"))
    for addr, word in bad:
        name, kind = enclosing(syms, addr)
        ok = kind != "function" or name.startswith("gap_")
        fails += 0 if ok else 1
        print("  0x%08X: 0x%08X  %-28s %-8s %s" % (addr, word, name, kind, "data" if ok else "REAL CODE"))
    if fails:
        print("\nFAIL: %d unhandled word(s) inside real (non-gap) functions" % fails)
        return 1
    print("OK: every unhandled word is data (object/label or a gap_ function)")
    return 0


def load_symbols(path):
    """dtk symbols.txt -> [(addr, size, type, name)] sorted by address."""
    import re as _re
    out = []
    for line in open(path):
        m = _re.match(r"^(\S+) = \.([\w.$]+):0x([0-9A-Fa-f]+); // (.*)$", line.strip())
        if not m:
            continue
        attrs = dict(tok.split(":", 1) for tok in m.group(4).split() if ":" in tok)
        out.append((int(m.group(3), 16), int(attrs.get("size", "0"), 16),
                    attrs.get("type", ""), m.group(1)))
    out.sort()
    return out


def enclosing(syms, addr):
    lo, hi = 0, len(syms)
    while lo < hi:
        mid = (lo + hi) // 2
        if syms[mid][0] <= addr:
            lo = mid + 1
        else:
            hi = mid
    if lo == 0:
        return ("<none>", "unknown")
    a, size, kind, name = syms[lo - 1]
    return (name, kind)


if __name__ == "__main__":
    sys.exit(main())
