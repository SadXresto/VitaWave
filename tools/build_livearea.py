#!/usr/bin/env python3
"""Generate Vita-legal LiveArea assets from the master artwork.

The Vita firmware validates every PNG in a VPK before installing it. A single
image that is not an 8-bit indexed PNG (bit depth 8, colour type 3) makes the
install fail at ~99% with 0x8010113D, which is invisible until you try it on
real hardware. This script is the only supported way to produce those files.

Masters live in assets/artwork/; generated package assets are written to
assets/pkg/sce_sys/. Requires Pillow.

    python3 tools/build_livearea.py
"""

import os
import struct
import zlib
import sys

from PIL import Image, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.join(ROOT, "assets", "artwork")
PKG = os.path.join(ROOT, "assets", "pkg", "sce_sys")

# The LiveArea validates size and colour format per file.
# None of the installed images may carry an alpha channel.
ICON_BG = (7, 11, 20)  # VitaWave shell background, used behind transparent corners

TEMPLATE = """<?xml version="1.0" encoding="utf-8"?>
<livearea style="a1" format-ver="01.00" content-rev="1">
  <livearea-background>
    <image>bg.png</image>
  </livearea-background>
  <gate>
    <startup-image>startup.png</startup-image>
  </gate>
</livearea>
"""


def flatten(im, bg):
    """Drop alpha the way the Vita expects: composite onto an opaque colour."""
    if im.mode in ("RGBA", "LA", "P"):
        im = im.convert("RGBA")
        base = Image.new("RGBA", im.size, bg + (255,))
        im = Image.alpha_composite(base, im)
    return im.convert("RGB")


def quantize(im, out_path, size, bg=ICON_BG, allow_alpha=False):
    im = im.convert("RGBA") if im.mode in ("RGBA", "LA", "P") else im.convert("RGB")
    if im.size != size:
        im = im.resize(size, Image.LANCZOS)
    q = flatten(im, bg).quantize(colors=256, method=Image.MEDIANCUT,
                                 dither=Image.FLOYDSTEINBERG)
    write_indexed_png(out_path, q, size)
    check_png(out_path)


def write_indexed_png(path, q, size):
    """Write an 8-bit palette PNG by hand.

    Pillow's encoder is not the issue on its own, but hand-writing IHDR/PLTE/IDAT
    removes every variable the Vita's validator could object to: fixed depth 8,
    colour type 3, interlace 0, a full 256-entry PLTE, filter 0 on every row, no
    tRNS and no ancillary chunks.
    """
    q = q.resize(size) if q.size != size else q
    if q.mode != "P":
        q = q.convert("RGB").quantize(colors=256, method=Image.MEDIANCUT,
                                      dither=Image.FLOYDSTEINBERG)
    w, h = q.size
    pal = list(q.getpalette() or [])
    pal = (pal + [0, 0, 0] * 256)[:768]
    idx = q.tobytes()
    if len(idx) != w * h:
        raise SystemExit(f"{path}: unexpected palette data length")
    raw = b"".join(b"\x00" + idx[y * w:(y + 1) * w] for y in range(h))

    def chunk(tag, data):
        return (struct.pack(">I", len(data)) + tag + data +
                struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 3, 0, 0, 0))
    png += chunk(b"PLTE", bytes(pal))
    png += chunk(b"IDAT", zlib.compress(raw, 9))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def check_png(path):
    with open(path, "rb") as f:
        data = f.read(33)
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise SystemExit(f"{path}: not a PNG")
    w, h = struct.unpack(">II", data[16:24])
    depth, ctype = data[24], data[25]
    if depth != 8 or ctype != 3:
        raise SystemExit(
            f"{path}: {w}x{h} depth={depth} colour_type={ctype}; "
            "the Vita requires depth=8 colour_type=3 (8-bit indexed)")
    return w, h


def main():
    os.makedirs(os.path.join(PKG, "livearea", "contents"), exist_ok=True)
    icon = Image.open(os.path.join(ART, "icon0.png"))
    bg = Image.open(os.path.join(ART, "bg.png"))
    startup = Image.open(os.path.join(ART, "startup.png"))

    quantize(icon, os.path.join(PKG, "icon0.png"), (128, 128))
    quantize(bg, os.path.join(PKG, "livearea", "contents", "bg.png"), (840, 500))
    quantize(startup, os.path.join(PKG, "livearea", "contents", "startup.png"),
             (280, 158), allow_alpha=True)

    with open(os.path.join(PKG, "livearea", "contents", "template.xml"), "w",
              newline="\n") as f:
        f.write(TEMPLATE)

    for name in ("icon0.png",
                 "livearea/contents/bg.png", "livearea/contents/startup.png"):
        w, h = check_png(os.path.join(PKG, name))
        print(f"  sce_sys/{name:34s} {w}x{h} 8-bit indexed")


if __name__ == "__main__":
    try:
        main()
    except FileNotFoundError as e:
        sys.exit(f"missing master artwork: {e}")
