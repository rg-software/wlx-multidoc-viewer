# Spec Delta

## MODIFIED Requirements

### Requirement: Open a comic archive

The viewer SHALL accept a `.cbr` or `.cb7` file whose underlying container is a RAR or 7-Zip archive and open it as a multi-page document where each "page" is one image entry inside the archive. Archive enumeration MUST complete without a failed or fatal read error; an archive whose header walk fails partway MUST be declined as a whole rather than opened with only the entries read before the failure.

#### Scenario: Open a RAR-based CBR
- **WHEN** the user opens a `.cbr` file that is a genuine RAR archive of images
- **THEN** the viewer loads it, exposes the image count as the page count, and shows page 1

#### Scenario: Open fails on corrupt container
- **WHEN** the user opens a `.cbr`/`.cb7` file that is corrupt or not a readable archive
- **THEN** the viewer does not crash and the lister shows no document

#### Scenario: Fatal read during enumeration declines the archive
- **WHEN** an archive yields one or more valid image entries and then the archive reader reports a failed or fatal header error (for example a RAR4 solid archive that libarchive cannot decode)
- **THEN** the viewer opens no document instead of showing a partial page count
