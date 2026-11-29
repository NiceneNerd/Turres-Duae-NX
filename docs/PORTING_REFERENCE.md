# Turres Duae NX — Two Towers Port Reference — everything established so far (2026-11-26)

A single reference for the native port of *The Lord of the Rings: The Two Towers* (GameCube, disc ID
**GLOE69**, USA rev 0). It records what was measured in the game's own binary and in the running
port, the porting architecture, and the work still to do. Every claim below was measured or read
out of a reference project — paths are given so any agent can re-check.

> **Companion file:** `../AGENTS.md` holds the working rules and points here for detail.
> **Provenance:** [`PROVENANCE.md`](PROVENANCE.md) — the fork chain and the MPL-2.0 obligations.
> **Source of the skeleton:** the ROTK port (`/cella/decomp/rotk-port`), whose own reference is
> `/cella/decomp/rotk-port/docs/PORTING_REFERENCE.md`; the Two Towers feasibility pass that
> preceded this tree is recorded in
> `/cella/decomp/rotk-port/docs/TWO_TOWERS_PORT_NOTES.md`.
> **Disc image:** the player's own dump, never committed. `baserom/game.iso` →
> `/cella/Games/GameCube/Lord of the Rings, The - The Two Towers (USA).iso`.

---

## 1. Status

| Milestone | State |
|---|---|
| Disc accepted, `main.dol` identified and hashed | **done** |
| `dtk dol split` of the whole DOL | **done** (needs dtk ≥ 1.9.0) |
| Translator census green (no unhandled executed instruction) | **done** |
| Host build (SDL2 + OpenGL) | **done** — `build/host/tt` |
| **Game boots and runs in the runtime** | **done** — 60 fps front-end, then the opening Bink movie at 30 fps |
| Switch build (`tt.nro`) | **done** — `build/switch/tt.nro`; **runs in yuzu and on hardware**, deployed to `sdmc:/switch/tt/` and hash-verified; the ARAM/HSP sound-loading abort is fixed and the game reached level select (§6.5, §9.8) |
| "Skip every movie" (the game's own button, every movie) | **done** — §5.7 |
| Pixel-exact DFF comparison against Dolphin | **not started** |
| Widescreen patch (camera + 2D) | **done** — the game's own projection builder (`fn_8000DC40`) patched and the three `TT_PORT` 2D branches re-derived from TT's own draw logs; 4:3 byte-identical, wide verified at matrix and pixel level (§6.4, §6.6, §9.9); full-width 2D quads (cutscene letterbox) now stretch after the console test; the in-game HUD's 4:3/16:9 swaps traced to the anchor-table cap + a second, unanchored HUD path, instrumented in §9.11 |
| Settings menu on the console (hold Minus) | **done** — `runtime/src/overlay_tt.c`, a self-contained C overlay over the backends' existing `overlay_image` compositing (§6.7, §9.10); the `SR_*` env.txt lines still override the saved `settings.ini` at start-up |
| Per-account saves on the console | **not started** (the code is inherited and ready) |
| C++ exception support | **not started** (3 registered handlers; unreachable in practice, probably) |
| `EXI2_*` device API | **not started** (8 SDK functions present; not known to be called) |

**The headline:** the game boots, plays its front-end at 60 fps, and plays its opening Bink movie
at 30 fps — *with no Bink work at all*, because the movie decoder is ordinary game code that the
translator recompiles like everything else. The movie's picture is *animating* (measured: 3–7 % of
the pixels change between consecutive captured frames), but it has **not** yet been compared against
Dolphin's, so "plays" does not yet mean "correct".

---

## 2. The game, measured

### 2.1 Identity

```
disc image     /cella/Games/GameCube/Lord of the Rings, The - The Two Towers (USA).iso
game code      GLOE69        revision 0        maker code 0x69 ("EA")
sys/main.dol   1,863,072 bytes
               SHA-1   3b3d6d54ee8a6735d8c0cdf980b37eed7e780465
               SHA-256 b8cc6cf5cf52b7ab1728347ec1bc19ec7bbaea65586bbf299e2c707db0f504b0
entry point    0x80003140 (__start)
REL modules    none — a single DOL, like ROTK
FST            17,285 bytes, 680 files
```

`dtk disc info` reports the disc as **lossless** (no scrambling anomalies).

### 2.2 Memory map (from `config/GLOE69/symbols.txt`)

| Section | Range | Notes |
|---|---|---|
| `.init` | `0x80003100`–`0x800055F0` | the SDK's startup code and the ROM copy tables |
| `.text` | `0x800056C0`–`0x80180D80` | |
| `.rodata` | `0x80181300`–`0x8018F260` | |
| `.data` | `0x8018F660`–`0x801C6A10` | |
| `.bss` | `0x801C6A80` + `0x2F062C` → `0x804B70AC` | ~2.9 MiB of zeroed data |
| `.sdata` | `0x804B2E80`–`0x804B3378` | |
| `.sbss` | `0x804B3380`–`0x804B41E8` | |
| `.sdata2` | `0x804B4200`–`0x804B7070` | |
| `.sbss2` | `0x804B7080`–`0x804B70A8` | the stack lives above this (`_stack_addr`) |

The whole guest image fits in MEM1 (24 MiB) with room to spare, so the runtime's guest window
(`MEM1 0x01800000`, backed `GUEST_RAM_SIZE 0x01C00000`) covers it unchanged.

### 2.3 Disc contents

```
FMV/       36 × .bik    546.5 MiB   Bink 1.x movies, 640×448 or 640×480, 29.97 fps
SOUND/    534 files     505 .mib + 14 .msb + 14 .msh + 1 .hdl
Worlds/    70 files     14 each of .bfa .bfc .bfg .bfi .bfl
UI/        23 × .BFF
NGC/       13 files     12 .GBI + 1 .GPS
MemCard/    2 × .tpl     MCBanner.tpl, MCIcn5a3.tpl
root/      lang.cfg, opening.bnr
```

The semantics of `.bfa/.bfc/.bfg/.bfi/.bfl`, `.BFF`, `.mib/.msb/.msh`, `.GBI`, `.GPS` and `.tpl` are
**not known** — they are this game's own formats (the same studio shipped them in both ROTK and
Two Towers). Each is a work item in §7.

### 2.4 SDK surface: what is different from ROTK

dtk names **265** of this game's functions (ROTK: 297); 243 are shared. The 22 that exist only in
Two Towers are the interesting ones:

| Address | Symbol | Why it matters |
|---|---|---|
| `0x801520AC`/`0x80152124`/`0x8015221C` | (3 `eti` handlers, the last named `dtor_8015221C`) | **C++ exception tables** — new for this port |
| `0x801529E8` / `0x801529B4` | `__init_cpp_exceptions` / `__fini_cpp_exceptions` | the Metrowerks EH ABI |
| `0x80152C70` / `0x80152C3C` / `0x80152064` | `__register_fragment` / `__unregister_fragment` / `__register_global_object` | static-initialisation bookkeeping |
| `0x801529AC` | `GetR2__Fv` | the EH ABI's global accessor |
| `0x8015E614`…`0x8015E650` | `EXI2_Init/Poll/ReadN/WriteN/Reserve/Unreserve/EnableInterrupts` | the **EXI2** device API (8 functions) |
| `0x8015E64C`…`0x8015EA30` | `DBOpen/Read/Write/Close/QueryData/InitComm/InitInterrupts` | MetroTRK debug stubs |
| `0x801291F4` | `OSGetConsoleType` | |

ROTK has **54** named functions that this game does not, among them `EXIClearInterrupts`,
`EXIGetID`, `OSGetGbsMode`/`OSSetGbsMode`, `__OSEnableBarnacle`, `__OSFPRInit`, `__save_gpr`/
`__restore_gpr`, `__begin_critical_region`/`__end_critical_region` and the `PPCMt*` register
helpers — i.e. the two games link against **different SDK revisions** (Two Towers: 2002-09-05,
ROTK: 2003-04-17).

Every function moved between the two games: the ROTK addresses are worthless here, and
`runtime/src/game_addrs.h` was written from this game's own symbol table (§6.1).

### 2.5 The one tool bug that blocks this game — and its fix

The ROTK port pins **decomp-toolkit 1.8.3**, because its frozen `config/GKLE69` split was
generated with it. **1.8.3 cannot split GLOE69:**

```
$ dtk dol split config/GLOE69/config.yml build/GLOE69
 WARN module{main}: Failed to locate extab/etabindex: Failed to locate section @ 0x80005618
 INFO Initial analysis completed (found 5625 functions)
Failed: While processing object 'main.dol' (module ID 0)
    Failed to find extab section
```

**Root cause** (dtk `src/util/dol.rs`, `locate_extab_extabindex`): for every *data* section dtk
scans backwards for the Metrowerks `_eti_init_info` structure, starting at

```rust
let mut addr = dol_section_end - (ETI_INIT_INFO_SIZE * (num_text_sections + 1)) as u32;
```

With one text section and `ETI_INIT_INFO_SIZE = 48`, that is `dol_section_end − 48`. For GLOE69
the end of `.text` is `0x80005620`, so the scan starts at `0x80005618` — **8 bytes before**
`.data2` begins, in the hole between `.init` and `.data2`. Upstream clamps the scan to the section
(`… .max(dol_section_start)`) in **1.9.x** and skips a failed candidate instead of abandoning the
whole analysis.

**Fix:** this port pins **dtk 1.9.1** (`tools/fetch_dtk.py`, SHA-256
`a8e4114589f206f5aec3ef4ae312ced3577357f8d7fb76b9eb0678694fd87d38`), which splits GLOE69 cleanly
into **142 objects / 10,396 symbols / 5,625 functions**.

> **The ROTK port must stay on 1.8.3.** Its frozen split was generated with it; changing that pin
> would invalidate its reproducibility. The two ports therefore have *different* dtk pins, on
> purpose, and neither may borrow the other's.

---

## 3. The translator: unchanged, and green on this game

`tools/recomp/gcrecomp.py` was copied from the ROTK port **unmodified** and translates the whole
Two Towers DOL. The census (`tools/census.py`) is the gate: *no executed instruction may be
unhandled*.

```
functions: 5635 (fixpoint rounds 1)
files: 20
jump tables: 79, case targets: 858
switch dispatches without a jump table: 1  80152364
CR writers rewritten: 25180
leaf functions in locals: 1962
non-leaf in locals: 3657
functions with a register summary: 3102
round25 multiplier operands: 8731, left out as already single precision: 8090
unhandled instruction kinds: 1649 × op=0 (zero/data words inside function ranges, never run)
                          +   1 × op19 xo=569 (mffs: FPSCR's FPCC field, a known caveat)
native replacements: 5
```

The 14 unhandled **non-zero** words are all data:

```
0x800033FC  gTRKInterruptVectorTable   label
0x80005574…0x800055E0  _rom_copy_info  (10 words)
0x800055F4…0x80005604  _bss_init_info  (3 words)
```

**Census result: green.** No real code is unhandled.

The translator's one game-specific assumption — that a leaf function's register file is read back
in full after `bl`, although the EABI does not promise it (`tools/recomp/leaflocal.py`) — was
derived from ROTK's Metrowerks-built code. Both games come from the same compiler and studio, so
the behaviour is expected to hold; **it has not been re-verified for this game** (§7, T2).

---

## 4. The porting architecture

### 4.1 What kind of port this is

A **static recompilation**: the game's PowerPC code is translated ahead of time into C, compiled
for the host, and run by a runtime that emulates the GameCube's hardware (CPU, threads, interrupts,
GX/GPU, VI, DVD, EXI+CARD, SI/PAD, DSP/AX audio). The game's own code decides everything; the
runtime only provides the machine. There is no source-level port and no game data in the tree.

Two consequences decide the whole work plan:

1. **Anything the game does that the runtime lacks stops the game.** The list of SDK functions the
   game calls is the to-do list.
2. **Anything the runtime emulates inexactly shows up as a visual or timing difference.** The
   method for finding those is a pixel-exact comparison against Dolphin (§5).

### 4.2 The layers

```
  build/gen/code_*.c     the game, translated to C (5,635 functions, 20 files)
  build/gen/table.c      the call table and the entry point
  runtime/               the emulated GameCube
    src/cpu.c            the PowerPC interpreter core (ppc.h models Gekko exactly)
    src/sched.c          guest threads and interrupts, each guest thread a host thread
    src/gx_*.c           the GX/GPU pipeline: FIFO, textures, TEV, EFB, the draw list
    src/vi.c             the video interrupt and the frame pacing
    src/di.c disc.c      the DVD: the disc image, the asynchronous reader, the DI registers
    src/dsp.c ax.c       the DSP and the AX audio mixer (a stand-in for the microcode)
    src/exi.c            the memory card and the EXI device
    src/si.c             the controllers
    src/account_files.c  per-account save files (the Switch's own saves are per title)
    src/platform/{host,switch}/   the window, the renderer, the files, the account
```

### 4.3 The native replacements (`config/GLOE69/hle.txt`)

`ADDRESS NAME` in `hle.txt` makes the translator call the runtime's `hle_NAME(c)` instead of the
game's own function; the game's own code stays available as `f_<address>_orig`.

| Address | Name | Why |
|---|---|---|
| `0x8012AF20` | `OSSaveContext` | cannot be recompiled (it hands the CPU to another guest thread) |
| `0x8012AFA0` | `OSLoadContext` | same |
| `0x8012C560` | `__OSInitMemoryProtection` | its `RealMode` helper (`0x8012C548`) sets the MI protection registers from real mode and returns with `rfi`, which recompiled code cannot do |
| `0x80005434` | `memset` | the SDK's byte-at-a-time routine; native on plain memory, the game's own code for hardware registers |
| `0x8000551C` | `memcpy` | same |
| `0x8004E21C` | `movie_skip_policy` | the game's own skip decision (§5.7); with `allow_all_movie_skips` on, a refused mode is handed to the game's own mode-0 check |

`OSSaveContext` is not named by dtk; its address was found by structure (0x80 bytes immediately
before `OSLoadContext`, as in every GameCube game) and is marked as such in
`runtime/src/game_addrs.h`.

---

## 5. How correctness is measured

### 5.1 The DFF capture-and-compare loop

`runtime/src/gx_dff.c` records the game's **GX FIFO** (the exact command stream the real GX
hardware would receive) for a chosen VI field, into a `.dff` file. The same file can then be
replayed with no disc, no boot code and no game (`SR_DFFPLAY=<file>`), which makes the renderer
testable in isolation.

The comparison is **against Dolphin**, running the same disc on the real emulator with the same
frame, capturing its output, and diffing the pictures numerically. The rules the ROTK port
established (and this port inherits):

- **Compare pixels, not impressions.** A screenshot is analysed programmatically (dimensions,
  colour histogram, per-pixel difference count); it is never judged by eye.
- **4:3 must stay byte-identical.** Any wide-mode change is opt-out through the settings.
- **Specialized and ubershader are compared separately** — they are two different code paths
  through the renderer, and a bug in one does not excuse the other.
- The window manager's tiling gets in the way (the WM tiles the window to 954×1008), so the host
  test hook **`SR_SHOT_SIZE=WxH`** fixes the presented size for byte-identical captures. It is
  off by default and is absent from the Switch build.

### 5.2 The reference captures for this game

**Not yet made.** The first DFF capture for GLOE69 is the next measurement (§7, T3).

### 5.3 What the boot already shows (measured, 2026-11-26)

The host build was run against the player's disc with `SR_BEAT=1` and a watchdog:

```
[disc] …/The Two Towers (USA).iso: GLOE69 "The Two Towers", FST 17285 bytes
[load] main.dol: entry 80003140, bss 801C6A80+2F062C
[card] slot A: new formatted card saves/card_a.raw (59 blocks)
[boot] 5635 recompiled functions, 5 native replacements; starting at 80003140
[irq] VI handler 801332E4
[gl] vsync on
[dsp] task boot: IRAM image 801B4EC0 (7968 bytes), entry 0010; using the AX stand-in
[ax] first command list at 80496960 (384 words)
[audio] SDL output at 32000 Hz
```

So, on the first try, with no game-specific work beyond the address table:

- the **DOL loads** and the game's own `__start` runs;
- the **VI interrupt** fires and the frame pacing works;
- the **DSP** boots from the game's own IRAM image and the AX stand-in mixes the audio;
- the **DVD** streams the disc asynchronously;
- the **GX** pipeline compiles specialized shaders and draws.

### 5.4 The measured boot timeline

From the long host run (`/tmp/opencode/tt_boot1/tt_long.log`, SHA-256
`d7a8c1455a269610d2932e9cd1d53c642a942955e5d0acaa8cda640a125a5609`):

| Presented frames | What the log shows | `[perf]` reading |
|---|---|---|
| 1–240 | the front-end: **373 then 302 draws/frame**, shaders compiled | 59.4 fps |
| ~240–360 | the picture goes fully black; the draw count collapses to **2/frame** | 43.1 fps |
| ~360 onwards | the **opening Bink movie** plays: **1 draw/frame** (a full-screen quad) at the movie's own rate | 30.0 fps |

The 30.0 fps is the Bink rate (29.97 fps) — the game is running the movie at its native speed, not
at the display's 60.

### 5.5 The Bink movie is really being decoded — measured

Three independent pieces of evidence:

1. **The disc reads are inside `FMV/mont.bik`.** Mapping every `dvd start` offset in the log
   through the disc's FST puts all of them inside that one file (35,988,068 bytes), at increasing
   offsets (+`0x12C841C`, +`0x12C941C`, +`0x12CA41C`, …) — a sequential stream, not a seek.
2. **The draw count is 1 per frame** and the presented rate is exactly the movie's.
3. **The picture changes.** Capturing eight frames four apart during the movie
   (`/tmp/opencode/tt_boot1/tt_movie.log`, SHA-256
   `ce851ab0e90ce2c0d165656e3e1c48c71ff31c424c455865d8306b11b6e661e2`) and diffing them
   numerically:

   | frame | non-black | mean RGB | changed vs. the previous capture |
   |---|---|---|---|
   | 700 | 71.0 % | 11, 9, 40 | — |
   | 704 | 71.0 % | 11, 10, 41 | 4.8 % |
   | 708 | 71.0 % | 11, 10, 43 | 5.7 % |
   | 712 | 71.0 % | 12, 11, 44 | 5.3 % |
   | 716 | 71.0 % | 11, 10, 43 | 6.3 % |
   | 720 | 71.0 % | 11, 10, 42 | 6.6 % |
   | 724 | 71.0 % | 10, 9, 42 | 3.9 % |
   | 728 | 71.0 % | 10, 9, 43 | 3.1 % |

   A still picture would diff 0.0 %; 3–7 % of the pixels changing per four frames, with a slowly
   drifting mean colour, is an animating video.

**This is the single most important result of the feasibility pass.** Two Towers' movies are Bink,
and the DOL carries **its own Bink decoder** (the strings `BinkOpen` and `Not a Bink file.` are in
the binary) while dtk recognises **no** Bink SDK symbols. So the decoder is ordinary game code:
the translator recompiles it like anything else and it runs. The movie path needs **no native
work at all** — only verification that the picture is *correct*.

**Caveat, stated plainly:** "the movie plays and animates" is not "the movie is pixel-correct".
The Bink decoder's arithmetic is the game's own; whether the runtime's Gekko emulation reproduces
it exactly is exactly what §5.1's DFF comparison will decide. The ROTK port learned the hard way
that a recompiled float path can differ in the last bits and still look fine.

### 5.6 The frame rates, measured

```
[perf] 59.4 fps, 59.9 retraces/s, 373 draws/frame, 11 MB disc, 887 AX frames, 13 textures
[perf] 59.4 fps, 59.9 retraces/s, 302 draws/frame, 11 MB disc, 1278 AX frames, 13 textures
[perf] 43.1 fps, 59.9 retraces/s, 2 draws/frame, 20 MB disc, 1834 AX frames, 19 textures
[perf] 30.0 fps, 59.9 retraces/s, 1 draws/frame, 21 MB disc, 2634 AX frames, 19 textures
```

The front-end is comfortably 60 fps on the host. The movie is 30 fps *by design*.

### 5.7 The movie-skip decision — this game's own, read out of the binary

The game has **one** function that decides whether the movie that is playing may be skipped:
`fn_8004E21C` at `0x8004E21C`. It is called from exactly one place, the movie loop
`fn_8004D7C4` at `0x8004DA54`, once per frame, with the movie's *mode* in `r3`:

| Mode | The game's own check | What it accepts |
|---|---|---|
| 0 | `fn_8011260C(port)` | any of **L, Z, Y, A, B, X, R, START** held (the press is consumed) |
| 1 | — | **never skip** |
| 2 | `fn_80112798(port, 12)` | the **A** button alone (index 12 = A) |
| ≥ 3, or < 0 | — | **never skip** |

The mode is the second argument of the movie player (`fn_8004D7C4(name, mode, …)`), which the
movie names' callers pass:

| Movie | Where it is played | Mode |
|---|---|---|
| `logos` (`lbl_804B69CC`) — **the long opening movie** | `fn_80125E84`, call at `0x801260F0` (`li r4, 0x1`) | **1 → unskippable** |
| `attract` (`lbl_804B5750`) | `fn_8009A484`, calls at `0x8009B2D4` and `0x8009B3C4` (`li r4, 0x0`) | 0 → the usual button set |
| the in-game FMV table (`lbl_801A2128`) | `fn_8009106C`, call at `0x8009911C` (`li r4, 0x0`) | 0 → the usual button set |

The button masks come from this game's own table at `0x80189B08` (20 entries):
`[1]=START, [6]=L, [7]=Z, [11]=Y, [12]=A, [13]=B, [14]=X, [16]=R`.

So the complaint that started this work — "the opening movie is long and there is no way past it" —
is the game **choosing** mode 1 for `logos`. The port's answer follows ROTK's rule: the player
still presses the real button and the game performs its normal teardown. The native replacement
`hle_movie_skip_policy` (`config/GLOE69/hle.txt`, `0x8004E21C movie_skip_policy`) rewrites a
refused mode to 0 **only** when the setting `allow_all_movie_skips` is on, and then calls the
game's own function unchanged. There is no synthetic input, no forced playback termination and no
timing change.

The retail build also contains a console-variable path: `fn_8004D7C4` looks up **`SKIPALLFMV`**
(`0x8018264C`) through `fn_800EF52C` before it opens the file, and returns "skipped" when that
variable exists and is non-zero. Whether the retail build registers that variable is unknown, so
it is **not** the chosen implementation — the button path is the one the player actually has.

**Measured A/B (host, 2026-11-26).** Same run, same scripted press (START at field 1800), the
only difference the setting:

| Run | Setting | What the log shows after the press |
|---|---|---|
| `/tmp/opencode/tt_skipA/run2.log` | `SR_ALLOW_ALL_MOVIE_SKIPS=1` | the movie ends: 1 → 121 → **233 → 505 draws/frame**, the game carries on |
| `/tmp/opencode/tt_skipB/run.log` | off (the default) | nothing happens: the movie keeps playing at 30.0 fps, 1 draw/frame |

The skip is the game's own: the press goes through the normal input path, the game reads it
through its own button table, and the movie's own teardown runs. The runtime only changed the
question it asked the game.

---

## 6. What had to be changed in the runtime, and why

The runtime is the ROTK port's, forked. Every change is listed in
[`PROVENANCE.md`](PROVENANCE.md); the ones with a reason are here.

### 6.1 The address table (`runtime/src/game_addrs.h`)

Every value was read out of **this** game's binary, never copied from ROTK's.

| Name | Value | How it was found |
|---|---|---|
| `OS_INTERRUPT_TABLE_PTR` | `0x804B3E20` | `__OSSetInterruptHandler` (`0x8012BB68`) does `lwz r3, InterruptHandlerTable_804B3E20@sda21(r0)` |
| `OS_RUNQUEUE` | `0x80492DD8` | `__OSThreadInit` (`0x8012D9E4`): `lis r3, RunQueue_80492DD8@ha` |
| `OS_IDLE_CONTEXT` | `RunQueue + 0x730` | the same function: `addi r3, r28, 0x730` → `__OSIdleContext` |
| `OS_DEFAULT_THREAD` | `RunQueue + 0x418` | `addi r31, r28, 0x418` → `__OSDefaultThread` |
| `OS_RUNQUEUE_BITS` / `_HINT` / `OS_RESCHEDULE` | `0x804B3E70` / `0x804B3E74` / `0x804B3E78` | named symbols |
| `FN_OSSaveContext` | `0x8012AF20` | by structure: 0x80 bytes immediately before `OSLoadContext` (`0x8012AFA0`) |
| `FN_OSLoadContext` | `0x8012AFA0` | named symbol |
| `FN_DecrementerExceptionCallback` | `0x80129FE8` | named symbol |
| `FN_OSReschedule` | `0x8012E064` | named symbol |

The `RunQueue` offsets (`+0x418` for the default thread, `+0x730` for the idle context, and the
OSThread field offsets `state +0x2C8`, `suspend +0x2CC`, `priority +0x2D0`, `queue +0x2DC`) are the
SDK's struct layout and are the same in both games — but they were *confirmed* in this game's
disassembly, not assumed.

### 6.2 What was removed (it belongs to ROTK, not to this game)

- **The Sofdec HLE kernels.** ROTK replaced 12 Sofdec decoder kernels with native float32 code
  (`tools/gen_hle_sofdec.py`, `config/GKLE69/hle_sofdec.txt`). Two Towers has no Sofdec, so the
  generator, the kernel set, the per-entry profiler and the 1 ms sampler are all gone. **This is
  the port's biggest performance risk area, and it is also its biggest simplification**: the movie
  decoder here is the game's own recompiled code, so its cost is the game's cost, not a native
  rewrite's.
- **The ROTK movie-skip policy replacements** (`ROTK 0x800CC498` / `0x800CC580`). Two Towers has its
  own, at `0x8004E21C`, and it is this game's replacement that is in the port (§5.7).
- **The ROTK display-library addresses** in the `[beat]` line (`0x8019D830`, `0x802515FC`, …).
- **The Sonic Riders "Chaos Emerald gear" setting.**
- **The `[dvd]` statics line** (the `dvd.c` statics' addresses are not known for this game, so it
  printed whatever was at address 0).

### 6.3 What was kept (it is game-independent)

- The **whole device runtime**: CPU, threads, interrupts, GX, VI, DVD, DSP/AX, EXI/CARD, SI/PAD.
- The **per-account save scheme** (`runtime/src/account_files.c`): one memory-card image per
  account, named by UID, with the shared `card_a.raw` / `settings.ini` as the template and
  fallback, and the claim recorded in `saves/card_a.owner`.
- The **forwarder-proof account resolution** (`runtime/src/platform/switch/platform_switch.c`):
  `envGetUserIdStorage` → the account-service chain → the single-profile fallback → the system
  picker (`SR_ACCOUNT_PICK=1`) → the `SR_UID` override. The Switch's own save data is per *title*,
  so a forwarder cannot give accounts separate progress; this port's file-based card can.
- The **frame pacing** (delta-time, never an unpaced VI turbo) and the **DFF capture/replay**.
- The **diagnostics** (`[beat]`, `[perf]`, `[hitch]`, `SR_WATCH`, `SR_WATCHDOG`, `SR_PEEK`,
  `SR_POKE`, `SR_DITRACE`, `SR_CPLOG`, `SR_DRAWDUMP`, `SR_PROFILE_WINDOW`, `SR_SCREENSHOT`,
  `SR_SHOT_SIZE`, `SR_SKIPSCAN`, `SR_SAME`, `SR_GX_SYNC`, `SR_DFFPLAY`, `SR_PERFTEST`,
  `SR_INPUT`, `SR_ACCOUNT_TEST`, `SR_CLOCKBENCH`).

### 6.4 The 2D side of the wide modes — ROTK's three branches, re-derived for Two Towers (2026-11-28)

`runtime/src/gx_render.c` had three game-specific branches inherited from ROTK, marked `TT_PORT`
and unsurveyed. All three are now re-derived from this game's own draw logs (`SR_WIDELOG` /
`SR_ANCHORLOG` / `SR_DRAWDUMP`, §9.9) and pixel captures:

1. **the wide-screen anchoring / `hud_blocks`** — kept as-is: it needs no game-mode state, and on
   this game's front-end the measured behaviour is the centred bottom text line (24 glyph draws,
   one block) → MIDDLE, full-screen art → COVER, and with `hud_edges` on a block hugging a 4:3 edge
   would move to that edge. The in-game HUD itself has not been reached on the host (console only,
   up to level select), so the edge rule is verified on menus only.
2. **the full-width rule** — *revised 2026-11-28 after the first console test*: **any** full-width
   draw stretches (STRETCH), textured or not. The first derivation kept full-width *textured* quads
   in the middle because the wide front-end/movie/menu logs showed zero untextured full-width draws
   — but the console test then showed the in-game cutscenes' letterbox bars are exactly such
   full-width *textured* quads (not full height), and kept in the middle they letterbox only the
   centre 4:3 while the widened sides stay unletterboxed. On the host the revision changes nothing
   that was verified: the settled wide front-end frames 120/180/236 are byte-identical before and
   after (the front-end logs contain **zero** full-width non-full-height draws; its full-screen
   textured quads — 1×1 fades, 256×64 overlays — are full-height too and only appear during
   transitions, where STRETCH is the correct anchor anyway), and 4:3 stays byte-identical
   (§9.9 addendum).
3. **the movie-draw detector** — now TT's own, measured: a Bink movie frame is exactly **one
   full-screen quad compositing three I8 planes (640×448 luma + two chroma) in three TEV stages,
   BP order `0x3CA`, texture 0 = 640×448 I8** (`SR_DRAWDUMP` at the movie fields), not an EFB copy.
   The menu screens' full-screen pieces (640×448 CMPR background, 512×256 RGBA32 overlay) do not
   match it. With the detector, `movie_fill` is honored: measured `movie frame -> filled` at the
   default and `movie frame -> 4:3` with `SR_MOVIEFILL=0`, and the pixel captures show the movie
   filling the 16:9 frame vs pillarboxed 4:3 inside it.

The camera side of the wide modes is this game's own (§6.6).

### 6.5 ARAM's 16 MiB boundary and the HSP — the sound-resource corruption, fixed

This was the deterministic failure that stopped both builds once a saved card was mounted: the host
dispatched through a null vtable, and the console aborted at `f_80105FC8+0x630`. Its root cause was
in the ARAM DMA hardware model, not in the card, the sound bank, or the game.

The evidence chain, in this game's own code:

1. **The SDK's ARAM-size probe is `fn_80137358`.** It writes and reads patterns at the addresses it
   is testing and stores the result in `lbl_804B400C`. Before the fix, the runtime's log showed
   **15** probe transfers at `0x1000000`, `0x1200000`, `0x1400000`, …; the probe selected
   **`0x01400000` (20 MiB)**. With the fix there are **3** transfers, and `lbl_804B400C` is
   **`0x01000000` (16 MiB)**, the size of the GameCube's internal ARAM.
2. **The sound loader reserves RAM from that reported size.** `fn_801121CC` (`0x80112270`–`0x80112288`)
   computes
   `size − fn_801372D0(0x4000) − 0x270000 − 0xB00`, then reserves `0x140000` and `0x130B00`
   (calls at `0x80112288`–`0x801122A4`). The fixed reservation where `INTRFACE.msb` lands therefore
   starts at **`size − 0x130B00`**.
3. **At 20 MiB that start is `0x12CF500`, beyond the real 16 MiB.** The game loaded
   `INTRFACE.msb` there in 64 KiB chunks. The runtime folded every out-of-range ARAM address back
   at 16 MiB, so the first chunk at `0x12CF500` became `0x02CF500` and overwrote the live
   `mainmenu.BFF` allocation at `0x00004500`. Hardware watchpoints caught the watched count word
   at `0x002D488C` changing from `0x00000001` to `0xF252130E` inside that DMA. The disc's bytes at
   `mainmenu.BFF+0x2D0380` were correct all along: `70 72 67 63 00 00 00 02 00 00 11 A0 00 00 00 01`.
4. **At the real 16 MiB the same allocation is `0x0ECF500`.** All 18 `INTRFACE.msb` chunks stay
   inside ARAM; the last one ends at `0x0FEE1E0`. At that point the `prgc` header above is still
   intact, and `lbl_804B400C` reads `0x01000000`.

**The fix (`runtime/src/dsp.c`):** an ARAM DMA touches ARAM only when its starting address is below
`ARAM_SIZE`. On a GameCube with no ARAM expansion, a transfer starting beyond internal ARAM addresses
the HSP instead: writes are discarded and reads leave their main-RAM destination unchanged.
Transfers that start in ARAM still wrap if they cross the end, which is the behavior the probe and
the sound loader rely on.

**Regression test:** `SR_ARAMTEST=1` runs `dsp_aram_selftest()` before the game starts. It checks an
out-of-range write does not alias ARAM, an out-of-range read leaves main RAM unchanged, and an
in-range transfer still wraps at the boundary.

| Runtime | Result |
|---|---|
| the old wrapping behavior (negative control) | **FAIL**: “an HSP write aliased internal ARAM at byte 0” and “an HSP read changed main RAM at byte 0”; exit 1 |
| the fix | **PASS**: “HSP reads/writes are inert; in-range ARAM DMA wraps”; exit 0 |

```
SR_ARAMTEST=1 ./build/host/tt baserom/game.iso    # exit 0 on the fixed runtime
```

The negative-control and fixed-test logs are `/tmp/opencode/tt_aram_fix/selftest_before.log`
(SHA-256 `6c454fc1cb0b2a5bce69d73fd1042397b6fbdd0c634796ff7128872e7479a6d2`) and
`/tmp/opencode/tt_aram_fix/selftest_after.log` (SHA-256
`92caca453b9dfd03ed64060996b9b0c29769bae2fe75001496089fe0eb09ecf1`).

**Hardware result (2026-11-26):** the hash-verified NRO ran on the console through the opening movie,
the main menu and into level select, and wrote a save. Its log has no data abort and no null-vtable
dispatch; the former `f_80105FC8+0x630` failure is gone. This closes the sound-resource corruption
and the card-dependent host crash.

### 6.6 The camera aspect — the game's own projection builder, found and patched (T5)

ROTK's widescreen hook (`0x80015278`) sat in its per-frame camera consumer; its constants
(`0.0018042205`, `554.256`) do not exist in this binary, so the equivalent was found structurally:
every `1.3333334` (4:3) float in `.sdata2` is loaded exactly once, and all loads funnel into one
call shape — `(fn_8000DC40)(camera, fovy, 1.3333334, near, far)`.

**`fn_8000DC40` (symbols.txt `.text:0x1F10`, 0xE4 bytes) is the game's `SetProjection`.** It takes
`(camera, fovy, aspect, near, far)` in `(r3, f1–f4)`, stores near/far at camera+0x00/+0x04, builds
the perspective with `yscale = 1/tan(fovy·0.5)` (`fn_8015E468` is tan) and has exactly one use of
the aspect,

    8000DCBC  fdivs f1, f30, f28      ; xscale = yscale / aspect

then stores the matrix into the camera at +0x5a4 (`xscale` at +0x5a4, `yscale` at +0x5b8). The
renderer reads it back there (`80074C94`, `psq_l f2, 0x5a4(r3)`, the view·projection path).
`fn_8000E7A0` is a thin wrapper (adds 0x114 to the camera pointer and forwards). Six call sites
pass the 4:3 constant in f2 — `lbl_804B4E1C`, `lbl_804B6154`, `lbl_804B6588`, `lbl_804B4390` at
`8004EE58`, `8004F008`, `800EE940`, `80109364`, `8000F2E4` — and one passes 10:7: `8006C574`
(`fn_8006C520`) reads the camera's own parameter block (fovy at +0x724, **aspect at +0x728 =
1.4285715 = 10:7, the raw 640×448 EFB ratio**, near/far at +0x72c/+0x730). The second builder
`fn_8000D9B0` (same argument shape plus three vectors; one caller, `fn_800136E0` at `80013D1C`,
constants π/4 and 1.4285715) never ran in any measurement — a texture-space camera path; it is
left untouched.

**The patch** (`config/GLOE69/patches.txt`) scales the aspect argument by `g_aspect_scale` (the
display aspect over 4:3, `runtime/src/settings.c`) at the function entry:

    8000DC40 before { double k = g_aspect_scale; if (k != 1.0) { c->f[2].ps0 = to_single(c->f[2].ps0 * k); c->f[2].ps1 = c->f[2].ps0; } }

At `k == 1.0` (screen = 4:3) it does nothing, so 4:3 output is untouched. In a wide mode every
camera's horizontal field of view — and the frustum culling with it — widens by the same factor as
the runtime's viewport (`gx_render.h GX_XR_WIDE_K`), which is what the vertex shader assumes: it
un-stretches 2D draws only (`gx.vert`), never perspective ones.

**Measured (§9.9):** 4:3 builds `xscale/yscale = 0.75` exactly (`1.81066/2.4142134` at fovy π/4);
wide builds `0.56210` (`1.3569349/2.4142134` = 1/1.77918, the EFB-rounded 16:9); the aspect
argument logs 1.33333 → 1.77917 and 1.42857 → 1.90625. The dynamic-fov camera (`8004F008`, near 2,
far 800) rebuilds with the widened aspect whenever the game changes its fov (verified during menu
navigation; fovy animates 0.3976 → 0.3934 → 0.7854 through a zoom).

**Deliberately left alone: the front-end menus.** Their backgrounds are full-screen 2D/Bink quads,
not camera views — measured: the wide picture equals the 4:3 picture's middle rows at the same x
(stretch residual ≈ the animation noise floor; the widen hypothesis's residual is 5–8× larger).
Fitting them is the job of the `TT_PORT` 2D classification in `gx_render.c` (§6.4), not of this
patch. Note the aspect is only read when a camera rebuilds its projection (boot, a fov change, a
level load): a mid-session screen-mode switch takes effect on the next rebuild, unlike ROTK's
per-frame hook.

### 6.7 The settings menu (overlay.h) — a self-contained C overlay (2026-11-28)

The ROTK/Sonic Riders port draws its settings menu with Dear ImGui (`menu.cpp`/`menu_raster.cpp`,
not vendored here — ROTK stubs the whole `overlay.h` too). This port implements the contract
directly in `runtime/src/overlay_tt.c`: a 1280×720 premultiplied-RGBA image software-drawn with
the public-domain font8x8 (`overlay_font.h`) and composited by the backends' existing overlay
paths (host `render_gl.c draw_overlay`, Switch `render_deko.c draw_overlay` with its dirty-box
upload — the overlay clears the image on every change and reports the content rect, so the union
upload stays correct). Hold Minus (Switch) / F1 or Back (desktop) for 0.5 s opens it; while open
`overlay_input` returns 1 and every port sees a neutral controller. D-pad moves, left/right
changes a value, A chooses, B or a held Minus closes; every change calls `settings_apply()`
(applies, logs, writes `settings.ini` at once), so the menu is the real settings mechanism on the
console — note the `SR_*` lines in `env.txt` still override the saved file at start-up.
Items: screen, FPS counter, fov, the wide-mode toggles (HUD edges, movie fill, background zoom),
movie skipping, and per-platform resolution / handheld GPU / screenshot / controllers (Switch) or
fullscreen / quit (desktop). The FPS counter and banner draw in the corner/top when set.

---

## 7. The work still to do

Phases in order; each one ends with a measurement.

### T1 — Switch bring-up *(done 2026-11-26: the NRO runs on hardware through level select)*

- `python3 configure.py --target switch --devkitpro <dkp>` → `build/switch/tt.nro`.
  **This already works** (measured 2026-11-26: 59 build steps, no errors, `tt.nro` produced), using
  the ROTK port's devkitPro install as the toolchain. The ROTK port's own pin is untouched.
- **It also boots and plays in yuzu** (the Switch emulator): the NRO was placed at
  `<yuzu>/sdmc/switch/tt/tt.nro` with the disc image at `…/tt/game.iso` and run for 75 s. The
  port's own log (`tt.log`) shows the whole stack working — deko3d's device and EFB, the VI
  interrupt, the DSP/AX mixer, the asynchronous disc reader — and the movie running at its own
  30.0 fps with one draw per frame and 30 MB of the disc streamed (§9.7).
- **Deployed to the console** (2026-11-26): `/switch/tt/` was created, the NRO and the disc image
  were uploaded with `/tmp/opencode/ftp.sh`, and the NRO was **downloaded back and hashed** — it is
  byte-identical to the build (§9.6).
- **Hardware run (2026-11-26):** the front-end held 59.9 fps with the GPU at 1.10–1.28 ms/frame,
  all 1021 encountered shader states were specialized, the opening movie was passed with the game's
  own skip button, and the game reached the main menu and level select. It saved a card file. The
  earlier hardware-only sound-loading abort is fixed; the log is in §9.8.
- The Switch layer is inherited and ready: the SD-card paths, the log (`tt.log`), the per-account
  saves and the forwarder-proof account resolution all point at `sdmc:/switch/tt/`.

### T2 — Verify the emulator against Dolphin *(not started)*

- Capture a DFF for a front-end frame and for a movie frame.
- Run the same disc in Dolphin (Vulkan, `DISPLAY=:1`) and capture the same frames.
- Diff the pictures numerically; fix the differences in the runtime, not in the game.
- The two things most likely to differ: the Bink decoder's arithmetic (recompiled double
  precision vs. the hardware's paired-single) and the TEV/EFB path (ROTK needed four rounds of
  fixes there — see its reference §5).

### T3 — The Bink path *(no implementation needed; verification only)*

- Confirm the decoder's output pixel-for-pixel against Dolphin (§7/T2).
- If the arithmetic differs, the fix is in `runtime/src/gekko_fp.c` / `ppc.h` (the Gekko's
  paired-single rounding), **not** in a native decoder.
- Measure the movie's cost: how much of the frame is the decoder (the ROTK port's 1 ms sampler
  method is the tool for it — re-add it for the Bink functions).

### T4 — The movie-skip policy *(done 2026-11-26)*

- The game's own decision is `fn_8004E21C` at `0x8004E21C`, called once per frame from the movie
  loop `fn_8004D7C4` (`0x8004DA54`); the full table of modes and the movies' modes are in §5.7.
- The port offers **"skip every movie"** the ROTK way: the setting `allow_all_movie_skips`
  (`settings.ini`, or `SR_ALLOW_ALL_MOVIE_SKIPS=1` for one run) makes the native replacement
  `hle_movie_skip_policy` hand a refused mode to the game's own mode-0 check. The player presses
  the real button; the game performs its normal teardown.
- **Never** script a skip into the harness: the movie plays to the end unless the game's own button
  path is used. (The scripted press in the §5.7 measurement is a *button press*, not a skip.)
- Measured A/B on the host: with the setting the press ends the opening movie, without it the
  movie plays on (§5.7).

### T5 — Widescreen *(done 2026-11-28, host-verified; console NRO deployed)*

- The game's camera-aspect code is found and patched — §6.6 and `config/GLOE69/patches.txt`.
  4:3 stays byte-identical (measured, §9.9); the wide modes are opt-out through the settings.
- The three `TT_PORT` 2D branches in `gx_render.c` are re-derived from this game's own draw logs
  and pixel captures — §6.4 and §9.9: Bink movie detector (movie_fill honored), menu backgrounds
  COVER, text lines MIDDLE, textured draws never stretched.
- Still open: the in-game HUD's edge anchoring under `hud_edges` (host never reached a level;
  console reached level select) — the mechanism is verified on menus, the gameplay look is not.

### T6 — Per-account saves on the console *(not started; code is ready)*

- Run the account matrix on the console: account A → save progress → account B → separate file
  and separate progress → back to A → progress intact → one launch without a selectable account →
  the shared-file fallback.
- Decide whether `SR_ACCOUNT_PICK=1` stays in the console's `env.txt` (the forwarder's picker
  already supplies the preselected user).

### T7 — The C++ exception tables *(probably unnecessary)*

Three registered handlers (`0x801520AC`, `0x80152124`, `dtor_8015221C`) and the Metrowerks EH ABI
(`__init_cpp_exceptions`). The cheap question first: **is any `throw` reachable?** If not, the
tables are dead weight and the OS exception API is never needed. If it is, the runtime needs the
MW EH ABI — real work.

### T8 — The `EXI2_*` device API *(unknown)*

Eight functions at `0x8015E614`–`0x8015E650`. Find out whether the game calls them; if it does,
what device is behind them.

### T9 — The unknown data formats *(not started)*

`.bfa/.bfc/.bfg/.bfi/.bfl` (14 sets), `.BFF` (23), `.mib/.msb/.msh` (505 + 14 + 14), `.GBI` (12),
`.GPS`, `.tpl` (2). Each is the game's own format; the cheapest route is to find the code that
reads them (the DOL's strings and the FST's directory names point at the readers).

### T10 — The remaining runtime addresses *(not started)*

The `dvd.c` statics, the display-library struct and the retrace callbacks, the SOUND/DSP mailbox
and the AI/DSP handshake — all read out of this game's binary, as §6.1 was.

---

## 8. The lessons from ROTK that this port inherits

These are the rules the ROTK port paid for. They are listed because each one cost real time there.

1. **Never unpaced VI turbo, never a scripted movie skip.** The frame pacing is delta-time; the
   movie plays to the end unless the game's own skip button is used.
2. **A per-call profiler is not free.** ROTK's HLE entry profiler cost **43–70 ms per frame** at
   ~241,000 calls/frame — it cost more than the thing it measured. It was replaced by a **1 ms
   statistical sampler** that reads a counter the CPU core already writes: zero hot-path cost.
   Anything measured here must be measured the same way.
3. **The first counter window must cover the whole startup.** ROTK's first `[perf]` block
   covered 240 frames and the rest 120; the counters are read and reset in the same place.
4. **A negative residual is information, not a bug.** The `[hitch]` residual is printed unclamped:
   a negative value means the measured parts overlapped.
5. **A "guest residual" is not exclusive CPU.** It includes waits. Never label it decoder time.
6. **Compare the reader's completion against the scheduled TCINT deadline**, not against when the
   timer was noticed.
7. **Serialize the profiler's own snapshots**, and exclude the profiler's own output from the next
   interval.
8. **Deploy by downloading and hashing**, never by trusting the copy on the console.
9. **The NRO hash changes with the minute-resolution build stamp.** Stamp-only differences are not
   code changes.
10. **4:3 output stays byte-identical**; every wide-screen behaviour is opt-out.
11. **Screenshots are analysed programmatically**, never judged by eye.
12. **The per-account scheme is path selection only** — no save-format change, so the host build
    and the Switch build share the code and the game's save stays a plain memory-card image.

---

## 9. The artifact appendix

Everything below is reproducible from this tree; the paths are given so it can be re-checked.

### 9.1 The binary

| What | Value |
|---|---|
| `sys/main.dol` | 1,863,072 B |
| SHA-1 | `3b3d6d54ee8a6735d8c0cdf980b37eed7e780465` |
| SHA-256 | `b8cc6cf5cf52b7ab1728347ec1bc19ec7bbaea65586bbf299e2c707db0f504b0` |
| entry | `0x80003140` |
| dtk | 1.9.1, SHA-256 `a8e4114589f206f5aec3ef4ae312ced3577357f8d7fb76b9eb0678694fd87d38` |

### 9.2 The census (2026-11-26)

`python3 tools/census.py` → **green**; the numbers are in §3. The report itself is
`build/gen/report.txt` (generated, never committed).

### 9.3 The boot runs (2026-11-26, host)

| Artifact | SHA-256 |
|---|---|
| `/tmp/opencode/tt_boot1/tt.log` (25 s, watchdog) | `f80e7a8148c905da2805bac60355d0e3e3bc8932b77622b46f2af41ecdbe7dab` |
| `/tmp/opencode/tt_boot1/tt_long.log` (120 s, the timeline of §5.4) | `d7a8c1455a269610d2932e9cd1d53c642a942955e5d0acaa8cda640a125a5609` |
| `/tmp/opencode/tt_boot1/tt_movie.log` (the movie frames of §5.5) | `ce851ab0e90ce2c0d165656e3e1c48c71ff31c424c455865d8306b11b6e661e2` |

The screenshots they produced are in `/cella/decomp/tt-port/build/shot_*.png` (generated, gitignored).

### 9.4 The build

```
$ python3 tools/census.py                     # dtk split + translate + census: green
$ python3 configure.py --target host
$ ninja -C build/host                         # 57 targets, no errors
$ ./build/host/tt baserom/game.iso            # boots; ~60 fps front-end, 30 fps movie

$ python3 configure.py --target switch --devkitpro <dkp>
$ ninja -C build/switch                       # 59 targets, no errors
$ ls -la build/switch/tt.nro                  # 19,058,744 bytes
```

The first `tt.nro` (2026-11-26, the minute-resolution build stamp included) has

```
SHA-256  6f2bce4ab117c84ae3e4021c99437e3d385a1b2d90e3dd2b12a3dcd7eed0163b
```

Remember that the NRO's hash changes with the minute-resolution build stamp: a stamp-only
difference is not a code change.

### 9.5 The skip-policy A/B runs (host, 2026-11-26)

| Run | SHA-256 | What it is |
|---|---|---|
| `/tmp/opencode/tt_skipA/run2.log` | `7264de40e6e9fff18a0cc4091b6cf032b4544521b25102c5b3361b07fda29bcc` | `SR_ALLOW_ALL_MOVIE_SKIPS=1`, START pressed at field 1800 → **the movie ends** |
| `/tmp/opencode/tt_skipB/run.log` | `904eb281f8d1a87aa5dd8c25258be7a99610325f3d10be0544d486b26b340bd0` | the same press, the setting off → **the movie plays on** |
| `/tmp/opencode/tt_skip1/run1.log` | `0d82cc9ce9118443831ae49b159c43b4e51dcbb0f64f3315b86bbea5fc861c94` | the setting on, no press → the movie plays on (the setting alone does nothing) |

### 9.6 The console deployment (2026-11-26)

The NRO was deployed to the console with `/tmp/opencode/ftp.sh` and **verified by downloading it
back and hashing it** (ROTK's rule 8: never trust the copy on the console):

| What | Value |
|---|---|
| Remote path | `/switch/tt/tt.nro` (the folder `/switch/tt` was created with `MKD /switch/tt`) |
| Size on the console | 19,058,744 B (the same as the build) |
| SHA-256 of the download | `28e32d294a79b55c836d2321b456189e857a2c67d5d415a1e529822c960139dd` — **identical to the build** |
| The disc image | `/switch/tt/game.iso` — 1,459,978,240 B; **downloaded back from the console and hashed**: SHA-256 `1edd00d538ff301c6c46d67b2ae025f39d9a0ed5152b1011ee323da7d1b2fff2`, **identical to the player's disc image** |
| `/switch/tt/env.txt` | `SR_ALLOW_ALL_MOVIE_SKIPS=1`, so the skip works on the console out of the box (read back and verified) |

That NRO is the one with the skip-policy hook in it (the hash changed from §9.4's because the
code changed; see the note about the build stamp above).

**The ARAM/HSP fix supersedes it (2026-11-26).** The deployed NRO is 19,152,952 bytes, SHA-256
`9ea1e75021dd89c74d16c96d2ccaa871a1c917498c9b8120239078eaca47cbc0`; it was uploaded, downloaded
again and compared byte-for-byte with the build. The console run of that NRO is §9.8.

**How to run it on the console:** put the NRO in `/switch/tt/`, the disc image next to it as
`game.iso` (any `.iso`/`.gcm` in that folder is found), and (optionally) `env.txt` with
`SR_ALLOW_ALL_MOVIE_SKIPS=1`. The port writes its log to `/switch/tt/tt.log` (the previous run is
kept as `tt.prev.log`). `SR_WATCHDOG=<seconds>` in the same `env.txt` ends a run on its own;
`SR_SHOTS=1` writes self-captures (`shot_<frame>.bmp`) for the pixel comparisons.

### 9.7 The Switch build in yuzu (2026-11-26)

The NRO was placed at `<yuzu>/sdmc/switch/tt/tt.nro` with the disc image at `…/tt/game.iso` and
run under yuzu on `DISPLAY=:1` for 75 s. The port's own log
(`/tmp/opencode/tt_yuzu/tt_yuzu_tt.log`, SHA-256
`5f92585568fd919d192806222fd5e84ea384d069f590f704071b22e08a912a56`, 379 lines) shows:

```
[switch] The Lord of the Rings: The Two Towers native port; log started
[build] tt switch 2026-11-26 12:23
[card] the homebrew environment holds no preselected user
[card] the account service is unavailable (0x2C7C)
[card] no account could be selected: the shared save file is used
[mem] guest window at 0x1081e28000 (svcMapMemory)
[switch] handheld performance configuration -> 0x00020004 (GPU 384 MHz): rc 0x0
[disc] sdmc:/switch/tt/game.iso: GLOE69 "The Two Towers", FST 17285 bytes
[load] main.dol: entry 80003140, bss 801C6A80+2F062C
[deko3d] ready: EFB 1708x1056, image pool 384 MiB
[boot] 5635 recompiled functions, 5 native replacements; starting at 80003140
[irq] VI handler 801332E4
[shader] recording fragment-shader keys to sdmc:/switch/tt/shader_keys.txt (0 known)
...
[perf] 30.0 fps, 59.9 retraces/s, 1 draws/frame, 30 MB disc, 16550 AX frames, 12 textures
[deko3d] 0.40 ms/frame on the render thread (0.00 waiting for the GPU), 420 KB/frame texture uploads
```

So on the Switch build: the movie plays at its own 30 fps, the render thread costs 0.4 ms/frame,
the audio mixes in 0.9 ms/frame, and the disc streams asynchronously.

Two things to note, both inherited and both expected:

- **No account in yuzu** (`the account service is unavailable (0x2C7C)`) → the shared save file
  is used. That is the documented fallback; on real hardware the account service is there.
- **The EFB is allocated at the maximum wide width** (1708×1056 = the 16:9 width at 2×) and the
  game's 4:3 content occupies the left part of it (`g_k = 1.0` in 4:3 mode). That is the ROTK
  port's design, not a Two Towers change.

**The shader-key table was empty at the time of this yuzu run** (`0 known`). It is no longer:
the console-recorded keys are now shipped in `config/GLOE69/shader_keys.txt`, and the hardware run
reports 29 specialized fragment shaders (§9.8). Unknown keys still retain the ubershader fallback.

Yuzu is not the console: its CPU and GPU are not the Switch's. The hardware numbers that matter are
in §9.8.

### 9.8 The console ARAM-fix run (2026-11-26)

The run used the hash-verified NRO of §9.6, the player's disc image, the player's per-account card
under `saves/`, and `SR_ALLOW_ALL_MOVIE_SKIPS=1`. The port's log
(`/tmp/opencode/tt_aram_fix/console_tt.log`, 237 lines, SHA-256
`a4fdb0cd80cb175ddcabafc02a3a83cc921f4dafea537dd7370adf39bd49c4fc`)
records:

```
[deko3d] 29 specialized fragment shaders
[perf] 59.9 fps, 59.9 retraces/s, 373 draws/frame, 11 MB disc, 920 AX frames, 13 textures
[deko3d] GPU 1.10 ms/frame (longest 1.35) at 1.0x internal resolution
[movie] the game would not skip this movie; the skip button is accepted anyway (allow_all_movie_skips)
[card] saved the card file (1 sector erases, 64 page writes since the last save)
[perf] 59.9 fps, 59.9 retraces/s, 273 draws/frame, 12 MB disc, 3239 AX frames, 36 textures
```

There is **no data abort, no null-vtable dispatch, no fatal error and no ARAM interrupt hang**. The
game passed the opening movie, reached the main menu and entered level select, and the save was
written. This is the hardware confirmation of the host diagnosis and fix in §6.5.

### 9.9 The widescreen camera patch A/B (host, 2026-11-27)

Two binaries from one tree: `tt_pre` (patch file held out) and `tt_patched` (the §6.6 patch); the
rebuild with the patch restored is byte-identical to `tt_patched` (`cmp` clean — the generated code
is deterministic). Identical runs from the repository root, a fresh copy of the card each time,
`SR_SHOT_SIZE=1280x960` fixing the presented size:

```
SR_CARD=<copy> DISPLAY=:1 SR_SHOT_SIZE=1280x960 SR_SCREENSHOT=60,120,180,236,400,500,700,900 \
    timeout 55 ./tt_pre|tt_patched baserom/game.iso
```

| Comparison | Frames 60–236 (front-end, the 3D-camera path) | Frames 400–900 (the movie) |
|---|---|---|
| pre vs patched, both 4:3 | **byte-identical** (8/8 frames) | differs 10–86 % |
| pre vs pre (control, same binary twice) | **byte-identical** | differs 65–98 % |

The movie frames differ *between two runs of the same binary*, so the movie's decode/stream timing
is wall-clock dependent and those frames cannot serve as an A/B oracle; the front-end frames are
VI-paced and deterministic, and they prove the patch is a no-op at 4:3. Logs:
`/tmp/opencode/tt_t5/run_pre.log` (SHA-256 `061ede21f34f3eaaf269619354b405c6e223be8f3729343487539c2e43678b25`),
`run_post43.log` (`8e09be44dbbefc604759db92eeca29815027b5dd5f3691152d1b28b85b75a824`),
`run_pre2.log` (`fc2552db1ecabd869b1e773a2136681c07d2d04cfc4631a961251122ad934cd4`); the shots and
the numeric diff (`pngdiff.py`, never judged by eye) are in `/tmp/opencode/tt_t5/`.

Wide-mode verification (`SR_SCREEN=1`), with the patch temporarily instrumented to log the aspect
argument and the built matrix (`/tmp/opencode/tt_t5/run_instrw.log` SHA-256
`9677525d571a39a458536d147ba7a86b112beb9cc611ef7154845661338d3991`, `run_xs43.log`
`99add66ee8544e540484260e32793e5302ca465f0257395b748cf90655564a01`, `run_xsw.log`
`9c7a34c6ddd32cb881c2968704dbb815a633a5e284927cd033b8c8e29f0eb46c`):

- the aspect argument arrives 1.33333 (4:3) / 1.42857 (10:7) and is built as 1.77917 / 1.90625;
- the built matrix's ratio `xscale/yscale` is 0.75 at 4:3 and 0.56210 = 1/1.77918 in wide, for the
  same fovy — the horizontal field of view widened by exactly the display factor;
- the front-end menu backgrounds measure as full-screen 2D/Bink quads (§6.6), which is the
  `TT_PORT` 2D classification work, not the camera patch.

Screen-mode A/B on animated scenes is frame-offset-sensitive (the opening movie's skip timing is
wall-clock dependent, which shifts every later screen by a few frames), so the matrix-level check
above, not a pixel diff, is the wide-mode evidence for the 3D camera.

**The 2D side, measured the same day (§6.4)** with `SR_WIDELOG=1` / `SR_ANCHORLOG=<frame>` /
`SR_DRAWDUMP=<field>` on wide runs (`/tmp/opencode/tt_t5/run_wl.log`, `run_wa2.log`, `run_mvfill.log`,
`run_mv0.log`): the Bink movie frame is one full-screen quad (TEV order `0x3CA`, 3 stages, tex0
640×448 I8) — now the `is_movie_draw()` signature, so `movie_fill` works (logs `movie frame ->
filled` / `-> 4:3`; pixel maps `mv1/shot_450.png` fills the 16:9 frame, `mv0/shot_450.png` pillarboxes
the movie to 4:3 inside it); the menu full-screen art (640×448 CMPR + 512×256 RGBA32) anchors COVER
("background -> zoomed"); the bottom text line's 24 glyph draws group into one centred block →
MIDDLE; zero STRETCH draws anywhere. 4:3 re-verified byte-identical after the detector change
(`n43/shot_{60,120,180,236}.png` vs the pre-patch `pre/` — all BYTE-IDENTICAL).

**Addendum (2026-11-28, console test report):** the first Switch build kept full-width *textured*
2D quads in the centre 4:3, which letterboxed the in-game cutscenes only in the middle of the wide
frame. Fixed by stretching every full-width draw (`full_w -> GX_ANCHOR_STRETCH`, textured or not).
Host A/B with the old and new binaries (`tt_old`/`tt_new`, wide runs `run_oldw.log`/`run_barw.log`,
shots `oldw/`/`barw/`): front-end frames 120/180/236 **byte-identical** old vs new; 4:3 run
(`run_bar43.log` + control `run_bar43b.log`) byte-identical to `n43/` at 60/120/180/236;
`SR_ARAMTEST=1` PASS. The wide log now shows 88 STRETCH draws, all full-screen quads (1×1 fades,
256×64 overlays, caller `80145534` and friends) that previously sat in the centre 4:3 during
transitions — the front-end logs contain zero full-width non-full-height draws, so the menu look
is unchanged. Switch NRO rebuilt and deployed, SHA-256
`f47ca666c98d0bb7326910888fd39e1207f3d867f09f59c091c2a3829a0b512e` (download hash-verified).
**Follow-up from the same console report:** the in-game HUD's 4:3/16:9 swaps and the audio
crackle were investigated from a console `SR_WIDELOG=1` log run — see §9.11.

### 9.10 The settings menu (host, 2026-11-28)

`runtime/src/overlay_tt.c` built into both targets (`configure.py` RUNTIME list; the overlay stubs
left `tt_stubs.c`). Host run with a scripted menu session (`SR_INPUT` `M.*` steps, `SR_SCREENSHOT`
frames, `run_menu.log`, shots `menu/`): hold `M.MENU` 0.5 s → `[overlay] settings menu open`;
`M.DOWN` + `M.ACCEPT` toggled the FPS counter → `[settings] changed: … fps counter on` and
`saves/settings.ini` written (`show_fps=1`); `M.BACK` closed. Pixel checks (never by eye): the
panel's solid border row is 100 % menu-blue in the open frame and 0 % in the closed frame; the
FPS counter's green text pixels are present once enabled. (Note: `SR_INPUT` steps are VI *fields*,
which sit ~90 presented frames ahead of their number.) Regression: with the overlay linked but
never opened, 4:3 frames 120/180/236 are **byte-identical** to the pre-patch `pre/` shots
(`run_ov43.log`, `ov43/`); `SR_ARAMTEST=1` PASS. Switch NRO rebuilt and deployed to
`sdmc:/switch/tt/tt.nro`, download SHA-256
`b99217044c9d2309b468d500aea381042a2bab8b96e5c0bef3fc7e44709a4b3d`.

### 9.11 The console log run — HUD swaps and audio crackle (2026-11-28)

The user played into gameplay and cutscenes with `SR_WIDELOG=1`; `tt.log` (122,933,849 bytes,
174,133 `[wide]` lines, 1,574 logged 2D frames) and the previous 4:3 run's `tt.prev.log` were
fetched and analysed programmatically (`/tmp/opencode/tt_t5/`).

**Audio: the port's audio path is healthy in both modes.** Every `[perf] devices:` sample in the
wide run *and* the 4:3 run reads `output dropped 0 samples, max queued 2-3/6` and `0 mixes
started late` — the audout ring never dropped and no AX mix ever missed its 5 ms deadline, wide
or not. The crackle is therefore not the ring starving under the wider frame's GPU cost (the old
hypothesis). It is guest-side or loading-related (the 15 fps loading hitches deliver audio frames
in bursts); no port-side audio change was made.

**HUD: the anchor table was far too small.** `ANCHOR_MAX` was 64 with a keep-the-newer-half shift;
the log shows in-game frames with 373–415 anchored 2D draws and the host front-end peaks at 886,
so the array shifted mid-frame many times and `hud_blocks` only ever saw the tail of each frame —
the edge rule could not fire on any real frame. Replaying the log's `hud_touch` grouping with the
cap applied reproduced exactly this: all 1,389 in-game blocks classified MIDDLE. Fixed:
`ANCHOR_MAX` 1024 (covers a whole frame), `hud_blocks` rewritten as O(n²) union-find (the old
grow-loop was O(n³) over uint64_t masks and only meaningful at 64).

**HUD: a second, unanchored draw path exists.** The whole console log contains *no* in-game
edge-cluster draws — every logged 2D block is centred menu/dialogue/pause text — yet the user saw
the HUD at the 16:9 edges during gameplay. Draws with XF 0x26 == 0 skip `wide_anchor` entirely
(they are not logged and render stretched across the wide frame), so the gameplay HUD's edge
elements arrive by that path; the swaps to 4:3-centre happen when the game draws the HUD through
the anchored path instead. New `SR_WIDELOG` instrumentation now prints, per wide frame, the
anchored/unanchored draw counts with the unanchored callers
(`[wide] frame N: A anchored 2D draws, U unanchored draws (XF 0x26==0), callers: …`), plus one
line per `hud_blocks` block — the next console run can pin the swap to exact frames and callers.

**One-edge guard.** With the cap fixed, the only block in the whole log that changed anchor was
the front-end's 56-draw bar at x −0.900..0.897: it classified LEFT and hugged the left edge
(asymmetric — wrong for a near-full-width element). `hud_blocks` now requires a LEFT block to
stay clear of the right edge (b1 < 0.85) and vice versa; near-full-width blocks and the pause
panel (−0.85..0.82) stay MIDDLE.

Verification of the fixed binary: 4:3 frames 120/180/236 **byte-identical** to `pre/`
(`v343/`), wide frames **byte-identical** to the previously verified `barw/` (`v3w/`), zero
non-middle blocks on the front-end, `SR_ARAMTEST=1` PASS. Switch NRO deployed, download SHA-256
`53ac32e7925667ae3626876ed2122c858fbe18a4bbb4d918ce46688d5f0387bd`.

### 9.12 The menu slowdown and its audio crackle — ubershader states on full-screen quads (2026-11-28)

The follow-up console test (NRO `53ac32e7…`) kept the HUD at its proper wide layout for the whole
session. The remaining consistently bad audio was on the main menu and level select, where fps sat
at 15–24 and animations ran slow. The new log (`tt_console2.log`) pinpoints it:

- those menu frames spend 33–45 ms/frame in guest `render wait`; `[deko3d]` reports **GPU 29.8–42.0
  ms/frame** (render thread 39–50 ms, nearly all waiting for the GPU) with only ~400 primitives but
  2.5–3.3 M fragment-shader runs (≈3.5× overdraw at 1280×720);
- in the same stretches only **1,440 of 2,040 states** had specialized fragment shaders, versus
  99.8 % in gameplay — a handful of full-screen menu/level-select quads were running the slow
  ubershader, and the low presented-frame rate then starved the host audio output (audout itself
  still reported zero dropped samples and zero late mixes; underruns are silent, not counted);
- the console's `shader_keys.txt` had recorded **31 new keys** over the 29 shipped in
  `config/GLOE69/shader_keys.txt`. Merged (now 60 keys, `k_spec_keys[60]` in
  `build/switch/gen/gx_spec_dksh.h`), Switch NRO rebuilt and deployed, download SHA-256
  `3fca789c93663bdd8408a820e97ea32075417f60c5001f72ab3ad0a7eec441fb`. The expectation for the
  next test is menu GPU time back in the single-digit ms, 60 fps menus, and clean menu audio;
  `SR_WIDELOG=1` can now be removed (the HUD question is answered, and the logging itself is not
  free). The `[deko3d]` `specialized shaders for X of Y states` line verifies the coverage.

---

## 10. Open questions

1. **Is the Bink picture pixel-correct?** (T2) — the one thing that decides whether the movie
   path needs work.
2. **Is any `throw` reachable?** (T7) — decides whether the C++ exception tables matter.
3. **Does the game call `EXI2_*`?** (T8) — decides whether a second device API is needed.
4. ~~**Where is the camera-aspect code?** (T5)~~ — **answered 2026-11-27**: `fn_8000DC40`, §6.6.
5. **Is the `SKIPALLFMV` console variable registered in the retail build?** (§5.7) — the game's own
   "skip every movie" switch; the port does not rely on it, but it would be the cleanest one if it
   worked.
6. **What are the unknown file formats?** (T9) — needed for anything that is not the front-end or
   the movies.
7. **Is the game sound in the `.mib`/`.msb` system, or in the Bink files?** The `.bik` headers
   carry no `DSTS` audio track and no `none` fourcc in their first 64 KiB, which points to the
   separate MIB/MSB system. Audio *is* flowing — the log's AX counter climbs steadily (887 → 1,278
   → 1,834 → 2,634 command lists over the first four reports, i.e. ~800 per 120 presented frames
   once the movie is running) and the AX stand-in is mixing them — but which source is not yet
   identified.
8. **Is there a Two Towers decompilation project** to cross-check facts against? ROTK had one
   (`/cella/decomp/rotk`); there is no equivalent for GLOE69 yet, so every address here was read
   out of the binary itself.
