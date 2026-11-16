struct HierarchyNodeInput { float4 boundsMin; float4 boundsMax; uint4 meta; };
StructuredBuffer<HierarchyNodeInput> nodes : register(t0);
StructuredBuffer<float4> frustumPlanes : register(t1);
StructuredBuffer<uint> params : register(t2);
RWStructuredBuffer<uint> nodeVisibility : register(u0);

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
        // 16 float32 epsilons times the evaluated magnitude: uncertain
        // boundary/overflow cases stay visible rather than false-negative.
        if (signedMaximum < -1.9073486328125e-6f * magnitude) return false;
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
