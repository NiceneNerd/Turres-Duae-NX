# AGENTS.md — Two Towers native port (static recompilation)

Working rules for any agent operating in `/cella/decomp/tt-port/`. **Read
[`docs/PORTING_REFERENCE.md`](docs/PORTING_REFERENCE.md) before doing anything else** — it holds
the measured facts about the binary, the architecture, the phasing (T0–T10) and the key paths.
This file only carries the rules and the short version.

## What this workspace is

A native port of *The Lord of the Rings: The Two Towers* (GameCube, **GLOE69**, USA rev 0), built
by **statically recompiling the original DOL** (PowerPC → C) on the player's PC and running it
against a runtime that reimplements the GameCube SDK surface (GX/DSP/DI/PAD/CARD/VI/OS).

The runtime and the translator are **forked from the ROTK port**
(`/cella/decomp/rotk-port`), which is itself forked from `sonic-riders-recomp` (MPL-2.0). This
tree adds the Two Towers' own configuration, the game's own address table, and the bring-up
measurements. The ROTK port's own reference (`/cella/decomp/rotk-port/docs/PORTING_REFERENCE.md`)
is the source of the architecture and of every hard-won lesson listed in §8 of this tree's
reference. The fork was taken from the ROTK port's commit `d143826` **plus its uncommitted
working tree** of 2026-11-26 — those changes are committed here, so they survive independently
(see [`docs/PROVENANCE.md`](docs/PROVENANCE.md)).

**The plan of record** is the reference's §7 phasing (T1 Switch bring-up → T2 Dolphin diff →
T3 the Bink path → … → T10 the remaining runtime addresses). Do not invent a different
architecture without updating the reference first.

## Hard rules

1. **No game content in the repository.** No game code, data, assets, disc extracts, or
   recompiled output. Generated code (`build/gen/*.c`) is derived from the player's disc and is
   never committed. Assets are read at runtime from the user's own copy of the game.
2. **License discipline.** Forked translator/runtime code is MPL-2.0 (via
   ZeldaWWHDRecomp/SwitchWakerHD/sonic-riders-recomp/rotk-port) — keep the licence files and the
   attribution. Preserve each third-party component's licence (decomp-toolkit, deko3d, libnx,
   SDL, …). When adapting code from a reference project, put a provenance comment in the file
   header naming the source file and what changed.
3. **The Two Towers is copyrighted** (EA / New Line Cinema). Never redistribute decompiled game
   source or game data through this repo.
4. **Verify claims, don't guess.** Binary facts (addresses, constants, engine behaviour) come
   from this game's own dtk listings (`build/GLOE69/asm/`) and symbol table
   (`config/GLOE69/symbols.txt`), or from the reference document. **ROTK's addresses are not this
   game's addresses** — every function moved. Cite the path of any claim you carry into a doc.
5. **The DOL is the oracle.** Behaviour questions ("what does this code do") are answered by
   reading this game's own disassembly, never by analogy with ROTK or with a PC/Xbox version.
6. **Never touch the ROTK port.** This tree is separate. In particular: **do not change the ROTK
   dtk pin (1.8.3)** and **do not change the ROTK's frozen split**. This tree pins dtk **1.9.1**
   because 1.8.3 cannot split GLOE69 at all (reference §2.5). The two pins differ on purpose.

## Short facts (details in the reference)

- **Engine**: the same EA/TT GameCube stack as ROTK (TT build 2002-09-05, ROTK 2003-04-17);
  single DOL, **no REL module**.
- **The binary**: `sys/main.dol`, 1,863,072 B, SHA-1 `3b3d6d54ee8a6735d8c0cdf980b37eed7e780465`,
  entry `0x80003140`, 5,625 functions / 10,396 symbols.
- **The movies are Bink, and the game carries its own Bink decoder.** dtk recognises no Bink SDK
  symbols, so the decoder is ordinary game code: it is recompiled like everything else and it
  works (measured: the opening `FMV/mont.bik` plays at 30 fps with one draw per frame and an
  animating picture — reference §5.5). **What is not yet proven is that the picture is
  pixel-correct**; that is T2/T3.
- **New relative to ROTK**: C++ exception tables (3 handlers + the Metrowerks EH ABI) and the
  `EXI2_*` device API (8 functions). Both are open questions, not known blockers (§7 T7/T8).
- **Census status: passed (2026-11-26).** 5,635 functions, 20 files, 79 jump tables, 1 untabled
  switch, **0 executed instructions unhandled** (all 14 non-zero unhandled words are data). The
  translator needed **no changes** for this game.
- **Host build: green, and the game boots.** 60 fps front-end, then the opening Bink movie at
  30 fps (reference §5.3–5.6).

## Working conventions

- Keep `docs/PORTING_REFERENCE.md` current: when an experiment settles an open question
  (reference §10), fold the answer into the reference with its evidence path. The reference is
  the memory; this file stays short.
- Decisions that change the architecture, the route, or the licensing stance get recorded in the
  reference before implementation starts.
- **Performance work is measurement-first**: no optimisation without a harness number before and
  after. And measure it cheaply — ROTK's per-call profiler cost 43–70 ms/frame and had to be
  replaced by a 1 ms sampler (reference §8).
- **Screenshots are analysed programmatically**, never judged by eye.
- **4:3 output stays byte-identical**; every wide-screen behaviour is opt-out through the
  settings.
- **Never unpaced VI turbo, never a scripted movie skip.** The movie plays to the end unless the
  game's own skip button is used.
- Prefer small verified increments: boot → first frame → front-end → movie → pixel diff → Switch.

## Key paths (full table in the reference, §9)

| What | Where |
|---|---|
| This port's reference doc | `docs/PORTING_REFERENCE.md` |
| Provenance ledger | `docs/PROVENANCE.md` |
| The ROTK port (the fork's parent) | `/cella/decomp/rotk-port` |
| The ROTK port's reference (the lessons) | `/cella/decomp/rotk-port/docs/PORTING_REFERENCE.md` |
| The Two Towers feasibility notes | `/cella/decomp/rotk-port/docs/TWO_TOWERS_PORT_NOTES.md` |
| This game's dtk listings / symbol table | `build/GLOE69/{asm,obj}/`, `config/GLOE69/symbols.txt` |
| Translator + runtime to fork (MPL-2.0) | `/cella/decomp/rotk-port/{tools/recomp,runtime}` |
| 60 fps playbook / perf methodology | `/cella/Games/Recomp/references/mkdd-nx/docs/OPTIMIZATION.md`, `.../sonic-riders-recomp/docs/PERF.md` |
| The user's disc image | `/cella/Games/GameCube/Lord of the Rings, The - The Two Towers (USA).iso` |

## Current status (2026-11-26)

- The skeleton is in place, the census is green, the host build is green, and **the game boots and
  runs**: the front-end at 60 fps, then the opening Bink movie at 30 fps.
- **The Switch build works too** (`build/switch/tt.nro`, 59 build steps, no errors) and **runs on
  hardware**: deployed to `sdmc:/switch/tt/` and hash-verified, it holds 59.9 fps at the front end,
  passes the opening movie, and reaches the main menu and level select with 29 specialized
  shaders. The runtime's Switch layer is inherited and ready (folder `sdmc:/switch/tt/`,
  per-account saves, the forwarder-proof account resolution).
- **The ARAM/HSP sound-resource corruption is fixed and hardware-confirmed** (reference §6.5,
  §9.8): the SDK now reports 16 MiB instead of 20 MiB, so `INTRFACE.msb` no longer wraps onto
  `mainmenu.BFF`. `SR_ARAMTEST=1` is the regression test.
- **T2 (the pixel-exact Dolphin diff) is the other big open item**: the movie plays and animates,
  but it has not been compared against Dolphin's, so "plays" does not yet mean "correct".
- Host: `python3 tools/census.py && python3 configure.py --target host && ninja -C build/host &&
  ./build/host/tt baserom/game.iso`.
- Switch: `python3 configure.py --target switch --devkitpro /path/to/devkitpro && ninja -C
  build/switch`.
