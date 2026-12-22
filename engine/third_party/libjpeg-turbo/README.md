# libjpeg-turbo source archive 3.2.2

Official release: https://github.com/libjpeg-turbo/libjpeg-turbo/releases/tag/3.2.2

Archive: https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/3.2.2/libjpeg-turbo-3.2.2.tar.gz

SHA-256: `6d47c2b56790451c118a7a5d6a905c7a0f0ca51ba7adeaf5321f576d95ed385a` (2,559,172 bytes), matched against the official GitHub release asset digest. Archive preserved byte-for-byte; no source changes. The upstream copyright and licensing, including IJG terms, are retained in the archive and copied LICENSE.md / README.ijg. See upstream licenses for bundled codec support sources.

CMake extracts and builds the local archive as an independent ExternalProject, as upstream requires; no build-time download. Static TurboJPEG, no external codec runtime, SIMD disabled in this baseline for consistent native builds without assembler setup. This is not a security certification or a promise to decode every JPEG extension.

New Black Engine wrapper restricts input to 8-bit RGB/YCbCr/grayscale JPEG and bounded pixels, dimensions, encoded bytes, progressive scans, decoder memory and warnings. Engine owns sRGB/linear material interpretation. Reproducible wrapper test fixtures are synthetic.

Batch 6 updates to stable 3.2.2 (2026-12-17) for upstream TurboJPEG error handling fixes, not because TJBench-only defects were reachable in Black Engine's decoder. Historical 3.2.1 qualification remains in its batch report and Git history. Build directory includes the new version to prevent accidental stale-codec linking.
