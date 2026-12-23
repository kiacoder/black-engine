# Scene interchange Batch 25 — native Alembic bounded archive-local instancing

2026-12-23 | Native Alembic 1.8.13 Ogawa C++ adapter, expanded triangle-cache profile.

## Implementation

Raw AbcCoreAbstract ObjectReader hierarchy is indexed before SDK instance resolution. Physical aliases must be leaf placeholders with valid instance metadata and one typed, static .instanceSource property. Target is same-archive existing non-alias, non-root and non-face-set. Expand the graph with distinct use-site logical paths, active source-ancestor cycle detection, unique paths, and separate physical and expanded limits (8,192 objects, 128 depth, 1,024-name/4,096-path bounds). Every expanded occurrence charges the existing per-array and aggregate geometry, part, face-set, sample and polygon-work limits. Invalid/missing/alias-to-alias/cyclic/over-expanding cases fail transactionally before publication. No filesystem/network target is accepted; the strict worker is still required for hostile-source isolation.

The sample traversal now uses expanded hierarchy parent transforms and visibility rather than the prototype's enclosing world transform. Shared authored mesh positions, normals, UVs, per-property clocks and topology are interpreted at the use site, including nonuniform negative scale and winding. Stable distinct part names and face-set partitions retained; original source remains visible according to its own hierarchy. No native hardware instance deduplication: existing triangle BGCache wire contains flattened world-space samples. No new runtime or wire dependency.

## Reproducible tests and exact CPU cross-platform evidence

Original SDK-generated fixture tests/assets/interchange_alembic/instance_sdk.abc, 4,226 bytes, SHA256 ca7a4ec35bc842a55bd5da1acc79659e43a47fba0636527e1f265baf75c65bee. Regenerate with alembic_import_tests --emit-instance-fixture <new-path>. Actual SDK test checks high-level alias target and source sample, computes analytic expected world points/UV/normal/winding/part paths, rejects SDK-authored missing-target, cyclic and expanding DAG cases. All previous plus new native tests pass MSVC and GCC on Windows / WSL. Clean, private source copy used for public CLI cook; input removed before eager and range-streamed playback, independent decoder compares every cooked triangle name, position, normal, UV and index.

```text
ctest --test-dir <alembic-enabled-build> -R '^alembic_import$' --output-on-failure
python tests/alembic_instance_cache_test.py --cli <actual-native-cli> --source tests/assets/interchange_alembic/instance_sdk.abc
# Append --strict on qualified non-root Linux for mandatory isolated conversion.
```

Windows trusted CLI and mandatory strict WSL cook produce byte-identical 1,635-byte native cache SHA256 7f2913723730d519080f0aa639333d8c295b39365d2a9032c17a90aa75ce15d7. Authored seconds 1,2; 4→3 distinct visible parts; 12→9 vertices, 4→3 triangles; position hashes 9142985961072838357 and 9879567326947736386. All decoded positions/normals/UVs/winding/paths exact for fixture. Two stream range reads; 895-byte largest frame. Prior 15-case malformed-source corpus still 14 refusals+1 valid mutation per OS; original native visibility cache digest unchanged (8922bbb6694cbe8b7f9939121976f21e0828c22f1323aa181076367e5dc1d801). Source-free play exact on both platforms.

## Actual Windows GPU preview

Two native source-free geometry cache preview runs --stream --verify --verify-all --expect-motion, Vulkan and Direct3D12, both exit 0. Distinct two-frame images; corresponding image hashes exact across backends (13847883931784600185, 1622433014277130268). Four then three parts, five then four lit draws, range bytes 1,571 in two reads, peak frame 895 bytes. Proof is the existing scene renderer, not an SDK preview. ![Actual streamed render comparison](https://github.com/kiacoder/black-engine/blob/main/docs/media/alembic-instance-batch25.png)

[Machine-readable proof](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch25-results.json).

## Open limitations

The profile remains Ogawa same-archive acyclic mesh hierarchy expansion. Points, Curves, SubD, camera, authorable material graphs, HDF5, arbitrary attributes, external and alias-to-alias targets remain addressed by refusal, not approximation. Flattened native draw parts are not editable source graph instances. Strict Windows, physical Linux GPU, hostile-file fuzzing, asynchronous streaming/cooking and complete release qualification remain open. BAP-F006 stays unchecked. Batch 24 and Batch 25 together advance the trusted production profiles; Batch 26 targets isolation/editor/performance and Batch 27 final clean-machine release qualification, subject to evidence.
