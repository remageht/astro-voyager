"""Convert res/models/*.bmp PBR atlases to pixel-identical .png siblings.

Why: 312 uncompressed 24-bit BMPs weigh ~2.2 GB of the ~2.7 GB portable
build. ObjModel prefers the .png sibling when present (stb_image returns
rows top-down, exactly like the built-in BMP loader), so the conversion is
lossless and visually neutral — same decoded pixels, deflate instead of raw.

Run with any Python 3 + numpy (e.g. Blender's bundled python):
    python tools/convert_bmp_to_png.py [--force] [models_dir]

BMP input contract matches ObjModel::loadBmp: BI_RGB, 24/32 bpp,
positive height = bottom-up storage. Output PNG: 8-bit truecolor RGB.
"""
import os
import struct
import sys
import zlib

import numpy as np


def read_bmp_rgb(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:2] != b"BM":
        raise ValueError("not a BMP: " + path)
    data_off = struct.unpack_from("<I", data, 10)[0]
    w = struct.unpack_from("<i", data, 18)[0]
    h_raw = struct.unpack_from("<i", data, 22)[0]
    bpp = struct.unpack_from("<H", data, 28)[0]
    compression = struct.unpack_from("<I", data, 30)[0]
    if compression != 0 or bpp not in (24, 32) or w <= 0 or h_raw == 0:
        raise ValueError("unsupported BMP variant: %s (bpp=%d comp=%d)" % (path, bpp, compression))
    top_down = h_raw < 0
    h = -h_raw if top_down else h_raw
    bytes_per_px = bpp // 8
    stride = ((w * bytes_per_px) + 3) & ~3
    raw = np.frombuffer(data, dtype=np.uint8, count=stride * h, offset=data_off)
    img = raw.reshape(h, stride)[:, : w * bytes_per_px].reshape(h, w, bytes_per_px)
    rgb = img[:, :, [2, 1, 0]]  # BMP stores BGR(A) -> RGB
    if not top_down:
        rgb = rgb[::-1]  # to top-down rows, like ObjModel::loadBmp output
    return np.ascontiguousarray(rgb)


def write_png_rgb(path, rgb):
    h, w, _ = rgb.shape

    def chunk(kind, payload):
        crc = zlib.crc32(kind + payload) & 0xFFFFFFFF
        return struct.pack(">I", len(payload)) + kind + payload + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)  # 8-bit truecolor RGB
    scanlines = b"".join(b"\x00" + rgb[y].tobytes() for y in range(h))
    idat = zlib.compress(scanlines, level=6)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", idat))
        f.write(chunk(b"IEND", b""))


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    force = "--force" in sys.argv
    if args:
        models_dir = args[0]
    else:
        models_dir = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "res", "models")
    bmps = sorted(f for f in os.listdir(models_dir) if f.lower().endswith(".bmp"))
    total_before = 0
    total_after = 0
    done = 0
    skipped = 0
    for name in bmps:
        src = os.path.join(models_dir, name)
        dst = src[:-4] + ".png"
        if os.path.exists(dst) and not force:
            skipped += 1
            continue
        rgb = read_bmp_rgb(src)
        write_png_rgb(dst, rgb)
        total_before += os.path.getsize(src)
        total_after += os.path.getsize(dst)
        done += 1
        if done % 50 == 0:
            print("  ... %d converted" % done)
    print("converted: %d, skipped(existing png): %d" % (done, skipped))
    print("bmp total: %.1f MB -> png total: %.1f MB" % (total_before / 1e6, total_after / 1e6))


if __name__ == "__main__":
    main()
