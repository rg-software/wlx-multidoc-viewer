# Spec Delta

## REMOVED Requirements

### Requirement: Detect sibling images at load
**Reason**: WebP is no longer undecodable - the build now includes WebP and AVIF decoders, so both join the standalone raster roster and the sibling image set. The previous requirement text and scenarios excluded WebP and therefore describe behavior that no longer holds.
**Migration**: Directories containing WebP or AVIF files now include them in boundary sibling navigation; TIFF remains excluded as a document format.

## ADDED Requirements

### Requirement: Detect sibling images including WebP and AVIF at load

When the viewer opens a standalone raster image, it SHALL find the other natively-decodable raster images in the same directory so the image can be navigated as part of its neighborhood. The sibling roster covers the formats the image engine decodes directly (`.jpg`, `.jpeg`, `.png`, `.gif`, `.bmp`, `.ico`, `.webp`, `.avif`); TIFF is a document, so it is not counted as a sibling image.

#### Scenario: Siblings discovered on open
- **WHEN** the user opens a raster image in a directory containing other natively-decodable raster images
- **THEN** the viewer records those sibling images for boundary navigation

#### Scenario: No siblings yields empty neighborhood
- **WHEN** the user opens a raster image in a directory with no other natively-decodable raster images
- **THEN** the viewer records an empty sibling set and boundary navigation is unavailable

#### Scenario: WebP and AVIF are counted while TIFF is not
- **WHEN** a directory mixes natively-decodable images (`.jpg`/`.png`/`.gif`/`.bmp`/`.ico`/`.webp`/`.avif`) with TIFF files
- **THEN** the WebP and AVIF files are recorded as siblings while the TIFF files are excluded from the sibling set and the image count
