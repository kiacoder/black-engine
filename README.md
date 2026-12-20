# Black Engine

**Research in practice:** [Engine decisions and validation](docs/RESEARCH_TO_PRACTICE.md) · [Repository wiki](wiki/README.md)

## Project Horizon and Stayborough: current local previews (2026-12-20)

The playable Project Horizon mountain base now uses the approved [Stayborough cumulus sky](docs/PROJECT_HORIZON_CUMULUS_SKY.md): one cloud family, six shapes, with the larger sun. Use **Play Project Horizon - Cumulus** on THINKCOCO, or [the launcher](run-project-horizon-cumulus.cmd) from a built checkout with the world assets. The editable scene profile controls the atlas, azimuth, wind, contrast and shape motion; the editor UI is planned.

[Stayborough v0.17](docs/STAYBOROUGH_INTEGRATION.md) is a separate internal game build. Native Project Horizon passed on Windows Vulkan. The Direct3D 12 startup attempt timed out, so that backend is not qualified for this preset. These are local review builds, not a public release.

[Documentation map](docs/README.md) · [Current status](docs/CURRENT_STATUS.md)

## Future systems and discoveries — 2026-12-16

The [future systems roadmap](docs/BLACK_ENGINE_FUTURE_SYSTEMS_ROADMAP.md) records the console-hosted editor, Black Studio VR, Black Compute CPU/server workers, Black Live cross-device collaboration and Black Device Simulator. Adds 140 open FUT tasks across five areas. Total roadmap inventory: 1,171 entries (746 historical + 64 LNX + 221 UNI + 140 FUT), with overlapping dependencies. No mandatory hardware purchases; Apple deferred; console/VR claims require real-device evidence and authorized access. First preserve Windows and finish Linux presentation; prototype bounded CPU build workers and shared editor contracts. Server capacity is unverified; no deployment or release authorized by this document.

## Universal platform expansion — 2026-12-16

The [universal platform roadmap](docs/BLACK_ENGINE_UNIVERSAL_ROADMAP.md) adds 221 UNI tasks across 10 areas, covering all 54 selected technologies, PC/mobile/web/XR/handheld/console/embedded targets and capability-tiered rendering. Apple targets are deferred indefinitely (no Mac/iPhone development or paid Apple requirements); proprietary console work requires legitimate SDK and hardware access. Pre-FUT inventory: 1,031 task entries (746 historical + 64 LNX + 221 UNI; overlapping dependencies are not independent implementation claims). Continue Linux presentation and Windows regression first, then Android/web and modern backend parity. No new release or support claim.

<p align="center"><img src="design/logos/logo-1-black-cube.png" alt="Black Engine cube logo" width="116"></p>

**An independent C++23 game engine and real-time renderer.** Black Engine explores GPU-driven virtualized geometry with Black-Mesh and physically motivated lighting and weather with Black-Horizon. Vulkan and Direct3D 12 are the primary native targets.

## Try the demo: Alpine Pass

**[Download the Windows x64 demo](https://github.com/kiacoder/black-engine/releases/download/alpine-pass-dev2-20261208/black-engine-alpine-pass-windows-x64.zip)** · [Watch the actual capture](https://github.com/kiacoder/black-engine/releases/download/alpine-pass-dev2-20261208/alpine-pass-demo.mp4) · [Quickstart](docs/ALPINE_PASS.md) · [Release and checksum](https://github.com/kiacoder/black-engine/releases/tag/alpine-pass-dev2-20261208)

1. Extract the ZIP, then open **Black-Engine-Alpine-Pass.exe**.
2. Watch the camera tour the procedural mountains. No editor or asset download is needed.
3. Press **Space** to pause or resume and **Esc** to close.

Windows 10/11 x64 with Direct3D 12. This is a small, unsigned development preview, separate from the research gallery below.

![Alpine Pass captured directly from the packaged Black Engine executable](docs/media/alpine-pass-preview.jpg)

[Renderer Foundations v4 research release](https://github.com/kiacoder/black-engine/releases/tag/renderer-foundations-v4-dev-20261201) | [Start here](docs/PUBLIC_PREVIEW.md) | [Roadmap](docs/BLACK_ENGINE_MASTER_ROADMAP.md) | [Research](research/README.md) | [Graphics Wiki](wiki/README.md) | [Discussions](https://github.com/kiacoder/black-engine/discussions)

The source is public as of 2026-12-08. Original engine software is [0BSD-licensed](LICENSE): use it, modify it, and ship commercial work without attribution. See [licensing scope](docs/LICENSING.md) for third-party materials and branding. This is still a development preview.

## Platform support

The native graphics executable currently targets Windows x64. Linux users can build the CPU research subset without the Windows Resource Compiler. Vulkan SDK discovery uses standard CMake search paths, with an explicit header-directory override. See the [platform build guide](docs/PLATFORM_BUILD.md). Full Linux graphics support is still in development. The proposed [full Linux support roadmap](docs/BLACK_ENGINE_LINUX_ROADMAP.md) tracks 64 tracked tasks for native Wayland, X11, Vulkan and release qualification.

## Engine screenshots

![Station 04 interior rendered in Black Engine, showing a lit operations room](docs/media/station-04-interior.jpg)

![Close view of the Station 04 workstations rendered in Black Engine](docs/media/station-04-workstations.jpg)

![Black Engine Project Horizon exterior with mountain terrain, trees, and an outpost](docs/media/project-horizon-exterior.jpg)

*Actual Black Engine development captures. These scenes and settings may differ from the downloadable v4 build.*



## Current BVG checkpoint (2026-12-08)

**Current-scene V58: 60/68 original, 61/71 expanded.** Best archived result: 61/68 and 62/71. V46 remains the accepted experimental baseline. This is a public experimental source checkpoint, not a production release. [Current evidence and gate ledger](docs/BVG_CURRENT_EVIDENCE.md).



## Renderer Foundations v4 checkpoint - 2026-12-01

Renderer Foundations v4 adds opt-in conservative tiled direct PBR lighting. See [v4 evidence](docs/BLACK_ENGINE_RENDERER_FOUNDATIONS_V4.md) and [current status](docs/CURRENT_STATUS.md). Two matched native Vulkan resolution pairs have pixel-exact output versus the all-light reference; 315,934 CPU oracle checks and 3/3 focused regression tests passed. This source checkpoint contains accumulated experimental work, not a fully qualified production release. Large local scene assets, raw captures and build products are excluded.

## Research and roadmap checkpoint - 2026-12-01

[Master roadmap](docs/BLACK_ENGINE_MASTER_ROADMAP.md) contains 746 tasks across 38 areas, including Black Cinema, animation, procedural modeling, AI integration and 2D. [Research coverage](research/RESEARCH_COVERAGE_2026-12-01.md) maps 91 selected research/documentation/measurement candidates; eight standalone CPU experiments pass. This is a research/documentation checkpoint, not a release or publication of the latest local renderer. Later local Horizon v31 / Station 04 v63 evidence is described in [scene repair record](docs/BLACK_HORIZON_QUALITY_V31_SCENE_REPAIR.md). The working implementation and large assets remain local; historical implementation descriptions below are dated. No native 1080p 120 FPS, Unreal parity or production-ready claim.

---

## Historical reconciliation — 2026-11-29

Black Engine is an independent C++23 engine under active development. Latest local demo: **Project Horizon v0.23** (native Vulkan/D3D12, 991,036 scene triangles). Core features include scoped Black Mesh static virtual geometry, physical atmosphere, experimental depth-aware fog/volumetric clouds, clustered lights and persistent virtualized shadows. Native PBR cluster adapter is bounded full-source; no Nanite/Lumen parity, GI completion, production release or 120 FPS claim. Latest local envelope culling cuts close shadow submissions 26.3% and draws 5.5% with exact tested LDR output, pending timings. [Live status](docs/CURRENT_STATUS.md) · [Demo evidence](docs/PROJECT_HORIZON_FINDINGS.md) · [Next work](docs/NEXT.md) · [Research](research/README.md). Committed HEAD d85b696 predates current uncommitted work.

---

## Historical material (retained; not current status)

**Live project snapshot reconciled 2026-11-23 — private and uncommitted.**
The last committed checkpoint is [d85b696 / H3.4](docs/REPOSITORY_CHECKPOINT_2026-11-23.md). The worktree has advanced beyond that frozen snapshot.

Black Engine is an original C++23 renderer/engine. Its Black-Mesh **v1/1.x static virtual-geometry milestone** is accepted for its scoped requirements, not equivalent to Nanite or the whole engine.

## Black-Horizon current state

- **Technically implemented:** H3.4 physical Sun/sky atmosphere and real HDR renderer; H3.5A atmosphere-attenuated direct surface Sun; H3.5B.1 opt-in classic GGX aerial preview; **H3.6A.1 experimental sky-background exponential fog + procedural six-step clouds** on D3D12/Vulkan.
- **Important visual rejection:** the current weather prototype's cloud/fog appearance has **NOT been approved**. Its physical appearance, all-material depth fog, real cloud self-shadowing and weather simulation remain unfinished. The rejected terrain shortcut is removed.
- **Required architecture:** layered modular fog and cloud providers, separate density/lighting models, versioned Scene weather configurations, correct HDR depth/atmosphere composition, capability/fallback contracts. [Approved ADR](docs/BLACK_HORIZON_MODULAR_WEATHER_ARCHITECTURE.md) is **design only**, not implemented support for all types.
- **QA:** 22 bounded Black-Lab modules (12 core + 10 research). **81 tests registered (80 enabled, 1 deliberately disabled)**; latest Release main 78/78 and NVIDIA D3D12 passed, Intel D3D12 *failed once at teardown then passed on rerun*. Latest Debug focused weather/Horizon checks **5/5 passed**, NOT a fresh full Debug sweep. See [CURRENT_STATUS](docs/CURRENT_STATUS.md).
- **Next:** research and design the modular weather interfaces and production acceptance tests, not further cosmetic noise tuning. [NEXT](docs/NEXT.md) / [Horizon scope charter](docs/BLACK_HORIZON_V1_SCOPE_CHARTER.md).

---

## Black-Mesh 1.0 status

The defined **Black-Mesh 1.0 static virtual-geometry milestone is complete**. “100%” here means the scoped milestone below is implemented and accepted; it does **not** mean every future Black-Mesh feature, all of Black Engine, or Nanite parity/superiority is complete.

Implemented and acceptance-tested:

- deterministic clustering, conservative bounds, QEM parents, geometric error, ancestry and recursive spatial LOD;
- robust mixed-LOD seam handling with transactional rejection of malformed/non-manifold cases;
- normal, tangent, UV0, four-influence skinning and per-triangle material sidecars through preprocessing and BSX;
- first-party Wavefront OBJ ingestion: v, vt, vn, f, usemtl, polygon fan triangulation and positive/negative indices;
- BSX v2 preprocessed hierarchy, page topology and independently addressable page payloads;
- asynchronous random-access reads, CPU residency, pinned fallback, prefetch and deterministic LRU;
- D3D12/Vulkan DeviceLocal page upload, fence-gated readiness and exact GPU byte budgets;
- rich streamed-page GPU sidecars for normals, tangents, UV0, joint indices/weights and material IDs;
- GPU cluster feedback, page-request compaction and renderer-owned same-device streaming;
- streamed page-grouped indirect drawing with exact pinned fallback and retirement of monolithic atlas raster geometry;
- conservative previous-frame HZB occlusion with fail-open temporal/camera/resize invalidation;
- D3D12/Vulkan hardware verification and direct-RHI pixel verification.

## Accepted scale gate

The final shared-static acceptance scene uses one **32,768-triangle** preprocessed asset instantiated **320 times**, for **10,485,760 effective source triangles**. This is **not 10M unique triangles** and is **not a Nanite comparison**.

| Backend | Streamed entities | Page batches | Atlas fallbacks | Streaming failures | GPU p50 | GPU p99 |
|---|---:|---:|---:|---:|---:|---:|
| D3D12 | 320 | 6,142 | 0 | 0 | 1.682 ms | 1.731 ms |
| Vulkan | 320 | 6,142 | 0 | 0 | 1.653 ms | 2.307 ms |

These figures apply only to the accepted THINKCOCO workload/hardware.

## Scope boundary

Black-Mesh 1.0 is scoped around **static virtualized geometry**. The page format and GPU residency contract carry skinning/deformation inputs, but skeletal deformation execution, vegetation/wind policy, alpha-tested foliage, displacement-specific policy and a full production shading/material system are outside this 1.0 finish line.

OBJ establishes a real external static-asset path with normals, UVs and material IDs. OBJ does not standardize skinning or tangent data; those streams remain supported through MeshData/BSX for asset producers and future importers.

## Renderer and backends

Native backends exist for Direct3D 12, Direct3D 11, Direct3D 9, Vulkan and OpenGL. Browser/WASM paths exist for WebGL 2, WebGL 1 and WebGPU. The complete compute/storage/dispatch/indirect Black-Mesh path is hardware-verified on **D3D12 and Vulkan**.

D3D12 HZB keeps a pyramid-sized readback-heap compatibility residency reserve on the no-readback path. It performs no hidden per-frame readback; DRED/GPU validation isolated a driver-sensitive copied-depth SRV failure that the reserve stabilizes. Vulkan does not require it.

## Verification

At the **historical committed H3.4 checkpoint**, the registry had **68 tests (67 enabled passed Debug and Release; one disabled Vulkan-iGPU)**. For the **current** 81-entry worktree and qualified iGPU shutdown result, use [CURRENT_STATUS](docs/CURRENT_STATUS.md). The 2026-11-23 wrap-up used split CTest coverage for the D3D12 entries because the monolithic Windows CTest driver can hang at the documented D3D12 wrapper boundary; see `docs/REPOSITORY_CHECKPOINT_2026-11-23.md`. Disabled is not pass.

Final logs:
- build/bm91-clean-final-debug-build.log
- build/bm91-clean-final-debug-ctest.log
- build/bm91-clean-final-release-build.log
- build/bm91-clean-final-release-ctest.log
- build/bm91-clean-final-10m-d3d12.log
- build/bm91-clean-final-10m-vulkan.log

## Claims boundary

**No claim of Nanite parity or superiority is currently made.** A fair comparison requires equivalent imported assets, camera paths, output quality, hardware, memory accounting and reproducible side-by-side measurements.

## Current documentation

[Documentation map](docs/README.md) · [Current status](docs/CURRENT_STATUS.md) · [Next work](docs/NEXT.md) · [AI handoff](docs/AI_HANDOFF.md) · [Modular weather architecture](docs/BLACK_HORIZON_MODULAR_WEATHER_ARCHITECTURE.md) · [Known failures](docs/KNOWN_FAILURES.md) · [H3.6 research record](docs/BLACK_HORIZON_H3_6_WEATHER.md).

The repository is public as a development preview. GitHub Pages was not enabled as part of this publication. See the [public preview guide](docs/PUBLIC_PREVIEW.md) for release, license and support scope.

## 2D physics follow-up (2026-12-17)

[2D rotating contacts and Workbench](docs/2d/rigid_contacts2d.md) · [Physics research and roadmap](research/physics-rigid-body-roadmap-2026-12-17.md). Both are review-branch work, not a public release.

## Rotating CCD follow-up (2026-12-17)

[Continuous 2D rotation experiment](docs/2d/rotating_ccd2d.md): bounded box sweeps and side-by-side static-wall comparison; review branch only.
