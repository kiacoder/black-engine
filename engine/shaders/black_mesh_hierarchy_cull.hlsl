struct HierarchyNodeInput { float4 boundsMin; float4 boundsMax; uint4 meta; uint4 children; };
struct HierarchyChildRef { uint index; uint kind; };
StructuredBuffer<uint> activeFrontier : register(t0);
StructuredBuffer<HierarchyNodeInput> nodes : register(t1);
StructuredBuffer<HierarchyChildRef> childRefs : register(t2);
StructuredBuffer<float4> frustumPlanes : register(t3);
RWStructuredBuffer<uint> nextFrontier : register(u0);
RWStructuredBuffer<uint> visibleClusters : register(u1);
RWStructuredBuffer<uint> nodeVisibility : register(u2);
StructuredBuffer<uint> hierarchyLimits : register(t4);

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

static const uint kOverflowBit = 0x80000000u;

void PoisonHierarchy() {
    uint ignored;
    InterlockedOr(nextFrontier[0], kOverflowBit, ignored);
    InterlockedOr(visibleClusters[0], kOverflowBit, ignored);
}

bool InRange(uint id, uint first, uint count) {
    return id >= first && id - first < count;
}
bool TryReserveNext(uint capacity, out uint slot) {
    slot = 0u;
    uint observed;
    InterlockedAdd(nextFrontier[0], 0u, observed);
    [loop] for (;;) {
        if ((observed & kOverflowBit) != 0u || observed >= capacity) return false;
        uint original;
        InterlockedCompareExchange(nextFrontier[0], observed, observed + 1u, original);
        if (original == observed) {
            slot = observed;
            return true;
        }
        observed = original;
    }
    return false;
}

bool TryReserveVisible(uint capacity, out uint slot) {
    slot = 0u;
    uint observed;
    InterlockedAdd(visibleClusters[0], 0u, observed);
    [loop] for (;;) {
        if ((observed & kOverflowBit) != 0u || observed >= capacity) return false;
        uint original;
        InterlockedCompareExchange(visibleClusters[0], observed, observed + 1u, original);
        if (original == observed) {
            slot = observed;
            return true;
        }
        observed = original;
    }
    return false;
}

[numthreads(64, 1, 1)]
void main(uint3 dispatchId : SV_DispatchThreadID) {
    uint localId = dispatchId.x;
    uint activeCount = activeFrontier[0];
    uint activeFirst = hierarchyLimits[0], activeCapacity = hierarchyLimits[1];
    uint nextFirst = hierarchyLimits[2], nextCapacity = hierarchyLimits[3];
    uint nodeCount = hierarchyLimits[4], childRefCount = hierarchyLimits[5];
    uint clusterCapacity = hierarchyLimits[6], fanout = hierarchyLimits[7];
    if ((activeCount & kOverflowBit) != 0u || activeCount > activeCapacity) {
        PoisonHierarchy(); return;
    }
    if (localId >= activeCount) return;
    uint nodeId = activeFrontier[localId + 1u];
    if (nodeId >= nodeCount || !InRange(nodeId, activeFirst, activeCapacity)) {
        PoisonHierarchy(); return;
    }
    HierarchyNodeInput node = nodes[nodeId];
    uint firstChild = node.meta.w;
    uint childCount = node.children.x;
    if (childCount < 2u || childCount > fanout || firstChild > childRefCount ||
        childCount > childRefCount - firstChild) {
        PoisonHierarchy(); return;
    }
    if (!IntersectsFrustum(node.boundsMin.xyz, node.boundsMax.xyz)) return;

    nodeVisibility[nodeId] = 1u;
    for (uint childOffset = 0; childOffset < childCount; ++childOffset) {
        HierarchyChildRef child = childRefs[firstChild + childOffset];
        uint slot;
        if (child.kind == 1u) {
            if (child.index >= nodeCount || !InRange(child.index, nextFirst, nextCapacity) ||
                !TryReserveNext(nextCapacity, slot)) {
                PoisonHierarchy(); return;
            }
            nextFrontier[slot + 1u] = child.index;
        } else if (child.kind == 0u) {
            if (child.index >= clusterCapacity || !TryReserveVisible(clusterCapacity, slot)) {
                PoisonHierarchy(); return;
            }
            visibleClusters[slot + 1u] = child.index;
        } else {
            PoisonHierarchy(); return;
        }
    }
}
