# BC-002 / B-085–090: scene and merge budgets

SceneCollectBudget2D defaults to 65,536 registered sprite entries and 65,536 emitted draws. All entries count, including disabled, stale and culled items; only visible draws consume the draw limit. Entries are checked before scanning, and failure leaves the store unchanged. Hierarchy traversal cost is not independently capped.

DrawMergeBudget2D defaults to 4,096 source lists and 65,536 total draws. Preflight checks aggregate sizes without overflowing, then validates every source without expanded geometry allocation before reserving the result. Stable painter ordering and batch rebuilding are preserved. Empty sources count toward the source cap. The default limits intentionally reject oversized requests; callers can override them.

This complements Ahura's H-007 raster budget, which remains on a separate review branch. Merge validation is intentionally named separately from H-007's geometry helper; consolidate when integrating the branches. No whole-frame allocation or timing guarantee, and no GPU performance claim. Regression coverage includes a malformed later source and exact/short budgets.
