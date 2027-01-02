#!/usr/bin/env python3
"""Generate ComicInfo.xml fixtures for add-comicinfo-outline-metadata.

Produces (relative to the repo root, committed):
  examples/comicinfo.cbz           - root ComicInfo.xml with metadata and
                                     page bookmarks (out-of-order, out-of-range,
                                     and empty-bookmark entries included)
  examples/comicinfo.cbr           - same content in a solid RAR4 container
                                     (ComicInfo.xml first in the solid stream)
  examples/comicinfo.cb7           - same content in a 7-Zip container
  examples/comicinfo-malformed.cbz - broken ComicInfo.xml (must fail soft)
  examples/comicinfo-nested.cbz    - nested uppercase COMICINFO.XML
  examples/no-comicinfo.cbz        - same three pages without ComicInfo.xml

Regenerate with:
  python tools/generate_sample_comicinfo.py

Requires Pillow, py7zr, and WinRAR's Rar.exe for the CBR fixture (or set
RAR_EXE to another RAR 6.x-compatible executable).
"""

import os
import shutil
import subprocess
import tempfile
import zipfile

from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXAMPLES = os.path.join(ROOT, "examples")
PAGE_NAMES = ["page1.png", "page2.png", "page3.png"]

COMICINFO_XML = """<?xml version="1.0" encoding="utf-8"?>
<ComicInfo>
  <Title>Sample Comic</Title>
  <Series>Test Series</Series>
  <Number>1</Number>
  <Summary>A test book</Summary>
  <Writer>Ada Writer</Writer>
  <Artist>Bea Artist</Artist>
  <Genre>Adventure</Genre>
  <Year>2027</Year>
  <Publisher>Example Press</Publisher>
  <Translator>Carol Translator</Translator>
  <LanguageISO>en</LanguageISO>
  <Tags>test, comic</Tags>
  <PageCount>3</PageCount>
  <Pages>
    <Page Image="2" Bookmark="Chapter 1" />
    <Page Image="0" Bookmark="Cover" />
    <Page Image="9" Bookmark="Out Of Range" />
    <Page Image="1" />
  </Pages>
</ComicInfo>
"""

MALFORMED_XML = """<?xml version="1.0" encoding="utf-8"?>
<ComicInfo>
  <Title>Broken Book</Title>
  <Pages>
    <Page Image="1" Bookmark="Never Reached"
  </Pages>
"""

NESTED_XML = """<?xml version="1.0" encoding="utf-8"?>
<ComicInfo>
  <Title>Nested Comic</Title>
  <Pages>
    <Page Image="1" Bookmark="Middle Page" />
  </Pages>
</ComicInfo>
"""


def make_pages(directory):
    colors = [(200, 40, 40), (40, 160, 60), (40, 80, 220)]
    for i, color in enumerate(colors, start=1):
        img = Image.new("RGB", (120, 80), color)
        draw = ImageDraw.Draw(img)
        draw.rectangle([0, 0, 59, 39], fill=(255, 255, 255))
        draw.rectangle([60, 40, 119, 79], fill=(0, 0, 0))
        img.save(os.path.join(directory, f"page{i}.png"))


def write_zip(directory, path, entries):
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for arcname, data in entries:
            if isinstance(data, str):
                data = data.encode("utf-8")
            if data is None:
                z.write(os.path.join(directory, arcname), arcname)
            else:
                z.writestr(arcname, data)


def write_7z(directory, path, entries):
    import py7zr

    with py7zr.SevenZipFile(path, "w") as z:
        for arcname, data in entries:
            if isinstance(data, str):
                data = data.encode("utf-8")
            if data is None:
                z.write(os.path.join(directory, arcname), arcname=arcname)
            else:
                z.writestr(data, arcname=arcname)


def write_rar(directory, path, names):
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
        [rar, "a", "-ep", "-ms", "-m0", "-idq", path] + names,
        cwd=directory, check=True)


def main():
    os.makedirs(EXAMPLES, exist_ok=True)
    with tempfile.TemporaryDirectory() as td:
        make_pages(td)

        # ComicInfo.xml first in the solid RAR stream: the parser must consume
        # its remainder so subsequent pages stay decodable.
        with open(os.path.join(td, "ComicInfo.xml"), "w", encoding="utf-8") as f:
            f.write(COMICINFO_XML)
        rar_names = ["ComicInfo.xml"] + PAGE_NAMES

        base_entries = [("ComicInfo.xml", COMICINFO_XML)] + [
            (name, None) for name in PAGE_NAMES
        ]
        write_zip(td, os.path.join(EXAMPLES, "comicinfo.cbz"), base_entries)
        write_7z(td, os.path.join(EXAMPLES, "comicinfo.cb7"), base_entries)
        write_rar(td, os.path.join(EXAMPLES, "comicinfo.cbr"), rar_names)

        write_zip(td, os.path.join(EXAMPLES, "comicinfo-malformed.cbz"),
                  [("ComicInfo.xml", MALFORMED_XML)] +
                  [(name, None) for name in PAGE_NAMES])
        write_zip(td, os.path.join(EXAMPLES, "comicinfo-nested.cbz"),
                  [(name, None) for name in PAGE_NAMES] +
                  [("meta/COMICINFO.XML", NESTED_XML)])
        write_zip(td, os.path.join(EXAMPLES, "no-comicinfo.cbz"),
                  [(name, None) for name in PAGE_NAMES])

    for name in ("comicinfo.cbz", "comicinfo.cbr", "comicinfo.cb7",
                 "comicinfo-malformed.cbz", "comicinfo-nested.cbz",
                 "no-comicinfo.cbz"):
        print("wrote", os.path.join(EXAMPLES, name))


if __name__ == "__main__":
    main()
