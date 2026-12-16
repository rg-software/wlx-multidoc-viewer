#!/usr/bin/env python3
"""Generate RAR4 comic fixtures for add-solid-rar-support.

Produces (relative to the repo root, committed):
  examples/solid-rar4.cbr     - solid RAR4 archive with page1.png, page2.jpg,
                                page3.tiff
  examples/non-solid-rar4.cbr - same pages in a non-solid RAR4 archive

Regenerate with:
  set RAR_EXE=C:\\path\\to\\Rar.exe  (WinRAR 6.x; RAR 7 dropped RAR4 creation)
  python tools/generate_sample_solid_rar.py

Requires Pillow and a RAR 6.x Rar.exe.
"""

import os
import shutil
import subprocess
import tempfile

from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXAMPLES = os.path.join(ROOT, "examples")
PAGE_NAMES = ["page1.png", "page2.jpg", "page3.tiff"]


def pattern(size, color):
    img = Image.new("RGB", size, color)
    draw = ImageDraw.Draw(img)
    draw.rectangle([0, 0, size[0] // 2, size[1] // 2], fill=(255, 255, 255))
    draw.rectangle([size[0] // 2, size[1] // 2, size[0] - 1, size[1] - 1],
                   fill=(0, 0, 0))
    return img


def make_pages(directory):
    pattern((90, 60), (200, 40, 40)).save(os.path.join(directory, "page1.png"))
    pattern((110, 70), (40, 160, 60)).save(
        os.path.join(directory, "page2.jpg"), quality=90)
    pattern((80, 100), (40, 80, 220)).save(
        os.path.join(directory, "page3.tiff"), compression="tiff_deflate")


def find_rar():
    candidates = [
        os.environ.get("RAR_EXE"),
        r"C:\Program Files\WinRAR\Rar.exe",
        "rar",
    ]
    for p in candidates:
        if not p:
            continue
        if os.path.isabs(p) and os.path.exists(p):
            return p
        if not os.path.isabs(p) and shutil.which(p):
            return p
    raise RuntimeError("Rar.exe (RAR 6.x) not found; set RAR_EXE")


def write_rar(directory, rar, path, solid):
    args = [rar, "a", "-ma4", "-ep", "-m3", "-idq"]
    args.append("-s" if solid else "-s=-")
    args.append(path)
    args.extend(PAGE_NAMES)
    subprocess.run(args, cwd=directory, check=True)


def main():
    os.makedirs(EXAMPLES, exist_ok=True)
    rar = find_rar()
    with tempfile.TemporaryDirectory() as td:
        make_pages(td)
        write_rar(td, rar, os.path.join(EXAMPLES, "solid-rar4.cbr"), solid=True)
        write_rar(td, rar, os.path.join(EXAMPLES, "non-solid-rar4.cbr"),
                  solid=False)
    for name in ("solid-rar4.cbr", "non-solid-rar4.cbr"):
        print("wrote", os.path.join(EXAMPLES, name))


if __name__ == "__main__":
    main()
