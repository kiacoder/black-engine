# PSSR: design the math around the model

Reading guide to Daniel Craig, Sony Interactive Entertainment, *Upgrading PSSR on PlayStation 5 Pro*, SIGGRAPH 2026. [Course material with speaker notes](https://advances.realtimerendering.com/s2026/content/siggraph2026_advances_dcraig_v1_0_publish.pdf) · [Kiacoder's page-by-page references](../research/18-pssr-deep.md). Sony's results are source-reported; this article does not reproduce the model or generalize its hardware performance.

## The temporal problem comes first

With a fixed motion convention, a jittered current sample can be combined with reprojected history. The history must represent the same surface: velocity, depth, camera cuts and changing shading affect validity. A low-resolution frame may not contain enough samples to distinguish foliage or a thin line from noise. At 720p input and 2160p output, the linear scale is 3× and the pixel-count ratio is 9×, assuming the same aspect ratio. This does not imply 9× runtime savings because passes, memory movement and the upscaler itself scale differently. See speaker notes pp. 10, 14–20.

## Compare responsibilities, not buzzwords

The talk contrasts an earlier neural approach doing much of the reconstruction with a design that keeps some operations in ordinary GPU math and uses learned predictions where fixed rules are less reliable (pp. 54–59). Working in input-space units matters: a kernel whose radius is fixed in output pixels covers fewer input pixels as the scale factor rises (p. 65). Explicit coordinate and filtering contracts make such effects measurable even without access to the neural network.

| Evidence channel | Practical first test |
|---|---|
| Jitter sequence and motion | Freeze camera and scene separately; inspect history coordinates on a high-contrast moving target. |
| Depth and rejection | Film a thin object revealing a bright background; inspect where old pixels survive. |
| Lighting variation | Animate an area light with geometry stationary; distinguish shading lag from geometric trail. |
| Input footprint | Test the same pattern at equal output size with 1.5×, 2× and 3× per-axis scale. |
| Cost | Time reconstruction and measure bytes independently of internal rendering savings. |

The slides describe Sony's platform and show its own examples. Motion-vector errors and poor inputs cannot be fixed by calling the algorithm AI. A Black Engine investigation should compare a deterministic baseline to any new predictor at matched resolution, exposure and motion traces, recording artifacts across entire clips and reporting compute/memory separately. See [Temporal debugging](Temporal-Debugging-Playbook.md) and [Validation and benchmarks](Validation-and-Benchmarks.md).
