# Viewer Navigation Specification

## Purpose

Defines how the viewer moves between pages of a multi-page document, including the viewport-preserving next/prev behavior in continuous mode. The page indicator is owned by `viewer-info-panel` and is not duplicated here. Applies to both the Win32 viewer on Windows and the Qt viewer on Linux.

## Requirements

### Requirement: Navigate to next and previous page

The viewer SHALL provide commands to advance to the next page and to return to the previous page of the open document. The semantics of "next/prev" depend on the active display mode and are defined in `viewer-display-modes`.

#### Scenario: Advance from a middle page in paged mode
- **WHEN** the viewer is in paged mode on a page that is neither the first nor the last and a "next page" command is issued
- **THEN** the viewer displays the next page with the scroll position reset to the top

#### Scenario: Go back from a middle page in paged mode
- **WHEN** the viewer is in paged mode on a page that is neither the first nor the last and a "previous page" command is issued
- **THEN** the viewer displays the previous page with the scroll position reset to the top

### Requirement: Navigate to first and last page

The viewer SHALL provide commands to jump directly to the first and to the last page of the open document.

#### Scenario: Jump to first page
- **WHEN** a "first page" command is issued from any page other than page 1
- **THEN** the viewer displays page 1

#### Scenario: Jump to last page
- **WHEN** a "last page" command is issued from any page other than the last page
- **THEN** the viewer displays the last page of the document

### Requirement: Clamp navigation at document bounds

The viewer SHALL NOT navigate beyond the first or last page. Issuing a navigation command that would move past either bound MUST leave the current page unchanged, except for a standalone raster image document where next at the last page or prev at the first page SHALL open the adjacent sibling image in the same directory when one exists.

#### Scenario: Next at last page
- **WHEN** the viewer is on the last page of a multi-page document and a "next page" command is issued
- **THEN** the viewer remains on the last page

#### Scenario: Previous at first page
- **WHEN** the viewer is on page 1 of a multi-page document and a "previous page" command is issued
- **THEN** the viewer remains on page 1

#### Scenario: Next at last page of a standalone image opens sibling
- **WHEN** the viewer is on the sole page of a standalone raster image document and a sibling image exists after it in natural order, and a "next page" command is issued
- **THEN** the viewer opens that sibling image

#### Scenario: Previous at first page of a standalone image opens sibling
- **WHEN** the viewer is on the sole page of a standalone raster image document and a sibling image exists before it in natural order, and a "previous page" command is issued
- **THEN** the viewer opens that sibling image

### Requirement: Direct page jump

The viewer SHALL accept a target page index and display that page when the index is within range.

#### Scenario: Jump to a valid page
- **WHEN** the viewer receives a target page index that is within `[1, pageCount]`
- **THEN** the viewer displays that page

#### Scenario: Jump to an out-of-range page
- **WHEN** the viewer receives a target page index outside `[1, pageCount]`
- **THEN** the viewer rejects the request and the current page is unchanged

### Requirement: Continuous-mode next/prev preserves viewport position

In continuous mode, the "next page" and "previous page" commands SHALL advance the document by exactly one page without scrolling the viewport, so the same vertical slice of the viewport that showed the current page continues to show the next page.

#### Scenario: Next from split view
- **WHEN** the viewer is in continuous mode and the viewport shows the bottom 1/3 of page N and the top 2/3 of page N+1, and a "next page" command is issued
- **THEN** the viewport shows the bottom 1/3 of page N+1 and the top 2/3 of page N+2, with no scroll animation

#### Scenario: Previous from split view
- **WHEN** the viewer is in continuous mode and the viewport shows a split between page N and page N-1, and a "previous page" command is issued
- **THEN** the viewport shifts up by exactly one page with no scroll animation

#### Scenario: Clamped at document bounds in continuous mode
- **WHEN** the viewer is in continuous mode on the first or last page and the corresponding nav command is issued
- **THEN** the current page is unchanged (same bounds as paged mode)

### Requirement: Provide a "go to page" input on Linux

On Linux the viewer SHALL provide a dialog that prompts for a target page index and routes it to the direct-jump command. On Windows the viewer SHALL also expose the dialog when triggered programmatically (e.g. via `ListSendCommand`).

#### Scenario: Linux go-to-page dialog
- **WHEN** the user triggers the go-to-page command on Linux
- **THEN** an input dialog appears with the current page preselected and a numeric range of `[1, pageCount]`

### Requirement: PageUp/PageDown advance one view unit per step in paged mode

In paged mode, the PageUp/PageDown commands SHALL advance the view by one view unit per key press when the current view unit fits within the viewport at the active zoom, and SHALL scroll within the current view unit when it overflows the viewport vertically.

A view unit SHALL be defined as in `viewer-display-modes`: one page in single-page presentation, two adjacent pages in double page presentation, or a cover page alone followed by two-page pairs in double page with cover presentation.

When the current view unit fits the viewport vertically (either exactly, or with an overflow no larger than the small overlap band the viewer keeps between consecutive blocks), a single PageDown press SHALL advance to the next view unit and a single PageUp press SHALL return to the previous view unit, with the scroll position reset to the top. When the current view unit overflows the viewport by more than that overlap band, the first press SHALL scroll the visible part down/up by one screenful toward the overflow; once the unit is fully visible or already scrolled to its end, the next press SHALL advance.

This applies to paged mode only; in continuous mode PageUp/PageDown SHALL scroll by one screenful and may land mid-page (see `viewer-scrolling`).

#### Scenario: PageDown on a unit that fits advances one unit
- **WHEN** the viewer is in paged mode, fit-to-page is active (so the current view unit fits the viewport), and the user presses PageDown
- **THEN** the viewer advances to the next view unit with the scroll position reset, without a preliminary scroll step within the current unit

#### Scenario: PageUp on a unit that fits returns one unit
- **WHEN** the viewer is in paged mode, the current view unit fits the viewport, and the user presses PageUp
- **THEN** the viewer returns to the previous view unit with the scroll position reset, without a preliminary scroll step

#### Scenario: PageDown on a unit taller than the viewport scrolls first
- **WHEN** the viewer is in paged mode and the current view unit is taller than the viewport (e.g. manual zoom or fit-to-width on a tall page) so it overflows vertically
- **THEN** the first PageDown press scrolls the visible part of the unit by one screenful, and only once the overflow is exhausted does the next PageDown advance to the following view unit

### Requirement: Space and Shift+Space advance like PageDown and PageUp

The viewer SHALL bind Space to the same next-page behavior as PageDown and Shift+Space to the same previous-page behavior as PageUp on both platforms, in paged and continuous modes. Space or Shift+Space typed while focus is inside an editable toolbar control MUST remain text input and MUST NOT navigate.

#### Scenario: Space advances in paged mode
- **WHEN** the viewer is in paged mode on a page that is not the last page, the current view unit fits the viewport, and the user presses Space in the document area
- **THEN** the viewer advances to the next view unit exactly as if PageDown were pressed

#### Scenario: Shift+Space returns in paged mode
- **WHEN** the viewer is in paged mode on a page that is not the first page, the current view unit fits the viewport, and the user presses Shift+Space in the document area
- **THEN** the viewer returns to the previous view unit exactly as if PageUp were pressed

#### Scenario: Space scrolls within an overflowing unit first
- **WHEN** the viewer is in paged mode and the current view unit overflows the viewport vertically, and the user presses Space
- **THEN** the viewer scrolls the visible part down by one screenful just like PageDown, advancing only once the overflow is exhausted

#### Scenario: Shift+Space scrolls within an overflowing unit first
- **WHEN** the viewer is in paged mode and the current view unit is scrolled below its top and overflows the viewport vertically, and the user presses Shift+Space
- **THEN** the viewer scrolls the visible part up by one screenful just like PageUp, returning to the previous unit only once the top is reached

#### Scenario: Space scrolls one block in continuous mode
- **WHEN** the viewer is in continuous mode and the user presses Space in the document area
- **THEN** the viewport scrolls down by one PageDown block with the same clamping as PageDown

#### Scenario: Shift+Space scrolls one block up in continuous mode
- **WHEN** the viewer is in continuous mode and the user presses Shift+Space in the document area
- **THEN** the viewport scrolls up by one PageUp block with the same clamping as PageUp

#### Scenario: Space and Shift+Space in toolbar edit boxes type text
- **WHEN** keyboard focus is inside the find box or the page box and the user presses Space or Shift+Space
- **THEN** no navigation occurs and the edit box receives the space character
