# Renderer-owned SDR display adjustment — issue #17

30 December 2026; starting source 797906c2449f873fd810500f0bc8e2838bc83b7d. [Cross-project proposal](https://github.com/kiacoder/black-engine/issues/17).

## API and scope
The public [renderer contract](../engine/renderer.h) exposes SupportsDisplayAdjustmentV1, SetDisplayAdjustmentV1 and GetDisplayAdjustmentV1. DisplayAdjustmentV1 contains brightness, contrast and saturation (each finite in [0,2], all neutral at 1). Set returns explicit applied, invalidProfile, unsupported or resourceFailure. Failed changes preserve the prior profile. A neutral reset is supported even where the active pass is unavailable. The [portable CPU fallback](../engine/display_adjustment.h) transforms already encoded RGBA8 pixels without exposing renderer-owned handles.

Active adjustment is scoped to ordinary native Direct3D 12 and Vulkan offscreen-framegraph SDR presentation. HDR configurations use the output of their selected Reinhard, spatial reconstruction, filmic or bloom tone mapping; already encoded SDR configurations use their existing offscreen RGBA8 scene color directly. The pass does not change tone mapping, transfer function or exposure. Disabled frame graphs, reduced/unsupported backends and incompatible diagnostic replay configurations return unsupported rather than silently using an altered scene-linear path.

## Implementation
The neutral route retains its original output path and needs no adjustment texture, vertex upload, or extra draw. Native offscreen SDR color supports both copy and sampling, retaining the usual copy-to-swapchain when neutral; active SDR replaces that copy with the adjustment draw and needs no additional color target. Active HDR profiles materialize the selected tone-map result in a dedicated sampled RGBA8_UNORM render target, then use an integer-pixel full-screen GPU pass into the normal swap chain. This intentionally retains the original 8-bit display-domain quantization instead of adjusting scene-linear HDR or relying on the diagnostic replay target. Saturation uses Rec.709 luma, then contrast about 0.5, then brightness and clamp. Alpha is forwarded. Profile gains live in an immutable fullscreen vertex buffer; a changed profile replaces it, with ordinary RHI fence-owned retirement. The target is recreated on resize. These resources are independent of linear verification data and public handles.

The frame graph declares both HDR passes and their read/write transition, or the single replacement SDR composite. Swap-chain verification captures post-adjustment if separately enabled; linear HDR verification remains pre-tone. No new pixel readback, CPU/GDI surface, or per-frame explicit GPU wait is introduced by the active setting. Application UI drawn outside the engine is unaffected. Unsupported configurations can retain the CPU fallback; BLACK-NEURO integration and pinned-source adoption are separate.

[CPU contract](../engine/display_adjustment.h) · [Shader](../engine/shaders/black_display_adjustment.frag) · [Renderer](../engine/renderer.cpp) · [Native regression](../tests/renderer_display_adjustment_tests.cpp) · [CPU tests](../tests/black_math_tests.cpp).

## Qualification
Strict GCC Release BlackMath including CPU display tests passed. The new Vulkan binary (1,996 bytes) compiled and validated; the D3D12 offline archive contains 128 exact source identities with 127 prior entries proven byte-identical and the single new entry separately recompiled exactly. The independent full shader lock refresh passed: 737 tracked files, 227 exact compiler-qualified SPIR-V modules. The first refresh correctly refused the unreviewed changed archive; the separate exact archive review preceded the successful refresh. No limits were weakened.

### Native Windows final-source receipt
Strict named gate 5/5 passed (BlackMath, WARP Reinhard, WARP filmic, WARP direct SDR, WARP with offscreen graph disabled). Five separate physical-adapter receipts each passed 1/1: D3D12 Reinhard/direct SDR, Vulkan Reinhard/filmic/direct SDR. Actual driver receipts identify the NVIDIA GeForce RTX 4060 Laptop GPU and Microsoft Basic Render Driver (verified WARP). Physical GPU was 54.28–55.82 °C at the checks; no thermal stop.

Eight active mode/adapter combinations each compared 61,283 output pixels against an independent normalized CPU operation on the original neutral bytes, totaling 490,264 pixels. The baseline contains varied foreground RGB (993 or more non-background pixels). WARP HDR modes were exactly equal; WARP SDR and physical modes had maximum RGB byte error of one; alpha and restored neutral frames were all exact. Active profile updates and invalid-profile transactionality, odd 127×93 and 139×101 extents, resize while active, unsupported graph-disabled presentation and active rendering with readback disabled passed. The first final gate invocation refused an existing receipt path; the subsequent fresh exact receipt passed. The actual GPU tests never require readback in normal presentation: the explicit test capture is enabled only to verify pixels, followed by readback-disabled render/timing loops.

Small-fixture frame timing (median GPU frame ns, alternating readback-disabled modes, not a production-scene FPS claim):

| Adapter / mode | Neutral | Adjusted | Samples neutral / active |
| --- | ---: | ---: | ---: |
| WARP Reinhard | 410600 | 777900 | 21 / 19 |
| WARP filmic | 643900 | 834900 | 20 / 19 |
| WARP direct SDR | 119900 | 367000 | 24 / 22 |
| RTX 4060 D3D12 Reinhard | 4096 | 5120 | 46 / 46 |
| RTX 4060 D3D12 direct SDR | 5120 | 4096 | 47 / 45 |
| RTX 4060 Vulkan Reinhard | 8736 | 12544 | 44 / 42 |
| RTX 4060 Vulkan filmic | 9664 | 13664 | 41 / 48 |
| RTX 4060 Vulkan direct SDR | 7456 | 8384 | 42 / 42 |

The active HDR path intentionally adds a GPU RGBA8 intermediate and draw; SDR replaces the copy with a draw. The tiny fixture is not proof of overall BLACK-NEURO frame-speed improvement or a clinical/physical-display claim. No BLACK-NEURO source, settings, pinned ABI or fallback was changed. Bloom/spatial-AA/weather combinations, device removal and HDR display color-space presentation beyond the existing SDR UNORM outputs were not separately qualified. Native feature evidence is local pending exact hosted CI.

### First hosted run and inventory correction
Published implementation source 7cd616658322973a7b61fefadaab2c4f10369e81 passed Windows CPU, Linux CPU, CPU parser sanitizers, browser WASM, standalone physics, BVG CPU, dependency review, Pages, and software graphics. Software graphics run 52815142788 explicitly executed all four display WARP tests (Reinhard, filmic, direct SDR, disabled-graph fallback); its strict 10/10 named gate passed without omissions. Repository integrity run 52815142694 failed because the new generator was not classified in the top-level CLI inventory, not because a renderer test failed. The new inventory entry accurately classifies its argparse --write/--check build-generator interface. All seven CLI contract tests and the 424-tool inventory pass locally after correction, as do Python test inventory, environment inventory, storage, shader and remaining integrity checks. The original failed workflow is retained as failed, not represented as green; the follow-up source must qualify separately.

### Corrected hosted qualification

The original 7cd6166 scene interchange workflow 52815142814 also passed. Corrected cd509f78f928aa9af76021b9dd402026bd3cc76e passed seven of eight triggered workflows, including the repaired repository integrity gate 52817863534; Windows 52817863572 was cancelled. Exact 2ab18bb38e22ebfd336e4f95f22ced10233ee871 passed all seven triggered workflows, including Windows 52818991501 (92/92). The intervening diffs leave renderer, RHI, shader, display tests and software graphics workflow unchanged, so the original 10/10 WARP qualification remains applicable to the corrected source. This qualifies the scoped implementation and integrity correction, not an all-green first run or adoption by BLACK-NEURO.
