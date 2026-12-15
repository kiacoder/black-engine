# Visual repair V4 — GI, atmospheric sun, lit glass reflections, foliage
Date: 2026-12-02. Native Vulkan experimental capture only; not a production promotion.

## Implemented
- Reuse the authored Station 04 v63 validated tight.field (GIW5, 4,841,246 words, 105 probes), probe visibility certificates and cached BVH segment consumer. Standalone binding 13; exact authored manifest path restriction and field structure validation. No dynamic scene invalidation/hash qualification.
- Real six-direction atmospheric diffuse irradiance from existing CPU atmosphere evaluator, using original authored sun. East-facade outdoor classification x=9.75 with 0.2m transition is fixture-specific, not general sky visibility. Indoor light comes from the field, not a constant ambient term.
- Existing atmospheric surface sun attenuation at 40m: RGB 0.87937/0.712557/0.514179. No second attenuation of baked GI or sky diffuse.
- Half-resolution planar reflected geometry receives same GI field, sun/point shadow atlas sampling and authored emissive textures. Retain prior direct-only mode when GI off. Existing single-plane thin-glass limitations remain.
- Native filmic SDR output with existing spatial AA, exposure 0.18 (CPU previews at 0.18/0.28/0.4 inspected). No temporal AA claim.
- Explicit Station conifer atlas leaf tag: first 3/8 bark preserved, remaining 5/8 foliage; grass tagged separately. Only specified double-sided asset paths/atlas dimensions. Emission alpha carries leaf coefficient while RGB unchanged. Bounded 0.25 thin-leaf direct-sun reflection/transmission mix and sky normal-side mix. Approximate, not measured leaf optical parameters or translucent shadow transport.

## Render / inspect / revise evidence
Five native 80-frame runs inspected in sequence: 720p_gi_on, 720p_gi_lit_filmic, 720p_gi_atmosphere, 720p_gi_foliage, 1080p_gi_foliage.
Root: artifacts/renderer_visual_repair_v1. Final PNG: 1080p_gi_foliage/filmic.png.
- GI versus 720p_glass_planar: exact geometry, shadow maps, visibility and emission RGB; near-black linear luminance <0.001 across complete frame 120351 -> 2982 (includes background). Fixed left/right window and corner sample near-black fractions 27.74%/56.81%/68.37% -> 0%.
- Lit planar before attenuation: opaque HDR byte-identical to first GI capture. Reflected image finite/nonnegative; max 4.1952386.
- Foliage versus 720p_gi_atmosphere: all 10086 tagged pixels changed; zero nonleaf changes above 1e-5 absolute. Max scaled nonleaf error 3.549e-6. Leaf median luminance 0.03496155 -> 0.06493978 (+85.75%). Geometry/shadows/camera/emission RGB exact.
- Final 1080p: 22595 tagged leaf pixels, 121111 visible glass pixels changed, zero unambiguous changes outside visible glass, 119783 reflection-effect pixels. All HDR finite. Native capture passed; verifier first invoked with default 720p accidentally, rerun with --resolution 1080p passed. No rerender needed.
- Reusable tools/verify_scene_gi_visual.py and tools/verify_scene_glass.py; evidence JSON written beside captures.
- Release build and all 15 focused CTests passed; git diff --check passed (line-ending warnings only). Not a full suite run. Peak sampled temperature across this iteration 79.41C; final 55.42C idle; no thermal cutoff. GPU start <=70C, abort >=83C.

## Performance / remaining visual gate
Final medians (720p / 1080p milliseconds): geometry 1.349/1.587, main GI resolve 6.369/10.616, planar 6.758/6.800, glass resolve .092/.257, display .055/.190. 1080p main+planar alone 17.416 ms; 120 FPS budget 8.333 ms. No full-frame FPS claim; diagnostic capture also renders a separate forward reference.
Image inspection: black room corner and grayscale exterior substantially repaired, foliage greener, windows clearer. Still rejected as final visual milestone: ceiling hotspot, uneven right wall/ceiling illumination, flat materials, distant foliage aliasing, incomplete sky background (black uncovered reflected regions), residual outdoor shadow artifacts, no proper environment specular/refraction/multi-plane/layer transport. Baked GI field limited to existing local probe bounds. No production integration.
Next priority: inspect light fixture geometry/photometry and probe coverage for dark right corner; general sky visibility and environment specular; improve receiver shadow bias and foliage coverage; split GI into independent reduced-resolution/cacheable pass and optimize reflected shading without regressions. Re-render and inspect after each change. No commit/push performed.
