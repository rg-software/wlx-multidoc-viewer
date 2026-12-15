# Proposal

## Why

Issue #24 asks for Space to advance to the next page like PageDown. Reading
in the lister currently requires reaching for PgDn or the arrow keys even
though Space is the conventional "next page" key in comic/image readers.
SumatraPDF pairs this with Shift+Space for the previous page (same as
PageUp), so the pair belongs together.

## What Changes

- Bind Space to the same next-page action as PageDown (`pageBlockDown` /
  `onPageDown`) and Shift+Space to the same previous-page action as PageUp
  (`pageBlockUp` / `onPageUp`) on both the Win32 and Qt viewers.
- Both inherit the existing mode semantics: in paged mode they advance or
  return a view unit (scrolling within an overflowing unit first); in
  continuous mode they scroll one vertical block.
- Existing keyboard focus neutrality is preserved: Space and Shift+Space
  typed in the toolbar find/page edit boxes edit text and never navigate.
- README hotkey table and the `viewer-navigation` capability document the
  Space/Shift+Space pair alongside PageDown/PageUp.

## Capabilities

### Modified Capabilities

- `viewer-navigation`: adds Space as a PageDown-equivalent and Shift+Space as
  a PageUp-equivalent navigation key on both platforms, retaining
  paged/continuous semantics and edit-box focus neutrality.

## Impact

- `src/viewer_win32.cpp` - `VK_SPACE` in the key handler.
- `src/viewer.cpp` - `Qt::Key_Space` in the key event filter.
- `README.md` - hotkey table.
- Tests/verification: `harness-win` or interactive smoke check plus Linux Qt
  key check; no dependency or controller changes.
