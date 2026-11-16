struct HierarchyNodeInput { float4 boundsMin; float4 boundsMax; uint4 meta; uint4 children; };
struct HierarchyChildRef { uint index; uint kind; };
StructuredBuffer<uint> activeFrontier : register(t0);
StructuredBuffer<HierarchyNodeInput> nodes : register(t1);
StructuredBuffer<HierarchyChildRef> childRefs : register(t2);
StructuredBuffer<float4> frustumPlanes : register(t3);
RWStructuredBuffer<uint> nextFrontier : register(u0);
RWStructuredBuffer<uint> visibleClusters : register(u1);
RWStructuredBuffer<uint> nodeVisibility : register(u2);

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
    uint localId = dispatchId.x;
    uint activeCount = activeFrontier[0];
    if (localId >= activeCount) return;
    uint nodeId = activeFrontier[localId + 1];
    HierarchyNodeInput node = nodes[nodeId];
    if (!IntersectsFrustum(node.boundsMin.xyz, node.boundsMax.xyz)) return;

    nodeVisibility[nodeId] = 1;
    uint firstChild = node.meta.w;
    uint childCount = node.children.x;
    for (uint childOffset = 0; childOffset < childCount; ++childOffset) {
        HierarchyChildRef child = childRefs[firstChild + childOffset];
        uint slot;
        if (child.kind == 1) {
            InterlockedAdd(nextFrontier[0], 1, slot);
            nextFrontier[slot + 1] = child.index;
        } else {
            InterlockedAdd(visibleClusters[0], 1, slot);
            visibleClusters[slot + 1] = child.index;
        }
    }
}
