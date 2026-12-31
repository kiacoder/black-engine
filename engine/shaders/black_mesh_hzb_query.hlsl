StructuredBuffer<float> pyramid : register(t0);
StructuredBuffer<uint> metadata : register(t1);
StructuredBuffer<uint> queries : register(t2);
RWStructuredBuffer<uint> results : register(u0);

[numthreads(64, 1, 1)]
void main(uint3 dispatchId : SV_DispatchThreadID) {
    uint id = dispatchId.x;
    uint queryCount = queries[0];
    if (id >= queryCount) return;

    uint q = 1u + id * 6u;
    uint minX = queries[q + 0u];
    uint minY = queries[q + 1u];
    uint maxX = queries[q + 2u];
    uint maxY = queries[q + 3u];
    float nearestDepth = asfloat(queries[q + 4u]);
    float depthBias = asfloat(queries[q + 5u]);

    uint sourceWidth = metadata[0];
    uint sourceHeight = metadata[1];
    uint levelCount = metadata[2];
    uint resultBase = id * 2u;
    results[resultBase + 0u] = 0u;
    results[resultBase + 1u] = 0u;

    if (levelCount == 0u || minX >= maxX || minY >= maxY ||
        maxX > sourceWidth || maxY > sourceHeight ||
        isnan(nearestDepth) || isinf(nearestDepth) ||
        isnan(depthBias) || isinf(depthBias) ||
        nearestDepth < 0.0 || nearestDepth > 1.0 || depthBias < 0.0)
        return;

    uint spanX = maxX - minX;
    uint spanY = maxY - minY;
    uint footprint = max(spanX, spanY);
    uint level = 0u;
    while (footprint > 1u && level + 1u < levelCount) {
        footprint = (footprint + 1u) / 2u;
        ++level;
    }
    // Match the CPU reference: refine elongated rectangles within a bounded
    // conservative covering-cell budget, not only their center or corners.
    if (max(spanX, spanY) / min(spanX, spanY) >= 4u) {
        while (level > 0u) {
            uint fine = level - 1u;
            uint columns = ((maxX - 1u) >> fine) - (minX >> fine) + 1u;
            uint rows = ((maxY - 1u) >> fine) - (minY >> fine) + 1u;
            if (columns > 16u / rows) break;
            level = fine;
        }
    }
    results[resultBase + 1u] = level;

    uint m = 4u + level * 3u;
    uint levelWidth = metadata[m + 0u];
    uint levelHeight = metadata[m + 1u];
    uint levelOffset = metadata[m + 2u];
    uint sx0 = minX >> level;
    uint sy0 = minY >> level;
    uint sx1 = (maxX - 1u) >> level;
    uint sy1 = (maxY - 1u) >> level;
    if (sx0 >= levelWidth || sy0 >= levelHeight ||
        sx1 >= levelWidth || sy1 >= levelHeight)
        return;

    float farthest = 0.0;
    for (uint y = sy0; y <= sy1; ++y)
        for (uint x = sx0; x <= sx1; ++x)
            farthest = max(farthest, pyramid[levelOffset + y * levelWidth + x]);

    results[resultBase + 0u] =
        farthest + depthBias < nearestDepth ? 1u : 0u;
}
