# libjpeg-turbo source archive 3.2.1

Official release: https://github.com/libjpeg-turbo/libjpeg-turbo/releases/tag/3.2.1

Archive: https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/3.2.1/libjpeg-turbo-3.2.1.tar.gz

SHA-256: `c27ad72a68da151177929aa969ae773a2da5ac2af9ce946079314fdac8cece7f` (2,549,854 bytes), matched against the official GitHub release asset digest. Archive preserved byte-for-byte; no source changes. The upstream copyright and licensing, including IJG terms, are retained in the archive and copied LICENSE.md / README.ijg. See upstream licenses for bundled codec support sources.

CMake extracts and builds the local archive as an independent ExternalProject, as upstream requires; no build-time download. Static TurboJPEG, no external codec runtime, SIMD disabled in this baseline for consistent native builds without assembler setup. This is not a security certification or a promise to decode every JPEG extension.

New Black Engine wrapper restricts input to 8-bit RGB/YCbCr/grayscale JPEG and bounded pixels, dimensions, encoded bytes, progressive scans, decoder memory and warnings. Engine owns sRGB/linear material interpretation. Reproducible wrapper test fixtures are synthetic.
