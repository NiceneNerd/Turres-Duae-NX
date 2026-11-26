#!/usr/bin/env python3
"""Extract the game's main.dol from the player's disc dump into orig/GLOE69/.

usage: tools/extract_dol.py DISC_IMAGE

Accepts an ISO/GCM or RVZ (decomp-toolkit reads both). Writes
orig/GLOE69/sys/main.dol, verifies its SHA-1 against the value in
config/GLOE69/config.yml, and tells you the disc image can be moved away
afterwards (dtk already extracted what it needs). The image itself is never
copied into the repository and never committed.
"""
import hashlib
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DOL_REL = os.path.join("orig", "GLOE69", "sys", "main.dol")
WANT_SHA1 = "3b3d6d54ee8a6735d8c0cdf980b37eed7e780465"


def dtk():
    out = os.path.join(ROOT, "build", "tools", "dtk")
    if not os.path.exists(out):
        raise SystemExit("build/tools/dtk missing — run tools/fetch_dtk.py first")
    return out


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    src = os.path.abspath(sys.argv[1])
    if not os.path.exists(src):
        raise SystemExit("no such disc image: %s" % src)
    out = os.path.join(ROOT, DOL_REL)
    if os.path.exists(out):
        got = hashlib.sha1(open(out, "rb").read()).hexdigest()
        if got == WANT_SHA1:
            print("%s already extracted (sha1 ok)" % DOL_REL)
            return 0
        print("%s exists with sha1 %s — re-extracting" % (DOL_REL, got))
    os.makedirs(os.path.dirname(out), exist_ok=True)
    tmp = os.path.join(ROOT, "build", "extract")
    # the disc is 1.4 GB; extract only what the build needs (sys/main.dol) and drop the rest
    if os.path.isdir(tmp):
        shutil.rmtree(tmp)
    subprocess.check_call([dtk(), "disc", "extract", src, tmp], cwd=ROOT)
    extracted = os.path.join(tmp, "sys", "main.dol")
    if not os.path.exists(extracted):
        raise SystemExit("dtk extracted no sys/main.dol — is %s a GameCube disc of this game?" % src)
    got = hashlib.sha1(open(extracted, "rb").read()).hexdigest()
    if got != WANT_SHA1:
        raise SystemExit("main.dol sha1 %s != expected %s — wrong disc or bad dump" % (got, WANT_SHA1))
    os.replace(extracted, out)
    print("%s extracted, sha1 ok — the disc image can be moved away now" % DOL_REL)
    return 0


if __name__ == "__main__":
    sys.exit(main())
