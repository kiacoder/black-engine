# Native directional-shadow and terrain qualification — 2026-12-30

Scope: [issue #7](https://github.com/kiacoder/black-engine/issues/7) and [issue #8](https://github.com/kiacoder/black-engine/issues/8), current integrated source on top of 8cb72d9. Physical Windows RTX 4060, Direct3D 12 and Vulkan. This report supersedes the unfinished native candidate in [the previous qualification handoff](GPU_QUALIFICATION_HANDOFF_2026-12-30.md); it does not claim general driver/platform or visual-perfect coverage.

## Directional-shadow repair

- Reproduced false self-shadow on an analytically unoccluded curved receiver. The earlier D3D12 candidate retained 144 filtered false pixels in classic shadows, and 91 hard/172 filtered false pixels in clipmaps across four views. All 407 residual pixel/cases were at the silhouette, rather than the interior.
- The fine-derivative-only experiment failed to remove those residuals and was discarded. The diagnostic shader changed execution, so its counts were not treated as a production fix.
- The integrated receiver uses curvature-aware depth comparison, the backend's raster subpixel precision, and a bounded same-primitive attribute sampling fallback when D3D12's ordinary derivatives are degenerate at the silhouette. Perspective-interpolated clip z/w allows valid neighboring receiver reconstruction without sampling SV_POSITION. Classic normalized depth and clipmap world-depth units remain separate. Existing strict thresholds and near-contact blocker guards remain unchanged.
- Canonical textured, normal-mapped, emissive and extended PBR receiver variants are updated for classic and clipmap shadows; generated local-shadow/GI variants were rebuilt. Unknown raster precision disables the correction rather than assuming a device value.

## Native results

The integrated native build and serial native/CPU qualification finished with **43/43 CTests passing, zero failures**. All 16 analytic curved receiver cases (four material families, two shadow modes, two APIs) had zero false shadow pixels in all four unoccluded views, with all 514 exact-ray near-contact blocker interior pixels retained per test. Includes both flat receiver modes, raster, clipmap, local atlas, depth-only, receiver and atlas tests, D3D12 offline startup, and terrain tests. Material-family draw counters verify actual expected branches were exercised. The previous fine-derivative failure and 29/31 candidate are historical, not current passes.

## Final historical terrain replay

Exact original v47 scene and five camera poses, actual physical GPU captures at 1920x1080, shadows enabled (receiver bypass disabled). Both APIs exercised ordinary and clustered geometry. Four capture sequences, five frames each, all exit zero; each sequence recorded 622 shadow draws and 35 pages. Scene contains 2,574,218 triangles, with Black-Mesh mode containing 31 entities and 1,666,756 Black-Mesh triangles.

- Ten ordinary-versus-clustered comparisons (five per API): pixel-identical, maximum difference zero.
- Ten D3D12-versus-Vulkan comparisons: all pass the original limits (MAE <= 0.5, <= 1% pixels differing by more than two).
- Worst MAE 0.067306617; maximum affected pixels 17,575/2,073,600 (0.847559799%).
- All five cross-backend difference-mask symmetric differences zero between ordinary and clustered.
- Capture executable SHA-256: D7A8594C20F1311854E61263EBBDD44DDE55D435357C4966CF9849018B4045C8.
- Native alpha-card and legacy geometry-only parity tests also passed in the integrated 43-test run. This does not establish arbitrary clustered alpha/streamed-PBR parity or eliminate all LOD differences from deliberate geometric simplification.

The replay is evidence against clustering as the cause of the reported v47 terrain discrepancy, not proof of equivalence for every scene and content type.

## Shader integrity and storage

Strict compiler inventory passed: 734 files, 226 exact SPIR-V modules. The offline D3D12 archive has 127 shader identities: 24 regenerated (22 pixel, two vertex), 103 unchanged byte-for-byte. After the integrated deflate archive exceeded the existing cap, deterministic ZIP LZMA compression reduced it from 1,627,032 to 707,721 bytes. Native CMake extraction matched both members byte-for-byte; Ubuntu Python ZIP CRC passed. Repeated generation produced the same SHA-256 f7a34f29bf3bc6185eccb2c164b58854cb52cfcd89c533ea0404c1977bc6f482. Storage review refreshed 43 exact changed payload pins and three large blob identities, with no cap raised: shader bytes 12,211,305 / 13,101,383; payload bytes 95,658,007 / 96,605,336.

## Follow-up

The local native RTX 4060 results are not a general GPU-performance claim. Published [02bc48e](https://github.com/kiacoder/black-engine/commit/02bc48ed8bfcc0b99e207e1935d7f744e74ee4cf) passed [10/10 hosted push workflows plus the separate dynamic main check](https://github.com/kiacoder/black-engine/actions?query=sha%3A02bc48ed8bfcc0b99e207e1935d7f744e74ee4cf) on 30 December 2026, with zero failures or cancellations. Unrelated pixelated-shadow quality requests, other hardware/drivers and unsupported backend/material combinations remain distinct qualification topics.
