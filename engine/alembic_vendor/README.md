# Pinned native Alembic SDK
Offline source archives, unmodified, with upstream license texts:
- Alembic 1.8.9: https://codeload.github.com/alembic/alembic/tar.gz/refs/tags/1.8.9 (SHA256 8c59c10813feee917d262c71af77d6fa3db1acaf7c5fecfd4104167077403955).
- Imath 3.1.12: https://codeload.github.com/AcademySoftwareFoundation/Imath/tar.gz/refs/tags/v3.1.12 (SHA256 8a1bc258f3149b5729c2f4f8ffd337c0e57f09096e4ba9784329f40c4a9035da).
Both BSD-style licenses are included. ExternalProject verifies the hashes, builds static Release libraries under the build tree with no network calls or system installs. Optional BLACK_ENGINE_ALEMBIC_PREFIX permits matching prebuilt SDKs. Ogawa only; no HDF5, Python binding or upstream executables. MSVC bundled SDK is Release CRT; use a matching prebuilt prefix for Debug.
