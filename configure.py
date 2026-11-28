#!/usr/bin/env python3
"""Generate the native port's build.ninja.

    python3 configure.py                         # host Linux/SDL2 build
    python3 configure.py --target host
    python3 configure.py --target switch --devkitpro /path/to/devkitpro

Pipeline:
  1. tools/census.py            disc image -> orig/GLOE69/sys/main.dol, dtk listings, build/gen/*.c
  2. configure.py               the file list below -> build/<target>/build.ninja
  3. ninja -C build/<target>    build/gen/*.c + the runtime -> tt / tt.nro

The recompiled code in build/gen/ is produced by the vendored translator (tools/recomp/, MPL-2.0, see
docs/PROVENANCE.md). The runtime under runtime/ is forked from the ROTK port, which is itself
forked from sonic-riders-recomp (MPL-2.0); this tree's changes are listed in docs/PROVENANCE.md.

Forked from the ROTK port's configure.py (MPL-2.0): the differences are the game id in the paths
and names, the Sofdec HLE generator (Two Towers has no Sofdec), and the native-replacement list.
"""
import argparse
import glob
import os
import sys

ROOT = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from ninja_syntax import Writer  # noqa: E402

GEN = "build/gen"

# ---- the runtime file list -------------------------------------------------
# Everything that is game-agnostic. The Sonic Riders only files (netplay.c, mods*.c, game_mods.c,
# update_check.c, frame_pacing.c, menu*.cpp) are left out;
# runtime/src/tt_stubs.c provides the few symbols the kept files still ask of them.
# overlay_tt.c is this port's settings menu (overlay.h; the ImGui menu.cpp is not vendored).
# perftest.c measures the game as it runs (windows are given by SR_PERFTEST_WIN).
RUNTIME = """
    account_files audio_out ax cpu di disc dsp exi gx_dff gx_fifo gx_render gx_shader_key gx_texture
    hle_misc input_script loader log memory mmio os_irq overlay_tt perftest tt_stubs sched settings si vi gekko_fp
""".split()
PLATFORM = {
    "host": "input_sdl platform_host render_gl audio_sdl profile_win".split(),
    "switch": "audio_switch input_hid platform_switch render_deko".split(),
}


def dkp_tool(dkp, name):
    """devkitPro's tools have no suffix on Linux and .exe in its Windows packages."""
    for suffix in ("", ".exe"):
        path = os.path.join(dkp, "tools", "bin", name + suffix)
        if os.path.isfile(path):
            return path.replace("\\", "/")
    return os.path.join(dkp, "tools", "bin", name).replace("\\", "/")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--target", default="host", choices=["host", "switch"])
    ap.add_argument("--cc", default=os.environ.get("CC", "clang-19"))
    ap.add_argument("--cxx", default=os.environ.get("CXX", "clang++-19"))
    ap.add_argument("--debug", action="store_true", help="-O0 -g instead of the target's optimized build")
    ap.add_argument("--devkitpro", default=os.environ.get("DEVKITPRO", ""), help="devkitPro folder (switch)")
    ap.add_argument("--no-base-reg", action="store_true", help="switch: keep the guest memory base out of x28")
    args = ap.parse_args()
    out = "build/" + args.target

    gen_c = sorted(os.path.relpath(p, ROOT) for p in glob.glob(os.path.join(ROOT, GEN, "code_*.c")))
    gen_c.append(GEN + "/table.c")
    if not gen_c[:-1]:
        sys.exit("configure: build/gen/code_*.c is missing; run tools/census.py first")

    rt_c = ["runtime/src/%s.c" % n for n in RUNTIME]
    rt_c += ["runtime/src/platform/%s/%s.c" % (args.target, n) for n in PLATFORM[args.target]]
    rt_c.append(out + "/gen/version.c")
    rt_c.append("runtime/src/main.c")
    shader_src = ["$root/runtime/shaders/gx_common.glsl", "$root/runtime/shaders/gx_light.glsl",
                  "$root/runtime/shaders/gx.vert", "$root/runtime/shaders/gx.frag",
                  "$root/runtime/shaders/overlay.vert", "$root/runtime/shaders/overlay.frag",
                  "$root/tools/embed_shaders.py"]

    opt = ["-O0", "-g"] if args.debug else (["-O1"] if args.target == "host" else ["-O2"])
    # generated code: no FMA contraction (Gekko rounds the product of fmadds; ppc.h models it exactly)
    common = ["-ffp-contract=off", "-fno-strict-aliasing", "-fwrapv", "-pthread", "-std=gnu11", "-DTT_PORT", "-D_GNU_SOURCE"]
    gen_flags = common + opt + ["-w"]
    rt_flags = common + opt + ["-Wall", "-Wno-unused-parameter", "-Wno-unused-function",
                              "-Wno-unused-variable", "-Wno-sign-compare", "-Wno-missing-field-initializers"]
    inc = ["-I$root/runtime/include", "-I$root/runtime/src", "-I$root/" + GEN, "-Igen"]
    cc, cxx = args.cc, args.cxx
    platform_inc = ""
    dkp = ""

    if args.target == "host":
        platform_inc = "-isystem /usr/include/SDL2"
        link = ["-lSDL2", "-lGL", "-lm", "-lpthread", "-ldl"]
    else:
        dkp = os.path.abspath(args.devkitpro).replace("\\", "/").rstrip("/")
        if not os.path.isdir(os.path.join(dkp, "devkitA64")):
            sys.exit("devkitPro not found (--devkitpro DIR or $DEVKITPRO)")
        if " " in dkp:
            sys.exit("the devkitPro folder must not contain spaces (libnx's switch.specs reads $DEVKITPRO): %s" % dkp)
        arch = "-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
        if not args.no_base_reg:
            # The guest memory base stays in x28 (runtime/include/ppc.h): nothing we compile may use it.
            arch += " -ffixed-x28 -DPPC_FIXED_X28"
            gen_flags += ["-DPPC_GEN_CODE", "-DPPC_BASE_X28"]
        cc = dkp + "/devkitA64/bin/aarch64-none-elf-gcc"
        cxx = dkp + "/devkitA64/bin/aarch64-none-elf-g++"
        target_flags = [arch, "-D__SWITCH__", "-I" + dkp + "/libnx/include", "-ffunction-sections"]
        gen_flags += target_flags
        rt_flags += target_flags
        link = ["-specs=" + dkp + "/libnx/switch.specs", "-g", arch, "-L" + dkp + "/libnx/lib",
                "-Wl,-Map,tt.map", "-ldeko3d", "-lnx", "-lm"]
        shader_src += ["$root/runtime/shaders/vk_quad.vert", "$root/runtime/shaders/vk_bright.frag",
                       "$root/runtime/shaders/vk_blur.frag", "$root/runtime/shaders/vk_grade.frag",
                       "$root/runtime/shaders/vk_easu.frag", "$root/runtime/shaders/vk_rcas.frag"]

    os.makedirs(os.path.join(ROOT, out, "gen"), exist_ok=True)
    os.makedirs(os.path.join(ROOT, out, "obj"), exist_ok=True)
    with open(os.path.join(ROOT, out, "gen", "version.c"), "w") as f:
        # the date identifies a build in a hardware test report (the log's first line)
        import datetime
        f.write('/* written by configure.py */\nconst char g_build_version[] = "tt %s %s";\n'
                % (args.target, datetime.datetime.now().strftime("%Y-%m-%d %H:%M")))

    n = Writer(open(os.path.join(ROOT, out, "build.ninja"), "w"), width=200)
    n.variable("cc", cc)
    n.variable("cxx", cxx)
    n.variable("root", os.path.relpath(ROOT, os.path.join(ROOT, out)))
    n.rule("cc_gen", "$cc %s %s -MMD -MF $out.d -c $in -o $out" % (" ".join(gen_flags), " ".join(inc)),
           depfile="$out.d", deps="gcc")
    n.rule("cc_rt", "$cc %s %s %s -MMD -MF $out.d -c $in -o $out" % (" ".join(rt_flags), " ".join(inc), platform_inc),
           depfile="$out.d", deps="gcc")
    link_env = "DEVKITPRO=" + dkp + " " if args.target == "switch" else ""
    n.rule("link", link_env + "$cc -o $out $in %s" % " ".join(link))
    if args.target == "host":
        shader_h = "gen/gx_shaders_gl.h"
        n.rule("shaders", "python3 $root/tools/embed_shaders.py gl $out", description="SHADERS $out")
    else:
        shader_h = "gen/gx_shaders_dksh.h"
        spec_h = "gen/gx_spec_dksh.h"
        n.rule("shaders", "python3 $root/tools/embed_shaders.py dksh $out %s shaders" % dkp_tool(dkp, "uam"),
               description="UAM $out")
        key_files = []
        shipped_keys = os.path.join(ROOT, "config/GLOE69/shader_keys.txt")
        if os.path.isfile(shipped_keys):
            key_files.append("$root/config/GLOE69/shader_keys.txt")
        key_files += ["$root/" + os.path.relpath(p, ROOT)
                      for p in sorted(glob.glob(os.path.join(ROOT, "build/shaderkeys/*.txt")))]
        n.rule("specshaders", "python3 $root/tools/gen_shaders.py $out %s spec $in_keys" % dkp_tool(dkp, "uam"),
               description="SPEC $out")
        n.build(spec_h, "specshaders", ["$root/tools/gen_shaders.py", "$root/tools/embed_shaders.py",
                                        "$root/runtime/shaders/gx.frag", "$root/runtime/shaders/gx_common.glsl",
                                        "$root/runtime/shaders/gx_light.glsl"] + key_files,
                variables={"in_keys": " ".join(key_files)})
    n.newline()

    # ninja runs in the build directory: sources are reached through $root, objects stay here
    objs = []
    for src in gen_c:
        o = "obj/" + os.path.basename(src).replace(".c", ".o")
        n.build(o, "cc_gen", "$root/" + src)
        objs.append(o)
    for src in rt_c:
        o = "obj/" + src.replace("/", "_").replace(".c", ".o")
        implicit = []
        if args.target == "host" and src.endswith("render_gl.c"):
            implicit = [shader_h]
        elif args.target == "switch" and src.endswith("render_deko.c"):
            implicit = [shader_h, spec_h]
        n.build(o, "cc_rt", "$root/" + src, implicit=implicit)
        objs.append(o)
    n.build(shader_h, "shaders", shader_src)
    exe = "tt" if args.target == "host" else "tt.elf"
    n.build(exe, "link", objs)
    if args.target == "host":
        n.default("tt")
    else:
        n.rule("nacp", '%s --create "The Two Towers" "native port (own disc image required)" 0.1.0 $out'
               % dkp_tool(dkp, "nacptool"), description="NACP $out")
        n.build("tt.nacp", "nacp")
        n.rule("nro", "%s $in $out --nacp=tt.nacp" % dkp_tool(dkp, "elf2nro"), description="NRO $out")
        n.build("tt.nro", "nro", exe, implicit="tt.nacp")
        n.default("tt.nro")
    print("wrote %s/build.ninja (%d generated, %d runtime sources)" % (out, len(gen_c), len(rt_c)))


if __name__ == "__main__":
    main()
