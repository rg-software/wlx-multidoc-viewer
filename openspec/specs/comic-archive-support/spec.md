## Purpose

Lets the lister open RAR-based (CBR) and 7-Zip-based (CB7) comic book archives as multi-page documents. Pages are the image entries inside the archive, ordered naturally; each page renders to a bitmap through Qt's image decoding.

## Requirements

### Requirement: Open a comic archive

The viewer SHALL accept a `.cbz`, `.cbr`, or `.cb7` file whose underlying container is a ZIP, RAR, or 7-Zip archive and open it as a multi-page document where each "page" is one image entry inside the archive. Archive enumeration MUST complete without a failed or fatal read error; an archive whose header walk fails partway MUST be declined as a whole rather than opened with only the entries read before the failure.

#### Scenario: Open a ZIP-based CBZ
- **WHEN** the user opens a `.cbz` file that is a genuine ZIP archive of images
- **THEN** the viewer loads it, exposes the image count as the page count, and shows page 1

#### Scenario: Open a RAR-based CBR
- **WHEN** the user opens a `.cbr` file that is a genuine RAR archive of images
- **THEN** the viewer loads it, exposes the image count as the page count, and shows page 1

#### Scenario: Open fails on corrupt container
- **WHEN** the user opens a `.cbz`/`.cbr`/`.cb7` file that is corrupt or not a readable archive
- **THEN** the viewer does not crash and the lister shows no document

#### Scenario: Fatal read during enumeration declines the archive
- **WHEN** an archive yields one or more valid image entries and then the archive reader reports a failed or fatal header error
- **THEN** the viewer opens no document instead of showing a partial page count

### Requirement: Page enumeration in natural order

The viewer SHALL enumerate image entries using one container-independent roster shared by `.cbz`, `.cbr`, and `.cb7`, covering every image format available decoders can decode: PNG, JPEG, GIF, BMP, ICO, TIFF, JPEG 2000, JBIG2, PNM, and JXR families (case-insensitive). Pages SHALL be ordered naturally so embedded digit sequences compare numerically, making `page2` precede `page10`. The same archive contents MUST yield the same page count and order regardless of container extension.

#### Scenario: Numeric ordering across decades
- **WHEN** the archive contains entries named `page1.jpg` : `page12.jpg`
- **THEN** the page order is numeric (`page2` before `page10`), not lexicographic

#### Scenario: Non-image entries ignored
- **WHEN** the archive mixes images with text files, cover.txt-style metadata, or nested directories
- **THEN** only image entries become pages

#### Scenario: Same image set yields same pages in each container
- **WHEN** the same mixed image files are packed into `.cbz`, `.cbr`, and `.cb7` containers
- **THEN** all three open with the same page count and page order

### Requirement: Render a comic page

The viewer SHALL decode the selected entry through one container-independent comic image decoder and render it honoring zoom, DPI scale, and rotation. The decoder SHALL support every format in the shared roster, including formats decoded through a document-engine fallback, so the same image renders the same in any comic container.

#### Scenario: Render honors display parameters
- **WHEN** the viewer paints a comic page with zoom and rotation applied
- **THEN** the bitmap dimensions reflect the zoom/DPI product and the rotation orientation

#### Scenario: Exotic image formats render in every container
- **WHEN** a TIFF, JPEG 2000, JBIG2, or PNM image entry is opened from a CBZ, CBR, or CB7 archive
- **THEN** the page renders an image with the same decoded dimensions as when opened from the other containers

#### Scenario: Same image renders identically across containers
- **WHEN** the same JPEG/PNG image bytes appear in CBZ, CBR, and CB7 archives
- **THEN** the decoded page dimensions and rendered pixels match

### Requirement: Page dimensions from headers

The viewer SHALL determine comic page dimensions from image headers without rendering or fully decoding page pixels during layout probing, and opening a comic archive MUST NOT decode every page image up front.

#### Scenario: Large comic opens without full page decodes
- **WHEN** the user opens a many-page comic archive
- **THEN** page layout dimensions become available without reading/decoding all page pixel data, and the reported dimensions match the fully rendered image dimensions

### Requirement: WebP and AVIF pages in comic archives

All comic archive containers (`.cbz`, `.cbr`, `.cb7`) SHALL treat `.webp` and `.avif` entries as pages using the same decoders as standalone images, so the same image bytes yield the same page count, order, dimensions, and rendered pixels regardless of the archive container.

#### Scenario: WebP and AVIF entries become pages
- **WHEN** a CBZ, CBR, or CB7 archive contains `.webp` and `.avif` image entries alongside JPEG pages
- **THEN** all image entries are enumerated as pages in natural order and render with decoded image content

#### Scenario: Same modern image renders identically across containers
- **WHEN** the same WebP or AVIF image bytes are packed into CBZ, CBR, and CB7 archives
- **THEN** each archive produces the same page dimensions and rendered pixels for that page

#### Scenario: Animated modern image inside an archive is one page
- **WHEN** a comic archive contains an animated `.webp` or `.avif` entry
- **THEN** it contributes one page showing the first frame

### Requirement: Open solid RAR comic archives

The viewer SHALL open solid RAR4 and RAR5 comic archives (including archives whose paths contain non-ASCII characters) with the complete set of image entries exposed as pages in natural order and render every page through the shared comic image decoders.

#### Scenario: Solid RAR4 CBR opens all pages
- **WHEN** the user opens a solid RAR4 `.cbr` archive containing multiple JPEG pages
- **THEN** the viewer loads the archive with the full page count and shows page 1

#### Scenario: Later pages render from a solid archive
- **WHEN** the user navigates to a later page of a solid RAR comic archive
- **THEN** that page renders its decoded image with the same dimensions as a non-solid archive containing the same image

#### Scenario: Unicode archive path opens
- **WHEN** the user opens a solid RAR comic archive from a directory whose path contains non-ASCII characters
- **THEN** the viewer opens the archive and renders its pages normally

#### Scenario: Unsupported RAR variants decline cleanly
- **WHEN** the user opens an encrypted, multi-volume, or corrupt RAR archive
- **THEN** the viewer does not crash and the lister shows no document instead of a partial page list
