# Black Engine Research 10 — Audio & VFX (BX + the Black-Echo audio fabric)

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

**Research date:** 2026-11-07 · **Researcher:** ZCode fleet (serpkite primary) · **Scope:** engine audio architecture, spatial audio licensing, streaming TTS adjacency, GPU particles, volumetrics. Reference tier GTX 1650-class.
**Honesty note:** this session's searches returned mostly middleware comparisons and tutorials, not internals — this brief is **thinner-evidenced than 01–09**. Sections lean on banked prior art (user's `epic-deep-code-audit-inventions.md`) and standard lineage, marked accordingly. Re-sweep internals before any audio spike.

---

## 1. AUDIO ARCHITECTURE

**Proven / banked.**
- Middleware split: FMOD/Wwise = editor + event graph + mixer; engines ship native audio because middleware = Article Zero violation + license fees. Unity's native audio never matched middleware (community consensus 2014–2024, anecdotal).
- Open lineage: miniaudio/SoLoud prove a small clean-room mixer is viable at single-digit-KLOC scale — **existence proof only, no comparative benchmarks recovered this session**.
- Windows output: WASAPI shared/exclusive + IAudioClient3 low-latency modes; ASIO for pro paths. First-party OS APIs → Article Zero clean.
- **Banked invention seed (user's WaveOpUtil audit):** SIMD/wave-summed channel mixing — summing N channel buffers in wide registers instead of per-sample scalar mixing; the user's spec claims "80% CPU reduction" — **aspirational, unmeasured**. Realistic framing: mixing is bandwidth-bound, not ALU-bound; the win is in *zero-copy paths* (decode→mix→WASAPI ring without intermediate copies), not wave tricks alone. **Test, don't quote.**

**Openings:**
1. **Zero-copy audio fabric**: WASAPI ring buffer as the single destination; all sources mix straight into it; TTS (Black-Echo) streams tokens→synth→ring with no file passes. Test: end-to-end TTS-to-speaker latency <80ms target (the BE spec's number, treated as a design goal).
2. **Pre-baked viseme/audio alignment bus** (from brief 06): the audio fabric timestamps every buffer so face/viseme sync needs no live inference. This is the audio side of G-CHAR-1.

## 2. SPATIAL AUDIO & HRTF

**Proven.** Steam Audio = free but **license-encumbered** (Valve SDK license, not MIT) → excluded by Article Zero unless Director grants exception. Intel ESP/XeSS-adjacent spatial: license check required before any use. Open-source HRTF datasets exist (MIT IRCAM_listen etc.) — convolution cost is real but bounded (one FFT convolution per 3D source); **no fresh benchmarks this session — re-verify before spikes**. Realistic BE scope: HRTF stereo binaural + distance model + occlusion via **BH's SDF** (raycast per source = one SDF query — rides the shared structure again). Convolution reverb: bake per-room IRs offline; live FIR only for the few hero sources.

## 3. GPU PARTICLES (BX)

**Proven (lineage).**
- Niagara = GPU sim with persistent-state buffers + event graph; sorting for alpha-blended particles is the recurring cost; modern path = compute sim → indirect draw, no CPU readback.
- Sort-free alternatives: additively-blended/stochastic splat particles skip sorting entirely at some quality cost — commodity technique.
- FleX (unified particle solver, 2014) proved fluids/cloth/soft/rigid-in-one at GPU rates on 2014 hardware — never shipped as product middleware (dropped); evidence the *idea* is real, the *product* wasn't.

**Engineering read for BE:** BX should be **BM/BH-adjacent by doctrine**: particle collision = SDF queries (one BH query per particle, no BVH rebuilds); lighting of particles = BH probes (no separate light pass). "Particles as tiny BM clients" — unshipped framing, cheap to test. Volumetric fog: Frostbite's volumetric-fog lineage (banked standard: froxel grid + light scattering, half-res viable) — commodity, ship at half-res on potato tier; **no fresh primary source this session — re-verify numbers before budgeting**.

## 4. WHAT BX IS NOT (Year-3 honesty)

Per the constitution's non-goals: no graph editor like Niagara (afternoon pillar — fixed-function "energy archetypes": sparks/streams/clouds/ribbons with parameters, not node graphs). Novelty lives in the shared-structure integration, not in reinventing particle math.

---

## RANKED OPENINGS

| Rank | Opening | Test | Stop |
|---|---|---|---|
| 1 | **Zero-copy audio fabric** (WASAPI ring destination, TTS streams into it, timestamped for G-CHAR-1 sync) | End-to-end TTS→speaker latency + CPU% during a stream simulation | If >100ms latency or CPU budget blown |
| 2 | **SDF-occluded spatial audio** (per-source SDF raycast for occlusion, HRTF binaural) | Occlusion correctness vs portals/volumes approach; CPU cost per active source | If per-source queries exceed budget at 32+ sources |
| 3 | **Particles as BM/BH clients** (SDF collision + probe lighting, sort-free additive tier) | 1M additive particles + SDF collisions vs standalone particle sim; full-frame p99 | If SDF queries dominate frame |
| 4 | Energy-archetype VFX model (fixed-function, no graph editor) | Artist test on Lightning's stream effects | If artists blocked by parameter limits |

## DEAD ENDS TO AVOID
- ❌ Steam Audio / any license-encumbered audio SDK — Article Zero.
- ❌ Quoting "80% CPU reduction" wave-mixing from the Armilary spec — unmeasured; mixing is bandwidth-bound.
- ❌ Graph editors — permutation + UX explosion, anti-pillar.
- ❌ CPU readback in particle pipelines — keep sim→draw indirect.
- ❌ Full volumetric fog at full-res on potato tier — froxels at half-res or not at all.
- ❌ Treating this brief as final — evidence thin this session; internals re-sweep before audio/VFX spikes.
