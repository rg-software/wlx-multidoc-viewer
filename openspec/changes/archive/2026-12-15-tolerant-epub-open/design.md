# Design: tolerant-epub-open

## Context

See `proposal.md` (Why) and TD-012. Current state: `MuPdfEngine::open` calls
`fz_open_document_with_stream`; any `FZ_ERROR_FORMAT` from MuPDF's strict
`fz_parse_xml` (container/OPF/NCX/nav) fails the whole open. Per-chapter
loads already tolerate errors (bad chapter dropped, book opens), but
`epub_parse_ncx`/`epub_parse_nav` rethrow. Fixtures
`examples/epub21-{bad-ncx,unclosed}.epub` reproduce; `harness_epub21` §2
records the refusal. No `epub-format` spec existed.

## Goals / Non-Goals

- Goals: malformed-TOC EPUBs open with full spine content on both platforms;
  malformed container/OPF still declines; no MuPDF rebuild required.
- Non-Goals: mirroring SumatraPDF's `0013` parser patch (mismatched-closer
  recovery inside body content, incl. FB2 bodies); repairing (vs dropping)
  outline entries; changing any other format's open contract. TD-012 stays
  open for the `0013` follow-up.

## Decisions

### D1: Two-phase open with TOC-stripping retry (primary mechanism)

`MuPdfEngine::open` for EPUB keeps the plain open as phase 1. Only on an EPUB
format/syntax error (`FZ_ERROR_FORMAT` or `FZ_ERROR_SYNTAX`, because MuPDF's
strict `fz_parse_xml` throws the syntax code for malformed XML), phase 2
rebuilds the archive in memory with the TOC references stripped from the OPF
(remove the spine `toc` attribute and remove the `nav` token from the
`properties` manifest attribute) and retries via the existing buffer-open
`.epub` path. Rationale: one shared code path delivers the spec on both
platforms with no vcpkg rebuild; the retry runs only after a failure, so a
book that opens today never takes the new path (zero regression surface
for well-formed files). Blind-strip (no pre-parse triage) keeps it
deterministic: if the failure was container/OPF, phase 2 fails identically
and the open declines exactly as today.

Alternatives considered: patching MuPDF (`0013` mirror + NCX warn-and-continue)
— Windows-only effect, needs a full libmupdf port rebuild, and leaves Linux
diverged; deferred to follow-up. Pre-parse triage with `QXmlStreamReader`
— rejected as redundant given the failure-gated retry.

### D2: libarchive for the in-memory rebuild

Read the source zip entries and write the edited archive with libarchive
(already linked for comic/FB2-zip engines, both platforms). Rationale: no
new dependency; zip write support included. Spine entries are copied
byte-identical; only `content.opf` bytes change.

### D3: Partial outline preserved

Stripping removes only the TOC references; a parseable nav survives a broken
NCX and vice versa. Rationale: matches the spec's "empty (or partial)"
language with no extra machinery.

## Risks / Trade-offs

- [Risk] Phase-2 retry doubles open cost for genuinely broken files → Mitigation:
  only malformed files pay it, and only once per open; well-formed files are untouched.
- [Risk] OPF surgery could mask a container/OPF failure into a confusing
  partial open → Mitigation: surgery touches only the two TOC references;
  container/OPF malformation still throws in phase 2 and the open declines.
- [Risk] libarchive zip-write quirks (extra fields, data descriptors) →
  Mitigation: verify byte-level open parity on the existing valid EPUB
  fixtures (`harness-epub-count`).

## Platform-specific code

None in product code: the two-phase open lives in shared `MuPdfEngine`
with no `#ifdef` (libarchive + Qt are linked on both platforms).
Platform split is verification-only: Windows builds with
`cmake --preset windows-x64-release` and smokes F3/Ctrl+Q in Total
Commander; Linux builds with `cmake --preset linux-release` and smokes a
file manager. The `QuickViewUnzipReadMe` TC quirk (issue #21.3) is
orthogonal and needs no code.

## Migration Plan

No migration: additive retry path, no config keys, no spec changes to
existing capabilities. Rollback is a revert of the engine change.

## Open Questions

None — the deferred `0013` mirror is recorded scope (TD-012), not a question.
