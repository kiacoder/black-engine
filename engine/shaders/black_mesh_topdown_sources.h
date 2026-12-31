#pragma once

// Canonical Black-Mesh top-down compute kernels. D3D12 compiles the HLSL
// variants through the platform compiler; Vulkan matches the GLSL variants
// to their checked-in build-time SPIR-V modules. Keep these strings byte-for-
// byte synchronized with the adjacent .hlsl/.comp source files.

namespace black::shaders {

inline constexpr char kHierarchyCullHlsl[] = R"(struct HierarchyNodeInput { float4 boundsMin; float4 boundsMax; uint4 meta; uint4 children; };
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
)";

inline constexpr char kHierarchyCullVulkanHlsl[] = R"(struct HierarchyNodeInput { float4 boundsMin; float4 boundsMax; uint4 meta; uint4 children; };
struct HierarchyChildRef { uint index; uint kind; };
[[vk::binding(0, 0)]] StructuredBuffer<uint> activeFrontier : register(t0);
[[vk::binding(1, 0)]] StructuredBuffer<HierarchyNodeInput> nodes : register(t1);
[[vk::binding(2, 0)]] StructuredBuffer<HierarchyChildRef> childRefs : register(t2);
[[vk::binding(3, 0)]] StructuredBuffer<float4> frustumPlanes : register(t3);
[[vk::binding(4, 0)]] RWStructuredBuffer<uint> nextFrontier : register(u0);
[[vk::binding(5, 0)]] RWStructuredBuffer<uint> visibleClusters : register(u1);
[[vk::binding(6, 0)]] RWStructuredBuffer<uint> nodeVisibility : register(u2);
[[vk::binding(7, 0)]] StructuredBuffer<uint> hierarchyLimits : register(t4);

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
)";

inline constexpr char kDispatchArgsHlsl[] = R"(StructuredBuffer<uint> activeFrontier : register(t0);
RWStructuredBuffer<uint> dispatchArgs : register(u0);
[numthreads(1, 1, 1)]
void main(uint3 dispatchId : SV_DispatchThreadID) {
    uint encodedCount = activeFrontier[0];
    uint activeCount = (encodedCount & 0x80000000u) != 0u ? 0u : encodedCount;
    dispatchArgs[0] = (activeCount / 64u) + ((activeCount % 64u) != 0u ? 1u : 0u);
    dispatchArgs[1] = 1u;
    dispatchArgs[2] = 1u;
}
)";

inline constexpr char kDispatchArgsVulkanHlsl[] = R"([[vk::binding(0, 0)]] StructuredBuffer<uint> activeFrontier : register(t0);
[[vk::binding(1, 0)]] RWStructuredBuffer<uint> dispatchArgs : register(u0);
[numthreads(1, 1, 1)]
void main(uint3 dispatchId : SV_DispatchThreadID) {
    uint encodedCount = activeFrontier[0];
    uint activeCount = (encodedCount & 0x80000000u) != 0u ? 0u : encodedCount;
    dispatchArgs[0] = (activeCount / 64u) + ((activeCount % 64u) != 0u ? 1u : 0u);
    dispatchArgs[1] = 1u;
    dispatchArgs[2] = 1u;
}
)";
inline constexpr char kLeafCullHlsl[] = R"(struct ClusterCullInput { float4 boundsMin; float4 boundsMax; uint4 draw; };
StructuredBuffer<uint> visibleClusters : register(t0);
StructuredBuffer<ClusterCullInput> clusters : register(t1);
StructuredBuffer<float4> frustumPlanes : register(t2);
RWStructuredBuffer<uint> args : register(u0);
RWStructuredBuffer<uint> drawCount : register(u1);

static const uint kOverflowBit = 0x80000000u;

bool TryReserveDraw(uint capacity, out uint slot) {
    slot = 0u;
    uint observed = drawCount[0];
    [loop] for (;;) {
        if ((observed & kOverflowBit) != 0u || observed >= capacity) return false;
        uint original;
        InterlockedCompareExchange(drawCount[0], observed, observed + 1u, original);
        if (original == observed) {
            slot = observed;
            return true;
        }
        observed = original;
    }
    return false;
}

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
    uint visibleCapacity = asuint(frustumPlanes[6].x);
    uint clusterCapacity = asuint(frustumPlanes[6].y);
    uint drawCapacity = asuint(frustumPlanes[6].z);
    if (visibleCapacity == 0u || clusterCapacity == 0u || drawCapacity == 0u) return;

    uint id = dispatchId.x;
    uint encodedCount = visibleClusters[0];
    if ((encodedCount & kOverflowBit) != 0u ||
        encodedCount > visibleCapacity || id >= encodedCount) return;

    uint clusterId = visibleClusters[id + 1u];
    if (clusterId >= clusterCapacity) return;
    ClusterCullInput cluster = clusters[clusterId];
    if (!IntersectsFrustum(cluster.boundsMin.xyz, cluster.boundsMax.xyz)) return;

    uint slot;
    if (!TryReserveDraw(drawCapacity, slot)) return;
    uint base = slot * 5u;
    args[base + 0u] = cluster.draw.x;
    args[base + 1u] = 1u;
    args[base + 2u] = cluster.draw.y;
    args[base + 3u] = cluster.draw.z;
    args[base + 4u] = 0u;
})";

inline constexpr char kLeafCullVulkanHlsl[] = R"(struct ClusterCullInput { float4 boundsMin; float4 boundsMax; uint4 draw; };
[[vk::binding(0, 0)]] StructuredBuffer<uint> visibleClusters : register(t0);
[[vk::binding(1, 0)]] StructuredBuffer<ClusterCullInput> clusters : register(t1);
[[vk::binding(2, 0)]] StructuredBuffer<float4> frustumPlanes : register(t2);
[[vk::binding(3, 0)]] RWStructuredBuffer<uint> args : register(u0);
[[vk::binding(4, 0)]] RWStructuredBuffer<uint> drawCount : register(u1);

static const uint kOverflowBit = 0x80000000u;

bool TryReserveDraw(uint capacity, out uint slot) {
    slot = 0u;
    uint observed = drawCount[0];
    [loop] for (;;) {
        if ((observed & kOverflowBit) != 0u || observed >= capacity) return false;
        uint original;
        InterlockedCompareExchange(drawCount[0], observed, observed + 1u, original);
        if (original == observed) {
            slot = observed;
            return true;
        }
        observed = original;
    }
    return false;
}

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
    uint visibleCapacity = asuint(frustumPlanes[6].x);
    uint clusterCapacity = asuint(frustumPlanes[6].y);
    uint drawCapacity = asuint(frustumPlanes[6].z);
    if (visibleCapacity == 0u || clusterCapacity == 0u || drawCapacity == 0u) return;

    uint id = dispatchId.x;
    uint encodedCount = visibleClusters[0];
    if ((encodedCount & kOverflowBit) != 0u ||
        encodedCount > visibleCapacity || id >= encodedCount) return;

    uint clusterId = visibleClusters[id + 1u];
    if (clusterId >= clusterCapacity) return;
    ClusterCullInput cluster = clusters[clusterId];
    if (!IntersectsFrustum(cluster.boundsMin.xyz, cluster.boundsMax.xyz)) return;

    uint slot;
    if (!TryReserveDraw(drawCapacity, slot)) return;
    uint base = slot * 5u;
    args[base + 0u] = cluster.draw.x;
    args[base + 1u] = 1u;
    args[base + 2u] = cluster.draw.y;
    args[base + 3u] = cluster.draw.z;
    args[base + 4u] = 0u;
})";

// Black-Mesh GPU LOD selection (atlas path): top-down projected-error
// traversal. Each active node either keeps its coarse representation (emit
// coarse clusters) or descends into finer children (emit base clusters at
// level 1). Node bounds/error are world-baked at atlas build time, so the
// selection needs only the camera parameters, not a per-entity transform.
inline constexpr char kLodSelectHlsl[] = R"(// Black-Mesh GPU LOD selection (atlas path): top-down projected-error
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
StructuredBuffer<uint> hierarchyLimits : register(t4);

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
)";

inline constexpr char kLodSelectVulkanHlsl[] = R"(// Black-Mesh GPU LOD selection (atlas path): top-down projected-error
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
)";

inline constexpr char kLodSelectGlsl[] = R"(#version 450
// Black-Mesh GPU LOD selection (atlas path): top-down projected-error traversal.
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
struct GpuLodNodeInput { vec4 boundsMin; vec4 boundsMax; vec4 misc; uvec4 meta; };
struct HierarchyChildRef { uint index; uint kind; }; // 0 base cluster, 1 node child, 2 coarse cluster
layout(std430, set = 0, binding = 0) readonly buffer ActiveFrontier { uint activeFrontier[]; };
layout(std430, set = 0, binding = 1) readonly buffer Nodes { GpuLodNodeInput nodes[]; };
layout(std430, set = 0, binding = 2) readonly buffer ChildRefs { HierarchyChildRef childRefs[]; };
layout(std430, set = 0, binding = 3) readonly buffer Params { vec4 params[]; };
layout(std430, set = 0, binding = 4) buffer NextFrontier { uint nextFrontier[]; };
layout(std430, set = 0, binding = 5) buffer SelectedClusters { uint selectedClusters[]; };
layout(std430, set = 0, binding = 6) readonly buffer HierarchyLimits { uint hierarchyLimits[]; };

const uint kOverflowBit = 0x80000000u;

void poisonSelected() {
    atomicOr(nextFrontier[0], kOverflowBit);
    atomicOr(selectedClusters[0], kOverflowBit);
}

bool tryReserveNext(uint capacity, out uint slot) {
    slot = 0u;
    uint observed = atomicAdd(nextFrontier[0], 0u);
    for (;;) {
        if ((observed & kOverflowBit) != 0u) return false;
        uint count = observed;
        if (count >= capacity) {
            atomicOr(nextFrontier[0], kOverflowBit);
            return false;
        }
        uint original = atomicCompSwap(nextFrontier[0], observed, count + 1u);
        if (original == observed) {
            slot = count;
            return true;
        }
        observed = original;
    }
}

bool tryReserveSelected(uint capacity, out uint slot) {
    slot = 0u;
    uint observed = atomicAdd(selectedClusters[0], 0u);
    for (;;) {
        if ((observed & kOverflowBit) != 0u) return false;
        uint count = observed;
        if (count >= capacity) {
            atomicOr(selectedClusters[0], kOverflowBit);
            return false;
        }
        uint original = atomicCompSwap(selectedClusters[0], observed, count + 1u);
        if (original == observed) {
            slot = count;
            return true;
        }
        observed = original;
    }
}

void main() {
    uint activeCount = activeFrontier[0];
    uint activeFirst = hierarchyLimits[0], activeCapacity = hierarchyLimits[1];
    uint nextFirst = hierarchyLimits[2], nextCapacity = hierarchyLimits[3];
    uint childRefCount = hierarchyLimits[5], baseCount = hierarchyLimits[7];
    if ((activeCount & kOverflowBit) != 0u || activeCount > activeCapacity) {
        poisonSelected();
        return;
    }

    uint slot = gl_GlobalInvocationID.x;
    if (slot >= activeCount) return;

    vec4 header = params[0];
    uint viewCount = floatBitsToUint(header.y);
    uint nodeCount = floatBitsToUint(header.z);
    uint selectedCapacity = floatBitsToUint(header.w);
    if (viewCount == 0u || viewCount > 4u || nodeCount != hierarchyLimits[4] ||
        selectedCapacity != hierarchyLimits[6] || baseCount > selectedCapacity) {
        poisonSelected();
        return;
    }
    uint nodeId = activeFrontier[slot + 1u];
    if (nodeId >= nodeCount || nodeId < activeFirst || nodeId - activeFirst >= activeCapacity) {
        poisonSelected();
        return;
    }

    GpuLodNodeInput node = nodes[nodeId];
    vec3 center = vec3(node.boundsMin.w, node.boundsMax.w, node.misc.x);
    float maximumPixels = 0.0;
    for (uint viewIndex = 0u; viewIndex < viewCount; ++viewIndex) {
        vec4 viewPosScale = params[1u + viewIndex * 2u];
        vec4 viewNear = params[2u + viewIndex * 2u];
        vec3 delta = center - viewPosScale.xyz;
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
        poisonSelected(); return;
    }

    for (uint childOffset = 0u; childOffset < childCount; ++childOffset) {
        HierarchyChildRef child = childRefs[firstChild + childOffset];
        if (child.kind > 2u ||
            (child.kind == 1u && (child.index >= nodeCount || child.index < nextFirst ||
                                  child.index - nextFirst >= nextCapacity)) ||
            (child.kind != 1u && (child.index >= selectedCapacity ||
                (child.kind == 0u ? child.index >= baseCount : child.index < baseCount)))) {
            poisonSelected();
            return;
        }

        uint target;
        if (descend && child.kind == 1u) {
            if (!tryReserveNext(nextCapacity, target)) {
                poisonSelected();
                return;
            }
            nextFrontier[target + 1u] = child.index;
        } else if ((descend && child.kind == 0u) || (!descend && child.kind == 2u)) {
            if (!tryReserveSelected(selectedCapacity, target)) {
                poisonSelected(); return;
            }
            selectedClusters[target + 1u] = child.index;
        }
    }
}
)";

inline constexpr char kHierarchyCullGlsl[] = R"(#version 450
// Compact visible-node frontier traversal; child references are parent-local ranges.
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
struct HierarchyNodeInput { vec4 boundsMin; vec4 boundsMax; uvec4 meta; uvec4 children; };
struct HierarchyChildRef { uint index; uint kind; };
layout(std430, set = 0, binding = 0) readonly buffer ActiveFrontier { uint activeFrontier[]; };
layout(std430, set = 0, binding = 1) readonly buffer Nodes { HierarchyNodeInput nodes[]; };
layout(std430, set = 0, binding = 2) readonly buffer ChildRefs { HierarchyChildRef childRefs[]; };
layout(std430, set = 0, binding = 3) readonly buffer Frustum { vec4 planes[6]; };
layout(std430, set = 0, binding = 4) buffer NextFrontier { uint nextFrontier[]; };
layout(std430, set = 0, binding = 5) buffer VisibleClusters { uint visibleClusters[]; };
layout(std430, set = 0, binding = 6) buffer NodeVisibility { uint nodeVisibility[]; };
layout(std430, set = 0, binding = 7) readonly buffer HierarchyLimits { uint hierarchyLimits[]; };

bool intersectsFrustum(vec3 boundsMin, vec3 boundsMax) {
    for (uint p = 0; p < 6; ++p) {
        vec4 plane = planes[p];
        float planeScale = max(max(abs(plane.x), abs(plane.y)),
                               max(abs(plane.z), abs(plane.w)));
        if (isnan(planeScale) || isinf(planeScale) || planeScale <= 0.0) continue;
        vec3 normal = plane.xyz / planeScale;
        float distance = plane.w / planeScale;
        vec3 positive = mix(boundsMin, boundsMax, greaterThanEqual(normal, vec3(0.0)));
        vec3 terms = normal * positive;
        float signedMaximum = distance + terms.x + terms.y + terms.z;
        float magnitude = abs(distance) + abs(terms.x) + abs(terms.y) + abs(terms.z);
        if (isnan(signedMaximum) || isinf(signedMaximum) ||
            isnan(magnitude) || isinf(magnitude)) continue;
        if (signedMaximum < -1.9073486328125e-6 * magnitude) return false;
    }
    return true;
}

const uint kOverflowBit = 0x80000000u;

void poisonHierarchy() {
    atomicOr(nextFrontier[0], kOverflowBit);
    atomicOr(visibleClusters[0], kOverflowBit);
}

bool inRange(uint id, uint first, uint count) {
    return id >= first && id - first < count;
}
bool tryReserveNext(uint capacity, out uint slot) {
    slot = 0u;
    uint observed = atomicAdd(nextFrontier[0], 0u);
    for (;;) {
        if ((observed & kOverflowBit) != 0u || observed >= capacity) return false;
        uint original = atomicCompSwap(nextFrontier[0], observed, observed + 1u);
        if (original == observed) {
            slot = observed;
            return true;
        }
        observed = original;
    }
}

bool tryReserveVisible(uint capacity, out uint slot) {
    slot = 0u;
    uint observed = atomicAdd(visibleClusters[0], 0u);
    for (;;) {
        if ((observed & kOverflowBit) != 0u || observed >= capacity) return false;
        uint original = atomicCompSwap(visibleClusters[0], observed, observed + 1u);
        if (original == observed) {
            slot = observed;
            return true;
        }
        observed = original;
    }
}

void main() {
    uint localId = gl_GlobalInvocationID.x;
    uint activeCount = activeFrontier[0];
    uint activeFirst = hierarchyLimits[0], activeCapacity = hierarchyLimits[1];
    uint nextFirst = hierarchyLimits[2], nextCapacity = hierarchyLimits[3];
    uint nodeCount = hierarchyLimits[4], childRefCount = hierarchyLimits[5];
    uint clusterCapacity = hierarchyLimits[6], fanout = hierarchyLimits[7];
    if ((activeCount & kOverflowBit) != 0u || activeCount > activeCapacity) {
        poisonHierarchy(); return;
    }
    if (localId >= activeCount) return;
    uint nodeId = activeFrontier[localId + 1u];
    if (nodeId >= nodeCount || !inRange(nodeId, activeFirst, activeCapacity)) {
        poisonHierarchy(); return;
    }
    HierarchyNodeInput node = nodes[nodeId];
    uint firstChild = node.meta.w;
    uint childCount = node.children.x;
    if (childCount < 2u || childCount > fanout || firstChild > childRefCount ||
        childCount > childRefCount - firstChild) {
        poisonHierarchy(); return;
    }
    if (!intersectsFrustum(node.boundsMin.xyz, node.boundsMax.xyz)) return;

    nodeVisibility[nodeId] = 1u;
    for (uint childOffset = 0; childOffset < childCount; ++childOffset) {
        HierarchyChildRef child = childRefs[firstChild + childOffset];
        uint slot;
        if (child.kind == 1u) {
            if (child.index >= nodeCount || !inRange(child.index, nextFirst, nextCapacity) ||
                !tryReserveNext(nextCapacity, slot)) {
                poisonHierarchy(); return;
            }
            nextFrontier[slot + 1u] = child.index;
        } else if (child.kind == 0u) {
            if (child.index >= clusterCapacity || !tryReserveVisible(clusterCapacity, slot)) {
                poisonHierarchy(); return;
            }
            visibleClusters[slot + 1u] = child.index;
        } else {
            poisonHierarchy(); return;
        }
    }
}
)";

inline constexpr char kLeafCullGlsl[] = R"(#version 450
// GPU compact leaf emission from the visible hierarchy frontier.
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
struct ClusterCullInput { vec4 boundsMin; vec4 boundsMax; uvec4 draw; };
layout(std430, set = 0, binding = 0) readonly buffer VisibleClusters { uint visibleClusters[]; };
layout(std430, set = 0, binding = 1) readonly buffer Clusters { ClusterCullInput clusters[]; };
layout(std430, set = 0, binding = 2) readonly buffer Frustum { vec4 planes[]; };
layout(std430, set = 0, binding = 3) writeonly buffer Arguments { uint args[]; };
layout(std430, set = 0, binding = 4) buffer DrawCount { uint drawCount[]; };

const uint kOverflowBit = 0x80000000u;

bool tryReserveDraw(uint capacity, out uint slot) {
    slot = 0u;
    uint observed = drawCount[0];
    for (;;) {
        if ((observed & kOverflowBit) != 0u || observed >= capacity) return false;
        uint original = atomicCompSwap(drawCount[0], observed, observed + 1u);
        if (original == observed) {
            slot = observed;
            return true;
        }
        observed = original;
    }
    return false;
}

bool intersectsFrustum(vec3 boundsMin, vec3 boundsMax) {
    for (uint p = 0; p < 6; ++p) {
        vec4 plane = planes[p];
        float planeScale = max(max(abs(plane.x), abs(plane.y)),
                               max(abs(plane.z), abs(plane.w)));
        if (isnan(planeScale) || isinf(planeScale) || planeScale <= 0.0) continue;
        vec3 normal = plane.xyz / planeScale;
        float distance = plane.w / planeScale;
        vec3 positive = mix(boundsMin, boundsMax, greaterThanEqual(normal, vec3(0.0)));
        vec3 terms = normal * positive;
        float signedMaximum = distance + terms.x + terms.y + terms.z;
        float magnitude = abs(distance) + abs(terms.x) + abs(terms.y) + abs(terms.z);
        if (isnan(signedMaximum) || isinf(signedMaximum) ||
            isnan(magnitude) || isinf(magnitude)) continue;
        if (signedMaximum < -1.9073486328125e-6 * magnitude) return false;
    }
    return true;
}

void main() {
    uint visibleCapacity = floatBitsToUint(planes[6].x);
    uint clusterCapacity = floatBitsToUint(planes[6].y);
    uint drawCapacity = floatBitsToUint(planes[6].z);
    if (visibleCapacity == 0u || clusterCapacity == 0u || drawCapacity == 0u) return;

    uint id = gl_GlobalInvocationID.x;
    uint encodedCount = visibleClusters[0];
    if ((encodedCount & kOverflowBit) != 0u ||
        encodedCount > visibleCapacity || id >= encodedCount) return;
    uint clusterId = visibleClusters[id + 1u];
    if (clusterId >= clusterCapacity) return;
    ClusterCullInput cluster = clusters[clusterId];
    if (!intersectsFrustum(cluster.boundsMin.xyz, cluster.boundsMax.xyz)) return;
    uint slot;
    if (!tryReserveDraw(drawCapacity, slot)) return;
    uint base = slot * 5u;
    args[base + 0u] = cluster.draw.x;
    args[base + 1u] = 1u;
    args[base + 2u] = cluster.draw.y;
    args[base + 3u] = cluster.draw.z;
    args[base + 4u] = 0u;
})";


inline constexpr char kHzbReduceHlsl[] = R"(StructuredBuffer<float> depthInput : register(t0);
StructuredBuffer<uint> params : register(t1);
RWStructuredBuffer<float> pyramid : register(u0);

[numthreads(8, 8, 1)]
void main(uint3 dispatchId : SV_DispatchThreadID) {
    uint x = dispatchId.x;
    uint y = dispatchId.y;
    uint sourceKind = params[0];
    uint sourceOffset = params[1];
    uint sourceWidth = params[2];
    uint sourceHeight = params[3];
    uint sourceStride = params[4];
    uint destinationOffset = params[5];
    uint destinationWidth = params[6];
    uint destinationHeight = params[7];
    if (x >= destinationWidth || y >= destinationHeight) return;

    float value;
    if (sourceKind == 0u) {
        value = depthInput[y * sourceStride + x];
    } else {
        uint x0 = x * 2u;
        uint y0 = y * 2u;
        uint x1 = min(x0 + 1u, sourceWidth - 1u);
        uint y1 = min(y0 + 1u, sourceHeight - 1u);
        float a = pyramid[sourceOffset + y0 * sourceWidth + x0];
        float b = pyramid[sourceOffset + y0 * sourceWidth + x1];
        float c = pyramid[sourceOffset + y1 * sourceWidth + x0];
        float d = pyramid[sourceOffset + y1 * sourceWidth + x1];
        value = max(max(a, b), max(c, d));
    }
    pyramid[destinationOffset + y * destinationWidth + x] = value;
}
)";

inline constexpr char kHzbReduceGlsl[] = R"(#version 450
layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(std430, set = 0, binding = 0) readonly buffer DepthInput {
    float depthInput[];
};
layout(std430, set = 0, binding = 1) readonly buffer Params {
    uint params[];
};
layout(std430, set = 0, binding = 2) buffer Pyramid {
    float pyramid[];
};

void main() {
    uint x = gl_GlobalInvocationID.x;
    uint y = gl_GlobalInvocationID.y;
    uint sourceKind = params[0];
    uint sourceOffset = params[1];
    uint sourceWidth = params[2];
    uint sourceHeight = params[3];
    uint sourceStride = params[4];
    uint destinationOffset = params[5];
    uint destinationWidth = params[6];
    uint destinationHeight = params[7];
    if (x >= destinationWidth || y >= destinationHeight) return;

    float value;
    if (sourceKind == 0u) {
        value = depthInput[y * sourceStride + x];
    } else {
        uint x0 = x * 2u;
        uint y0 = y * 2u;
        uint x1 = min(x0 + 1u, sourceWidth - 1u);
        uint y1 = min(y0 + 1u, sourceHeight - 1u);
        float a = pyramid[sourceOffset + y0 * sourceWidth + x0];
        float b = pyramid[sourceOffset + y0 * sourceWidth + x1];
        float c = pyramid[sourceOffset + y1 * sourceWidth + x0];
        float d = pyramid[sourceOffset + y1 * sourceWidth + x1];
        value = max(max(a, b), max(c, d));
    }
    pyramid[destinationOffset + y * destinationWidth + x] = value;
}
)";

inline constexpr char kHzbQueryHlsl[] = R"(StructuredBuffer<float> pyramid : register(t0);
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
)";

inline constexpr char kHzbQueryGlsl[] = R"(#version 450
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
layout(std430, set = 0, binding = 0) readonly buffer Pyramid { float pyramid[]; };
layout(std430, set = 0, binding = 1) readonly buffer Metadata { uint metadata[]; };
layout(std430, set = 0, binding = 2) readonly buffer Queries { uint queries[]; };
layout(std430, set = 0, binding = 3) buffer Results { uint results[]; };
void main() {
    uint id = gl_GlobalInvocationID.x;
    uint queryCount = queries[0];
    if (id >= queryCount) return;
    uint q = 1u + id * 6u;
    uint minX = queries[q + 0u];
    uint minY = queries[q + 1u];
    uint maxX = queries[q + 2u];
    uint maxY = queries[q + 3u];
    float nearestDepth = uintBitsToFloat(queries[q + 4u]);
    float depthBias = uintBitsToFloat(queries[q + 5u]);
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
)";

inline constexpr char kPageRequestsHlsl[] = R"(StructuredBuffer<uint> selectedClusters : register(t0);
StructuredBuffer<uint> pageTable : register(t1);
RWStructuredBuffer<uint> pageFlags : register(u0);
RWStructuredBuffer<uint> pageRequests : register(u1);

static const uint kOverflowBit = 0x80000000u;

void PoisonRequests() {
    uint ignored;
    InterlockedOr(pageRequests[0], kOverflowBit, ignored);
}

bool TryReserveRequest(uint capacity, out uint slot) {
    slot = 0u;
    uint observed = pageRequests[0];
    [loop] for (;;) {
        if ((observed & kOverflowBit) != 0u) return false;
        if (observed >= capacity) {
            PoisonRequests();
            return false;
        }
        uint original;
        InterlockedCompareExchange(
            pageRequests[0], observed, observed + 1u, original);
        if (original == observed) {
            slot = observed;
            return true;
        }
        observed = original;
    }
}

[numthreads(64, 1, 1)]
void main(uint3 dispatchId : SV_DispatchThreadID) {
    uint encodedSelected = selectedClusters[0];
    if ((encodedSelected & kOverflowBit) != 0u) {
        PoisonRequests();
        return;
    }

    uint id = dispatchId.x;
    if (id >= encodedSelected) return;

    uint clusterCount = pageTable[0];
    uint pageCount = pageTable[1];
    uint clusterId = selectedClusters[id + 1u];
    if (clusterId >= clusterCount || pageCount == 0u) {
        PoisonRequests();
        return;
    }

    uint pageId = pageTable[clusterId + 2u];
    if (pageId >= pageCount) {
        PoisonRequests();
        return;
    }
    uint residencyOffset = clusterCount + 2u;
    if (pageTable[residencyOffset + pageId] != 0u) return;

    uint originalFlag;
    InterlockedCompareExchange(pageFlags[pageId], 0u, 1u, originalFlag);
    if (originalFlag != 0u) return;

    uint slot;
    if (!TryReserveRequest(pageCount, slot)) return;
    pageRequests[slot + 1u] = pageId;
}
)";

inline constexpr char kPageRequestsGlsl[] = R"(#version 450
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

layout(std430, set = 0, binding = 0) readonly buffer SelectedClusters {
    uint selectedClusters[];
};
layout(std430, set = 0, binding = 1) readonly buffer PageTable {
    uint pageTable[];
};
layout(std430, set = 0, binding = 2) buffer PageFlags {
    uint pageFlags[];
};
layout(std430, set = 0, binding = 3) buffer PageRequests {
    uint pageRequests[];
};

const uint kOverflowBit = 0x80000000u;

void poisonRequests() {
    atomicOr(pageRequests[0], kOverflowBit);
}

bool tryReserveRequest(uint capacity, out uint slot) {
    slot = 0u;
    uint observed = pageRequests[0];
    for (;;) {
        if ((observed & kOverflowBit) != 0u) return false;
        if (observed >= capacity) {
            poisonRequests();
            return false;
        }
        uint original = atomicCompSwap(
            pageRequests[0], observed, observed + 1u);
        if (original == observed) {
            slot = observed;
            return true;
        }
        observed = original;
    }
}

void main() {
    uint encodedSelected = selectedClusters[0];
    if ((encodedSelected & kOverflowBit) != 0u) {
        poisonRequests();
        return;
    }

    uint id = gl_GlobalInvocationID.x;
    if (id >= encodedSelected) return;

    uint clusterCount = pageTable[0];
    uint pageCount = pageTable[1];
    uint clusterId = selectedClusters[id + 1u];
    if (clusterId >= clusterCount || pageCount == 0u) {
        poisonRequests();
        return;
    }

    uint pageId = pageTable[clusterId + 2u];
    if (pageId >= pageCount) {
        poisonRequests();
        return;
    }
    uint residencyOffset = clusterCount + 2u;
    if (pageTable[residencyOffset + pageId] != 0u) return;

    uint originalFlag = atomicCompSwap(pageFlags[pageId], 0u, 1u);
    if (originalFlag != 0u) return;

    uint slot;
    if (!tryReserveRequest(pageCount, slot)) return;
    pageRequests[slot + 1u] = pageId;
}
)";

} // namespace black::shaders
