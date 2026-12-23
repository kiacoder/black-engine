# Batch 27: fresh source-free scene release qualification

2026-12-23 | Final planned release-candidate qualification, after Batch 26 renderer and strict-worker repair. Universal production readiness remains open.

## Outcome
- Windows: 131/131; 74 immutable files; archive SHA-256 `c3c620a46e9ce2ef9a2c6708d4e8a15b60e7db994ae38154c1198c0617898700` (15,796,757 bytes).
- Ubuntu WSL CPU: 44/44; 41 immutable files; archive SHA-256 `010ad73f7c67c240136b05b42a6c0b693c61f6782daec4cf79fb23089e53ecc5` (5,200,564 bytes).
- Both have 30 cooked files, 27 byte-identical across platforms. Platform-specific prior DQS outputs differ: usd-dqs-rigid.bchar, usd-dqs-rigid.bgcache, usd-dqs-affine.bgcache. Both have independently verified playback.

## Scope and reproducibility
The release preserves all 19 Batch8 cooked fixtures and adds 11 B22–25 artifacts: rigid DQS character and cache, affine DQS cache, mixed indexed morph character and cache, Blender shape-only and shape+rig, three UV cache graph fixtures, and native Alembic instance cache. These are previously cooked source assets, not a claim that all importers were re-run in this packaging batch.

`tools/qualify_scene_release_batch27.py --build-root <prior-qualified-build-root> --runtime-dir <native-built-runtime-directory> --output <new-empty-output-directory> --platform windows|linux` builds the package, checks immutable manifest and asset digests, ZIP CRC and exact extracted inventory, required license texts and attribution, Windows PE dependency allowlist and distinct cache/character launchers. `tools/verify_scene_interchange_package.py <fresh-extracted-directory> <new-proof-directory> --platform windows|linux --raw-alembic <genuine-external.abc>` verifies each cooked asset from unrelated working directory under a minimized environment, declared profile, cooked-only format refusal and deterministic corrupted cache/character rejection. No raw authoring source is included.

Windows tests cover actual native Vulkan and D3D12 cache rendering and CPU/GPU skin preview for each character asset. WSL is CPU-only. No claim of physical Linux GPU, VM clean-machine qualification, universal schema support, arbitrary source security or installer/signing readiness.

## Timing evidence
Verification wall time includes setup and capture overhead; division by checkpoint count is arithmetic only (not real-time FPS, per-frame latency or p99). See machine proof for each reported cache run.

## Artifacts
- Windows: `Scene-Interchange-Batch27-Windows-final`
- Ubuntu: `Scene-Interchange-Batch27-Linux`
- Machine-readable exact hashes, per-case results and timing: [Batch27 proof](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_27_PROOF.json).

## Cross-backend capture comparison
69/191 corresponding PPM files are byte-identical across Vulkan and D3D12; remaining pairs differ bytewise, without a perceptual equality assertion. Per-asset hashes are in machine proof.

## Inventory hashes

- `alembic-affine.bgcache`: Windows `bca87c4655e2efff8e3b858a43d4db379fcad124595dd8aa2993a1988405148d`; Ubuntu `bca87c4655e2efff8e3b858a43d4db379fcad124595dd8aa2993a1988405148d`
- `alembic-empty-visibility.bgcache`: Windows `d89d6cf4b04f668b664a4c28fd7ab2540eeadec7bacb63f35ca4ecc767ebf6fd`; Ubuntu `d89d6cf4b04f668b664a4c28fd7ab2540eeadec7bacb63f35ca4ecc767ebf6fd`
- `alembic-instance.bgcache`: Windows `7f2913723730d519080f0aa639333d8c295b39365d2a9032c17a90aa75ce15d7`; Ubuntu `7f2913723730d519080f0aa639333d8c295b39365d2a9032c17a90aa75ce15d7`
- `alembic-visibility-sdk.bgcache`: Windows `8922bbb6694cbe8b7f9939121976f21e0828c22f1323aa181076367e5dc1d801`; Ubuntu `8922bbb6694cbe8b7f9939121976f21e0828c22f1323aa181076367e5dc1d801`
- `alembic-visibility.bgcache`: Windows `cd61475406ba05d9dcc1e05bd1f5be92b64d2b8019b279a4879c6b6deb722e7b`; Ubuntu `cd61475406ba05d9dcc1e05bd1f5be92b64d2b8019b279a4879c6b6deb722e7b`
- `alembic.bgcache`: Windows `8a90966d2567d1c47fd7ba851a8b0425e9a822c415135ec73d1738638df51c37`; Ubuntu `8a90966d2567d1c47fd7ba851a8b0425e9a822c415135ec73d1738638df51c37`
- `blender-animated.bchar`: Windows `dc2cb05f741e165b7d80aebd7da8144aea54aba410571a72c37052991a1a6ea7`; Ubuntu `dc2cb05f741e165b7d80aebd7da8144aea54aba410571a72c37052991a1a6ea7`
- `blender-compressed.bchar`: Windows `401c5ca085d4788aa041edfd3aa1567bfcd5c9db8059c82b3725521a41e726c7`; Ubuntu `401c5ca085d4788aa041edfd3aa1567bfcd5c9db8059c82b3725521a41e726c7`
- `blender-evaluated.bchar`: Windows `66c0e5cfef43dc1749ff9abbd19f955b26595823a8f7f61e5cd8885fcaae917d`; Ubuntu `66c0e5cfef43dc1749ff9abbd19f955b26595823a8f7f61e5cd8885fcaae917d`
- `blender-mixed.bchar`: Windows `29b4178af2ddd7f306c125dfa41984bc0d3f4f2c9d480313fc2334e63c51205b`; Ubuntu `29b4178af2ddd7f306c125dfa41984bc0d3f4f2c9d480313fc2334e63c51205b`
- `blender-multirig.bchar`: Windows `669261fa401f8606500a0ea6da7190c62c8db076746d982a3984aa735b3035e2`; Ubuntu `669261fa401f8606500a0ea6da7190c62c8db076746d982a3984aa735b3035e2`
- `blender-shape-rig.bchar`: Windows `8f167984b67776c23b1f87228baa30f41d36351d34b34e5d4bfaa3b23e62807f`; Ubuntu `8f167984b67776c23b1f87228baa30f41d36351d34b34e5d4bfaa3b23e62807f`
- `blender-shape.bchar`: Windows `5ca440b144205df57eab8cf936381963fc9437d045e2ab2e97f788198f5ded35`; Ubuntu `5ca440b144205df57eab8cf936381963fc9437d045e2ab2e97f788198f5ded35`
- `blender-static.bchar`: Windows `401c5ca085d4788aa041edfd3aa1567bfcd5c9db8059c82b3725521a41e726c7`; Ubuntu `401c5ca085d4788aa041edfd3aa1567bfcd5c9db8059c82b3725521a41e726c7`
- `usd-composed.bgcache`: Windows `7544313464ffbc32536c8ddd8de450c92aadbced53cde8c1971a156594805d10`; Ubuntu `7544313464ffbc32536c8ddd8de450c92aadbced53cde8c1971a156594805d10`
- `usd-dcc-base.bchar`: Windows `7ea4829f70b046f67dd12e69236b8e0164c2caa8c7c783a614a4932c982adc9f`; Ubuntu `7ea4829f70b046f67dd12e69236b8e0164c2caa8c7c783a614a4932c982adc9f`
- `usd-dcc-normal.bchar`: Windows `f8cf2d70cd8bc9d6710d848d2ef6440bffc0ed616906115aaf276ba576f05562`; Ubuntu `f8cf2d70cd8bc9d6710d848d2ef6440bffc0ed616906115aaf276ba576f05562`
- `usd-dqs-affine.bgcache`: Windows `953482f1722bb96311dc0f5922866d8cc828cb345885cd78cf9432fa494e9242`; Ubuntu `5962d523bb931ba856e690ad314e58f014bc449bd75e2e101fe557a0bd438fc5`
- `usd-dqs-rigid.bchar`: Windows `4084db52e5d239a6377a9a8b13ad36ff9489fdf59afa5d29240b4a14d2c2753b`; Ubuntu `2bb1182c5ce35cad3d8244ebb80ef5e6511cc5130748106cb755a362716f53e4`
- `usd-dqs-rigid.bgcache`: Windows `3c28c81a4955f633dc60a47736fc7b078dda600ed1301857129ae59708898dac`; Ubuntu `1479d09eba725b77948b10bd52b868b93354b7ab7e395400cd10546c8a4d8737`
- `usd-mixed-indexed.bchar`: Windows `b11418211bae4d4ef51b737cdefde5df6da74ca4d0e7a32f3d50ba86f2a312de`; Ubuntu `b11418211bae4d4ef51b737cdefde5df6da74ca4d0e7a32f3d50ba86f2a312de`
- `usd-mixed-indexed.bgcache`: Windows `178e46a7885c84c0c9ef892d79dc42e11324b19a73012cd4badc3299f6bb197c`; Ubuntu `178e46a7885c84c0c9ef892d79dc42e11324b19a73012cd4badc3299f6bb197c`
- `usd-textured.bgcache`: Windows `d7916a5646d488ef9fd4ee9190f0c39b72cc21f9c4bffa611175c758d3d8906b`; Ubuntu `d7916a5646d488ef9fd4ee9190f0c39b72cc21f9c4bffa611175c758d3d8906b`
- `usd-uv-axis.bgcache`: Windows `bdd16c60ac67f14141cb4f0d1a16d55c3c5a08c0e9c4b6536d9ca003a2ff1fd4`; Ubuntu `bdd16c60ac67f14141cb4f0d1a16d55c3c5a08c0e9c4b6536d9ca003a2ff1fd4`
- `usd-uv-partition.bgcache`: Windows `ed1d389e21ee5b4751151c4878803267b66acedce18b27718bb59fa5a1a57283`; Ubuntu `ed1d389e21ee5b4751151c4878803267b66acedce18b27718bb59fa5a1a57283`
- `usd-uv-rotation.bgcache`: Windows `05f45ffe656ffbe69e075f604d0be509930b1abc28609c9dd5e34acb2534a199`; Ubuntu `05f45ffe656ffbe69e075f604d0be509930b1abc28609c9dd5e34acb2534a199`
- `usd.bgcache`: Windows `5d740051c48fd87dd08dcb8de9ecc719bbe0e81f1df39614258c1078ab6ba381`; Ubuntu `5d740051c48fd87dd08dcb8de9ecc719bbe0e81f1df39614258c1078ab6ba381`
- `warehouse-alembic.bgcache`: Windows `fd0c3b1566302af9aca03f15432c044abe194b458e7e93af68d9689539bf1741`; Ubuntu `fd0c3b1566302af9aca03f15432c044abe194b458e7e93af68d9689539bf1741`
- `warehouse-blender.bchar`: Windows `1e9656ff3d7e57b44cc3ea41780ba7fbb9cdce1a575e314ce4ee326591553d7d`; Ubuntu `1e9656ff3d7e57b44cc3ea41780ba7fbb9cdce1a575e314ce4ee326591553d7d`
- `warehouse-usd.bgcache`: Windows `65f02903f26b6cb826b6f2ba4f41964324b4f16429c97caae7f2cad83644e00b`; Ubuntu `65f02903f26b6cb826b6f2ba4f41964324b4f16429c97caae7f2cad83644e00b`

## Scene interchange Batches 28–29 (2026-12-23)

Real native cache and character latency profiling adds bounded 100–2000 iteration modes, 30 warmup frames, measured CPU stage/pose/render/deform wall times and serial-matched renderer GPU Frame-scope p50/p99/max. Fixed missed GPU samples by draining every completed timestamp, requiring exact sample coverage; separates retained static playback from explicitly forced restaging. 31/31 Windows and 11/11 WSL functional qualification, 20 total 180-frame Windows native Vulkan/D3D12 timing runs with complete 3,600 GPU observations, plus 4 post-hardening native 100-frame checks and 42/42 matching prior capture images. Warehouse Blender resident GPU skin CPU-wall p50 0.779 ms Vulkan / 0.572 ms D3D12 versus CPU skin 10.592 / 10.556 ms. G-05 gains bounded real timing evidence, not displayed FPS, peak process memory or broad target budgets. Batch 26–27 exact hosted CI all green; BAP-F004/F005/F006 remain open for broader semantics, real isolation, independent clean machine and physical Linux graphics. [Batch 28](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_28.md) | [Batch 29](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_29.md).
