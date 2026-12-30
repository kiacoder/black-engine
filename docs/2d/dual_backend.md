# BC-006: dual-backend rendering contract

Owner directive: preserve existing features and support CPU and GPU execution for computationally applicable engine features. Do not remove features, silently omit unsupported commands, or label a CPU substitute as hardware acceleration. OS input, file I/O and window services are host responsibilities shared by the execution paths.

The 2D reference renderer is the executable semantics baseline: ordered flat-color quads, textures/tints, nearest and linear sampling, clipping, opaque/straight-alpha/additive blending, RGBA8 output, preserved untouched pixels, and explicit draw/pixel work budgets. Existing CPU API remains available. Shared validation is extracted from the reference renderer and the optional synchronous FrameBackend2D readback contract selects CPU-only, GPU-required or GPU-preferred. GPU-preferred may fall back only when capabilities are unavailable; selected backend execution errors propagate rather than being hidden. Staged output is committed only on success. This adds an image copy and is a validation/readback path, not a production zero-copy presentation API.

GPU adapters must advertise their implemented capabilities and target extent limits and preserve all required semantics. The test double executes CPU code and is solely a dispatch/transaction regression, not GPU support. The candidate contains no native 2D GPU adapter yet. In particular straight-alpha destination-dependent blending and exact integer sampling/rounding require deliberate implementation and parity evidence, not an assumption that fixed-function blending matches the reference.

## GPU acceptance

Use the [backend interface](../../engine/2d/frame_backend2d.h) and [dispatch tests](../../tests/2d/frame_backend_tests.cpp) to check fallback and failure handling. A native adapter also needs device identity, capability checks, readback comparisons and failure cases on hardware. GPU physics requires its own determinism and tolerance criteria. Native presentation and cross-platform parity remain separate tests.
