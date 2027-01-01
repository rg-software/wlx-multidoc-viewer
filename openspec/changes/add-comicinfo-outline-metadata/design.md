# Design

## Context

See `proposal.md` — Why. `ComicEngine` (`src/comicengine.*`) opens `.cbz/.cbr/.cb7` by enumerating image entries, ordering them naturally, and rendering selected pages through `comicimage`. It currently returns no outline and no metadata. The existing viewer/sidebar already consumes `DocumentEngine::outline()`/`metadata()` on both platforms.

## Goals / Non-Goals

**Goals:**
- Provide basic ComicInfo-driven navigation (bookmarks -> outline) and metadata.
- Keep archive open tolerant: malformed/missing ComicInfo never blocks images.
- Preserve page order/count/render behavior and solid-RAR performance constraints.

**Non-Goals:**
- In-page caption overlays or rendered speech/caption UI.
- Full ComicInfo schema coverage.
- Writing/editing ComicInfo.xml.

## Decisions

### 1. Parse ComicInfo in one archive pass during open
- **Decision:** While enumerating archive entries, detect `ComicInfo.xml` (case-insensitive, root or nested path as encountered) and capture its bytes for parsing; continue collecting image entries as today.
- **Why:** Avoids a second archive scan and fits libarchive/unarr sequential access, which matters for solid RAR4.
- **Alternatives:** Re-open archive for a second metadata-only pass (extra I/O, awkward for solid sequential streams); parse after full image extraction (unnecessary).

### 2. Use Qt XML stream parsing for a conservative subset
- **Decision:** Parse with `QXmlStreamReader` over captured bytes and map only needed fields: basic metadata strings and `Pages/Page` bookmark entries (`Bookmark`, page index attribute).
- **Why:** Qt is already a dependency; stream parsing is tolerant and small. Conservative mapping limits risk.
- **Alternatives:** Manual string parsing (fragile for XML); adding a new XML dependency (unneeded).

### 3. Map bookmarks to existing outline model
- **Decision:** Convert valid bookmarks into `OutlineItem`s referencing 1-based page numbers in the existing comic page list. Ignore out-of-range bookmarks.
- **Why:** Reuses current sidebar navigation with no UI/platform work.
- **Alternatives:** New caption UI (deferred; needs UX); embedding captions into rendered image (not appropriate).

### 4. Metadata keys are additive
- **Decision:** Expose only fields present in ComicInfo (e.g. title/series/number/summary/writer/genre). Missing fields return empty.
- **Why:** Keeps behavior predictable and avoids inventing values.

## Risks / Trade-offs

- [ComicInfo.xml path/name variants] → Mitigation: case-insensitive match; prefer obvious root file, tolerate common archive layouts.
- [Malformed XML or unexpected types] → Mitigation: fail-soft to "no ComicInfo", log at debug/warning level only when useful.
- [Bookmark index semantics differ by writer] → Mitigation: document/implement conservative 0-based `Image` index mapping used by ComicInfo and validate with fixtures; ignore invalid refs.
- [Solid RAR performance regression] → Mitigation: capture small XML during existing pass; do not decode images.

## Migration Plan

- No migration. Existing archives without ComicInfo behave unchanged.
- Rollback: revert ComicInfo parsing and return empty metadata/outline as before.

## Platform-specific code

- No platform-specific code expected. `ComicEngine` is shared; archive backends (libarchive/unarr) are already cross-platform in this codebase.
- Verification: Windows and Linux builds; include a solid RAR4/CBR case on platforms where that path is supported.

## Open Questions

- Which ComicInfo metadata keys should be surfaced first (minimum useful set: Title, Series, Number, Summary, Writer)? Can be finalized during implementation without changing navigation behavior.
