# Spec Delta

## ADDED Requirements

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
