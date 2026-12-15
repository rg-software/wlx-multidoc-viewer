# Spec Delta

## ADDED Requirements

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
