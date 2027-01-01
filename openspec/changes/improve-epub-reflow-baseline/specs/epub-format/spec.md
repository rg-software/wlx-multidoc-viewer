# Spec Delta

## ADDED Requirements

### Requirement: Reflowable EPUB content wraps instead of overflowing
The viewer SHALL render reflowable EPUB body content with a baseline layout that prevents horizontal page overflow for preformatted text, code, long unbreakable tokens, and wide media on both Windows and Linux.

#### Scenario: Long code line wraps within the page
- **WHEN** the user opens an EPUB chapter containing a `<pre>` code block with lines longer than the viewport width
- **THEN** the rendered lines wrap within the page content area and the page does not require horizontal scrolling to read the code

#### Scenario: Long unbreakable token does not escape the page
- **WHEN** the user opens an EPUB chapter containing a long unbreakable token such as a URL or file path inside preformatted or inline code content
- **THEN** the token breaks or wraps within the page content area instead of extending past the visible page edge

#### Scenario: Wide image fits the page width
- **WHEN** the user opens an EPUB chapter containing an image wider than the page content area
- **THEN** the image is scaled down to fit within the page content area while preserving its aspect ratio

### Requirement: Reflowable EPUB images avoid unnecessary page-break splits
The viewer SHALL apply a best-effort layout rule for reflowable EPUB images so an image that can fit on one page is not split across a page break.

#### Scenario: Image that fits moves to the next page instead of splitting
- **WHEN** the user opens an EPUB where an image near the bottom of a page would be partially clipped but can fit entirely on the next page
- **THEN** the image is rendered wholly on the next page rather than split between the two pages

#### Scenario: Oversized image remains readable
- **WHEN** the user opens an EPUB containing an image taller than one page
- **THEN** the viewer renders the image without horizontal overflow and keeps the content readable, allowing a split only when the image cannot fit on a single page
