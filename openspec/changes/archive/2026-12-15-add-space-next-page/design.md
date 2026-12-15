# Design

## Context

See `proposal.md` - Why. Both viewers already route PageDown to a shared
semantic step:
- Windows: `ViewerWin32::onKeyDown()` maps `VK_NEXT` to `pageBlockDown()`.
- Linux/Qt: the event filter maps `Qt::Key_PageDown` to `onPageDown()`.
Edit-box focus neutrality is already enforced before viewer shortcuts run
(Win32 returns early when `ToolbarWin32::isEditFocused()`; Qt skips
`consumesKeys` widgets such as line edits/spin boxes).

## Goals / Non-Goals

**Goals:**
- Space behaves identically to PageDown and Shift+Space identically to
  PageUp on both platforms in paged and continuous modes.
- Typing Space or Shift+Space in toolbar edit boxes continues to insert a
  space.

**Non-Goals:**
- Binding Return or Ctrl+Down/Up aliases from SumatraPDF (no issue
  requirement).
- Changing PageDown/PageUp behavior, toolbars, or key handling when no
  document is open.

## Decisions

### D1: Reuse the PageDown/PageUp handlers, do not call `nextPage()` directly

Map Space to the existing page-block down handler and Shift+Space to the
existing page-block up handler rather than calling `nextPage()`/`prevPage()`.
This preserves the established semantics: paged mode scrolls a tall
overflowing unit before turning the page, and continuous mode scrolls one
page block instead of jumping page state. Calling page commands directly
would make Space/Shift+Space diverge from PgDn/PgUp in continuous mode.

### D2: Keep focus neutrality guards in place

The new cases sit inside the existing document-shortcut switches after the
edit-box guards, so Space and Shift+Space in the find/page boxes remain
ordinary text input. No new focus handling is needed.

## Risks / Trade-offs

- **[Risk] Space activating a focused toolbar button** - Mitigation: toolbar
  controls do not rely on this viewer key handler for activation; verify
  Space on a focused button/edit does not double-fire and add a
  focus-neutrality smoke check.
- **[Risk] Platform drift between Win32 and Qt handlers** - Mitigation: both
  map to their existing PageDown functions and tests cover paged and
  continuous modes on both.

## Platform-Specific Code

- **Windows:** `src/viewer_win32.cpp` adds `case ' ':`/`VK_SPACE` beside
  `VK_NEXT`, calling `pageBlockUp()` when Shift is held and `pageBlockDown()`
  otherwise, setting `captured = true`. Existing `isEditFocused()` early
  return remains ahead of the switch.
- **Linux/Qt:** `src/viewer.cpp` adds `case Qt::Key_Space:` beside
  `Qt::Key_PageDown`, calling `onPageUp()` when `shift` is set and
  `onPageDown()` otherwise, then returning true. The existing `consumesKeys`
  guard keeps edit boxes unaffected.

Both platforms share the PageDown semantic functions in the viewer
controller; no controller or spec-visible platform difference.

## Migration Plan

No data/config migration. Rollback removes the two key cases and README/spec
entries.
