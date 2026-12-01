# Black Horizon v29-v30: Station 04 operations environment

Two separate additive scene versions: v61_operations and v62_operations_detail. Original v59 geometry, lights, furniture, assets and renderer configurations preserved. The fictional alpine research station has a mission board, maintenance shelving, four labeled cases, sensor containers, mobile diagnostic trolley, radio, manuals, three capped bottles, layered notebooks and two indoor plants. V62 adds horizontal caster axles and hubs, fork brackets, leaf vein textures, refined planter geometry, equipment labels and a diagnostic display. Telemetry and shift schedules are static fictional artwork, not live systems.

Final asset batches: 13; 14,776 new triangles; total 2,635,790 triangles; 151 scene entities. Two independent GI bakes, original light records and probe positions checked, zero degenerate triangles in both geometry exports. V62 local BVH retains 146,860 triangles. Final field with reflection colors and tight cache: 19,382,600 bytes. Two sampled 40,000-ray triangle oracles found no missing blocking leaves. Release builds and native 1080p wide and three close-up captures passed for both variants. Close-ups inspected. No formal full-scene collision or navigation audit, no dynamic geometry or DX12 validation.

## Paired 720p GPU timings, tight GI cache + local reflections

| Scene | Pair | Original median ms | New median ms | Delta ms |
|---|---:|---:|---:|---:|
| v61 | 1 | 21.342 | 25.083 | 3.741 |
| v61 | 2 | 21.642 | 25.237 | 3.595 |
| v62 | 1 | 21.364 | 26.309 | 4.945 |
| v62 | 2 | 21.662 | 26.079 | 4.417 |

384 measured GPU frames in total. The asset increase is modest in triangle count but the new scene raises lighting/visibility workload; v62 is slower than baseline. These scene-level benchmarks do not isolate the individual causes. Keep separate as an optional showcase. Visual limitations: flat existing room architecture, simplified procedural equipment and leaves, some small labels too small to read at wide view, hard lighting boundaries remain. Future work: higher quality surfaces, believable wear, further room furnishing and performance profiling. No commit/push.

Final captures: cinematics/gi_quality_v30_operations_detail/1080p.png and before_after.png; cinematics/gi_quality_v30_operations_views/view_0.png through view_2.png. Comparison uses the historical v19 original room reflection capture and v30 final, not a controlled identical-binary A/B.
