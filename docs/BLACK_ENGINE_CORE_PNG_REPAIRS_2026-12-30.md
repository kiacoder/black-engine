# Scoped CORE PNG decoder repairs — 30 December 2026

Starting source: 810296c445f244a5f1da1904c70c69676a978cfa.

## CORE-02 — valid literal-only dynamic DEFLATE
The supported PNG decoder rejected a valid, two-pixel grayscale image compressed with a literal-only dynamic block. [RFC 1951 section 3.2.7](https://www.rfc-editor.org/rfc/rfc1951#section-3.2.7) describes the no-distance-symbol case. Independent Python zlib confirmed the exact three filtered bytes of the fixture. The repair accepts the specified literal-only case while preserving the existing output bounds and refusing unsupported or inconsistent streams. It does not add Adam7, other bit depths or complete PNG conformance.

## A4-F-22 — structural versus checksum errors
The decoder previously classified all zlib-wrapper and DEFLATE failures as checksum mismatches. It now reports structural or decoded-length failures as malformed, reserving checksumMismatch for an actual CRC32 or Adler32 disagreement. Output remains transactional for both types of rejection. No validation is removed.

[Decoder](../engine/png_image.cpp) · [API](../engine/png_image.h) · [Regression tests](../tests/png_image_tests.cpp).

Before repair, GCC Release reproduced five failing regression assertions, including the valid fixture. After repair, strict GCC Release (-Wall -Wextra -Wpedantic -Werror) and ASan/UBSan focused runs passed. The existing stored/fixed/dynamic DEFLATE, filtering, transparency, CRC and interlace fixtures remain intact. No physical GPU work is required by this CPU decoder.

Native Windows Release rebuilt PNG, OBJ/MTL and parser-negative tests; strict named CTest receipt 3/3 passed, no skips or omissions. These are scoped local repairs pending hosted qualification.

## Hosted qualification

All eight push workflows passed on exact 26da731c35ded4de981b39470dc5691fd20cb0c7: Windows, Linux, scene interchange, repository integrity, CPU parser sanitizers, browser WASM, standalone physics and Pages. Both scoped records have qualifying hosted evidence.
