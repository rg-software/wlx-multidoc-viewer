# Spec Delta

## MODIFIED Requirements

### Requirement: Open a standalone raster image

The viewer SHALL open a natively-decodable raster image file (`.jpg`, `.jpeg`, `.png`, `.gif`, `.bmp`, `.ico`, `.webp`, `.avif`, case-insensitive) as a single-page document rendered through the available image decoders.

#### Scenario: Open a JPEG
- **WHEN** the user opens a `.jpg` file that the viewer can decode
- **THEN** the viewer loads it as a one-page document and shows the decoded image

#### Scenario: Open a WebP
- **WHEN** the user opens a `.webp` file containing a valid WebP image
- **THEN** the viewer loads it as a one-page document with the image dimensions and pixels decoded

#### Scenario: Open an AVIF
- **WHEN** the user opens a `.avif` file containing a valid AVIF image
- **THEN** the viewer loads it as a one-page document with the image dimensions and pixels decoded

## ADDED Requirements

### Requirement: Single-page treatment of WebP and AVIF files

A WebP or AVIF file SHALL be presented as a single document page; multi-frame or animated WebP/AVIF files MUST show the first frame and MUST NOT expose frames as step-through pages.

#### Scenario: Animated WebP or AVIF is one page
- **WHEN** the user opens a multi-frame `.webp` or `.avif` file
- **THEN** the viewer reports a page count of 1 and displays the first frame

#### Scenario: Corrupt WebP or AVIF is declined gracefully
- **WHEN** the user opens a `.webp` or `.avif` file that cannot be decoded
- **THEN** the viewer does not crash and the lister shows no document
