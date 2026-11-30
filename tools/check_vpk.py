#!/usr/bin/env python3
"""Fail the build if the packaged VPK is not installable on real hardware.

Vita3K accepts packages that a real Vita rejects, so these checks are the only
thing standing between a broken build and a 0x8010113D at 99% on a console.

Checked: zip integrity, required entries, SCE eboot header, every PNG being
8-bit indexed, and the param.sfo fields the installer validates.

    python3 tools/check_vpk.py VitaWave.vpk
"""

import struct
import sys
import zipfile

EXPECTED = {
    "sce_sys/param.sfo",
    "sce_sys/icon0.png",
    "sce_sys/livearea/contents/bg.png",
    "sce_sys/livearea/contents/startup.png",
    "sce_sys/livearea/contents/template.xml",
    "eboot.bin",
}
TITLE_ID_PREFIX = "VITAWAVE"


def fail(msg):
    print(f"  CHECK FAILED: {msg}")
    return 1


def read_sfo(data):
    magic, _ver, key_start, data_start, count = struct.unpack("<4sIIII", data[:20])
    if magic != b"\x00PSF":
        raise ValueError("bad SFO magic")
    fields = {}
    for i in range(count):
        ko, fmt, ln, _mx, doff = struct.unpack("<HHIII", data[20 + i * 16:36 + i * 16])
        end = data.index(b"\x00", key_start + ko)
        key = data[key_start + ko:end].decode("ascii")
        raw = data[data_start + doff:data_start + doff + ln]
        if fmt == 0x0204:
            fields[key] = raw.split(b"\x00")[0].decode("utf-8", "replace")
        elif fmt == 0x0404:
            fields[key] = struct.unpack("<I", raw)[0]
        else:
            fields[key] = raw
    return fields


def main(path):
    problems = 0
    with open(path, "rb") as f:
        f.seek(0, 2)
        total = f.tell()

    try:
        z = zipfile.ZipFile(path)
    except zipfile.BadZipFile as e:
        return fail(f"not a zip: {e}")
    if z.testzip() is not None:
        return fail("corrupt zip entry")

    names = set(z.namelist())
    for need in sorted(EXPECTED - names):
        problems += fail(f"missing {need}")
    if "sce_sys/livearea/contents/bg0.png" in names:
        problems += fail("bg0.png is packed; the LiveArea background must be named bg.png")

    # Every image the firmware parses must be an 8-bit indexed PNG.
    for n in sorted(names):
        if not n.lower().endswith(".png"):
            continue
        d = z.read(n)
        if d[:8] != b"\x89PNG\r\n\x1a\n":
            problems += fail(f"{n} is not a PNG")
            continue
        w, h = struct.unpack(">II", d[16:24])
        depth, ctype = d[24], d[25]
        if depth != 8 or ctype != 3:
            problems += fail(f"{n} is {w}x{h} depth={depth} colour_type={ctype}, "
                             "needs depth=8 colour_type=3")
        else:
            print(f"  png  {n:44s} {w}x{h} 8-bit indexed")

    sfo = read_sfo(z.read("sce_sys/param.sfo"))
    if sfo.get("CATEGORY") != "gd":
        problems += fail(f"CATEGORY is {sfo.get('CATEGORY')!r}, needs 'gd'")
    tid = sfo.get("TITLE_ID", "")
    if len(tid) != 9 or not tid.startswith(TITLE_ID_PREFIX):
        problems += fail(f"TITLE_ID {tid!r} is not 9 chars / wrong app")
    if not sfo.get("TITLE"):
        problems += fail("TITLE is empty")
    for k in ("APP_VER", "VERSION"):
        v = sfo.get(k, "")
        if len(v) != 5 or v[2] != ".":
            problems += fail(f"{k}={v!r} is not MM.mm")
    if sfo.get("APP_VER") != sfo.get("VERSION"):
        problems += fail("APP_VER and VERSION disagree "
                         f"({sfo.get('APP_VER')} vs {sfo.get('VERSION')})")

    eboot = z.read("eboot.bin")
    if len(eboot) < 32 or eboot[:4] != b"SCE\x00":
        problems += fail("eboot.bin is not a SELF (bad SCE magic)")
    else:
        print(f"  self eboot.bin {len(eboot)} bytes")

    tpl = z.read("sce_sys/livearea/contents/template.xml").decode("utf-8", "replace")
    if "<image>bg.png</image>" not in tpl:
        problems += fail("template.xml does not reference bg.png")
    if 'format-ver="01.00"' not in tpl:
        problems += fail("template.xml is missing format-ver")
    if "startup-image" not in tpl:
        problems += fail("template.xml is missing the startup image")

    if problems:
        print(f"\n{problems} packaging problem(s); this VPK would not install on hardware.")
        return 1
    print(f"\n  OK: {len(names)} entries, {total} bytes, installable layout")
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: check_vpk.py <file.vpk>")
    sys.exit(main(sys.argv[1]))
