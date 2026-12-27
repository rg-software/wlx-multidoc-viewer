#!/usr/bin/env python3
"""Generate FB2 repair fixtures for the harness_fb2repair harness.

Produces (relative to the repo root):
  examples/fb2-double-eq.fb2      - windows-1251 FictionBook with a duplicated
                                    '=' in an l:href attribute (the reported
                                    Rabelais failure mode); must open via the
                                    tolerant FB2 repair retry.
  examples/fb2-double-eq.fb2.zip  - the same FB2 packed in a zip; exercises the
                                    Fb2ZipEngine -> MuPdfEngine::openBuffer path.
  examples/fb2-unrepairable.fb2   - windows-1251 FictionBook with an unclosed
                                    tag; must decline with a zero-page engine.

The generated fixtures are committed, so this script is only needed to
regenerate them.
"""

import os
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXAMPLES = os.path.join(ROOT, "examples")

HEAD = (
    '<?xml version="1.0" encoding="windows-1251"?>\n'
    '<FictionBook xmlns="http://www.gribuser.ru/xml/fictionbook/2.0" '
    'xmlns:l="http://www.w3.org/1999/xlink">\n'
    '<description><title-info><genre>proce</genre>'
    '<author><first-name>Франсуа</first-name><last-name>Рабле</last-name></author>'
    '<book-title>Гаргантюа и Пантагрюэль</book-title>'
    '</title-info></description>\n'
    '<body>\n'
)


def fb2_body(paragraphs):
    return HEAD + paragraphs + "</body>\n</FictionBook>\n"


def main():
    os.makedirs(EXAMPLES, exist_ok=True)

    # Many paragraphs so the bad attribute sits past the first layout chunk,
    # like in the reported 299 KB book.
    filler = "".join(
        "<p>Глава %d: повесть о делах и подвигах Гаргантюа и Пантагрюэля.</p>\n" % i
        for i in range(1, 40)
    )
    repaired = fb2_body(
        filler
        + '<p><a l:href=="http://example.invalid/rable">Ссылка на источник</a></p>\n'
        + "<p>Конец книги.</p>\n"
    ).encode("cp1251")
    path = os.path.join(EXAMPLES, "fb2-double-eq.fb2")
    with open(path, "wb") as f:
        f.write(repaired)
    print("wrote", path)

    zip_path = os.path.join(EXAMPLES, "fb2-double-eq.fb2.zip")
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("book.fb2", repaired)
    print("wrote", zip_path)

    broken = fb2_body("<p>Незакрытый абзац\n</body>\n</FictionBook>\n").encode("cp1251")
    path = os.path.join(EXAMPLES, "fb2-unrepairable.fb2")
    with open(path, "wb") as f:
        f.write(broken)
    print("wrote", path)


if __name__ == "__main__":
    main()
