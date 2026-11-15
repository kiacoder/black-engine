// Black-Mesh: conservative GPU hierarchy + leaf frustum culling.
struct ClusterCullInput { float4 boundsMin; float4 boundsMax; uint4 draw; };
struct HierarchyNodeInput { float4 boundsMin; float4 boundsMax; uint4 meta; };
struct DrawIndexedArgs { uint indexCountPerInstance; uint instanceCount; uint firstIndex; int vertexOffset; uint firstInstance; };
StructuredBuffer<ClusterCullInput> clusters : register(t0);
StructuredBuffer<float4> frustumPlanes : register(t1);
StructuredBuffer<uint> params : register(t2);
StructuredBuffer<HierarchyNodeInput> hierarchyNodes : register(t3);
RWStructuredBuffer<DrawIndexedArgs> args : register(u0);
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
    bool visible = true;
    uint parent = cluster.draw.w;
    uint visited = 0;
    while (parent != 0xffffffffu && visited < params[1]) {
        uint safeParent = parent < params[1] ? parent : 0u;
        if (parent >= params[1]) { visible = false; break; }
        HierarchyNodeInput node = hierarchyNodes[safeParent];
        if (!IntersectsFrustum(node.boundsMin.xyz, node.boundsMax.xyz)) {
            visible = false;
            break;
        }
        parent = node.meta.x;
        ++visited;
    }
    if (parent != 0xffffffffu && visited >= params[1]) visible = false;
    if (visible) visible = IntersectsFrustum(cluster.boundsMin.xyz, cluster.boundsMax.xyz);
    DrawIndexedArgs command;
    command.indexCountPerInstance = visible ? cluster.draw.x : 0;
    command.instanceCount = visible ? 1 : 0;
    command.firstIndex = cluster.draw.y;
    command.vertexOffset = (int)cluster.draw.z;
    command.firstInstance = 0;
    args[id] = command;
}
