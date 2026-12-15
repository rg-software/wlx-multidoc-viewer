# Spec Delta

## ADDED Requirements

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
