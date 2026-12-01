# PR005-J — joint pixel density experiment (2026-11-27)

Preserve both PR005-I slices (solar compute work elimination and wind-only geometry reuse). Added nativejointdensity / nativejointdensity1080p modes to renderer_mixed_local_light_benchmark, with BLACK_JOINT_HDR_CAPTURE (path prefix) and BLACK_JOINT_HDR_COMPARE (presence selects compare rather than capture). Same compact solar cache and ring active; 3 coverage levels (.25/.65/1) x 3 moving poses (0/3/7), 161x91 and 1920x1080, full RGBA16F bytes. Native timing only after the exact quality gate, no verification readback, 4 warm/12 measure/6 drain, 2 runs/coverage, serial-matched Frame and Weather GPU timestamps. Baseline captured 36 frames across both APIs/resolutions before edit; 144 timed baseline samples total. Logs build/pratm11-baseline-* and build/pratm11-candidate-*; raw data build/pratm11-hdr.

Candidate modified only the Vulkan GLSL joint solar variant in compile_aerial_planetary_solar_shader.py, preserving HLSL identity and procedural reference: evaluate mask only for coverage<1, early return on exact zero mask, retain same detail evaluation and integration elsewhere. SPIR-V validated; DXBC 81 source identities unchanged. 18/18 exact cross-build HDR comparisons (9 at each resolution) on RTX4060 Laptop. This does not establish universal Vulkan replay determinism; earlier pose-specific discrepancy remains open.

Native weather GPU p50 milliseconds (baseline pair -> candidate pair):
- .25: 38.4292/38.4128 -> 35.2812/35.9723.
- .65: 49.6122/49.6192 -> 53.8665/54.8568.
- 1: 50.5834/34.1905 -> 42.3204/40.6311.

Native total frame GPU p50: .25 38.5579/38.5507 -> 35.8654/36.6641; .65 49.7084/49.7247 -> 54.5769/55.6534; 1 51.2991/34.2935 -> 43.0296/41.365. 72 candidate timing samples. Sequential A/A/B/B per coverage, not full controlled ABBA; substantial full-coverage baseline variability. Sparse conservative improvement ~6.4% Weather, medium coverage ~8.6-10.6% slower. No universal speedup claim. Rejected unconditional shader change, restored original generator and regenerated shader files, kept independent benchmark fixture. Do not promote branch without coverage specialization and matched timing. No quality reduction or tolerance relaxation. Next: isolate mask early-return for sparse variant only, or exact coherent lattice hash reuse and atmosphere phase/transport hoisting. Resolve Vulkan repeat discrepancy separately. No commit/push.

Restored source and SPIR-V synchronization check passed; git diff --check passed, Release rebuild passed, and both restored 161x91 smoke fixtures 9/9 exact each (18/18). Existing build warnings remain. No full-suite rerun or new HLSL candidate.
