# Sensei environment workflow: source audit and Black Engine transfer plan

Research date: 2026-12-23. Status: **source research, not a feature-completion or end-to-end benchmark claim**.

## Provenance and boundaries

- Upstream: [UnrealSensei/sensei-environment-workflow](https://github.com/UnrealSensei/sensei-environment-workflow), [pinned source tree](https://github.com/UnrealSensei/sensei-environment-workflow/tree/612009b5d1af768343bd15bdbdbe33f24f23d8ce), commit `612009b5d1af768343bd15bdbdbe33f24f23d8ce`.
- Local read-only source snapshot on THINKCOCO: 128 tracked files, 27 Markdown and 55 Python files. Inventoried Python definitions via AST, reviewed pipeline/settings/lessons and selected gate implementation bodies. This supplements the 1,766 video captions and [measured MCP/Marso benchmark](BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).
- Upstream is MIT-licensed; dependencies, models, providers and generated assets have their own licensing and trust boundaries. No installer, external provider, add-on bootstrap, Unreal export or end-to-end scene build was executed in this audit. No user files or existing instructions were overwritten. Upstream claims about results/cost are author-reported, not Black Engine measurements.
- The important distinction: Blender Lab MCP and Ahuja MCP are control interfaces; Sensei is an agent-driven production workflow; Marso is a set of specialist skills plus optional external services. They are complementary, not three equivalent transports.

## Workflow architecture and Black Engine translation

Source: [pipeline](https://github.com/UnrealSensei/sensei-environment-workflow/blob/612009b5d1af768343bd15bdbdbe33f24f23d8ce/sensei/pipeline/PIPELINE.md), [settings](https://github.com/UnrealSensei/sensei-environment-workflow/blob/612009b5d1af768343bd15bdbdbe33f24f23d8ce/sensei/pipeline/settings.md), [lessons](https://github.com/UnrealSensei/sensei-environment-workflow/blob/612009b5d1af768343bd15bdbdbe33f24f23d8ce/sensei/pipeline/lessons.md).

| Upstream phase | Black Engine proposed durable representation | Required evidence |
|---|---|---|
| Reference/brief | Immutable reference ID, rights/provenance, dimensions, desired completeness, style, target device profiles | Reference digest and decision log; distinguish observed from inferred |
| Adopt existing scene | Import existing objects/cameras/materials into a staging scene and inventory unknowns | Stable IDs, source hash, no destructive replacement |
| Camera and greybox | Meter-scale layout, explicit coordinate conventions; camera intrinsics/extrinsics/film fit | Camera-aligned overlay, scale figure, projected bounds |
| Decomposition/proxy | Asset manifest with class, target size, count, material, route, dependencies, unique/repeated placement | Every visible asset has an ID; proxies match footprints; unknown surfaces tagged |
| Pilot | One representative hard-surface, organic or material test before expensive batch | Image comparison, topology, texture, timing, memory and estimated cost |
| Asset authoring | Parametric mesh operations for deterministic shapes, optional generation adapter for complex props, reusable catalog | Editable asset source, original generated mesh preserved; licensed and bounded |
| Material production | Material graph, typed texture roles, color space and sampler/UV transforms, source preservation | Texture-channel tests, UV audit, PBR reference render |
| Kit assembly/dressing | Typed sockets, snap frames, shared meshes plus per-instance variation, placement graph | Contact and collision tests; editable hierarchy; no duplicate source mesh |
| Extend coverage | Explicitly label views/surfaces not established by original photograph | Alternate angles; plausible rather than falsely exact reconstruction |
| Light and compare | Native lighting, environment, exposure, grade and fixed comparison cameras | HDR/SDR images, object groups, native-resolution details |
| Engine finalization | Native scene registry/cooked assets; incremental sync and preserved human edits | Import/reimport, undo/save/reopen, CPU/GPU parity, Windows/Linux, actual playable fixture |

A scene workflow is not an engine architecture by itself. Retain the native interchange roadmap and use the new workflow for the future editor/AI Creator layer above importer, renderer, physics, animation and asset registry. Never make mandatory cloud generation a dependency of runtime playback.

## Design rules worth implementing

### 1. Scope locks and transactional scenes
The upstream locks reference, camera, composition, individual assets, materials, dressing and lighting at checkpoints. Translate to stable UUID/component-revision hashes, explicit requested edit scope, preflight diff, staged transaction and undo/redo. Run a render using the same camera and compare unrelated transforms/properties against the approved checkpoint. Allow expected shadow changes only with an explicit recorded reason. If a lamp change modifies its material or the camera, report it as an unexpected dependency change; do not silently compensate on another locked entity. Routine reversible work can continue without repetitive approvals; user-directed scope and permission boundaries remain binding.

### 2. Compare geometry AND appearance
The upstream `object_compare.py` creates flat object masks and compares eroded pixel regions in reference and render. Implementation uses a Euclidean Lab mean difference, plus lightness percentiles (10/50/90), chroma and circular hue. Its thresholds are advisory (`differs`: mean difference >10, lightness percentile difference >15, or chroma difference >10; intermediate flags at 5/8/5). This is not a calibrated perceptual guarantee, particularly when silhouettes, occlusion, perspective or masks are misaligned. For Black Engine: use integer object ID render targets plus deterministic camera, fixed tone mapper, same resolution, mask coverage and IoU, compare linear/HDR as well as output encoded pixels; report silhouette mismatch separately from material/lighting. Compare each object at native resolution, close-up and low-angle, plus whole scene. Never accept a numeric PASS that human inspection or geometry invalidates. Use an identical camera across backend comparisons.

### 3. Geometry, placement, material and kit acceptance
Source implementation inventory: `audit_normals.py` checks facing/topology; `coplanar_check.py` checks overlapping planes and disconnected mesh islands; `validate_placement.py` uses evaluated geometry, AABB prefilter, BVH intersections and support rays; `material_class_check.py` examines shader categories and image roles; `uv_islands.py` handles atlas overlaps; `kit_check.py` checks roots, scales, names and connector contracts.
- Upstream support sample defaults: 10 mm floating tolerance, 5 mm contact tolerance, eight rays per unit. Their intersection depth is an estimate based on bounding extents, not a minimum translation vector. Surface-only BVH overlap can miss full containment; one valid support sample can hide an unstable pose. Use explicit collision categories, containment, signed gap/penetration, support fraction, scene-scale tolerances and dynamic settling where appropriate. Test deliberate floating, embedded and coplanar furniture.
- Never count zero inspected expected objects as success. Return checked IDs, skipped IDs/reasons and expected denominator, not only a Boolean. Distinguish intended overlapping decals, glass/foliage cards, shared boundaries and terrain planting from invalid penetration. Require review of exemptions; no unrestricted automatic repair.
- Source UV and normal scripts distinguish asset classes and generated models. Preserve originals; validate topology, winding, finite attributes, bounds, duplicate faces, zero-area triangles, tangent handedness, texture role and mip seams. UV overlaps may be intentional on tileable surfaces but not unique baked atlases.
- Kit contracts need deterministic unit-scale rigid attachment frames, handedness, symmetry/variants, snap tolerances, connection occupancy, socket compatibility and collision clearance. Support fixture: wall corner, door frame, modular panels and a chair, independent editable assets and shared render instances.
- For large generated assets, budget triangles, VRAM and runtime draw cost by actual device and camera. Author's size thresholds (0.5 m and 1.5 m) and texture tiers (4K/2K/1K) are artistic starting points, not universal engine limits. Retain original texture bytes; generate explicit platform variants, mips and compression. Do not copy upstream's Unreal/Nanite dependence as if Black Engine already has equivalent virtual geometry.

### 4. Authoring route, texture and lighting lessons
- Model precise manufactured shapes using dimensions, separated functional pieces and bevels. Route organic/high-detail props through optional generation or manual/parametric fallback; benchmark the route before committing a whole scene. Never substitute a painted seam for a functional moving part. Preserve source/working model side by side; no blanket mesh reduction on UV-mapped originals.
- Repetition: create one asset master, then instance with carefully constrained orientation, dirt and color variation; seeds/rebuild order recorded. Avoid repeated highly distinctive patterns in material tiles. Match tile scale to meters, not random UV scale. Use independent base color, roughness, metallic, normals, emissive/opacity where appropriate, and correct color spaces.
- Diagnose global hue/exposure errors at lighting/color management rather than retinting every material. Compare shadow placement and tonal range, not simply average color. Separate atmosphere from distant material color. Review unlit material, neutral studio, final lighting and hidden/underside views (especially generated paint).
- A single source photograph cannot show the unseen backs of props, room exits or building interiors. Model missing evidence as design choices and validate them from first-person/gameplay and alternate inspection views.
- For Stayborough's future room-building workflow, preserve bed/walls and layout during a desk edit; test wall clipping and usable movement clearance. For Horizon, preserve approved clouds, camera and sunlight while editing geometry. These are future applications, not changes to either project today.

### 5. Reliable execution and review economics
Upstream `review_ledger.py` compares the best historic error with best recent error across an iteration window. Default 5%/3. It detects plateaus instead of unbounded fixes, and records direction reversals. In source, values use Python floating point and the stopping predicate is strict less-than; a zero baseline with zero gain does not trigger a relative plateau, and nonfinite values need validation. This is a static observation, not an upstream bug reproduction. Black Engine should require finite nonnegative metrics, stable metric/camera version, explicit success target, no-improvement floor and hard iteration/time/resource caps. Preserve best accepted state; revert regressions. Independent critic scores do not override evidence or user preferences.
- Upstream `render_queue.py` uses exclusive lockfile creation with PID/label/time and stale-owner recovery. A process could see the newly created file before its JSON write, treat it as stale and unlink it; release also unlinks without matching an ownership token. This is a source-level race candidate, not an observed race test. Prefer platform-native exclusive locks or leases with owner token and atomic state publication; bound waiting and test crash/recovery and multi-process contention.
- Upstream `check_state.py` enforces a brief current state block (3 KB default in workflow) and matching latest Blender filename. Black Engine: durable journal and short generated status with source revision, pending review, asset hashes, test receipts, explicit incomplete items. Never rely on a filename alone as proof of freshness.
- Separate a worker crash from a successful return: require fresh per-job IDs, expected artifact checksums, explicit completion markers, exit status, timeout and atomic publishing. The author reports cases where old result files or Blender script failures looked like passes. Do not reuse stale screenshots or cooked files.
- Keep provider-specific account/credits, network upload permission, cancellation, timeout, retries and budgets explicit. Offline mode must work without account tokens; fallback path must be tested rather than asserted. The upstream no-Marso, no-generation and whole kit-first routes are themselves labeled untested in settings.
- Installer is not necessary to use this research. It can write agent configuration/ignore/LFS files. Do not install its agent instructions into Black Engine wholesale; adapt reviewed ideas into our own contracts with versioned permission boundaries.

## Proposed Black Engine AI Creator qualification backlog

| Milestone | Target | Minimum verification |
|---|---|---|
| W1 | Manifest, immutable refs, scoped transaction, deterministic IDs | Roundtrip and undo/reopen; reject dangling/duplicate IDs, nonfinite values and invalid paths |
| W2 | Native parametric mesh/kit authoring and sockets | Hard-surface fixture; connector mismatch refusal; CPU/GPU render parity |
| W3 | Object-mask comparison and visual QA | Same-camera reference pair, intentional geometry/color defect, zero-sample and stale-receipt rejection |
| W4 | PBR and texture preparation | Asymmetric atlas, color-space tests, tiling/seams, hidden surface view, signed source ownership |
| W5 | Scene authoring and incremental import | Actual .blend/.glb or USD fixture, preserved human edits, master instances and source-free runtime |
| W6 | Offline and optional providers | No account local run, explicit per-job scope/budget, canceled or failed network job never mutates approved asset |
| W7 | Playable environment benchmark | Multiple camera angles, walkable area, interaction, collisions, CPU/GPU routes, real Windows and Linux execution; benchmark separate from aesthetic review |

Future benchmark protocol: compare official Lab and community MCP on identical scene tasks, not just tool-list length; compare Sensei's orchestration against equivalent native Creator workflow with the same input image and constraints. Log pinned version, hardware, provider/model, tool calls, time, triangles, UV quality, cost (if explicitly authorized), coverage and failed attempts. Compare scene images before/after, verify editability and runtime behavior; judge generalization with at least two reference classes. Include Marso when available as separate assistive-service tier, never conflate offline helpers with paid generative model quality. Report hardware/software coverage, missing gates and residual limitations explicitly.

## Next action
Keep these principles as a design reference and future benchmark acceptance checklist. Resume current USD/Blender/Alembic production qualification independently; research does not close its outstanding gates. No changes were made to engine runtime or game files for this audit.

## What can be reproduced locally?

The pinned workflow review describes a source snapshot. It does not time the workflow. The [four-session benchmark](../../docs/media/blender-mcp-dual-benchmark-results.json) measures separate Blender control sessions. Compare query samples by operation and session. The pinned source tree could not be independently retrieved during the follow-up review, so the file counts remain attributed to the original inventory.
