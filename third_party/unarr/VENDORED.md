# Vendored unarr

Source: https://github.com/selmf/unarr
Commit: `834ed49f82a4a4eba5baab033b72e38d0538793c` (version 1.2.0)
License: GNU Lesser General Public License v3 (see `COPYING`); copyright notices
are in `AUTHORS` and the file headers.

Only the common stream/utility code, RAR4 decoder, and the Ppmd7 subset of the
LZMA SDK needed by the RAR decoder are vendored. `unarr.h` was generated from
the upstream `unarr.h.in` template with the version placeholders filled in.
RAR5 and the archive formats other than RAR4 remain handled by libarchive in
`ComicEngine`; unarr is built statically as `wlx-unarr`.
