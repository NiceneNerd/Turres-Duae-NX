# Turres Duae NX — The Lord of the Rings: The Two Towers native GameCube port

A native port of *The Lord of the Rings: The Two Towers* (GameCube, disc ID **GLOE69**, USA
rev 0), built by **statically recompiling the original game binary**: the PowerPC code is
translated ahead of time into C, compiled for the host, and run against a runtime that emulates
the GameCube's hardware (CPU, threads, interrupts, GX/GPU, VI, DVD, EXI+CARD, SI/PAD, DSP/AX
audio).

**You need your own disc image.** No game data is in this repository, and none may be added.

## ⚠️🛑🚨 VIBE-CODED SLOP WARNING 🚨🛑⚠️

This software is **almost entirely** produced by LLMs. As I have long said, AI agents are very curious tools: it's like having a highly talented assistant with ADD and substance abuse issues. So why do I use them? Well, they can accomplish quite a bit, even if poorly, and my condition of life no longer permits me quite so much time for involved programming projects as I once had. In particular, I have an excellent wife, seven children, several chickens (fewer every week, though), and an honestly-more-than-full-time job as a humanities teacher at a classical Christian school. I love this life and render thanks to God for it daily, but it does put limits on how much code I can crank out.

Thus, clankers to the rescue. They can do an awful lot in the time it would take for me to research and implement new projects on my own. I can't say the quality is great (not that the quality of my own work has always been stellar; just look at [BCML](https://github.com/NiceneNerd/BCML)), but I can say that I usually know enough about what's going on to make sure it's not a **complete** mess.

Do be suspicious of this work. Feel free to add human review. You don't have to trust the clankers. My only assurance is that, if I bothered posting a README, it probably means the output was good enough to satisfy my own daily use.

## Status

| | |
|---|---|
| The game boots and runs | **yes** — the front-end at 60 fps, then the opening Bink movie at 30 fps |
| Switch build (`tt.nro`) | **runs on hardware** — through the opening movie, main menu and level select |
| Widescreen / settings | 16:9 via `SR_SCREEN=1`; hold Minus/F1 to open the in-game settings menu |

The full record — every measured fact, the memory map, the tool bug that had to be fixed, the
bring-up timeline, the evidence that the Bink movie really is decoding, and the list of what is
still open — is in **[`docs/PORTING_REFERENCE.md`](docs/PORTING_REFERENCE.md)**.

## Installation (Switch)

1. Download the latest release zip from the Releases page.
2. Unzip it to your SD card so the NRO lands at `sdmc:/switch/tt/tt.nro`.
3. Copy your own Two Towers disc image to `sdmc:/switch/tt/game.iso` — the repository
   contains no game data.

## Settings

Settings live in `sdmc:/switch/tt/settings.ini` on Switch (`saves/settings.ini` on desktop)
and take effect immediately when changed.

**In-game menu** — hold **Minus** (Switch) / **F1** or **Back** (desktop) for 0.5 s to open
the settings menu. D-pad moves, left/right changes a value, A chooses, B or held Minus closes.
Items: Screen (4:3 / 16:9), FPS counter, FOV, HUD edges, Movie fill, Menu backgrounds, Movie
skipping, Resolution, Handheld GPU, Save screenshot, Controllers, and Save & close.

**env.txt overrides** — `SR_*` lines in `sdmc:/switch/tt/env.txt` override `settings.ini` at
every boot. If you want the menu's Screen setting to survive reboots, remove `SR_SCREEN=1`
(and `SR_ALLOW_ALL_MOVIE_SKIPS=1` if you like) from `env.txt`; the menu now covers both.

## Building it

```bash
# 1. the toolchain and the analysis (needs your own disc image)
python3 tools/fetch_dtk.py                  # decomp-toolkit 1.9.1 (SHA-256 pinned)
python3 tools/extract_dol.py <disc.iso>     # → orig/GLOE69/sys/main.dol (verified by SHA-1)
python3 tools/census.py                     # dtk split → translate → the green-light gate

# 2. the build
python3 configure.py --target host
ninja -C build/host

# 3. run it
./build/host/tt /path/to/your/disc.iso
```

For the Switch:

```bash
python3 configure.py --target switch --devkitpro /path/to/devkitpro
ninja -C build/switch                        # → build/switch/tt.nro
```

Copy `tt.nro` and your disc image to `sdmc:/switch/tt/`.

## How it works

```
  build/gen/code_*.c     the game, translated to C
  build/gen/table.c      the call table and the entry point
  runtime/               the emulated GameCube (CPU, threads, GX, VI, DVD, DSP/AX, EXI, SI)
  config/GLOE69/         this game's own dtk config, native-replacement list and code patches
  tools/                 the translator and the build scripts
  docs/                  the reference and the provenance ledger
```

The game's own code decides everything; the runtime only provides the machine. Anything the game
does that the runtime lacks stops the game, and anything the runtime emulates inexactly shows up
as a visual difference — so correctness is measured by capturing the game's GX command stream
(`gx_dff.c`) and diffing the resulting picture against Dolphin's, numerically.

## Rules

- **No game content in the repository.** No game code, data, assets, disc extracts, symbol tables
  or recompiled output; all of it is derived from your own disc at build time and lands under
  `build/` or in gitignored paths.
- **Licence**: the translator and the runtime are MPL-2.0, forked from
  `sonic-riders-recomp` via the ROTK port; see [`docs/PROVENANCE.md`](docs/PROVENANCE.md).
- **The game is copyrighted** (EA / New Line Cinema). Nothing derived from it is redistributed
  here.