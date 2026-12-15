# Tasks

## 1. Shared behavior documentation and viewers

- [x] 1.1 In `src/viewer_win32.cpp`, add a `VK_SPACE` case beside `VK_NEXT`/`VK_PRIOR` in `ViewerWin32::onKeyDown()` that calls `pageBlockUp()` when `shift` is true and `pageBlockDown()` otherwise, marking the key captured; verify it is behind the existing `isEditFocused()` early return
- [x] 1.2 In `src/viewer.cpp`, add a `Qt::Key_Space` case beside `Qt::Key_PageDown`/`Qt::Key_PageUp` in the event filter that calls `shift ? onPageUp() : onPageDown()` and returns true; verify it remains behind the existing `consumesKeys` guard
- [x] 1.3 Update the `README.md` hotkeys table to list `Space` alongside `PgDn` for next page and `Shift+Space` alongside `PgUp` for previous page; verify the table renders correctly

## 2. Verification

- [x] 2.1 Verify on Windows (`harness-win` or in-host smoke) that Space advances in paged mode, scrolls within an overflowing page before advancing, scrolls one block in continuous mode, and types a space in the find/page edit boxes without navigating; verify Shift+Space mirrors PageUp including scroll-first within an overflow and continuous scroll-up
- [x] 2.2 Verify the same Space and Shift+Space behaviors in the Qt viewer on Linux if the environment is available (otherwise record as pending host verification); confirm existing PgDn/PgUp/arrow shortcuts are unchanged
- [x] 2.3 Build the plugin and existing harnesses on Windows to confirm the new key cases compile cleanly with no regressions
