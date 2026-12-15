# Renderer foundations v5.1: bounded deferred light-list CPU contract

Date: 2026-12-02. Local development on e76aefc. No production renderer or V4 shader changes.

## Implementation

- Added engine/deferred_light_lists_v1.h, a packed uint32 CSR light-list contract (BDL1) reusing the existing conservative BEP012 cluster builder, rather than duplicating the algorithm. View-space +Z forward; normalized equally spaced XY cells and logarithmic depth slices, not V4's fixed 32-pixel edge tiles.
- Supports up to 4096 original local lights and 262144 cells. Packed word budget is configurable, capped at 8,388,608 words (32 MiB); intermediate builder allocations are additional. Invalid input leaves previous table untouched. A budget failure yields a 10-word explicit all-light fallback, not silently truncated lists. Out-of-domain lookup also requests all-light evaluation.
- Header words: magic, mode (0 indexed / 1 all-light), original light count, X/Y/Z counts, CSR offset section absolute word base, index section absolute word base, index count, packed word count. Indexed mode stores X, Y, Z edge floats as bit patterns followed by relative CSR offsets and ascending original light IDs. Fallback mode has zero section bases/index count and length 10.
- Float edge conversion uses conservative radius padding before CPU assignment; original light positions/radii are retained externally for exact shading. Table must be generated from and paired with the same trusted view-space light snapshot; arbitrary untrusted table authentication is outside this contract. Invalid header/selected span checks request all-light fallback. No GPU decoder, native upload, world-to-view camera precision contract or shader integration yet.

## Release evidence

Native MSVC Release CPU executable; CTest 3/3 passed (black_deferred_light_lists, black_horizon_clustered_lighting, black_scene_light_tiles). Final test: 4 synthetic moving-light frames, 2048 lights, 40x23x24 cells, 32000 receiver points; 65,536,000 sphere-membership checks, 117,746 contributing pairs, zero omissions. 320,644 selected candidates (0.4893% of all-light visits), 512 exact scalar BRDF accumulation comparisons, deterministic byte-identical rebuilds. 4096-light indexed case verifies ID4095; dense 4096-light capacity failures explicitly select all lights; invalid inputs, empty lists and out-of-domain fallback passed.

Final packed table 257050 words (1,028,200 bytes); mean build time 1.61472 ms across four synthetic frames (first run 1.80048 ms). Not a GPU or end-to-end benchmark, not a representative performance guarantee. MSBuild emitted existing MSB8029 temporary-directory warning. No new GPU screenshots because no visual execution path changed. No full repository suite or cross-backend qualification.

## Next

V5.2: bind trusted packed table plus scalable original light buffer in native Vulkan resolve; exact camera world-to-view mapping and depth reconstruction oracle; compare all-light vs indexed resolve for sparse/dense moving-camera workloads, include explicit forced fallback and edge cases. Then compare GPU axis assignment/CSR generation, memory, upload cost, repeated timings, and D3D12 parity. Keep RHI-1/2 and SHD-10 open. Preserve V4 and existing production path.
