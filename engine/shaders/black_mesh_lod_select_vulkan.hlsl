// Black-Mesh GPU LOD selection (atlas path): top-down projected-error
// traversal. Keep byte-for-byte in sync with kLodSelectHlsl in
// black_mesh_topdown_sources.h.
struct GpuLodNodeInput { float4 boundsMin; float4 boundsMax; float4 misc; uint4 meta; };
struct HierarchyChildRef { uint index; uint kind; }; // 0 base cluster, 1 node child, 2 coarse cluster
[[vk::binding(0, 0)]] StructuredBuffer<uint> activeFrontier : register(t0);
[[vk::binding(1, 0)]] StructuredBuffer<GpuLodNodeInput> nodes : register(t1);
[[vk::binding(2, 0)]] StructuredBuffer<HierarchyChildRef> childRefs : register(t2);
[[vk::binding(3, 0)]] StructuredBuffer<float4> params : register(t3); // [0]: threshold, uintBits(viewCount), uintBits(nodeCount), uintBits(clusterCapacity); then 2 float4/view: camera.xyz+projScale, nearPlane
[[vk::binding(4, 0)]] RWStructuredBuffer<uint> nextFrontier : register(u0);
[[vk::binding(5, 0)]] RWStructuredBuffer<uint> selectedClusters : register(u1);
[[vk::binding(6, 0)]] StructuredBuffer<uint> hierarchyLimits : register(t4);

static const uint kOverflowBit = 0x80000000u;

void PoisonSelected() {
    uint ignored;
    InterlockedOr(nextFrontier[0], kOverflowBit, ignored);
    InterlockedOr(selectedClusters[0], kOverflowBit, ignored);
}

bool TryReserveNext(uint capacity, out uint slot) {
    slot = 0u;
    uint observed;
    InterlockedAdd(nextFrontier[0], 0u, observed);
    [loop] for (;;) {
        if ((observed & kOverflowBit) != 0u) return false;
        uint count = observed;
        if (count >= capacity) {
            uint ignored;
            InterlockedOr(nextFrontier[0], kOverflowBit, ignored);
            return false;
        }
        uint original;
        InterlockedCompareExchange(nextFrontier[0], observed, count + 1u, original);
        if (original == observed) {
            slot = count;
            return true;
        }
        observed = original;
    }
    return false;
}

bool TryReserveSelected(uint capacity, out uint slot) {
    slot = 0u;
    uint observed;
    InterlockedAdd(selectedClusters[0], 0u, observed);
    [loop] for (;;) {
        if ((observed & kOverflowBit) != 0u) return false;
        uint count = observed;
        if (count >= capacity) {
            uint ignored;
            InterlockedOr(selectedClusters[0], kOverflowBit, ignored);
            return false;
        }
        uint original;
        InterlockedCompareExchange(selectedClusters[0], observed, count + 1u, original);
        if (original == observed) {
            slot = count;
            return true;
        }
        observed = original;
    }
    return false;
}

[numthreads(64, 1, 1)]
void main(uint3 dispatchId : SV_DispatchThreadID) {
    uint activeCount = activeFrontier[0];
    uint activeFirst = hierarchyLimits[0], activeCapacity = hierarchyLimits[1];
    uint nextFirst = hierarchyLimits[2], nextCapacity = hierarchyLimits[3];
    uint childRefCount = hierarchyLimits[5], baseCount = hierarchyLimits[7];
    if ((activeCount & kOverflowBit) != 0u || activeCount > activeCapacity) {
        PoisonSelected();
        return;
    }

    uint slot = dispatchId.x;
    if (slot >= activeCount) return;

    float4 header = params[0];
    uint viewCount = asuint(header.y);
    uint nodeCount = asuint(header.z);
    uint selectedCapacity = asuint(header.w);
    if (viewCount == 0u || viewCount > 4u || nodeCount != hierarchyLimits[4] ||
        selectedCapacity != hierarchyLimits[6] || baseCount > selectedCapacity) {
        PoisonSelected();
        return;
    }
    uint nodeId = activeFrontier[slot + 1];
    if (nodeId >= nodeCount || nodeId < activeFirst || nodeId - activeFirst >= activeCapacity) {
        PoisonSelected();
        return;
    }

    GpuLodNodeInput node = nodes[nodeId];
    float3 center = float3(node.boundsMin.w, node.boundsMax.w, node.misc.x);
    float maximumPixels = 0.0f;
    [loop] for (uint viewIndex = 0u; viewIndex < viewCount; ++viewIndex) {
        float4 viewPosScale = params[1u + viewIndex * 2u];
        float4 viewNear = params[2u + viewIndex * 2u];
        float3 delta = center - viewPosScale.xyz;
        float distance = length(delta);
        float nearest = max(distance - node.misc.y, viewNear.x);
        float pixels = node.misc.z * viewPosScale.w / nearest;
        maximumPixels = max(maximumPixels, pixels);
    }
    bool descend = maximumPixels > header.x;
    uint firstChild = node.meta.y;
    uint childCount = node.meta.z;
    if (node.meta.w != nextCapacity || firstChild > childRefCount ||
        childCount > childRefCount - firstChild) {
        PoisonSelected(); return;
    }

    for (uint childOffset = 0; childOffset < childCount; ++childOffset) {
        HierarchyChildRef child = childRefs[firstChild + childOffset];
        if (child.kind > 2u ||
            (child.kind == 1u && (child.index >= nodeCount || child.index < nextFirst ||
                                  child.index - nextFirst >= nextCapacity)) ||
            (child.kind != 1u && (child.index >= selectedCapacity ||
                (child.kind == 0u ? child.index >= baseCount : child.index < baseCount)))) {
            PoisonSelected();
            return;
        }

        uint target;
        if (descend && child.kind == 1u) {
            if (!TryReserveNext(nextCapacity, target)) {
                PoisonSelected();
                return;
            }
            nextFrontier[target + 1] = child.index;
        } else if ((descend && child.kind == 0u) || (!descend && child.kind == 2u)) {
            if (!TryReserveSelected(selectedCapacity, target)) {
                PoisonSelected(); return;
            }
            selectedClusters[target + 1] = child.index;
        }
    }
}
