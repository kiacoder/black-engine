struct HierarchyNodeInput { float4 boundsMin; float4 boundsMax; uint4 meta; };
StructuredBuffer<HierarchyNodeInput> nodes : register(t0);
StructuredBuffer<float4> frustumPlanes : register(t1);
StructuredBuffer<uint> params : register(t2);
RWStructuredBuffer<uint> nodeVisibility : register(u0);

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
    uint localId = dispatchId.x;
    if (localId >= params[0]) return;

    HierarchyNodeInput node = nodes[localId];
    uint parent = node.meta.x;
    uint parentCount = params[1];
    // Keep even a speculatively evaluated lookup in range for root sentinels.
    uint safeParent = parent < parentCount ? parent : 0u;
    bool visible = parent == 0xffffffffu;
    if (parent != 0xffffffffu) {
        visible = parent < parentCount && nodeVisibility[safeParent] != 0;
    }
    if (visible) visible = IntersectsFrustum(node.boundsMin.xyz, node.boundsMax.xyz);
    if (node.meta.z < params[1]) nodeVisibility[node.meta.z] = visible ? 1u : 0u;
}
