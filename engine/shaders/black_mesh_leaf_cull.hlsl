struct ClusterCullInput { float4 boundsMin; float4 boundsMax; uint4 draw; };
StructuredBuffer<ClusterCullInput> clusters : register(t0);
StructuredBuffer<float4> frustumPlanes : register(t1);
StructuredBuffer<uint> params : register(t2);
StructuredBuffer<uint> nodeVisibility : register(t3);
RWStructuredBuffer<uint> args : register(u0);

bool IntersectsFrustum(float3 boundsMin, float3 boundsMax) {
    [unroll] for (uint p = 0; p < 6; ++p) {
        float3 positive = float3(
            frustumPlanes[p].x >= 0.0 ? boundsMax.x : boundsMin.x,
            frustumPlanes[p].y >= 0.0 ? boundsMax.y : boundsMin.y,
            frustumPlanes[p].z >= 0.0 ? boundsMax.z : boundsMin.z);
        if (dot(frustumPlanes[p].xyz, positive) + frustumPlanes[p].w < 0.0) return false;
    }
    return true;
}

[numthreads(64, 1, 1)]
void main(uint3 dispatchId : SV_DispatchThreadID) {
    uint id = dispatchId.x;
    if (id >= params[0]) return;
    ClusterCullInput cluster = clusters[id];
    uint parent = cluster.draw.w;
    uint parentCount = params[1];
    // The root sentinel must never become an out-of-range UAV/SRV address,
    // even if the compiler predicates or speculates the visibility load.
    uint safeParent = parent < parentCount ? parent : 0u;
    bool visible = parent == 0xffffffffu;
    if (parent != 0xffffffffu) {
        visible = parent < parentCount && nodeVisibility[safeParent] != 0;
    }
    if (visible) visible = IntersectsFrustum(cluster.boundsMin.xyz, cluster.boundsMax.xyz);
    uint base = id * 5u;
    args[base + 0u] = visible ? cluster.draw.x : 0u;
    args[base + 1u] = visible ? 1u : 0u;
    args[base + 2u] = cluster.draw.y;
    args[base + 3u] = cluster.draw.z;
    args[base + 4u] = 0u;
}
