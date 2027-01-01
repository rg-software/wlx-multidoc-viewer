# Spec Delta

## ADDED Requirements

### Requirement: Expose ComicInfo metadata when present
The viewer SHALL read ComicInfo metadata from a comic archive when a `ComicInfo.xml` entry is present and expose available book metadata through the document metadata surface on both Windows and Linux.

#### Scenario: Archive with ComicInfo metadata
- **WHEN** the user opens a comic archive that contains a valid `ComicInfo.xml` with book metadata fields
- **THEN** the viewer exposes the available ComicInfo metadata for that document

#### Scenario: Archive without ComicInfo metadata
- **WHEN** the user opens a comic archive that does not contain `ComicInfo.xml`
- **THEN** the viewer opens the archive normally and returns no ComicInfo-derived metadata

### Requirement: Expose ComicInfo bookmarks as outline navigation
The viewer SHALL map ComicInfo page bookmarks to outline entries so bookmarked pages can be navigated from the existing outline/sidebar on both Windows and Linux.

#### Scenario: Bookmarked pages appear in outline
- **WHEN** the user opens a comic archive whose `ComicInfo.xml` contains page bookmark entries that reference existing pages
- **THEN** the viewer shows outline entries for those bookmarks in page order
- **THEN** activating an outline entry navigates to the referenced page

#### Scenario: Bookmark references a missing page
- **WHEN** a ComicInfo bookmark references a page index that does not exist in the archive
- **THEN** the viewer ignores that bookmark and keeps the archive open with the remaining valid outline entries

### Requirement: Malformed ComicInfo does not block opening
The viewer SHALL ignore missing, malformed, or unreadable ComicInfo metadata without failing to open an otherwise valid comic archive.

#### Scenario: Malformed ComicInfo XML
- **WHEN** the user opens a valid comic archive whose `ComicInfo.xml` is malformed or cannot be parsed
- **THEN** the viewer opens the archive and renders its pages as if no ComicInfo metadata were present

#### Scenario: ComicInfo handling preserves existing page behavior
- **WHEN** the user opens a comic archive that contains `ComicInfo.xml`
- **THEN** the page count, page order, and rendered page content remain identical to the same archive without ComicInfo metadata
