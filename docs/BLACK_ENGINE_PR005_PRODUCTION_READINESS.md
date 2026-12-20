# PR005 ? Five-system production readiness campaign (2026-11-27)

## Local baked sky is not production signoff (2026-12-20)

The approved sky, basic settings validation and matched Vulkan frames are local evidence. Direct3D 12 startup, editor save/reload and reflectance/shadow support remain open. No release or performance promotion changed.

[Project Horizon evidence](PROJECT_HORIZON_CUMULUS_SKY.md)

Scope: planetary volumetric clouds, clustered local lighting, virtualized directional shadow caching, physical atmosphere, exponential height fog. Goal: supported, stable, editor-callable v1 features; not a claim of arbitrary-scene coverage or Unreal parity. Preserve reference quality and legacy paths. All milestones require implementation, cross-API correctness, visual acceptance, lifecycle/failure tests, native-resolution timings, documentation and a documented fallback. Performance goals remain 120 FPS / 8.33ms total on RTX 4060 Laptop at native1080p, weather target2ms; do not change quality to meet budgets.

| Work package | Exit gate |
|---|---|
| PR005-A integrated native profile | Typed API; one real scene all five systems; exact stationary and weather-off recovery; caster removal/re-add; D3D12/Vulkan |
| PR-ATM-01 physical atmosphere | Ground-to-orbit, horizon, dawn/dusk, nighttime and above-atmosphere independent optical oracle; finite HDR and GPU LUT lifecycle |
| PR-ATM-02 aerial perspective | Actual scene-depth scattering on all supported materials, matching atmospheric Sun, no double attenuation; validated lighting and sky coupling |
| PR-FOG-01 height fog | Analytic optical-depth accuracy, bounded/unbounded and overlapping layers, ordered joint cloud/fog integration; no-op, density edits, camera motion |
| PR-FOG-02 transparency | Explicit opaque/mask/blend composition policy, foreground/background and far-plane cases; no double fogging or missing coverage |
| PR-LIGHT-01 clustered lights | CPU oracle for point/spot, brute/cluster/adaptive equality, adversarial cluster boundaries, overflow/fallback and many moving lights |
| PR-LIGHT-02 mesh integration | Ordinary and virtualized geometry, all supported PBR families, no silent unlit draw, stable upload rings and native timing |
| PR-SHADOW-01 lifecycle | Persistent page correctness on caster move/removal/material edits/scene replacement/resize/Sun changes, across all clipmap levels; compare cold rebuild vs cached HDR |
| PR-SHADOW-02 coverage and demand | BEP040 hierarchy-aware work, valid caster policy for virtual geometry and supported opacity, conservative demand, capacity fallback and bounded VRAM |
| PR-CLOUD-01 profiling | BC020-B solar lookup hit/fallback counts, density/ALU/occupancy/refresh timings; deterministic native moving tracks |
| PR-CLOUD-02 nonempty transport | Native-resolution quality-gated cache and/or integration acceleration, no unapproved downsampling; stable lighting/weather/disocclusion |
| PR-CLOUD-03 production cloud scope | Weather maps/advection, below/inside/above, grazing/night, opaque coverage, combined fog, resource rings, cold/hit/refresh timing |
| PR005-Z release gate | Integrated scene at native resolution; baseline comparison, full Debug/Release regression and multi-GPU stress, user visual signoff; mark supported scope and default promotion explicitly |

## PR005-A implementation

New RendererProfileV1::NativeHorizonV1 and RendererOptionsV1 overload for Initialize. Native profile enables native HDR graph, scene-lit sky fog, specialized reference planetary pipeline with lazy universal fallback, classic Horizon PBR, adaptive clustered local lights, PCF directional clipmap, cache, fast/pan plan, empty alias, hierarchy demand, persistence, adaptive atlas, capability-gated depth-only and uniform ring, capability-gated ordered/hybrid light updates. Approximate weather switches from legacy environment do not override the native profile; BC017/018/019/020 optimizations are not silently promoted. Scene owns actual atmosphere/weather/lights. Verification flags typed. Legacy initialization stays unchanged. Other non-profile engine/diagnostic environment flags still exist; this is not a fully isolated configuration or a universal renderer. Existing scope restrictions: one unbounded height fog layer with one cloud, supported textured ordinary PBR for local lights/shadows, finite symmetric RH perspective, no complete transparency/virtualized geometry integration. Other backend families are not accepted for NativeHorizonV1. Unsupported input returns explicit failure, not fake output.

Test: renderer_mixed_local_light_benchmark nativeprofile, conflicting legacy feature flags set0 and approximate half-res/fast-planet flags set1, hidden321x181, two ordinary textured PBR meshes, eight point lights, physical sky, enabled planetary cloud and exponential height fog. Seven captured frames: no weather, combined weather, exact stationary replay, caster removal, exact caster restore, fog only, exact no-weather restore. Requires atmosphere, clustered light draw, persistent clipmap, specialized planetary when cloud active, exact cache replay and zero stationary shadow redraw. New CTests on both APIs. Vulkan Release passed 5.23s, 16 shadow pages initial, 16 reused and0 redraw on stationary; removal redraw16 and15 draws vs original24; restoration exact HDR. Atmosphere CPU regression passed. DX12 integration test PID24496 pending at initial write; no native timing or full registry claim. Existing BC020-A DX12 smoke log reports PASS, 10 additional HDR numerical comparisons; native DX not run, smoke timing below baseline drift, retain opt-in.

No commits/push/reset/clean. Next PR005-A complete both backends, then PR-FOG-01 / PR-SHADOW-01 and cloud profiling; prioritize scoped production support, do not label all five fully implemented until acceptance gates pass.


**PR005-B (2026-11-27):** PR005-A both native APIs PASS. Multi-layer height fog/cloud integration (up to30), no implicit native demo fog, 24 exact shadow lifecycle comparisons, 16 exact clustered/adaptive light-policy comparisons, 1005-ray CPU orbital atmosphere clipping, synchronized75-entry offline DXBC table. Native integration both APIs PASS; see docs/BLACK_ENGINE_PR005B_RENDERING_HARDENING.md. Final legacy motion/occupancy/mixed-light regression PID60528 pending. No full production acceptance or native1080p timing after shader generalization.


**PR005-B final regression closeout:** PID60528 exited 0: 7/7 tests passed (50.21 s), including offline DXBC sync, mixed local lighting, solar motion history, and incremental empty-space solar rendering on D3D12 and Vulkan. Combined with 13/13 Vulkan/shader tests and 7/7 integration/atmosphere/D3D12 tests, 27 distinct targeted tests passed. The latest native profile rerun passed 2/2. These are targeted Release regressions, not a full registry sweep or a new native-resolution performance benchmark. No production-complete designation or default promotion for experimental optimizations; remaining GPU orbital atmosphere, transparency, virtualized geometry coverage, and dense-cloud performance gates remain open.


**PR005-C (2026-11-27):** native GPU orbital sky LUT at actual height (24 cross-API checks), opt-in finite opaque-depth aerial perspective (26 cross-API checks, max spectral T error .000677365), 76 synchronized offline DXBC shaders. Joint fog/cloud with aerial explicitly rejected; orbital terrain, full multi-scatter oracle and transparency/virtual geometry still pending. Final regression/native benchmark PID69072. See docs/BLACK_ENGINE_PR005C_ATMOSPHERE.md.


## Final closeout
PID69072 exited 0 after 19/19 targeted Release CTests passed (108.31s), including CPU atmosphere, all three atmosphere SPIR-V syncs, DXBC sync, both orbital/aerial/native integration cases and both API fog volumes, skyfog, planetary and specialization. Native 1920x1080 A/B/B/A finite-depth benchmark, 12 serial-matched measurements/run, 4 warmup +6 drain, full-screen opaque tile, fixed Earth atmosphere/sun, verification readback disabled. 48 matched pairs/API; actual mode toggles unchanged. D3D12 frame p50 [1.90566,7.52947,2.82419,.64512] ms, weather p50 [.328704,5.95354,2.31526,.131072] ms; frame p95/max [2.26714,15.0723,2.83034,.65024] ms. Vulkan frame p50 [1.40227,4.59997,4.59642,.467808], weather p50 [.230848,3.59104,3.59069,.098432], frame p95/max [1.85603,6.57699,5.56243,.730848]. Noticeable timing drift, especially first DX enabled run; report ranges rather than claiming a clean delta or achieved 120 FPS. Aerial shader full-screen transport costs ~2.32?5.95ms DX and ~3.59ms VK median. Remains opt-in, target a quality-gated cumulative atmospheric transport cache/froxel LUT next; no quality reduction. Logs build/pr005c-final-tests.log and build/pr005c-aerial-{api}-1080p.log. No full registry/Debug/other hardware test.


**PR005-D (2026-11-27):** Opt-in full-resolution FP32 atmospheric transport cache with exact depth fallback and horizontal camera translation reuse; 116/116 final byte-identical HDR comparisons, 128 matched native GPU samples, weather p50 .346ms DX/.404ms VK on hits vs final reference2.316/2.660ms. Cold build5.05/6.45ms, 79.1MiB payload, no motion rotation/altitude reuse or automatic depth refresh. See docs/BLACK_ENGINE_PR005D_AERIAL_TRANSPORT_CACHE.md. Final targeted regression PID68904.


Final regression closeout: PID68904 initial 21/22 passed (160.77s). Existing VQ024 Vulkan specialization test failed exact display equality at altitude100: max1 RGB code, MAE .000243056, no pixels >3; five other scenarios exact. Aerial cache is disabled in that legacy test. Unchanged isolated rerun PID64876 exit0 (6.53s; all six cases exact), followed by PID65952 --repeat until-fail:2 exit0 (14.25s). All 22 targeted tests passed at least once, but one transient quality mismatch remains unexplained; do not report a clean initial sweep or claim resolved root cause. No tolerances relaxed. Final cache validation 116/116 exact verified by log counts, git diff --check clean, 78 shader identities synchronized. Next priority is unified atmosphere/fog/cloud integration and adaptive depth refresh; cache remains opt-in.


Final closeout: PR-ATM-03B initial DX12 and Vulkan 27 checks/API passed (PID54112 197.07s incl DX runtime compilation). Offline combined HLSL compiled in 165.38s, 311380 bytes; 80 exact-source identities synchronized (PID10000). Final Release rebuild includes independent shell absorption test with dark fog/cloud and pure atmospheric extinction at 7.98km path: max transmission ratio error .000311555 both APIs, 28 checks/API PASS. Final targeted tests 15 distinct PASS across two runs: first 10/15 completed (DXBC and six atmospheric shader syncs, DX cache/aerial/orbit); canceled our redundant runtime-compiling nativeprofile test to rerun remaining five with offline env, PID67208 5/5 PASS34.83s. No failed acceptance assertions. Both native integration, both cache, both aerial and orbital tests passed. No whole-suite or new native-resolution benchmark. Joint path opt-in, co-located local opaque geometry only; sky and cross-medium solar shadowing remain approximations. Next PR-ATM-03C joint sky transport and event-split quadrature; then cache acceleration, transparency, virtualized mesh light/shadow coverage, dense clouds. No commits/push.


**PR005-F (2026-11-27):** opt-in interior joint sky, settled-depth aerial cache refresh, exact unchanged sky history. 18 sky checks, 48 refresh exact comparisons, 52 history exact comparisons. Native1080p joint dense frame p50 DX233.455/VK277.516ms -> .126/.108ms on exact stationary history hits only. See docs/BLACK_ENGINE_PR005F_JOINT_SKY.md. Final regression PID75392 pending. Event-aligned integration and moving dense acceleration remain open.


Final closeout: PID75392 exited 0; both native1080p history benchmarks complete, 17/17 targeted CTests PASS (91.69s), including both native integration, orbital, aerial, aerial-cache and joint-sky tests and seven shader synchronization tests. 160 matched native frame timing samples, 32 history-hit samples included; no weather timestamp on skipped pass. git diff --check clean. New paths opt-in; moving dense-cloud cost still >200ms, event-aligned integration and virtualized geometry/transparency pending. No commits or pushes.


Final closeout: offline new DXBC 343756 bytes compiled in267.77s, 81 source identities synchronized. Both API/resolution nativejointsolar cases passed 112 checks total (36 direct quality pairs plus repeat/restore/fallback checks), max HDR abs .000488281, max rel L1 7.44814e-5. DX native weather medians .25 [42.1253,40.3548,42.2236,43.4115], .65 [249.46,56.7224,57.0839,248.33], full [259.062,62.3974,59.9316,266.143] ms; conservative .65 4.35x, full4.15x, sparse neutral. Combined288 native serial-matched timing samples, every cached moving run rebuilt22 times. Final targeted Release regression 20/20 PASS122.20s, git diff --check clean. Quality interpolation remains opt-in; no proof of universal quality or moving 120FPS. Next dense hash/transport acceleration and conservative sparse empty certification, then other production gates.


**PR005-H (2026-11-27):** opt-in 3-slot solar resource ring; DX1080p prep median51.7394->.7955ms but no overall frame speedup; 24/24 GPU optical words exact both APIs, DX24/24 HDR exact, VK18/24 HDR exact with same six mismatches in legacy replay. Strict gate remains, no VK native timing. See docs/BLACK_ENGINE_PR005H_SOLAR_RESOURCE_RING.md. Final targeted regression PID43508.


Final regression: PID43508 exit8; 21/22 targeted CTests passed (94.77s). Both isolated ring smoke cases passed with optical readback, all eight shader syncs passed. Existing renderer_native_jointsolar_vulkan failed at .25 coverage pose7 cached exact replay (hit=true, builds=3 unchanged); ring disabled. Native VK1080p ring HDR gate still fails, legacy replay reproduced same six discrepancies, no tolerances changed. Keep ring opt-in; investigate Vulkan determinism before claiming production readiness. No whole-suite or native GPU validation layer signoff. All files local, no commits or pushes.


**PR005-I (2026-11-27):** Vulkan replay isolated to joint shader/shared inputs, CPU uniform and actual GPU atmosphere LUT hashes stable, no cache required; precision experiments reverted. Optional exact wind-only compact geometry reuse: smoke both APIs exact, DX1080p12/12 HDR+optical, VK1080p optical12/12 HDR10/12, strict gate blocked. DX native prep .833->.183ms, no frame speedup claim. See docs/BLACK_ENGINE_PR005I_SOLAR_GEOMETRY_REPLAY.md. Final regression PID18632.


Final closeout: PID18632 exited0; 24/24 targeted Release CTests PASS88.73s, including both geometry/ring smoke tests, prior joint solar Vulkan smoke (passed on this run, previously intermittent), and eight shader synchronization tests. Native Vulkan geometry exact optical12/12, HDR10/12; still unresolved and no native Vulkan timing. DX native geometry prep .8327->.1834ms conservative, 78% reduction. Final git diff --check clean; 81 offline shader identities synchronized. No experimental shader precision changes retained. No commits/push.
