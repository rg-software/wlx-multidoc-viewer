# Proposal

## Why

Comic archives (`.cbz`/`.cbr`/`.cb7`) currently open as image slide reels with no navigation metadata: `ComicEngine::metadata()` and `ComicEngine::outline()` return empty. Many comic archives include `ComicInfo.xml`, which can provide basic book metadata and page bookmarks, giving users a low-friction TOC/navigation path on both Windows and Linux (#28).

## What Changes

- Read `ComicInfo.xml` from comic archives when present (ZIP/RAR/7-Zip paths handled by `ComicEngine`).
- Parse a conservative subset of ComicInfo metadata (e.g. title/series/summary/writer) and expose it through the engine metadata surface.
- Parse ComicInfo page bookmarks (`Pages/Page` bookmark entries) and expose them as outline/TOC items mapped to archive page indices, so the existing sidebar/outline navigation can jump to bookmarked pages.
- Ignore missing or malformed ComicInfo data without affecting archive open/render behavior.
- Defer in-page caption overlays/rendered annotations; this proposal covers metadata and TOC navigation only.

## Capabilities

### New Capabilities

<!-- None. -->

### Modified Capabilities
- `comic-archive-support`: Add requirements for optional ComicInfo.xml metadata and bookmark-to-outline navigation while preserving existing page enumeration/render behavior.

## Impact

- Affected code: `src/comicengine.h/.cpp` (archive metadata lookup, XML parse, outline/metadata mapping); possibly small shared helpers for XML/entry reading.
- Dependencies/build: prefer existing Qt/XML parsing facilities already available in the build; avoid adding new third-party dependencies unless required.
- Platforms: both Windows and Linux share `ComicEngine` and the outline/sidebar model.
- Risk: ComicInfo variants may be incomplete or inconsistent; parsing must be tolerant and must not regress solid-RAR/CBZ/CB7 open performance or behavior.
