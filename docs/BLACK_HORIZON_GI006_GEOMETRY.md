# GI006 J - v0.97 bounded dynamic geometry

Opt-in nativeGiLiveDynamicGeometryV1 requires moving-light snapshot. Existing initial snapshot is verified against fresh extraction and exact packed geometry/materials before dynamic use. Hardcoded trusted region [-2,30,-6]..[13,39,8]; transforms of non-chart meshes only. Reject scene identity/structure/mesh changes and moves of entities with chart materials. No skinning or moving receiver-chart remap. RebuildGiGeometryV1 uses existing extractor and owning BVH, preserves original light slot and lobe query records verbatim. Replacement only between jobs after fences drain; new geometry/material buffers created before retiring previous ones; reset cached receiver visibility and force revision even without light edits. Track installed/published geometry generations. Continue using last validated table during builds. Full rebuild is synchronous CPU work, not realtime-qualified.

Release initial manifest/oracle/scene targets built, focused6/6. CPU rebuild tests exact against initial pack; changed geometry; invalid template and capacity failures transactional. Six native 88-frame tracks (528 frames): H fast, I uncached, J 24 transform edits. Both APIs final images exact H/I/J. H publication 17 intervals vs I38; J 3 publications, final settle30 intervals after edit. Single-edit off-camera crates leave direct image unchanged, GI changes 34582 VK /34496 DX visible pixels, max 8 RGB8 codes; reduced VK comparison visually inspected. Continuous final vs last-edit indirect difference 32277 VK/32233 DX. First capture verification initially incorrectly required direct raster change; corrected test, retained raw/log in original v97_gi_geometry directory. Verified artifacts cinematics/v97_gi_geometry_verified.

## Baseline synchronous rebuild benchmarks (720p, 128 measured per mode)
|API|Mode|Latency after final edit|GPU build median/p95/max ms|CPU build max ms|CPU build over8.33ms|
|---|---|---:|---|---:|---:|
|VK|H|19|9.352/9.617/22.723|522.076|10/19|
|VK|J|34|4.577/9.834/14.380|576.977|26/55|
|DX|H|19|5.063/5.167/16.805|608.470|2/19|
|DX|J|34|4.676/9.283/16.963|641.749|25/55|

Four runs/512 measured frames; large CPU rebuild spikes and GPU visibility rebuild spikes. Do not promote. Artifacts analysis/v97_gi_geometry_bench. These figures predate the combined-motion status-drain change below.

## Additional foundations
GiBvhV1::Refit transactional O(N) topology-preserving bottom-up AABB refit, quality threshold against original surface-area cost; reject invalid geometry, size changes, excessive growth, caller falls back to fresh build. 12 motion steps/4800 CPU nearest-hit comparisons vs freshly built trees, max cost ratio 1.05143, zero errors. Not wired to renderer yet. Existing 24k and 4k ray oracle tests also pass. Split PollCompleted from Prepare so a new geometry snapshot can install between continuously coalesced light jobs; combined modes K/L (continuous combined vs uncached single final) added, final validation pending at this checkpoint. Next cache per-entity static geometry/materials and incremental BVH/refit, worker snapshot design and bounded GPU mask refresh; benchmark CPU and GPU separately. Multi-bounce/full-scene still outstanding. No commit/push.

Combined-motion follow-up: updated Release build and focused CTest6/6 passed. Vulkan K/L final raster exactly equal; continuous K 24 concurrent edits, three publications, settle28 intervals. DX K continuous passed with same publication/settle, L comparison pending at time of this note. Artifacts cinematics/v97_gi_combined.
