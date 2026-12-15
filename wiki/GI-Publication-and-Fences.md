# GI publication: scheduling, fences and coherent results

[Scheduling code](../engine/black_horizon_gi_pipeline_schedule.h) · [CPU stress fixture](../tests/black_horizon_gi_pipeline_schedule_tests.cpp) · [Native diagnostic test](../tests/black_horizon_gi_publication_gpu_tests.cpp) · [Dated publication record](../docs/BLACK_HORIZON_GI006_PUBLICATION.md).

Assume rendering is reading revision A while a new indirect-light field B is built. Publishing half of B can produce a visible discontinuity even when each individual sample has valid numbers. The checked-in scheduling fixture exercises a two-slot policy: build into the inactive slot, wait until ordered work is complete and validated, then publish the new revision. A cancelled or failed update preserves the old revision.

## Walk through the hazards

- **Submit is not complete.** The fixture rejects a completion serial below the pending fence and rejects out-of-order completion. That guards the publication transition.
- **Writer completion is not reader retirement.** The prior active slot may still be read by graphics. Reader fences therefore constrain when that slot can become a writer again.
- **Budgeting is not quality.** Probe and receiver work can be partitioned into batches; smaller batches do not change the required answer. Test complete counts, order and unchanged old output separately from timing.
- **Cancellation is not reuse permission.** Cancelled work must be drained or retired as appropriate rather than overwriting memory still in use.

## What was measured

The CPU fixture iterates **2,000 revisions**, deliberately varying work sizes and forcing cancellation cases. The public native GI006 record separately documents two real GPU buffers and a graphics diagnostic reading the active slot; it reports unchanged intermediate raster frames until publication on that fixture. It also explicitly describes serialized CPU polling and readback. This is not a continuous asynchronous game-frame result, concurrent queue proof, or a full dynamic GI qualification.

**Useful trigger scene:** Change one light sharply while translating the camera and halt an update midway. Look at the active slot and the accumulated output, but hold material and direct light constant if the goal is to isolate GI. Continue with [Black-Horizon evidence](Black-Horizon-Research-Trace.md) and [Frame graph evidence](Frame-Graph-Evidence.md).
