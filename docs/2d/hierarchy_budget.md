# BC-005: hierarchy traversal and independent acceptance

SceneCollectBudget2D now also bounds aggregate transform visits, defaulting to 1,048,576. A visit includes the sprite entity and every ancestor used to compose its world transform. Shared ancestors are counted again for each traversal; culled entries count because their transforms must be evaluated. Disabled and stale entries cost no transform visits. A collection exceeding the budget fails without publishing a partial draw list or mutating the scene/store.

Scene2D::world_bounded accepts a caller-owned remaining visit count, updates it only on successful computation and preserves the previous multiplication order. Scene2D::world retains its existing interface and effectively unlimited visit count. This bounds collection traversal rather than scene construction, parent assignment or all frame work. Hierarchy caching and spatial indexing remain separate optimizations.

The [standalone tests](foundation.md#run-the-standalone-tests) include `black_2d_ccd_full_tick` for analytic impact timing across one, two and four substeps and `black_2d_merge_raster` for all-or-nothing budget rejection across merge and raster stages.
