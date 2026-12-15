# epub-format Specification

## Purpose
Opens EPUB ebook files in the lister as multi-page documents with the same tolerance as reference readers: spine content always wins over a broken table of contents, and malformed XML recovers HTML-style instead of refusing the book. Applies to both the Win32 viewer on Windows and the Qt viewer on Linux.

## Requirements

### Requirement: Open an EPUB ebook

The viewer SHALL accept an `.epub` file and open it as a multi-page document whose spine text content is laid out and rendered through the MuPDF HTML pipeline.

#### Scenario: Open a valid EPUB
- **WHEN** the user opens a valid `.epub` file
- **THEN** the viewer loads the ebook, exposes the page count, and shows page 1

#### Scenario: Open an EPUB with stray non-manifest entries
- **WHEN** the user opens an `.epub` containing files unlisted in the OPF manifest (e.g. `OEBPS/about.txt`, `META-INF/calibre_bookmarks.txt`)
- **THEN** the viewer opens the book from the manifest spine and ignores the stray entries

### Requirement: Degrade a malformed table of contents instead of refusing the book

When the EPUB table of contents (EPUB2 NCX or EPUB3 nav) is malformed — unparseable XML or entries that resolve to nothing — the viewer SHALL still open the book with its full spine content and expose an empty (or partial, for the parseable entries) outline. Only a malformed `container.xml` or OPF package document SHALL fail the open, since the spine cannot be known without them.

#### Scenario: Malformed NCX tag
- **WHEN** the user opens an EPUB whose `toc.ncx` carries a malformed tag (e.g. `<contentsrc="…"/>`)
- **THEN** the viewer loads the ebook body with a nonzero page count and shows page 1

#### Scenario: Unclosed NCX element
- **WHEN** the user opens an EPUB whose `toc.ncx` has an unclosed element
- **THEN** the viewer loads the ebook body with a nonzero page count and shows page 1

#### Scenario: Malformed container or OPF still fails
- **WHEN** the user opens an EPUB whose `container.xml` or OPF package document is malformed
- **THEN** the viewer does not crash and the lister shows no document

### Requirement: Recover mismatched close tags in the table of contents

Mismatched close tags inside the table of contents (EPUB2 NCX or EPUB3 nav) SHALL degrade like any other TOC malformation — the book opens with an empty or partial outline — instead of aborting the parse, matching SumatraPDF behavior for this malformation class.

#### Scenario: Misnested tags in the NCX
- **WHEN** the user opens an EPUB whose `toc.ncx` nests tags badly (e.g. `<b><i>x</b></i>`)
- **THEN** the viewer loads the ebook body with a nonzero page count and shows page 1

### Requirement: Identical open behavior on Windows and Linux

The open-success contract above SHALL hold identically on Windows and Linux through the shared engine-level fallback (no MuPDF port patch): a file that opens on one platform SHALL open on the other with the same page count for the same reflow settings.

#### Scenario: Malformed-TOC book opens on both platforms
- **WHEN** the user opens the same malformed-TOC EPUB on Windows and on Linux
- **THEN** both open the book with the same spine page count
