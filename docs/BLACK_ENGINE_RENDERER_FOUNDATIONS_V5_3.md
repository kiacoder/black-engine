# Renderer foundations V5.3 — GPU-generated separable cluster masks

Date: 2026-12-02. Local opt-in diagnostic changes; V4 and V5.2 controls and production renderer preserved.

## Implementation
- New --gpu-axis capture mode reuses existing BEP014 conservative compute assignment, with GPU-readable X/Y/Z axis masks and intersection in the native PBR fragment resolve. Ascending original light order, partial final word masked, invalid layout or out-of-domain receiver uses all-light evaluation. CPU computes conservative view-space light spheres and small edge header; native compute writes all mask words. Explicit storage read/write to fragment read barrier. Last-frame mask readback and separate assignment timestamp.
- New generated shader/SPIR-V, exact existing six-binding Vulkan resolve ABI, shader synchronization CTest and independent NumPy verification of all CPU CSR memberships and all five raw planes against saved V5.2 captures.
- Per-frame buffer creation/upload remains diagnostic; persistent frame slots, camera/light revision lifecycle, moving lights, 4096-light stress, out-of-domain native tests and D3D12/production integration remain open.

## Native results
RTX 4060 Laptop GPU, Station 04 v63, 2,635,722 source triangles, 117 opaque draws, 128 lights (16 authored + 112 synthetic). 80 frames, 48 measured after excluding first 24 and last 8. Prior V5.2 controls reused, so timing comparisons are not contemporaneous paired trials.

| Metric | 720p | 1080p |
|---|---:|---:|
| All-light resolve ms | .632944 | 1.375664 |
| CPU CSR resolve ms | .217296 | .467104 |
| GPU axis resolve ms | .190800 | .581312 |
| GPU assignment ms | .015184 | .015392 |
| CPU axis preparation ms | .0148 | .0071 |
| CPU buffer creation ms | .0043 | .00185 |
| Axis metadata bytes | 1784 | 2404 |
| CPU CSR metadata bytes | 557972 | 1227484 |
| CPU CSR membership checks | 117312 | 257779 |
| Missing memberships | 0 | 0 |
| HDR changed pixels | 0 | 0 |

All five raw planes, camera and light records byte-identical across saved all-light, CSR and new axis outputs. Total covered pixels: 2,995,200. 375,091 CSR membership checks, zero omissions. Axis candidates 8,457,570 / 117,964,800 (720p), 18,809,269 / 265,420,800 (1080p). No out-of-domain covered pixels in these views. 1080p screenshot inspected; direct-light-only diagnostic excludes shadows/GI/transparency. Metadata savings exclude original and transformed light buffers. CPU preparation timing excludes buffer creation and submission; no end-to-end frame-speed claim.

## Validation and thermal discipline
Release scene capture build passed; SPIR-V 18800 bytes validated. Focused CTest 5/5 passed (CPU clustered, deferred lists, both shader syncs, V4 tile lists), 1.43s. Git tracked diff whitespace check passed, LF/CRLF warnings only. GPU tests gated at <=70 C, sampled during run with 83 C stop threshold. 1080p started 57.17 C, highest observed 69.82 C; 720p started 59.47 C, highest observed 60.45 C. These are sampled temperatures, not continuous maxima. First monitoring wrapper reported exit 1 despite capture PASS; separate verifier completed exit 0. Second wrapper and verifier exit 0. No thermal stop triggered.

## Reproduction
Use same v52 128-light manifest with --gpu-axis, save output under artifacts/renderer_foundations_v5_3. Run tools/verify_scene_axis.py reference_dir csr_dir axis_dir --resolution 720p|1080p. Source checkpoint under artifacts/renderer_foundations_v5_3_checkpoint. Native masks/readback, timing CSVs, logs, PNGs and comparison JSON retained locally. No commit/push.

## Next
V5.4 stress fixtures (non-multiple-of-32 light counts, dense overlap, camera cuts, dynamic light revisions, zero/outside-domain cases), persistent bounded GPU resources and repeat paired timing. Then independent shadow visibility and reduced-resolution GI. Keep existing roadmap tasks open.
