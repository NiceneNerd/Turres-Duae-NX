# Provenance ledger

Every file in this repository is either original to this project (no third-party code) or
carries the provenance of the file it was forked from. This page records the chain so the
licence terms can be honoured and re-checked.

The fork chain for this tree is one step longer than the ROTK port's:

```
ZeldaWWHDRecomp  ->  sonic-riders-recomp  ->  rotk-port (ROTK)  ->  tt-port (this tree)
```

Everything below that says "forked from the ROTK port" means: copied from
`/cella/decomp/rotk-port`, which itself carries its own ledger (`../rotk-port/docs/PROVENANCE.md`).
The MPL-2.0 obligations travel with the files; the no-game-content rule applies to all of them.

> **Which state of the ROTK port was forked?** The ROTK port's commit `d143826` plus its
> **uncommitted working tree as of 2026-11-26** — that is, the tree contained the per-account save
> work (`runtime/src/account_files.c`, the account resolution in `platform_switch.c`), the Sofdec
> HLE generator and its diagnostics, the widescreen QoL and the rest of the port work that had not
> been committed yet. Those changes are **committed here** (this tree's first commit), so they are
> not lost even though the ROTK port still has them uncommitted. The ROTK port's `docs/` were
> updated and committed separately (`c000696`), so the two trees agree on the facts.

## The translator — MPL-2.0

| Vendored path | Forked from | Upstream of that | Licence |
|---|---|---|---|
| `tools/recomp/ppc2c.py` | `rotk-port/tools/recomp/ppc2c.py` | `ZeldaWWHDRecomp/tools/recomp/ppc2c.py` @ `f10b566` | MPL-2.0 |
| `tools/recomp/crlive.py` | `rotk-port/tools/recomp/crlive.py` | `ZeldaWWHDRecomp/tools/recomp/crlive.py` @ `f10b566` | MPL-2.0 |
| `tools/recomp/leaflocal.py` | `rotk-port/tools/recomp/leaflocal.py` | `ZeldaWWHDRecomp/tools/recomp/leaflocal.py` @ `f10b566` | MPL-2.0 |
| `tools/recomp/singleflow.py` | `rotk-port/tools/recomp/singleflow.py` | `ZeldaWWHDRecomp/tools/recomp/singleflow.py` @ `f10b566` | MPL-2.0 |
| `tools/recomp/gcrecomp.py` | `rotk-port/tools/recomp/gcrecomp.py` | `ZeldaWWHDRecomp` front end, restructured for DOL+REL | MPL-2.0 |
| `tools/gcbin.py` | `rotk-port/tools/gcbin.py` | `ZeldaWWHDRecomp` (DOL/REL helpers) | MPL-2.0 |
| `tools/gen_shaders.py` | `rotk-port/tools/gen_shaders.py` | `sonic-riders-recomp` | MPL-2.0 |
| `tools/ninja_syntax.py`, `tools/embed_shaders.py` | `rotk-port/tools/…` | `sonic-riders-recomp` | MPL-2.0 |

## The runtime — MPL-2.0 (forked from the ROTK port)

`runtime/` is forked from `rotk-port/runtime`, which is forked from `sonic-riders-recomp/runtime`
(itself via ZeldaWWHDRecomp / SwitchWakerHD). Every source file already carries its provenance
header; this table records what **this** project changed.

| File | Our change |
|---|---|
| `runtime/src/port.h` | **ours**: game identity — `PORT_GAME_ID` `GLOE69`, name, region (was `GKLE69`). |
| `runtime/src/game_addrs.h` | **ours**: Two Towers' own addresses, read out of `config/GLOE69/symbols.txt` and dtk's disassembly (the interrupt-handler-table pointer, the OSThread statics, the context-switch entry points). The ROTK addresses were not carried over — every function moved between the two games. |
| `runtime/src/hle_misc.c` | **ours**: the native `memcpy`/`memset` replacements point at *this* game's symbols (`memcpy` 0x8000551C, `memset` 0x80005434). The ROTK Sofdec/movie-policy replacements were removed (Two Towers has neither Sofdec nor a located skip policy yet). |
| `runtime/src/tt_stubs.c` | **ours**: renamed from the ROTK port's `rotk_stubs.c`; the same neutral stubs for the sonic-riders-only modules (the overlay stubs were removed 2026-11-28 — `overlay_tt.c` implements `overlay.h` for real). |
| `runtime/src/overlay_tt.c` | **ours** (MPL-2.0): the settings menu implementing `overlay.h` in self-contained C (no Dear ImGui — that `menu.cpp` is not vendored in either port); see docs/PORTING_REFERENCE.md §6.7. |
| `runtime/src/overlay_font.h` | **public domain**: font8x8_basic by Daniel Hepper, based on Marcel Sondaar's IBM public-domain VGA font (via github.com/dhepper/font8x8), fetched 2026-11-28; attribution in the file header. |
| `runtime/src/gx_render.c` | **ours**: the Sofdec HLE profile and the 1 ms decoder sampler are gone (no Sofdec here); the movie-draw detector is Two Towers' own measured Bink signature and the three `TT_PORT` 2D branches were re-derived from this game's draw logs (docs/PORTING_REFERENCE.md §6.4, §9.9). |
| `runtime/src/main.c` | **ours**: the Sofdec self-test/profile/sampler hooks are gone; the `[beat]` line no longer reads ROTK's display-library struct and callback words (Two Towers' own are not surveyed yet); `SR_ARAMTEST=1` runs the ARAM/HSP regression test before the game starts. |
| `runtime/src/dsp.c` | **ours**: ARAM DMA follows the internal-ARAM/HSP boundary (out-of-range transfers do not alias ARAM), with the `SR_ARAMTEST` self-test; see `docs/PORTING_REFERENCE.md` §6.5. |
| `runtime/src/perftest.c` | **ours**: no default measurement windows (Two Towers' flow is not surveyed yet); the rest of the harness is the ROTK port's, unchanged. |
| `runtime/src/settings.c`, `runtime/src/settings.h` | **ours**: the Sonic Riders "Chaos Emerald gear" option is gone; the rest of the options are the ROTK port's. |
| `runtime/src/di.c` | **ours**: the `[dvd]` statics line is skipped (the `dvd.c` statics' addresses are not known for this game yet). |
| `runtime/src/platform/switch/platform_switch.c` | **ours**: the SD-card folder is `sdmc:/switch/tt/`, the log is `tt.log`, the program is `tt.nro`. The per-account save logic is the ROTK port's, unchanged. |
| `runtime/src/platform/host/platform_host.c`, `profile_win.c`, `render_gl.c` | **ours**: the host log is `tt.log`, the window title and the bug-report header name this game. |
| `runtime/src/gx_dff.c`, `gx_shader_key.c`, `platform/switch/render_deko.c` | **ours**: the SD-card paths under `sdmc:/switch/tt/`. |
| `runtime/src/account_files.c` | **ours** (via the ROTK port): the portable per-account card/settings handover. |

Full licence text: [`third_party/LICENSE-MPL-2.0`](../third_party/LICENSE-MPL-2.0).
Credit line to keep in redistributions: **centollOS / SwitchWakerHD, ZeldaWWHDRecomp,
sonic-riders-recomp, rotk-port**.

### Our changes to the vendored files

- `gcrecomp.py` — **unmodified** from the ROTK port: the REL module is optional (GLOE69 is a
  single DOL, like GKLE69) and the translator front end needed no changes for this game. The
  measured proof is in `docs/PORTING_REFERENCE.md` §2.
- `gcbin.py`, `ppc2c.py`, `crlive.py`, `singleflow.py` — **unmodified** apart from the provenance
  headers.
- `leaflocal.py` — **unmodified** from the ROTK port: a leaf return writes back every register the
  function touched (the Metrowerks-built code relies on the hardware's behaviour, not the EABI's).
  This is game-independent and was not re-derived for Two Towers; it must be validated against this
  game's own code before it is relied on.

The instruction semantics in `ppc2c.py` follow Cemu's Espresso interpreter (as upstream states);
the Gekko paired-single behaviour is the Gekko hardware's (25-bit multiplier rounding).

## Build tools (not vendored, downloaded by pinned hash)

| Tool | Version | Where it comes from | Recorded in |
|---|---|---|---|
| decomp-toolkit (`dtk`) | **1.9.1** | encounter/decomp-toolkit release asset | `tools/fetch_dtk.py` (SHA-256 pinned) |

**This pin differs from the ROTK port's 1.8.3 on purpose.** decomp-toolkit 1.8.3 cannot split
GLOE69: its backwards scan for the Metrowerks `_eti_init_info` structure starts at
`section_end − 48` without clamping to the section, which for this game lands in the hole between
`.init` and `.data2` (`0x80005618`) and aborts with *"Failed to find extab section"*. The clamp is
in dtk ≥ 1.9.0. The ROTK port stays on 1.8.3 because its frozen `config/GKLE69` split was
generated with it — the two ports must not share a pin.

dtk's own licence applies; we download the binary rather than fork it.

## Files original to this project

`AGENTS.md`, `README.md`, `docs/*`, `config/GLOE69/{config.yml,hle.txt,patches.txt}`,
`tools/fetch_dtk.py`, `tools/extract_dol.py`, `tools/census.py`, and any future runtime glue
written here. These are the project's own work; the MPL-2.0 obligations of the forked translator
do not extend to them (MPL-2.0 is file-scoped), but the same no-game-content rule applies.

## What is deliberately absent

- **No game code, data, assets, disc extracts, symbol tables or recompiled output.** Every one of
  those is derived from the player's own disc at build time and lands under `build/` or in the
  gitignored `config/GLOE69/{symbols,splits}.txt` and `orig/`.
- **No decompiled game source from any other repository.** The ROTK decompilation (`../rotk`) is a
  research artifact; nothing from it is copied here except *facts* (the SDK's layouts, the
  verified runtime behaviour), which are cited.
- **No Bink decoder source from anywhere.** The Two Towers movies are Bink; the DOL carries the
  game's own decoder, and no third-party Bink implementation is vendored here. See
  `docs/PORTING_REFERENCE.md` §7 for the three options that were weighed.
