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
)";

inline constexpr char kDispatchArgsHlsl[] = R"(StructuredBuffer<uint> activeFrontier : register(t0);
RWStructuredBuffer<uint> dispatchArgs : register(u0);
[numthreads(1, 1, 1)]
void main(uint3 dispatchId : SV_DispatchThreadID) {
    uint activeCount = activeFrontier[0];
    dispatchArgs[0] = (activeCount / 64u) + ((activeCount % 64u) != 0u ? 1u : 0u);
    dispatchArgs[1] = 1u;
    dispatchArgs[2] = 1u;
}
)";

inline constexpr char kDispatchArgsVulkanHlsl[] = R"([[vk::binding(0, 0)]] StructuredBuffer<uint> activeFrontier : register(t0);
[[vk::binding(1, 0)]] RWStructuredBuffer<uint> dispatchArgs : register(u0);
[numthreads(1, 1, 1)]
void main(uint3 dispatchId : SV_DispatchThreadID) {
    uint activeCount = activeFrontier[0];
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
)";

inline constexpr char kLeafCullVulkanHlsl[] = R"(struct ClusterCullInput { float4 boundsMin; float4 boundsMax; uint4 draw; };
[[vk::binding(0, 0)]] StructuredBuffer<uint> visibleClusters : register(t0);
[[vk::binding(1, 0)]] StructuredBuffer<ClusterCullInput> clusters : register(t1);
[[vk::binding(2, 0)]] StructuredBuffer<float4> frustumPlanes : register(t2);
[[vk::binding(3, 0)]] RWStructuredBuffer<uint> args : register(u0);
[[vk::binding(4, 0)]] RWStructuredBuffer<uint> drawCount : register(u1);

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
    uint localId = gl_GlobalInvocationID.x;
    uint activeCount = activeFrontier[0];
    if (localId >= activeCount) return;
    uint nodeId = activeFrontier[localId + 1u];
    HierarchyNodeInput node = nodes[nodeId];
    if (!intersectsFrustum(node.boundsMin.xyz, node.boundsMax.xyz)) return;

    nodeVisibility[nodeId] = 1u;
    uint firstChild = node.meta.w;
    uint childCount = node.children.x;
    for (uint childOffset = 0; childOffset < childCount; ++childOffset) {
        HierarchyChildRef child = childRefs[firstChild + childOffset];
        if (child.kind == 1u) {
            uint slot = atomicAdd(nextFrontier[0], 1u);
            nextFrontier[slot + 1u] = child.index;
        } else {
            uint slot = atomicAdd(visibleClusters[0], 1u);
            visibleClusters[slot + 1u] = child.index;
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
layout(std430, set = 0, binding = 2) readonly buffer Frustum { vec4 planes[6]; };
layout(std430, set = 0, binding = 3) writeonly buffer Arguments { uint args[]; };
layout(std430, set = 0, binding = 4) buffer DrawCount { uint drawCount[]; };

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
    uint id = gl_GlobalInvocationID.x;
    if (id >= visibleClusters[0]) return;
    uint clusterId = visibleClusters[id + 1u];
    ClusterCullInput cluster = clusters[clusterId];
    if (!intersectsFrustum(cluster.boundsMin.xyz, cluster.boundsMax.xyz)) return;
    uint slot = atomicAdd(drawCount[0], 1u);
    uint base = slot * 5u;
    args[base + 0u] = cluster.draw.x;
    args[base + 1u] = 1u;
    args[base + 2u] = cluster.draw.y;
    args[base + 3u] = cluster.draw.z;
    args[base + 4u] = 0u;
}
)";

} // namespace black::shaders
