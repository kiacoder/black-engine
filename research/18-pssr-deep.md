# Black Engine Research 18 — Upgrading PSSR: a primary-source reading

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

**Research date:** 2026-11-08  
**Source:** Daniel Craig, Sony Interactive Entertainment, *Upgrading PSSR on PlayStation 5 Pro*, SIGGRAPH 2026 Advances in Real-Time Rendering. [Archive](https://advances.realtimerendering.com/s2026/index.html) · [PDF with notes](https://advances.realtimerendering.com/s2026/content/siggraph2026_advances_dcraig_v1_0_publish.pdf). The archive reports materials updated 2026-08-13. Local research copy: `research/untrusted/pssr-2026/pssr.pdf`.

## Reading scope and evidence

The PDF has 84 pages. Its speaker notes are visible below the slide images and are selectable text: `research/pssr-extracted.txt` contains the page-by-page extracted notes, which were read throughout. The slide graphics are embedded images, so the text extraction does **not** capture all slide labels, diagrams or visual comparison content. Selected architecture and results slides (including pages 54, 57, 58, 68 and 79) were inspected visually; not every slide image or the moving comparisons was individually reviewed. Claims below refer to the speaker's presentation, not an independent benchmark. Page numbers are PDF page numbers.

**Correction:** an initial update said the notes were unavailable. This was wrong: the extracted text is the printed speaker notes. The absence of separate PDF annotations or embedded note files does not mean the notes are missing.

## Plain-language takeaway

Upscaling tries to build a larger, stable image from smaller pictures rendered over time. Sony's first PSSR made a neural network do much of the entire job. The upgrade keeps more of the ordinary image-processing mathematics outside the network and asks the network mainly to make difficult choices about how to combine information. Sony reports better image quality and stability alongside lower runtime and memory cost on its platform (pp. 54–59, 79). This is a research direction for Black-Upscale, **not** proof that we can match Sony, or that a neural model will be affordable on a GTX 1650.

## What problem the presentation addresses

- The goal is not merely to beat temporal anti-aliasing upscaling (TAAU) at the same input size, but to achieve comparable quality at a lower rendering resolution and recover GPU time (p. 4). This is an objective, not a quantified universal result.
- Temporal reconstruction reprojects information from previous frames and combines it with the current frame. Typical core inputs include jittered color, depth and motion vectors; incorrect or stale history can produce artifacts (pp. 14–16).
- As input resolution falls, fine detail can resemble noise in one frame, while useful information arrives farther apart across time. Low-frequency lighting changes and noisy pre-upscale effects make the decision about what history to trust harder (pp. 17, 23–24, 28–29).
- The presentation includes a 720p-to-2160p example, described as 3× per dimension, not a measured performance result (p. 10). Do not confuse the linear ratio with pixel count: 720p contains one ninth as many pixels as 2160p at the same aspect ratio.

## Launch PSSR: what the speaker says went wrong

1. The launch model was a **color-predicting network**: it generated output color and took on much of validation, correction and accumulation (pp. 33–36). It was co-designed with custom hardware and instructions; results should not be assumed portable to commodity hardware (p. 26).
2. The notes describe 11:11:10 floating-point input/output versus an 8-bit model. Representing HDR color inside the quantized model added encoding/decoding burdens and contributed to rare color fringing, according to the speaker (pp. 39–42).
3. The network also had to learn operations normally implemented as explicit image-processing math, including history rejection, blending and firefly rejection (pp. 43–44).
4. The notes describe difficulty learning distant temporal associations because of gradient attenuation through many operations; the launch model handled a handful of frames well but struggled farther out (pp. 45–48). This is the speaker's diagnosis of this architecture, not a claim that every neural temporal method has the same limitation.
5. Reported weak points included temporal stability for slow lighting effects and sharpness at 2.5×–3× upscaling; training reportedly took about four GPU-months (p. 28). GPU model, exact training setup and measurement methodology are not specified in the extracted notes.

## The upgrade, step by step

### 1. Separate calculations from decisions

The upgrade moves known operations back into explicit closed-form GPU calculations, leaving the neural component to focus on pattern recognition and decisions (pp. 53–56). This is a division of labor, **not** the removal of AI.

### 2. Predict how to blend rather than outputting color

The color-predicting network is replaced by a **kernel-predicting network**. It predicts blending weights; the actual color blend is performed explicitly. This avoids asking an 8-bit model to hold and blend HDR color directly (p. 57). The visual diagram shows rendering inputs, reprojection/resampling, a model, an explicit accumulation/blend stage and recurrent state. It is a high-level architecture, not a complete implementable specification.

### 3. Preserve a more direct path through time

The explicit weighted blend gives the training signal a path around the model to history and reprojection. The speaker characterizes this gated structure as a GRU and reports that longer temporal associations became easier to learn (pp. 58–59). This is a training-architecture claim; it does not establish a particular number of usable history frames or prove that all ghosting is solved.

### 4. Feed relative color information

Luminance alone was tested but reportedly produced significant ghosting (p. 61). The chosen representation passes luminance and a chroma-distance signal: the notes describe Euclidean distance between current and history Cb/Cr channels. The speaker says this conveys color differences without forcing the network to depend on absolute color patterns learned from training examples (pp. 62–63). Details sufficient to reproduce the whole input preprocessing are not provided here.

### 5. Change the filter's representation and scale

- A 3×3 kernel with nine predicted values improved on the earlier model but had correlated outputs and poor generalization at high scale factors (p. 64).
- At output resolution a fixed kernel covers a shrinking region of the lower-resolution input as the upscale factor rises; the presentation identifies this as an obstacle at 3× (p. 65).
- The upgrade uses an anisotropic Gaussian/elliptical filter, described as reducing nine outputs to three and allowing edge-oriented blending (pp. 66–67). The precise parameterization and complete implementation are not established by the notes alone.
- The filter is applied in input space. The speaker describes it as retaining nine distinct input samples at 1× and 3×, keeping meaningful sampling reach when the scale changes (p. 68). **Nine samples is the presenter's description of their design**, not a universal guarantee for all filters.
- The speaker states the Gaussian blend cannot exceed the convex hull of the sampled inputs, positioning that component as reconstructive rather than generative (p. 69). This assumes the relevant blend weights meet the needed nonnegative, normalized conditions; it should not be generalized to every stage of an entire upscaler without verification.

### 6. Move model capacity toward smaller images

The notes compare an earlier distribution with roughly 30% of parameters at its lowest 540p level against an upgrade with about 90% at 540p or below, with little work at 4K (pp. 71–72). Parameter distribution is **not** itself a measurement of GPU time or total operations; the slide does not establish transferability to another architecture or GPU.

## Reported results and limits

- Sony reports improved image quality and temporal stability and lower memory and runtime costs (p. 79). **No numerical runtime, VRAM consumption, GPU power, p95/p99 frame time or controlled cross-platform benchmark is given in the extracted results notes.** Do not invent a percentage or a GTX 1650 result.
- Reported training time fell from approximately four GPU-months to less than one GPU-week, attributed largely to quantization-related changes (p. 79). This is the presenter's report; GPU type/count, dataset, quality targets and accounting method need disclosure before comparing training economics elsewhere.
- Examples in the deck are Sony first-party demo content; the speaker points to external comparisons but the examples alone do not establish quality across all games and scenarios (p. 8). Slides 74–78 discuss fine detail, foliage, lighting flicker and neon; actual motion and full visual quality require viewing the relevant videos or animation, not just text extraction.
- PS5 Pro has purpose-built platform hardware and its own software/training ecosystem (pp. 5–6, 26). This does not demonstrate an equivalent implementation on GTX 1650, an integrated GPU, or a zero-third-party engine.

## Black-Upscale: hypotheses to test later, not design commitments

1. **First-party non-ML baseline first:** establish a reproducible temporal reconstruction baseline with documented motion, jitter, history and reset conventions. Sony's results do not prove AI is required, nor that conventional math alone matches PSSR.
2. **Split responsibilities:** compare an explicit filter and blend with a small decision mechanism; first test hand-authored decisions, then investigate a first-party trained model only if training data, inference implementation, licensing and costs are feasible under Article Zero. Studying the presentation does not authorize copying proprietary code, weights, or assets; evaluate patent and other legal restrictions separately.
3. **Scale-aware filter footprint:** compare output-space and input-space sampling on matched scenes and costs at 1×, 1.5×, 2× and 3× linear scales. Test whether direction-aware filters improve thin edges without excess blur or ringing.
4. **Temporal failure cases:** use slow-changing indirect lighting, bright neon, foliage, thin wires, disocclusion, fast motion, camera cuts, transparent particles, exposure changes, and dynamic resolution changes. Record ghosting, shimmer, stability and fine-detail loss separately.
5. **Measure the whole system:** identify exact GPU/CPU/driver, input/output dimensions, scene and camera path; compare full frame and pass timings, p50/p95/p99, resident/peak VRAM, transient memory, power where measurable, and visual quality. Include preprocessing and any inference overhead, not just the network kernel. Use the reference low-end tier before drawing conclusions.
6. **Training feasibility is separate:** a first-party neural approach would require lawful datasets, reference images, training compute, own inference implementation and explicit model/version provenance. Sony's GPU-week claim cannot be treated as our budget.

## Corrections to earlier research

- `research/03-memory-and-upscaling-sota.md` says not to attempt neural upscaling and calls shader-based temporal upscaling a realistic ceiling. That is an unsupported blanket conclusion. A non-neural first-party baseline is a sensible research starting point; whether a small neural component is practical is an **open measurement question**, not ruled out by this source.
- This presentation does **not** establish that Sony's approach is novel relative to all prior art, and provides no evidence that Black Engine has invented an equivalent technique. It is input for independent research.
- The archive inventory remains partial: inspecting this deck does not constitute extracting or reading the entire Advances archive.
