#!/usr/bin/env python3
"""Download the pinned decomp-toolkit binary into build/tools/dtk.

The port's step 1 (dtk dol split) needs decomp-toolkit. The version is pinned to
1.9.1 — GLOE69's Metrowerks exception table (extabindex) cannot be located by the
older 1.8.3, whose backwards scan for `_eti_init_info` starts at (section_end - 48)
without clamping to the section; for this game that lands in the hole between .init
and .data2 (0x80005618) and aborts the split. 1.9.x clamps the scan and skips a
failed candidate instead of abandoning the whole analysis.

Nothing here is game data; change the pin deliberately and with a reason.
(The ROTK port keeps 1.8.3 because its frozen config/GKLE69 split was generated
with that version.)
"""
import hashlib
import os
import stat
import sys
import urllib.request

DTK_VERSION = "1.9.1"
# {machine: (url, sha256)}; digests computed from the release assets.
ASSETS = {
    "x86_64": (
        "https://github.com/encounter/decomp-toolkit/releases/download/v%s/dtk-linux-x86_64" % DTK_VERSION,
        "a8e4114589f206f5aec3ef4ae312ced3577357f8d7fb76b9eb0678694fd87d38",
    ),
}


def main():
    import platform

    machine = platform.machine().lower()
    if machine not in ASSETS:
        raise SystemExit("no pinned dtk for machine %r; add one to tools/fetch_dtk.py" % machine)
    url, want = ASSETS[machine]
    out_dir = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "tools")
    out = os.path.join(out_dir, "dtk")
    if os.path.exists(out):
        got = hashlib.sha256(open(out, "rb").read()).hexdigest()
        if got == want:
            print("dtk %s already present (%s)" % (DTK_VERSION, out))
            return 0
        print("removing dtk with unexpected hash %s" % got)
        os.remove(out)
    os.makedirs(out_dir, exist_ok=True)
    tmp = out + ".tmp"
    print("downloading %s" % url)
    urllib.request.urlretrieve(url, tmp)
    got = hashlib.sha256(open(tmp, "rb").read()).hexdigest()
    if got != want:
        os.remove(tmp)
        raise SystemExit("dtk sha256 mismatch: got %s, want %s" % (got, want))
    os.replace(tmp, out)
    os.chmod(out, os.stat(out).st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    print("dtk %s -> %s" % (DTK_VERSION, out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
