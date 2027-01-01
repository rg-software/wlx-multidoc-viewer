"""Generate an EPUB fixture for the reflow CSS baseline (issues #27 and #29).

Contains:
  - a <pre> block with a long line and a >150-char unbreakable URL token
  - a wide solid-red image placed near a page boundary
  - publisher CSS that would break both if it were honored (it is disabled;
    the viewer's injected baseline must handle the layout)

The red image lets a harness detect partial-image splits by pixel color.
"""

import struct
import zlib
import zipfile
from pathlib import Path


def png_solid(width: int, height: int, rgb: tuple[int, int, int]) -> bytes:
    def chunk(kind: bytes, data: bytes) -> bytes:
        return (
            struct.pack(">I", len(data))
            + kind
            + data
            + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
        )

    row = b"\x00" + bytes(rgb) * width
    raw = row * height
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(raw, 6))
        + chunk(b"IEND", b"")
    )


def build(out: Path, filler_count: int = 9) -> None:
    url = "https://example.org/view?video_id=187&token=" + "Z" * 160
    pre_line = "    " + "word " * 20 + url
    filler = "\n".join(
        f"<p>Filler paragraph {i}: reflow layout baseline verifies that "
        "long preformatted lines wrap and images do not split across pages.</p>"
        for i in range(1, filler_count + 1)
    )
    xhtml = f"""<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE html>
<html xmlns="http://www.w3.org/1999/xhtml">
<head>
  <title>Reflow baseline fixture</title>
  <link rel="stylesheet" type="text/css" href="style.css" />
</head>
<body>
  <h1>Reflow baseline</h1>
  <pre>{pre_line}</pre>
  {filler}
  <p>BEFORE_IMAGE</p>
  <img src="red.png" alt="solid red image" border="0" width="256" height="145" />
  <p>AFTER_IMAGE</p>
</body>
</html>
"""
    css = (
        "pre { white-space: pre; }\n"
        "img { display: inline; }\n"
        "table { max-width: 100%; }\n"
    )
    opf = """<?xml version="1.0" encoding="utf-8"?>
<package xmlns="http://www.idpf.org/2007/opf" version="2.0" unique-identifier="id">
  <metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
    <dc:title>Reflow baseline fixture</dc:title>
    <dc:identifier id="id">urn:uuid:reflow-baseline</dc:identifier>
    <dc:language>en</dc:language>
  </metadata>
  <manifest>
    <item id="css" href="style.css" media-type="text/css" />
    <item id="ch1" href="chapter1.xhtml" media-type="application/xhtml+xml" />
    <item id="red" href="red.png" media-type="image/png" />
  </manifest>
  <spine>
    <itemref idref="ch1" />
  </spine>
</package>
"""
    container = """<?xml version="1.0" encoding="utf-8"?>
<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">
  <rootfiles>
    <rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml" />
  </rootfiles>
</container>
"""
    with zipfile.ZipFile(out, "w") as z:
        z.writestr("mimetype", "application/epub+zip", compress_type=zipfile.ZIP_STORED)
        z.writestr("META-INF/container.xml", container, compress_type=zipfile.ZIP_DEFLATED)
        z.writestr("OEBPS/content.opf", opf, compress_type=zipfile.ZIP_DEFLATED)
        z.writestr("OEBPS/style.css", css, compress_type=zipfile.ZIP_DEFLATED)
        z.writestr("OEBPS/chapter1.xhtml", xhtml, compress_type=zipfile.ZIP_DEFLATED)
        z.writestr("OEBPS/red.png", png_solid(256, 145, (255, 0, 0)), compress_type=zipfile.ZIP_DEFLATED)


if __name__ == "__main__":
    build(Path(__file__).resolve().parent.parent / "examples" / "epub-reflow-baseline.epub")
