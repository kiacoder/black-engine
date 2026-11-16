#pragma once

// Canonical Black-Mesh top-down compute kernels. D3D12 compiles the HLSL
// variants through the platform compiler; Vulkan matches the GLSL variants
// to their checked-in build-time SPIR-V modules. Keep these strings byte-for-
// byte synchronized with the adjacent .hlsl/.comp source files.

namespace black::shaders {

inline constexpr char kHierarchyCullHlsl[] = R"(struct HierarchyNodeInput { float4 boundsMin; float4 boundsMax; uint4 meta; };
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
)";

inline constexpr char kLeafCullHlsl[] = R"(struct ClusterCullInput { float4 boundsMin; float4 boundsMax; uint4 draw; };
StructuredBuffer<ClusterCullInput> clusters : register(t0);
StructuredBuffer<float4> frustumPlanes : register(t1);
StructuredBuffer<uint> params : register(t2);
StructuredBuffer<uint> nodeVisibility : register(t3);
RWStructuredBuffer<uint> args : register(u0);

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
)";

inline constexpr char kHierarchyCullGlsl[] = R"(#version 450
// Black-Mesh: one top-down hierarchy level per dispatch.
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
struct HierarchyNodeInput { vec4 boundsMin; vec4 boundsMax; uvec4 meta; };
layout(std430, set = 0, binding = 0) readonly buffer Nodes { HierarchyNodeInput nodes[]; };
layout(std430, set = 0, binding = 1) readonly buffer Frustum { vec4 planes[6]; };
layout(std430, set = 0, binding = 2) readonly buffer Params { uint counts[2]; };
layout(std430, set = 0, binding = 3) buffer Visibility { uint nodeVisibility[]; };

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
        // 16 float32 epsilons times the evaluated magnitude: uncertain
        // boundary/overflow cases stay visible rather than false-negative.
        if (signedMaximum < -1.9073486328125e-6 * magnitude) return false;
    }
    return true;
}

void main() {
    uint localId = gl_GlobalInvocationID.x;
    if (localId >= counts[0]) return;
    HierarchyNodeInput node = nodes[localId];
    uint parent = node.meta.x;
    uint parentCount = counts[1];
    // Keep speculatively evaluated root-parent lookups inside the visibility buffer.
    uint safeParent = parent < parentCount ? parent : 0u;
    bool visible = parent == 0xffffffffu;
    if (parent != 0xffffffffu) {
        visible = parent < parentCount && nodeVisibility[safeParent] != 0u;
    }
    if (visible) visible = intersectsFrustum(node.boundsMin.xyz, node.boundsMax.xyz);
    if (node.meta.z < counts[1]) nodeVisibility[node.meta.z] = visible ? 1u : 0u;
}
)";

inline constexpr char kLeafCullGlsl[] = R"(#version 450
// Black-Mesh: final cluster frustum test and fixed-slot indirect command emission.
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
struct ClusterCullInput { vec4 boundsMin; vec4 boundsMax; uvec4 draw; };
layout(std430, set = 0, binding = 0) readonly buffer Clusters { ClusterCullInput clusters[]; };
layout(std430, set = 0, binding = 1) readonly buffer Frustum { vec4 planes[6]; };
layout(std430, set = 0, binding = 2) readonly buffer Params { uint counts[2]; };
layout(std430, set = 0, binding = 3) readonly buffer Visibility { uint nodeVisibility[]; };
layout(std430, set = 0, binding = 4) writeonly buffer Arguments { uint args[]; };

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
        // 16 float32 epsilons times the evaluated magnitude: uncertain
        // boundary/overflow cases stay visible rather than false-negative.
        if (signedMaximum < -1.9073486328125e-6 * magnitude) return false;
    }
    return true;
}

void main() {
    uint id = gl_GlobalInvocationID.x;
    if (id >= counts[0]) return;
    ClusterCullInput cluster = clusters[id];
    uint parent = cluster.draw.w;
    uint parentCount = counts[1];
    // The root sentinel must never become an out-of-range visibility-buffer address.
    uint safeParent = parent < parentCount ? parent : 0u;
    bool visible = parent == 0xffffffffu;
    if (parent != 0xffffffffu) {
        visible = parent < parentCount && nodeVisibility[safeParent] != 0u;
    }
    if (visible) visible = intersectsFrustum(cluster.boundsMin.xyz, cluster.boundsMax.xyz);
    uint base = id * 5u;
    args[base + 0u] = visible ? cluster.draw.x : 0u;
    args[base + 1u] = visible ? 1u : 0u;
    args[base + 2u] = cluster.draw.y;
    args[base + 3u] = cluster.draw.z;
    args[base + 4u] = 0u;
}
)";

} // namespace black::shaders
