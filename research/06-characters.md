# Black Engine Research 06 — Character Animation: Skeletons, Skinning and the VTuber Problem

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

**Research date:** 2026-11-07  
**Target:** Black Engine character/VTuber pipeline; reference tier GTX 1650-class, 4 GB VRAM, Windows laptop. The mascot is a ~120 cm robot with a stylized face, hard armor and **seven signature quills**.  
**Scope:** Research only. No implementation or target-hardware benchmark was performed.

## Evidence and timing rules

A 60 fps frame is **16.67 ms for the whole application**: animation graph, pose search, IK, skinning, webcam capture/landmarks, face retarget, audio lip sync, quill motion, rendering and streaming compete for CPU/GPU/memory. A paper’s isolated deformation/ML pass is not an end-to-end stream benchmark. Every number below retains its source’s hardware and method; source snippets or vendor “real time” labels are not substituted for missing timings. Claims with unavailable primary measurements are explicitly **unverified**.

**Executive read:** LBS remains the practical baseline; DQS is a cheap quality branch for curved joints. Two-bone IK and constrained chain IK are better first tools than full-body nonlinear systems for the mascot’s hands, feet, head and quills. Motion matching is proven in commercial production; learned motion matching has compelling memory compression but no published target inference timing in the cited Ubisoft summary. MediaPipe supplies a CPU-capable model family with 478 landmarks / 52 expression scores, while NVIDIA Audio2Face requires CUDA/TensorRT and MetaHuman’s recommended workstation tier is far above the GTX 1650. For a VTuber, the strongest opening is an **end-to-end CPU-first tracking/viseme/control bus**, plus a tiny seven-quill secondary solver, not a custom neural facial renderer.

---

# 1. SKELETON / SKINNING STATE OF THE ART

## 1.1 Linear blend skinning (LBS)

**Proven.** LBS applies each vertex’s weighted bone-transform blend. It is simple, naturally fits GPU vertex processing and is widely used. Because a weighted sum of rigid transforms is generally not itself rigid, bending/twisting can produce elbow/shoulder collapse, volume loss and “candy-wrapper” twisting. These are structural artifacts, not a GPU precision bug. [Kavan et al. (2007)](https://users.cs.utah.edu/~ladislav/kavan07skinning/kavan07skinning.pdf) gives the mathematical comparison.

**GPU cost shape, not a universal ms claim:** cost scales with visible skinned vertices × influences × passes/instances plus transform-palette and vertex-memory traffic. Epic documents that its skeletal-mesh renderer clamps influences to **4/8 by default**, depending on target configuration, and can split sections when bone palette/index constraints require it. “Maximum GPU bones” is therefore not a universal constant; it depends on platform, sectioning, index width and shader path. [Epic Skeletal Mesh rendering paths](https://dev.epicgames.com/documentation/unreal-engine/skeletal-mesh-rendering-paths-in-unreal-engine).

**Abandoned/narrowed.** LBS is not abandoned; it remains the efficient baseline and many artifacts are handled by weights, corrective shapes or alternate skinning in only the troublesome areas.

**Open gap.** Benchmark the real mascot mesh—existing model memory says roughly 35K triangles—at 4 vs 8 influences, the actual bone/section palette and 1/2/4 characters. Measure complete frame, not only a vertex kernel.

## 1.2 Dual-quaternion skinning (DQS)

**Proven, quantitative, dated hardware.** [Kavan, Collins, Žára and O’Sullivan (2007)](https://users.cs.utah.edu/~ladislav/kavan07skinning/kavan07skinning.pdf) blend rigid transforms as dual quaternions and normalize. This avoids the LBS collapse while preserving ordinary weighted skeletal rigs. It uses **8 floats per joint transform** (two quaternions) rather than 12 for a 3×4 matrix. The authors’ benchmark used a **3.4 GHz Pentium 4 / GeForce 6600 GT** and a **5002-vertex, 9253-triangle, 54-joint** character. GPU skinning time is **0.32 ms LBS vs 0.39 ms DQS**; on CPU it is **3.67 ms vs 4.60 ms**. DQS is a modest overhead over LBS, and over twice as fast as their log-matrix/spherical alternatives. This is a 2007 test, not a GTX 1650 projection.

**Limits.** DQS represents rigid rotation/translation, not general bone scale/shear. It does not automatically generate muscle bulges, contact deformation or physically based secondary motion.

**Abandoned/narrowed.** DQS has not displaced LBS universally; its quality advantage is most useful at high-rotation joints and its limitations leave artist-directed corrective shapes valuable.

**Open gap.** Optional DQS on the mascot’s neck, face/jaw support and curved quill roots, retaining LBS for rigid armor. Test matched deformation, memory, total render cost and exported rig compatibility.

## 1.3 Implicit skinning, optimized centers of rotation and velocity skinning

### Implicit skinning

[Vaillant et al., SIGGRAPH 2013](https://dl.acm.org/doi/10.1145/2461912.2461960) propose a geometric post-process based on implicit fields/contact to reduce joint collapse, self-penetration and improve bulging. It enriches ordinary skinning but adds field construction/evaluation and surface projection. The primary source page was inaccessible here; an exact, hardware-specific mesh size/frame rate was **not verified**. Search snippets claiming particular vertex counts/fps are excluded.

**Narrowed.** A specialized corrective skinning research method, not evidence of a general-purpose, zero-cost rigless engine. It is most plausible for a few highly visible deformation regions.

**Open gap.** Compare localized implicit correction against DQS + authored correctives on a curved mascot shoulder/neck region. GTX 1650 cost is **unverified**.

### Optimized centers of rotation

Disney Research’s [Real-time Skeletal Skinning with Optimized Centers of Rotation](https://studios.disneyresearch.com/2016/07/11/real-time-skeletal-skinning-with-optimized-centers-of-rotation/) addresses LBS collapse through optimized rotation centers. The primary source excerpt available here did not provide a verified timing/hardware table or confirm use in a named shipped game. Treat GPU cost and commercial deployment as **unverified**. It introduces precomputed/optimized data rather than eliminating the deformation problem.

### Velocity skinning — directly relevant to seven quills

**Proven.** [Rohmer et al. (Eurographics 2021)](https://arxiv.org/abs/2104.04934) add artist-weighted displacement from linear/angular bone velocities on top of standard skinning. It supplies squash, drag and floppy secondary effects in a single-pass GPU vertex shader, with a CPU reference implementation. Their benchmark is a **Quadro P3200 laptop GPU and 2.6 GHz Intel Core i7**:

| Scene | LBS time | Velocity-skinning time | Extra memory |
|---|---:|---:|---:|
| 150K triangles | 3.9 ms | 8.0 ms | 13 MB → 21 MB |
| 500K triangles | 6.6 ms | 13.9 ms | 22 MB → 35 MB |
| 1.5M triangles | 18.7 ms | 34.8 ms | 64 MB → 106 MB |
| 4,000 instances × 3.2K vertices / 5.8K triangles, seven moving bones | 17.2 ms | 39.0 ms | 1.7 MB → 2.4 MB |

Authors report averages with min/max within about 0.5 ms. These are full example scene render/deformation numbers on that laptop GPU, not GTX 1650.

**Limits.** It is a stylization approximation, not physical simulation or contact-aware dynamics. Summing large opposing bone-velocity effects can create artifacts/self-intersection. It cannot propagate endpoint motion backward through the skeleton or solve IK. The seven-bone cow case shows that applying it to thousands of instances is expensive; it is a warning not to apply it to every vertex by default.

**Opening.** Try velocity-skin only on the mascot’s seven quills/ears or a few flexible facial regions, not the hard-shell body. Test one avatar on GTX 1650 with live camera, face, render and stream workloads.

---

# 2. REAL-TIME IK AND MOTION MATCHING

## 2.1 FABRIK, two-bone IK and full-body IK

**FABRIK proven.** Aristidou and Lasenby’s [2011 paper](https://www.andreasaristidou.com/publications/papers/FABRIK.pdf) solves chains through forward/backward point reaching rather than Jacobian matrices. The paper’s headline relative comparisons include approximately **10× faster than CCD** and **1000× faster than Jacobian** in its tests; hardware, chain/test configuration and exact game-character timings are not verified from the accessible primary excerpt. These relative results must not be read as a universal speed ratio.

**Shipped engine controls.** Epic’s [FABRIK Control Rig node](https://dev.epicgames.com/documentation/unreal-engine/node-reference/ControlRig/BasicFABRIK) solves an N-bone chain with a single effector and documents 4–16 iterations as common (default maximum 10 in the documented rig unit). More iterations and child-transform propagation cost more. Epic’s [Two Bone IK node](https://dev.epicgames.com/documentation/unreal-engine/node-reference/ControlRig/BasicIKPositions) solves a 2-link chain from root, pole vector and end target, with optional stretch. This is a robust, low-dimensional choice for robot arm reach, head look/aim and foot placement.

Epic’s [Full Body IK](https://dev.epicgames.com/documentation/unreal-engine/control-rig-full-body-ik-in-unreal-engine) is a position-based solver for multiple effectors/chains and per-bone constraints. Documentation says CPU cost rises with iteration count; stiffness, limits and mass multipliers can slow convergence. Its documented intent is procedural correction (ground alignment/reaching), not mandatory replacement of authored animation. No per-character measured ms benchmark was found.

**Abandoned/narrowed.** A single-chain FABRIK or two-bone solve is not a full-body solver. Multi-effector full-body IK can conflict across feet, hands, gaze and root balance; iteration count must be capped and the base pose blended deliberately.

**Open gap.** For a VTuber mascot, solve only interaction-relevant IK: hand-to-prop, arm gesture targets, feet/ground, head/eye aim. Benchmark 2-bone vs 4/8/16-iteration FBIK on reachable/unreachable targets and animation transitions. Stop if it costs more than the quality benefit or destabilizes the authored silhouette.

## 2.2 Motion Matching and learned motion matching

**Motion Matching shipped.** Ubisoft La Forge identifies *For Honor* as the first Ubisoft game using Motion Matching in its [motion-matching posts](https://montreal.ubisoft.com/en/tag/motionmatching/); Simon Clavet presented the method at [GDC 2016](https://www.gdcvault.com/play/1023280/Motion-Matching-and-The-Road). It searches a motion database for a pose/trajectory matching desired movement and current pose. It replaces state explosion with captured data/query coverage, not with free animation.

Epic’s [Pose Search/Motion Matching documentation](https://dev.epicgames.com/documentation/unreal-engine/motion-matching-in-unreal-engine) details practical costs: higher sample rates and more channels increase memory and processing; brute force scores every indexed pose; PCA-KDTree offers a more selective search; search throttling and cached data are tuning points. VPTree/EventOnly options are marked experimental in the cited docs. Exact For Honor database size/CPU time, and the GTX 1650 cost of a comparable pose database, are **unverified**.

**Learned Motion Matching.** [Holden et al., SIGGRAPH 2020](https://dl.acm.org/doi/10.1145/3386569.3392423) and the [Ubisoft La Forge summary](https://www.ubisoft.com/en-us/studio/laforge/news/6xXL85Q3bF2vEj76xmnmIu/introducing-learned-motion-matching) report database compression: one **590 MB** conventional controller is represented by about **17 MB** of network weights or **8.5 MB** at 16-bit quantization, described as **70× smaller**; another example claims 10×. Ubisoft says the learned approach has constant CPU cost and can produce almost imperceptibly different motion when accurate. The article gives no CPU/GPU benchmark machine or inference time; **memory saving is proven in that example, FPS advantage on GTX 1650 is unverified**.

**Abandoned/narrowed.** Unity Kinematica was an experimental preview; an old community post says development was suspended, but the current official product state was not verified. That is not evidence Motion Matching itself was abandoned: Unreal ships Pose Search and Ubisoft has production use.

**Open gap.** The hero’s key use case is mostly talking/idle/listen/turn/gesture, for which a small authored state graph plus IK may outperform a large locomotion database in memory and artist control. Motion Matching becomes attractive only if the actual locomotion/gesture repertoire requires it. Test ordinary and learned approaches on an identical dataset, measure controller memory, CPU cost, transitions, pose error and streaming/render frame tails. Stop if the small authored set is cheaper and equally expressive.

## 2.3 Implicit, neural and rigless deformation

Implicit skinning applies an implicit deformation/contact field to a skeletal pose; neural blend-shape methods learn skeletal articulation/deformation from examples. They can add bulges, contact-aware motion or corrective high-frequency shape without purely manual blendshape banks, but input/output data, mesh size, training, memory and per-vertex inference matter. No source reviewed here proves such a system is faster/lower-memory than LBS/DQS on the GTX 1650 target. Treat neural deformation as an offline authoring aid until measured local runtime gains exist.

**Opening:** offline generate or fit a small set of corrections for robot neck/shoulder/face, then play as ordinary blendshapes. Keep neural inference out of the steady per-frame pipeline unless it passes the target-device benchmark.

---

# 3. NEURAL/ML ANIMATION AND VTUBER FACE PIPELINE

## 3.1 Rig Logic and MetaHuman Animator

Epic’s [Rig Logic white paper](https://cdn2.unrealengine.com/rig-logic-whitepaper-v2-5c9f23f7e210.pdf) explains a compact face-rig evaluation layer: DNA describes a facial rig; inputs map to joints, blendshapes and animated textures. It is a facial-rig evaluator, not face tracking or an audio model. Per-avatar ms/hardware details were not extracted from accessible primary text; **GTX 1650 timing unverified**.

Epic’s [MetaHuman Animator real-time workflow](https://dev.epicgames.com/documentation/metahuman/realtime-animation-for-metahumans-in-unreal-engine) supports mono-camera/webcam, supported mobile face capture and audio inputs. Epic’s current [MetaHuman hardware requirements](https://dev.epicgames.com/documentation/metahuman/metahuman-hardware-requirements-in-unreal-engine) recommend **16 high-performance CPU cores, 32 GB RAM and RTX 3070/RX 6800 XT/Apple M2 Ultra with 8 GB VRAM** for MetaHuman Creator/Animator editor use. Exact standalone runtime/GTX 1650 requirements and latency are not stated. This is a premium editor/capture system, not the target-laptop baseline.

## 3.2 Webcam face tracking, blendshape standards

Google MediaPipe’s official [Face Landmarker documentation](https://developers.google.com/edge/mediapipe/solutions/vision/face_landmarker) specifies **478 3D landmarks**, **52 expression blendshape scores** and an optional facial transform matrix. The pipeline uses face detection, landmark model, then blendshape predictor; LIVE_STREAM supports asynchronous callbacks, and smoothing is applied for one face. CPU is a supported execution path; GPU delegates exist for supported platforms. Documentation does not provide a standard Windows laptop CPU frame time or GTX 1650 measurement. The 2019 primary [MediaPipe facial surface geometry paper](https://arxiv.org/abs/1907.06724) describes real-time monocular facial geometry, but any numerical result must be tied to that paper’s device/config.

Apple ARKit’s [`ARFaceAnchor.blendShapes`](https://developer.apple.com/documentation/arkit/arfaceanchor/blendshapes) exposes named coefficient values; the associated [BlendShapeLocation API](https://developer.apple.com/documentation/arkit/arfaceanchor/blendshapelocation) identifies semantic features. ARKit’s common 52-coefficient convention is a useful interchange target. MediaPipe’s output is similar in category/count but **do not assume identical semantics, calibration or distribution**. Mirrored camera input swaps perceived left/right unless handled; retarget/smoothing/calibration remain necessary.

**Proven/narrowed.** MediaPipe supplies geometry/control signals, not a finished avatar rig, eye solution or physical face. Dense 478-point outputs are often excessive for a stylized robot; using a selected, smoothed control subset can be sufficient. Current verified on-laptop timing and robustness across glasses, occlusion, lighting, glasses reflections and webcam exposures are **unverified**.

**Open gap.** CPU-first single-face tracking at 720p with asynchronous latest-frame processing; output just head pose, blink, brows, eye aim and jaw/smile controls to a reduced rig. Benchmark capture → inference → mapping → render → OBS, track CPU p50/p95, lost frames, end-to-end delay and expression error. GPU inference must not contend with the avatar renderer unless the end-to-end result is better.

## 3.3 Audio-driven visemes and local-only alternatives

**Oculus LipSync / 15 visemes.** Meta’s [LipSync guide](https://developers.meta.com/horizon/documentation/unreal/audio-ovrlipsync/) describes audio-driven viseme estimates and explicitly offers precomputation to save CPU or real-time generation. Common OVR LipSync output is **15 viseme weights**; this count appears in Meta/SDK-facing references, but this research did not retrieve a current full primary enum/table. Exact latency and hardware: **unverified**. This gives mouth shapes, not emotion, gaze, blink or a full 52-channel face.

**NVIDIA Audio2Face-3D.** Official [C++/CUDA SDK](https://github.com/NVIDIA/Audio2Face-3D-SDK) reads speech audio and generates facial animation/emotion using regression/diffusion approaches. README says faster-than-60-fps generation, but publishes no benchmark GPU/clip/model conditions or timing. Requirements include NVIDIA GPU, **CUDA 12.8+ (<13)**, TensorRT 10.13+, and **4 GB+ GPU memory recommended**; no CPU-only inference fallback is documented. For a GTX 1650, CUDA/TensorRT support and headroom alongside rendering must be validated. This is **not verified as feasible** on the reference GPU.

**Rhubarb Lip Sync as local offline baseline.** The [open-source project README](https://github.com/DanielSWolf/rhubarb-lip-sync) analyzes audio recordings to timestamp mouth shapes, runs on Windows/macOS/Linux, and offers PocketSphinx (English) and a phonetic recognizer (less precise but language-independent). It can use supplied transcript text to improve recognition and emits six basic plus up to three optional mouth shapes. It is a file/recording tool, not a verified low-latency livestream SDK; runtime on the target is not published. For known TTS text, phoneme timing can be generated before audio playback and aligned to audio timestamps, avoiding a live neural inference dependency.

**Open gap for VTuber:** Mix CPU webcam expression tracking with precomputed TTS viseme timing when text is known; reserve live CPU audio-to-viseme analysis for arbitrary microphone speech. Test delay against audio playout, coarticulation, bilingual speech, silence/rest, and CPU load. Keep fallback jaw-envelope animation if the speech recognizer stalls. Do not claim neural lip motion parity from a 15-viseme or 52-blendshape count alone.

---

# 4. SECONDARY MOTION: QUIllS, HAIR, CAPES

Epic’s [AnimDynamics docs](https://dev.epicgames.com/documentation/unreal-engine/animation-blueprint-animdynamics-in-unreal-engine) describe an explicitly lightweight per-character secondary solver. It approximates bones/segments as boxes, provides linear/angular/planar constraints and springs, and does **not** calculate general collision; planar/spherical limits offer simple prevention. Chains require more solver iterations and are more expensive than single-body motion. No per-node ms/bone measurement is published.

A compact Verlet/PBD/XPBD chain is a natural fit for quills, antennae, cables and cape corners. But no source establishes GTX 1650 time for exactly seven quills. A lightweight route should use 2–4 points/segment, fixed update or animation-rate substepping, simple head/shoulder collision proxies and teleport reset. Velocity skinning is an alternative for stylized drag, but its paper’s GPU costs show that applying it to a whole character can become expensive.

**“What Fortnite-class games do”**: the sources found Epic’s AnimDynamics and Fortnite’s Animation Blueprint talk, but no first-party Fortnite low-tier cape/back-bling implementation, active-character counts or frame-time budget. Exact proprietary method is **unverified**. Distinguish a general engine facility from a named game’s shipped setting.

**Open gap.** Benchmark the seven-quill silhouette across idle, quick head turns, jump, locomotion and camera cuts. Compare authored curves, velocity skinning and 7 × 2–4 point chains in combined streaming load. Stop if lag/jitter/teleport artifacts cost more than the silhouette gain or secondary motion exceeds a proposed 0.2 ms CPU budget (a test target, not a sourced result).

---

# RANKED OPENINGS FOR BLACK ENGINE CHARACTER PIPELINE

Relative ranking uses **novelty × GTX 1650 feasibility × impact**, heavily weighting the VTuber stream and mascot. Ranks are judgments, not numeric scores. Every row includes a falsifiable test and stop condition.

| Rank | Opening | Why it matters | Falsifiable test and stop condition |
|---|---|---|---|
| **Highest** | **CPU-first VTuber control bus**: MediaPipe-style single-face controls + head/eye/blink/brow/jaw mapping + timestamped TTS/audio visemes and confidence/smoothing. | Direct streaming value; small control stream, no mandatory CUDA. Distinctiveness is latency/resilience/retarget for a stylized robot, not inventing face landmarks. | 10-minute test on target laptop: 720p webcam, audio/TTS, avatar render and OBS. Measure inference p50/p95, audio-to-mouth delay, missed frames, CPU/GPU utilization, blink/jaw expression error through occlusion/lighting/mirroring. Stop if tracking destabilizes full-frame p95 or lip delay; reduce input res/rate or fallback to jaw envelope / precomputed visemes. |
| **High** | **Seven-quill hybrid secondary motion**: authored rest/pose plus velocity skinning or short XPBD chains only on seven quills; capsule contacts at head/shoulders; reset on teleport. | Strong mascot identity, tiny subsystem, feasible CPU-first. Novelty from robust seven-quill control/artist parameters and stream-ready sync. | Compare authored, velocity-skin and 2/4-segment chains during idle, quick turn, jump and teleports. Measure quality, quill/body intersections, jitter, latency, p95 CPU. Stop if it exceeds proposed <0.2 ms CPU budget or deforms signature spread; use authored/velocity-only fallback. |
| **High** | **LBS default + DQS where it visibly fixes collapse**; DQS at neck/quill roots and limited face transitions, corrective shapes at selected extremes. | 2007 evidence says DQS nearly matches LBS cost while improving twisting; low complexity/impact. | Compare LBS/DQS/corrective variants on mascot extreme poses at 4/8 influences, 1–4 instances; measure total skin+render ms, VRAM, silhouette and joint volume. Stop where DQS cost lacks visible quality gain. |
| **High/medium** | **Analytic IK before whole-body IK:** two-bone hand reach/foot placement/head aim; optional low-iteration FBIK for balance. | Simple, local and interactive; strong streaming use for talking, reaching and physical presentation. | Test unreachable targets, pole flips, hand props, uneven floor, animation blend and repeated target changes at 2-bone vs 4/8/16 FBIK iterations. Measure per-avatar CPU ms/error. Stop if solve fights base animation or costs materially more than simple IK. |
| **Medium** | **Memory-aware Motion Matching only when locomotion breadth needs it; learned compression as a measured alternate.** | Motion Matching is shipped; learned method reports substantial memory reduction. For mostly seated/talking robot, authored state graph may be better. | Same motion set/pose error compare authored graph, regular search and learned. Measure database/model memory, CPU query/inference p95, transition quality and frame impact on target. Stop if the small graph is cheaper/equally expressive or learned inference cost is unverified/unacceptable. |
| **Medium** | **Offline neural/corrective face refinement; lightweight runtime controls.** | Neural sculpting could reduce manual correctives while CPU control remains simple. | Capture varied facial poses, compare correction quality and exported blendshape/rig evaluation cost vs hand-authored correctives. Stop if the network must evaluate every vertex at runtime or retargeting is harder than authoring a small corrective set. |

**Recommended research order:** establish the actual LBS/face baseline; implement/benchmark CPU face+viseme controls; add two-bone IK; then test one DQS joint and the seven quills. Do not start with a full MetaHuman pipeline or neural face synthesis until the GTX 1650 end-to-end budget is measured.

# DEAD ENDS TO AVOID

- Treating 52 blendshape scores or 478 landmarks as “a complete face rig.” Tracking outputs require calibration, retargeting, smoothing and expressive asset shapes.
- Assuming MediaPipe CPU timing on an arbitrary laptop from the words “real time on mobile”; no matching GTX 1650/Windows CPU benchmark was obtained.
- Using MetaHuman Animator as a GTX 1650 baseline; Epic recommends RTX 3070/8 GB and 16 high-performance CPU cores for editor workflows.
- Treating Audio2Face-3D as CPU-only fallback; its published SDK requirements explicitly use CUDA/TensorRT and recommend 4 GB+ NVIDIA GPU memory. Its “faster than 60 fps” claim lacks published benchmark conditions.
- Running full 52-channel facial weights or full 478-point mesh deformation every frame when the robot needs a compact subset; benchmark camera + retarget + rendering + OBS together.
- Assuming DQS is faster than LBS. Its 2007 result is slightly slower than LBS; it buys fewer rotational artifacts and fewer matrix floats.
- Applying velocity skinning across all 35K triangles without measuring: Quadro P3200 paper results more than double LBS time in the tests shown.
- Using motion matching just because it is modern; database size/sample rate/channels increase memory and query cost. The mascot may only need idle/talk/turn/gesture.
- Treating learned motion matching’s 70× compression as a 70× runtime speedup; the cited summary publishes no inference timing/GPU result.
- Using FABRIK’s 10×/1000× headline as a universal ms budget; it is a study-specific comparison. Epic explicitly exposes iteration cost for FBIK.
- Simulating thousands of hair strands or full cloth for seven rigid quills. Use a tiny bounded chain with deterministic reset or authored curves.
- Claiming Fortnite uses a specific back-bling solver without a developer source; no exact pipeline or low-end budget was verified.

## Primary and official source list

1. [Kavan et al., Skinning with Dual Quaternions (2007)](https://users.cs.utah.edu/~ladislav/kavan07skinning/kavan07skinning.pdf) — 5002-vertex model timing on 3.4 GHz Pentium 4 / GeForce 6600 GT.
2. [Vaillant et al., Implicit Skinning (SIGGRAPH 2013)](https://dl.acm.org/doi/10.1145/2461912.2461960) — geometric/contact deformation; exact hardware table was not verified here.
3. [Disney Research, Optimized Centers of Rotation skinning](https://studios.disneyresearch.com/2016/07/11/real-time-skeletal-skinning-with-optimized-centers-of-rotation/).
4. [Rohmer et al., Velocity Skinning (Eurographics 2021)](https://arxiv.org/abs/2104.04934) — Quadro P3200 timings/memory and seven active bone-cow case.
5. [Aristidou & Lasenby, FABRIK (2011)](https://www.andreasaristidou.com/publications/papers/FABRIK.pdf).
6. [Epic Two Bone IK](https://dev.epicgames.com/documentation/unreal-engine/node-reference/ControlRig/BasicIKPositions), [FABRIK node](https://dev.epicgames.com/documentation/unreal-engine/node-reference/ControlRig/BasicFABRIK), [Full Body IK](https://dev.epicgames.com/documentation/unreal-engine/control-rig-full-body-ik-in-unreal-engine).
7. [GDC 2016 Motion Matching / For Honor](https://www.gdcvault.com/play/1023280/Motion-Matching-and-The-Road), [Ubisoft Motion Matching](https://montreal.ubisoft.com/en/tag/motionmatching/), [Holden et al., Learned Motion Matching (SIGGRAPH 2020)](https://dl.acm.org/doi/10.1145/3386569.3392423), [Ubisoft La Forge summary](https://www.ubisoft.com/en-us/studio/laforge/news/6xXL85Q3bF2vEj76xmnmIu/introducing-learned-motion-matching).
8. [Epic Motion Matching / Pose Search docs](https://dev.epicgames.com/documentation/unreal-engine/motion-matching-in-unreal-engine); [Unity Kinematica 0.8 preview docs](https://docs.unity3d.com/Packages/com.unity.kinematica@0.8/manual/index.html), current support status **unverified**.
9. [Google MediaPipe Face Landmarker](https://developers.google.com/edge/mediapipe/solutions/vision/face_landmarker), [MediaPipe Face Mesh paper](https://arxiv.org/abs/1907.06724).
10. [Apple ARKit `ARFaceAnchor.blendShapes`](https://developer.apple.com/documentation/arkit/arfaceanchor/blendshapes) and [BlendShapeLocation](https://developer.apple.com/documentation/arkit/arfaceanchor/blendshapelocation).
11. [Epic MetaHuman real-time workflow](https://dev.epicgames.com/documentation/metahuman/realtime-animation-for-metahumans-in-unreal-engine) and [MetaHuman hardware requirements](https://dev.epicgames.com/documentation/metahuman/metahuman-hardware-requirements-in-unreal-engine); [Rig Logic whitepaper](https://cdn2.unrealengine.com/rig-logic-whitepaper-v2-5c9f23f7e210.pdf).
12. [NVIDIA Audio2Face-3D SDK](https://github.com/NVIDIA/Audio2Face-3D-SDK) — CUDA/TensorRT requirements and unqualified faster-than-60fps claim.
13. [Meta Oculus LipSync guide](https://developers.meta.com/horizon/documentation/unreal/audio-ovrlipsync/) — live or precomputed audio-viseme generation.
14. [Rhubarb Lip Sync project](https://github.com/DanielSWolf/rhubarb-lip-sync) — offline command-line speech/audio-to-mouth-cue output, language-dependent recognizers.
15. [Epic AnimDynamics docs](https://dev.epicgames.com/documentation/unreal-engine/animation-blueprint-animdynamics-in-unreal-engine); [Fortnite Animation Blueprint GDC 2018 talk](https://www.gdcvault.com/play/1025245/Making-the-Most-of-Animation).

**Unverified items explicitly:** GTX 1650/Laptop end-to-end skin/IK/face/viseme/secondary-motion costs; MediaPipe CPU latency on target laptop; exact original FABRIK benchmark hardware/timings; MetaHuman live runtime vs editor requirements and latency; Audio2Face model-specific fps/GPU; exact current Kinematica support; Fortnite-specific low-tier quill/cape/back-bling implementation and budget; exact implicit-skinning hardware/mesh timing; general neural-skinning advantage over LBS/DQS.

## Native interchange lessons and reusable qualification (2026-12-22)

Research-to-practice update: actual imported native glTF/FBX rigs, supported curve semantics, morph composition then skinning, CPU reference before GPU, real numeric bone/key/weight editing and image comparison exist. IK, retargeting, full curve/tangent editing, automatic rigging, brush weight paint and topology still open; do not infer them from inspector success.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)
