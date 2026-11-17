// Black-Mesh GPU LOD selection (atlas path): top-down projected-error
// traversal. Keep byte-for-byte in sync with kLodSelectHlsl in
// black_mesh_topdown_sources.h.
struct GpuLodNodeInput { float4 boundsMin; float4 boundsMax; float4 misc; uint4 meta; };
struct HierarchyChildRef { uint index; uint kind; }; // 0 base cluster, 1 node child, 2 coarse cluster
StructuredBuffer<uint> activeFrontier : register(t0);
StructuredBuffer<GpuLodNodeInput> nodes : register(t1);
StructuredBuffer<HierarchyChildRef> childRefs : register(t2);
StructuredBuffer<float4> params : register(t3); // [0]: threshold, uintBits(viewCount), uintBits(nodeCount), uintBits(clusterCapacity); then 2 float4/view: camera.xyz+projScale, nearPlane
RWStructuredBuffer<uint> nextFrontier : register(u0);
RWStructuredBuffer<uint> selectedClusters : register(u1);

static const uint kOverflowBit = 0x80000000u;

void PoisonSelected() {
    uint ignored;
    InterlockedOr(selectedClusters[0], kOverflowBit, ignored);
}

bool TryReserveNext(uint capacity, out uint slot) {
    slot = 0u;
    uint observed = nextFrontier[0];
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
    uint observed = selectedClusters[0];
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
    if ((activeCount & kOverflowBit) != 0u) {
        PoisonSelected();
        return;
    }

    uint slot = dispatchId.x;
    if (slot >= activeCount) return;

    float4 header = params[0];
    uint viewCount = asuint(header.y);
    uint nodeCount = asuint(header.z);
    uint selectedCapacity = asuint(header.w);
    if (viewCount == 0u || viewCount > 4u) {
        PoisonSelected();
        return;
    }
    uint nodeId = activeFrontier[slot + 1];
    if (nodeId >= nodeCount) {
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
    uint nextCapacity = node.meta.w;

    for (uint childOffset = 0; childOffset < childCount; ++childOffset) {
        HierarchyChildRef child = childRefs[firstChild + childOffset];
        if (child.kind > 2u) {
            PoisonSelected();
            return;
        }

        uint target;
        if (descend && child.kind == 1u) {
            if (child.index >= nodeCount || !TryReserveNext(nextCapacity, target)) {
                PoisonSelected();
                return;
            }
            nextFrontier[target + 1] = child.index;
        } else if ((descend && child.kind == 0u) || (!descend && child.kind == 2u)) {
            if (child.index >= selectedCapacity || !TryReserveSelected(selectedCapacity, target))
                return;
            selectedClusters[target + 1] = child.index;
        }
    }
}
