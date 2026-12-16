#!/usr/bin/env python3
"""Generate cross-container comic fixtures for unify-comic-archive-engine.

Produces (relative to the repo root, committed):
  examples/comic-unify.cbz - ZIP container
  examples/comic-unify.cbr - RAR container
  examples/comic-unify.cb7 - 7-Zip container

Each archive contains the same five pages in natural order:
  page1.png, page2.jpg (EXIF orientation 6), page3.tiff, page4.ppm, page5.jp2,
  page6.webp, page7.avif
so a harness can verify identical page counts/dimensions/pixels across all
three containers, including formats Qt cannot decode (TIFF/JP2).

Regenerate with:
  python tools/generate_sample_comic_unify.py

Requires Pillow and py7zr, plus WinRAR's Rar.exe for the CBR fixture (or set
RAR_EXE to another compatible rar executable).
"""

import os
import shutil
import subprocess
import tempfile
import zipfile

from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXAMPLES = os.path.join(ROOT, "examples")
PAGE_NAMES = ["page1.png", "page2.jpg", "page3.tiff", "page4.ppm",
              "page5.jp2", "page6.webp", "page7.avif"]


def _pattern(size, color):
    img = Image.new("RGB", size, color)
    draw = ImageDraw.Draw(img)
    draw.rectangle([0, 0, size[0] // 2, size[1] // 2], fill=(255, 255, 255))
    draw.rectangle([size[0] // 2, size[1] // 2, size[0] - 1, size[1] - 1],
                   fill=(0, 0, 0))
    return img


def make_pages(directory):
    _pattern((120, 80), (200, 40, 40)).save(os.path.join(directory, "page1.png"))
    jpg = _pattern((160, 90), (40, 160, 60))
    exif = Image.Exif()
    exif[0x0112] = 6  # EXIF orientation: rotate 90 degrees clockwise
    jpg.save(os.path.join(directory, "page2.jpg"), quality=92, exif=exif)
    _pattern((100, 70), (40, 80, 220)).save(
        os.path.join(directory, "page3.tiff"), compression="tiff_deflate")
    _pattern((110, 60), (220, 200, 40)).save(
        os.path.join(directory, "page4.ppm"))
    _pattern((80, 120), (160, 40, 200)).save(
        os.path.join(directory, "page5.jp2"))
    _pattern((96, 64), (40, 120, 200)).save(
        os.path.join(directory, "page6.webp"), quality=90)
    _pattern((72, 108), (200, 120, 40)).save(
        os.path.join(directory, "page7.avif"), quality=90)


def write_zip(directory, path):
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for name in PAGE_NAMES:
            z.write(os.path.join(directory, name), name)


def write_7z(directory, path):
    import py7zr  # optional dev dependency

    with py7zr.SevenZipFile(path, "w") as z:
        for name in PAGE_NAMES:
            z.write(os.path.join(directory, name), arcname=name)


def write_rar(directory, path):
    candidates = [
        os.environ.get("RAR_EXE"),
        r"C:\Program Files\WinRAR\Rar.exe",
        "rar",
    ]
    rar = next((p for p in candidates if p and (os.path.isabs(p) and os.path.exists(p)
                                                or shutil.which(p))), None)
    if not rar:
        raise RuntimeError("Rar.exe not found; set RAR_EXE to generate the CBR fixture")
    subprocess.run(
        [rar, "a", "-ep", "-m0", "-idq", path] + PAGE_NAMES,
        cwd=directory, check=True)


def main():
    os.makedirs(EXAMPLES, exist_ok=True)
    with tempfile.TemporaryDirectory() as td:
        make_pages(td)
        write_zip(td, os.path.join(EXAMPLES, "comic-unify.cbz"))
        write_7z(td, os.path.join(EXAMPLES, "comic-unify.cb7"))
        write_rar(td, os.path.join(EXAMPLES, "comic-unify.cbr"))
    for name in ("comic-unify.cbz", "comic-unify.cbr", "comic-unify.cb7"):
        print("wrote", os.path.join(EXAMPLES, name))


if __name__ == "__main__":
    main()
