struct ClusterCullInput { float4 boundsMin; float4 boundsMax; uint4 draw; };
StructuredBuffer<uint> visibleClusters : register(t0);
StructuredBuffer<ClusterCullInput> clusters : register(t1);
StructuredBuffer<float4> frustumPlanes : register(t2);
RWStructuredBuffer<uint> args : register(u0);
RWStructuredBuffer<uint> drawCount : register(u1);

bool IntersectsFrustum(float3 boundsMin, float3 boundsMax) {
    [unroll] for (uint p = 0; p < 6; ++p) {
        float4 plane = frustumPlanes[p];
        float planeScale = max(max(abs(plane.x), abs(plane.y)),
                               max(abs(plane.z), abs(plane.w)));
        if (!isfinite(planeScale) || planeScale <= 0.0) continue;
        float3 normal = plane.xyz / planeScale;
        float distance = plane.w / planeScale;
        float3 positive = float3(
            normal.x >= 0.0 ? boundsMax.x : boundsMin.x,
            normal.y >= 0.0 ? boundsMax.y : boundsMin.y,
            normal.z >= 0.0 ? boundsMax.z : boundsMin.z);
        float3 terms = normal * positive;
        float signedMaximum = distance + terms.x + terms.y + terms.z;
        float magnitude = abs(distance) + abs(terms.x) + abs(terms.y) + abs(terms.z);
        if (!isfinite(signedMaximum) || !isfinite(magnitude)) continue;
        if (signedMaximum < -1.9073486328125e-6f * magnitude) return false;
    }
    return true;
}

[numthreads(64, 1, 1)]
void main(uint3 dispatchId : SV_DispatchThreadID) {
    uint id = dispatchId.x;
    if (id >= visibleClusters[0]) return;
    uint clusterId = visibleClusters[id + 1];
    ClusterCullInput cluster = clusters[clusterId];
    if (!IntersectsFrustum(cluster.boundsMin.xyz, cluster.boundsMax.xyz)) return;

    uint slot;
    InterlockedAdd(drawCount[0], 1, slot);
    uint base = slot * 5;
    args[base + 0] = cluster.draw.x;
    args[base + 1] = 1;
    args[base + 2] = cluster.draw.y;
    args[base + 3] = cluster.draw.z;
    args[base + 4] = 0;
}
