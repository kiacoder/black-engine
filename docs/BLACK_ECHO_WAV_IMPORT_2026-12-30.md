# Black Echo: classic PCM WAV import (2026-12-30)

## Delivered scope

BAP-I001 is **partial**: classic little-endian RIFF/WAVE PCM decoded through Black Echo is implemented and locally qualified. RF64, compressed codecs, IEEE float/WAVE_FORMAT_EXTENSIBLE, >2 channels, resampling, streaming, persistent editor assets, and browser WASM decoder integration remain separate. This does not claim subjective sound quality or real endpoint playback of the imported WAV.

- [Native API](../engine/black_echo_wav.h) and [implementation](../engine/black_echo_wav.cpp): allocation-free inspection and caller-buffer decoding; owned PCM decoding and bounded filesystem loading for workers. Existing mixer and control contracts remain unchanged: storage must remain immutable and alive until every consumer releases it. Native file loading accepts the platform filesystem path, including non-ASCII names.
- PCM tag 1; mono/stereo; unsigned 8-bit and signed 16/24/32-bit; 8 to 192 kHz; signed PCM normalized to binary32. Positive full-scale 32-bit values may round to +1.0; this is intentionally a float mixer representation, not a lossless 32-bit integer copy. Same-rate playback only.
- Strict profile: exactly one RIFF container, one fmt and one nonempty data chunk in either order; 16-byte fmt or 18-byte fmt with zero extension; byte-rate/block alignment checked; unknown chunks skipped only after bounds checks; required odd padding present; duplicate chunks, incomplete headers, trailing bytes, overlapping output and unsupported layouts refused transactionally.
- Hard ceiling: 128 MiB source sample data, 132 MiB input file, 16,777,216 frames, 65,536 chunks; explicit caller limits may only lower bounds. The allocating worker wrapper can hold source bytes and decoded float storage simultaneously, plus prior caller-owned clip storage; no streaming or fixed peak-process-memory claim.

## Arena integration and review

The owner supplied two Arena Code exports, each based on main 2dfbf2404ffda0279e1e5e0fdd26a7aa62792bcf. Archive receipts:

| Export | SHA-256 | Selected contribution |
| --- | --- | --- |
| A (suffix 1) | c043a6b95969c961d12a5eba358dba3ccdbc71a03e2b4c5fe68063be71e0ed97 | Owned clip and file-import convenience concept; strict duplicate rejection |
| B (no suffix) | 11139b762eb2348bffb1a2ad64353969c8ed90ff7c575a864dc48a5ca80a21cf | Allocation-free inspect/decode API, native PCM tests |

Reviewed both native sources, headers, CMake proposals and test suites. Consolidated one API instead of importing conflicting duplicate implementations. Hardened the original candidates' trailing-byte, duplicate-data, missing-padding, bounds and output-overlap behavior; implemented transactional ownership/file loading with exact size checking. Browser projects contained separate TypeScript WAV reference demos, not compiled C++ WASM evidence. No browser code, npm dependency tree or archive binaries were incorporated into the engine or executed. No runtime mixer, Scene or WASAPI source was replaced.

## Verification

- 6,135 deterministic WAV import checks on strict GCC 15.2 (-Wall -Wextra -Wpedantic -Werror), including 56 width/channel/rate profiles, independent sample normalization, all prefixes of a small valid fixture, ownership, Unicode filesystem path, strict container checks and actual CPU mixer playback. Separate ASan/UBSan executable also passed 6,135/6,135 with no reported findings.
- MSVC 19.52 Windows CPU-only CMake Release: three exact audio CTests (black_echo, black_echo_wav, black_echo_wasapi_contract) passed; WAV executable independently printed 6,135 checks, zero failures. WASAPI contract is not an endpoint playback claim. The temporary MSBuild output-directory warning is recorded.
- Initial WSL command's output path expanded incorrectly and the linker could not create the executable; corrected by using an explicit temp path and reran. The initial gate-inventory unit test failed because required counts changed intentionally; updated expected counts and explicitly required black_echo_wav, reran 17/17 plus coverage self-test. No test threshold was relaxed.
- CMake registration and exact gates: Windows CPU 92, portable core 31 and sanitizer CPU 23. Portable architecture, Windows and sanitizer workflows build the new test target explicitly; Linux builds all targets and portable-core LLVM coverage derives its targets from the gate list. Hosted qualification is separate from the local result.

See [audio roadmap](BLACK_ECHO_AUDIO_ROADMAP.md) and [asset import/export roadmap](BLACK_ASSET_PIPELINE_ROADMAP.md). BAP-I001 remains unchecked until RF64 and broader production qualification are established.
