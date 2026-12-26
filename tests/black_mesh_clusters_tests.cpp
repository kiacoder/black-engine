#include "black_mesh_clusters.h"
#include "black_mesh_native_cluster_raster.h"
#include "black_mesh_shadow_source_ranges.h"
#include "material_asset.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <map>
#include <unordered_set>
#include <vector>

namespace {

black::MeshData MakeWavyGrid(std::uint32_t side) {
    black::MeshData mesh;
    for (std::uint32_t y = 0; y <= side; ++y)
        for (std::uint32_t x = 0; x <= side; ++x) {
            const float z = 0.18f * std::sin(static_cast<float>(x) * 0.31f) *
                                      std::cos(static_cast<float>(y) * 0.23f);
            mesh.vertices.push_back({
                {static_cast<float>(x), static_cast<float>(y), z}, {1,1,1}});
        }
    for (std::uint32_t y = 0; y < side; ++y)
        for (std::uint32_t x = 0; x < side; ++x) {
            const auto a = y * (side + 1) + x;
            const auto b = a + 1;
            const auto c = a + side + 1;
            const auto d = c + 1;
            mesh.indices.insert(mesh.indices.end(), {a,b,d,a,d,c});
        }
    return mesh;
}

black::MeshData MakeThinRibbon(std::uint32_t segments) {
    black::MeshData mesh;
    mesh.vertices.reserve((segments + 1) * 2);
    for (std::uint32_t x = 0; x <= segments; ++x) {
        const float z = 0.12f * std::sin(static_cast<float>(x) * 0.37f);
        mesh.vertices.push_back({{static_cast<float>(x),-0.08f,z},{1,1,1}});
        mesh.vertices.push_back({{static_cast<float>(x), 0.08f,z},{1,1,1}});
    }
    for (std::uint32_t x = 0; x < segments; ++x) {
        const auto a = x * 2;
        const auto b = a + 1;
        const auto c = a + 2;
        const auto d = a + 3;
        mesh.indices.insert(mesh.indices.end(), {a,c,d,a,d,b});
    }
    return mesh;
}

black::MeshData MakeHighValenceFan(std::uint32_t triangles) {
    black::MeshData mesh;
    mesh.vertices.push_back({{0,0,0},{1,1,1}});
    for (std::uint32_t i = 0; i <= triangles; ++i) {
        const float angle = 6.28318530718f * static_cast<float>(i) /
                            static_cast<float>(triangles);
        const float radius = 1.0f + 0.08f * std::sin(angle * 7.0f);
        mesh.vertices.push_back({
            {radius * std::cos(angle), radius * std::sin(angle), 0.0f}, {1,1,1}});
    }
    for (std::uint32_t i = 0; i < triangles; ++i)
        mesh.indices.insert(mesh.indices.end(), {0u,i+1u,i+2u});
    return mesh;
}

struct ClusterQualityMetrics {
    std::uint32_t clusterCount = 0;
    std::uint32_t minimumTriangles = 0;
    std::uint32_t maximumTriangles = 0;
    double averageFill = 0.0;
    double vertexAmplification = 0.0;
    double boundaryCutRatio = 0.0;
    double averageRadiusOverMaxEdge = 0.0;
};

ClusterQualityMetrics MeasureClusterQuality(
    const black::MeshData& source,
    const black::mesh::ClusteredMesh& clustered,
    std::uint32_t cap) {
    ClusterQualityMetrics metrics;
    metrics.clusterCount = static_cast<std::uint32_t>(clustered.clusters.size());
    metrics.minimumTriangles = UINT32_MAX;
    std::uint64_t triangles = 0;
    double radiusRatioSum = 0.0;
    std::uint32_t radiusRatioCount = 0;
    std::vector<std::uint32_t> triangleCluster(source.indices.size()/3, UINT32_MAX);
    for (std::uint32_t clusterIndex = 0; clusterIndex < clustered.clusters.size();
         ++clusterIndex) {
        const auto& cluster = clustered.clusters[clusterIndex];
        metrics.minimumTriangles =
            (std::min)(metrics.minimumTriangles, cluster.triangleCount);
        metrics.maximumTriangles =
            (std::max)(metrics.maximumTriangles, cluster.triangleCount);
        triangles += cluster.triangleCount;
        if (cluster.bounds.maxEdgeLength > 0.0f) {
            radiusRatioSum += static_cast<double>(cluster.bounds.sphereRadius) /
                              cluster.bounds.maxEdgeLength;
            ++radiusRatioCount;
        }
        for (std::uint32_t i = 0; i < cluster.triangleCount; ++i)
            triangleCluster[clustered.sourceTriangleIds[
                cluster.sourceTriangleOffset + i]] = clusterIndex;
    }
    if (clustered.clusters.empty()) metrics.minimumTriangles = 0;
    if (metrics.clusterCount && cap)
        metrics.averageFill =
            static_cast<double>(triangles) /
            static_cast<double>(metrics.clusterCount * cap);
    if (!source.vertices.empty())
        metrics.vertexAmplification =
            static_cast<double>(clustered.vertices.size()) /
            static_cast<double>(source.vertices.size());
    if (radiusRatioCount)
        metrics.averageRadiusOverMaxEdge =
            radiusRatioSum / static_cast<double>(radiusRatioCount);

    using EdgeKey = std::uint64_t;
    const auto edgeKey = [](std::uint32_t a,std::uint32_t b) {
        if (a > b) std::swap(a,b);
        return (static_cast<EdgeKey>(a) << 32) | b;
    };
    std::map<EdgeKey,std::uint32_t> firstTriangle;
    std::uint32_t sharedEdges = 0;
    std::uint32_t cutEdges = 0;
    const auto triangleCount = static_cast<std::uint32_t>(source.indices.size()/3);
    for (std::uint32_t tri = 0; tri < triangleCount; ++tri) {
        const auto base = static_cast<std::size_t>(tri) * 3;
        const std::uint32_t v[3] = {
            source.indices[base], source.indices[base+1], source.indices[base+2]};
        for (int side = 0; side < 3; ++side) {
            const auto key = edgeKey(v[side],v[(side+1)%3]);
            const auto [it,inserted] = firstTriangle.emplace(key,tri);
            if (!inserted) {
                ++sharedEdges;
                if (triangleCluster[it->second] != triangleCluster[tri]) ++cutEdges;
            }
        }
    }
    if (sharedEdges)
        metrics.boundaryCutRatio =
            static_cast<double>(cutEdges) / static_cast<double>(sharedEdges);
    return metrics;
}

void PrintQuality(const char* name,const ClusterQualityMetrics& q) {
    std::cout << "CLUSTER_QUALITY " << name
              << " clusters=" << q.clusterCount
              << " fill=" << q.averageFill
              << " min=" << q.minimumTriangles
              << " max=" << q.maximumTriangles
              << " vertexAmp=" << q.vertexAmplification
              << " cutRatio=" << q.boundaryCutRatio
              << " radiusEdge=" << q.averageRadiusOverMaxEdge << '\n';
}

} // namespace

int main() {
    int failures = 0;
    auto check = [&](bool value, const char* message) {
        if (!value) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
    };

    black::MeshData grid;
    constexpr std::uint32_t side = 48;
    for (std::uint32_t y=0; y<=side; ++y)
        for (std::uint32_t x=0; x<=side; ++x)
            grid.vertices.push_back({{static_cast<float>(x),static_cast<float>(y),0.0f},{1,1,1}});
    for (std::uint32_t y=0; y<side; ++y) for (std::uint32_t x=0; x<side; ++x) {
        const std::uint32_t a=y*(side+1)+x, b=a+1, c=a+side+1, d=c+1;
        grid.indices.insert(grid.indices.end(), {a,b,d,a,d,c});
    }
    grid.normals.resize(grid.vertices.size());
    grid.tangents.resize(grid.vertices.size());
    grid.texcoords0.resize(grid.vertices.size());
    grid.jointIndices.resize(grid.vertices.size());
    grid.jointWeights.resize(grid.vertices.size());
    for (std::uint32_t i=0; i<grid.vertices.size(); ++i) {
        grid.normals[i] = {0.0f,0.0f,1.0f};
        grid.tangents[i] = {1.0f,0.0f,0.0f,(i & 1u) ? -1.0f : 1.0f};
        grid.texcoords0[i] = {
            grid.vertices[i].position[0] / static_cast<float>(side),
            grid.vertices[i].position[1] / static_cast<float>(side)};
        grid.jointIndices[i] = {
            static_cast<std::uint16_t>(i%5u),
            static_cast<std::uint16_t>((i+1u)%5u),0u,0u};
        grid.jointWeights[i] = {0.7f,0.3f,0.0f,0.0f};
    }
    grid.triangleMaterialIds.resize(grid.indices.size()/3);
    for (std::uint32_t tri=0; tri<grid.triangleMaterialIds.size(); ++tri)
        grid.triangleMaterialIds[tri] = tri % 7u;

    // A valid 8-influence MeshData cannot be silently reduced by the
    // legacy ClusteredMesh layout.
    auto extended=grid;
    for(auto& weights:extended.jointWeights) for(auto& w:weights) w*=.5f;
    extended.jointIndices1.assign(grid.vertices.size(),{5,6,7,8});
    extended.jointWeights1.assign(grid.vertices.size(),{.25f,.25f,0,0});
    black::mesh::ClusteredMesh rejected;
    check(black::ValidateMeshAttributeStreams(extended)&&
          black::mesh::BuildClusters(extended,rejected).error==black::mesh::ClusterBuildError::invalidAttributeData&&
          black::mesh::BuildConnectedClusters(extended,rejected).error==black::mesh::ClusterBuildError::invalidAttributeData,
          "legacy clustering explicitly rejects secondary influences");
    // Explicit lossless CPU-only contract. Each source vertex has distinct
    // joint IDs, all eight nonzero weights, and exact original corner identity.
    auto eight=MakeWavyGrid(18);
    eight.dualQuaternionSkinning=true;
    for(std::size_t i=0;i<eight.vertices.size();++i) {
        const auto j=static_cast<std::uint16_t>(i*8);
        eight.jointIndices.push_back({j,static_cast<std::uint16_t>(j+1),
            static_cast<std::uint16_t>(j+2),static_cast<std::uint16_t>(j+3)});
        eight.jointIndices1.push_back({static_cast<std::uint16_t>(j+4),static_cast<std::uint16_t>(j+5),
            static_cast<std::uint16_t>(j+6),static_cast<std::uint16_t>(j+7)});
        eight.jointWeights.push_back({.25f,.125f,.0625f,.0625f});
        eight.jointWeights1.push_back({.0625f,.0625f,.125f,.25f});
    }
    const auto exactClusteredSkin=[&](const black::mesh::ClusteredMesh& c) {
        if(!c.RequiresExtendedSkinning()||!c.dualQuaternionSkinning||c.jointInverseTransposeNormals||
           c.jointIndices.size()!=c.vertices.size()||c.jointWeights.size()!=c.vertices.size()||
           c.jointIndices1.size()!=c.vertices.size()||c.jointWeights1.size()!=c.vertices.size()||
           c.indices.size()!=eight.indices.size()||c.sourceTriangleIds.size()!=eight.indices.size()/3)
            return false;
        std::vector<unsigned> seen(eight.indices.size()/3,0);
        std::size_t corners=0;
        for(const auto& cluster:c.clusters) {
            if(cluster.vertexOffset>c.vertices.size()||cluster.vertexCount>c.vertices.size()-cluster.vertexOffset||
               cluster.indexOffset>c.indices.size()||cluster.indexCount>c.indices.size()-cluster.indexOffset||
               cluster.sourceTriangleOffset>c.sourceTriangleIds.size()||
               cluster.triangleCount>c.sourceTriangleIds.size()-cluster.sourceTriangleOffset||
               cluster.indexCount!=cluster.triangleCount*3u) return false;
            for(std::size_t t=0;t<cluster.triangleCount;++t) {
                const auto tri=c.sourceTriangleIds[cluster.sourceTriangleOffset+t];
                if(tri>=seen.size()||++seen[tri]!=1) return false;
                for(std::size_t k=0;k<3;++k) {
                    const auto local=c.indices[cluster.indexOffset+t*3+k];
                    if(local>=cluster.vertexCount) return false;
                    const auto v=cluster.vertexOffset+local, old=eight.indices[tri*3u+k];
                    if(c.jointIndices[v]!=eight.jointIndices[old]||c.jointWeights[v]!=eight.jointWeights[old]||
                       c.jointIndices1[v]!=eight.jointIndices1[old]||c.jointWeights1[v]!=eight.jointWeights1[old]||
                       std::memcmp(&c.vertices[v],&eight.vertices[old],sizeof(black::MeshVertex))!=0)
                        return false;
                    ++corners;
                }
            }
        }
        return corners==eight.indices.size()&&std::all_of(seen.begin(),seen.end(),[](auto n){return n==1;});
    };
    black::mesh::ClusterBuildOptions eightOptions;
    eightOptions.maxTrianglesPerCluster=32;
    eightOptions.preserveSecondarySkinning=true;
    black::mesh::ClusteredMesh spatialEight,fastEight,connectedEight,linearEight;
    check(black::ValidateMeshAttributeStreams(eight)&&
          black::mesh::BuildClusters(eight,spatialEight,eightOptions)&&exactClusteredSkin(spatialEight),
          "spatial cluster CPU opt-in preserves all eight weights at every source corner");
    eightOptions.fastMortonBuilder=true;
    check(black::mesh::BuildClusters(eight,fastEight,eightOptions)&&exactClusteredSkin(fastEight)&&
          spatialEight.jointIndices1==fastEight.jointIndices1&&spatialEight.jointWeights1==fastEight.jointWeights1&&
          spatialEight.indices==fastEight.indices&&spatialEight.sourceTriangleIds==fastEight.sourceTriangleIds,
          "fast Morton remap preserves exact secondary streams and stable order");
    eightOptions.fastMortonBuilder=false;
    eightOptions.spatialSort=false;
    check(black::mesh::BuildClusters(eight,linearEight,eightOptions)&&exactClusteredSkin(linearEight),
          "unsorted remap preserves exact secondary streams");
    eightOptions.spatialSort=true;
    check(black::mesh::BuildConnectedClusters(eight,connectedEight,eightOptions)&&exactClusteredSkin(connectedEight),
          "connected clustering preserves exact secondary streams");
    auto malformedEight=eight;malformedEight.jointWeights1.pop_back();
    check(black::mesh::BuildClusters(malformedEight,rejected,eightOptions).error==black::mesh::ClusterBuildError::invalidAttributeData&&
          black::mesh::BuildConnectedClusters(malformedEight,rejected,eightOptions).error==black::mesh::ClusterBuildError::invalidAttributeData,
          "explicit opt-in still rejects malformed secondary streams");
    black::MeshData rejectedRaster;
    check(!black::mesh::PackNativeClusterRasterV1(eight,spatialEight,rejectedRaster),
          "unsupported native raster cannot silently drop eight-influence sidecars");
    std::cout<<"Eight-influence cluster corner checks: "<<eight.indices.size()<<" per builder mode\n";
    black::mesh::ClusteredMesh clustered, second;
    auto result = black::mesh::BuildClusters(grid, clustered);
    check(static_cast<bool>(result), "build spatial clusters from grid");
    check(clustered.clusters.size() == (grid.indices.size()/3 + 63)/64, "cluster count obeys 64-triangle limit");
    check(clustered.sourceTriangleIds.size() == grid.indices.size()/3, "every source triangle is represented");
    check(clustered.indices.size() == grid.indices.size(), "lossless build preserves triangle index count");
    check(clustered.normals.size() == clustered.vertices.size() &&
          clustered.tangents.size() == clustered.vertices.size() &&
          clustered.texcoords0.size() == clustered.vertices.size() &&
          clustered.jointIndices.size() == clustered.vertices.size() &&
          clustered.jointWeights.size() == clustered.vertices.size(),
          "lossless clustering preserves aligned optional vertex/deformation streams");
    check(clustered.triangleMaterialIds.size() == clustered.sourceTriangleIds.size(),
          "lossless clustering preserves aligned per-triangle material IDs");
    std::unordered_set<std::uint32_t> seen;
    for (const auto& cluster : clustered.clusters) {
        check(cluster.triangleCount <= 64, "cluster triangle cap");
        check(cluster.indexCount == cluster.triangleCount*3, "cluster index count");
        check(cluster.vertexCount <= 65535, "cluster local index range");
        check(cluster.bounds.geometricError == 0.0f, "lossless cluster has zero approximation error");
        check(cluster.bounds.sphereRadius >= 0.0f && std::isfinite(cluster.bounds.sphereRadius), "finite conservative sphere");
        for (std::uint32_t i=0; i<cluster.indexCount; ++i)
            check(clustered.indices[cluster.indexOffset+i] < cluster.vertexCount, "cluster-local index is in range");
        for (std::uint32_t i=0; i<cluster.triangleCount; ++i) {
            const std::uint32_t sourceTri = clustered.sourceTriangleIds[cluster.sourceTriangleOffset+i];
            check(seen.insert(sourceTri).second, "source triangle appears once");
            check(clustered.triangleMaterialIds[cluster.sourceTriangleOffset+i] ==
                  grid.triangleMaterialIds[sourceTri],
                  "cluster triangle keeps its source material ID");
            for (std::uint32_t corner=0; corner<3; ++corner) {
                const auto local = clustered.indices[cluster.indexOffset+i*3+corner];
                const auto& actual = clustered.vertices[cluster.vertexOffset+local];
                const auto& expected = grid.vertices[grid.indices[sourceTri*3+corner]];
                check(actual.position[0] == expected.position[0] &&
                      actual.position[1] == expected.position[1] &&
                      actual.position[2] == expected.position[2] &&
                      actual.color[0] == expected.color[0] &&
                      actual.color[1] == expected.color[1] &&
                      actual.color[2] == expected.color[2],
                      "local remap preserves source vertex order and triangle winding");
                const auto outputVertex = cluster.vertexOffset + local;
                const auto sourceVertex = grid.indices[sourceTri*3+corner];
                check(clustered.normals[outputVertex] == grid.normals[sourceVertex] &&
                      clustered.tangents[outputVertex] == grid.tangents[sourceVertex] &&
                      clustered.texcoords0[outputVertex] == grid.texcoords0[sourceVertex] &&
                      clustered.jointIndices[outputVertex] == grid.jointIndices[sourceVertex] &&
                      clustered.jointWeights[outputVertex] == grid.jointWeights[sourceVertex],
                      "local remap preserves normal/tangent/UV/skinning sidecar attributes");
                for (int axis=0; axis<3; ++axis)
                    check(actual.position[axis] >= cluster.bounds.min[axis] &&
                          actual.position[axis] <= cluster.bounds.max[axis],
                          "cluster AABB contains every referenced vertex");
            }
        }
    }
    check(seen.size() == grid.indices.size()/3, "no source triangle omitted");

    result = black::mesh::BuildClusters(grid, second);
    check(static_cast<bool>(result) && second.sourceTriangleIds == clustered.sourceTriangleIds,
          "Morton ordering is deterministic");
    result = black::mesh::BuildClusters(grid, second, {64,false});
    check(static_cast<bool>(result) && second.sourceTriangleIds.front() == 0 &&
          second.sourceTriangleIds.back() == grid.indices.size()/3-1,
          "source-order mode preserves original triangle order");


    // LS010: the native full-source repack must retain exactly the original
    // index intervals and bounds, even when cluster storage is spatially sorted.
    {
        auto source=grid;
        source.jointIndices.clear();source.jointWeights.clear();
        source.triangleMaterialIds.assign(source.indices.size()/3,0);
        source.material=std::make_shared<black::horizon::MaterialAssetV1>();
        black::mesh::ClusteredMesh clusters;
        black::MeshData packed;
        check(bool(black::mesh::BuildClusters(source,clusters)),"point shadow repack build");
        check(black::mesh::PackNativeClusterRasterV1(source,clusters,packed),"point shadow source-order repack");
        std::vector<black::mesh::ShadowSourceRangeV1> a,b;
        check(black::mesh::BuildShadowSourceRangesV1(source,a)&&black::mesh::BuildShadowSourceRangesV1(packed,b),"source/repack ranges");
        check(a.size()==b.size()&&!a.empty(),"range count exact");
        for(std::size_t i=0;i<a.size()&&i<b.size();++i)
            check(a[i].firstIndex==b[i].firstIndex&&a[i].indexCount==b[i].indexCount&&a[i].lo==b[i].lo&&a[i].hi==b[i].hi,"source/repack interval bounds exact");
        check(source.indices.size()==packed.indices.size(),"source/repack index count");
        for(std::size_t i=0;i<source.indices.size()&&i<packed.indices.size();++i)
            check(std::memcmp(&source.vertices[source.indices[i]],&packed.vertices[packed.indices[i]],sizeof(black::MeshVertex))==0,"source/repack corner exact");
        if(!clusters.sourceTriangleIds.empty()){
            clusters.sourceTriangleIds[0]=UINT32_MAX;
            check(!black::mesh::PackNativeClusterRasterV1(source,clusters,packed),"corrupt source mapping rejected");
        }
        std::cout<<"Point shadow repack: "<<a.size()<<" exact source intervals, "<<source.indices.size()<<" original corners\n";
    }

    // Connected clustering is a deterministic alternative when spatial LOD
    // construction requires every leaf cluster to be one edge-connected patch.
    black::mesh::ClusteredMesh connected, connectedAgain;
    black::mesh::ClusterBuildOptions connectedOptions{16, true};
    auto connectedResult = black::mesh::BuildConnectedClusters(grid, connected, connectedOptions);
    check(static_cast<bool>(connectedResult), "build connected topology-aware clusters");
    check(connected.sourceTriangleIds.size() == grid.indices.size()/3,
          "connected clustering preserves every source triangle");
    check(connected.normals.size() == connected.vertices.size() &&
          connected.tangents.size() == connected.vertices.size() &&
          connected.texcoords0.size() == connected.vertices.size() &&
          connected.jointIndices.size() == connected.vertices.size() &&
          connected.jointWeights.size() == connected.vertices.size() &&
          connected.triangleMaterialIds.size() == connected.sourceTriangleIds.size(),
          "connected clustering preserves all optional attribute/deformation streams");
    for (std::size_t i=0; i<connected.sourceTriangleIds.size(); ++i)
        check(connected.triangleMaterialIds[i] ==
              grid.triangleMaterialIds[connected.sourceTriangleIds[i]],
              "connected clustering keeps material IDs aligned with source triangles");
    check(connected.clusters.size() < grid.indices.size()/3,
          "connected clustering avoids one-triangle leaf explosion");
    connectedResult = black::mesh::BuildConnectedClusters(grid, connectedAgain, connectedOptions);
    check(static_cast<bool>(connectedResult) &&
          connected.sourceTriangleIds == connectedAgain.sourceTriangleIds,
          "connected cluster partition is deterministic");
    std::unordered_set<std::uint32_t> connectedSeen;
    for (const auto& cluster : connected.clusters) {
        check(cluster.triangleCount > 0 && cluster.triangleCount <= 16,
              "connected cluster respects its triangle budget");
        std::unordered_set<std::uint32_t> members;
        for (std::uint32_t i = 0; i < cluster.triangleCount; ++i) {
            const auto tri = connected.sourceTriangleIds[cluster.sourceTriangleOffset + i];
            check(connectedSeen.insert(tri).second, "connected source triangle appears once");
            members.insert(tri);
        }
        std::unordered_set<std::uint32_t> reached;
        std::vector<std::uint32_t> pending;
        if (!members.empty()) pending.push_back(*members.begin());
        while (!pending.empty()) {
            const auto tri = pending.back(); pending.pop_back();
            if (!reached.insert(tri).second) continue;
            const auto a = grid.indices[tri*3], b = grid.indices[tri*3+1], c = grid.indices[tri*3+2];
            for (const auto other : members) {
                if (reached.contains(other)) continue;
                const auto x = grid.indices[other*3], y = grid.indices[other*3+1], z = grid.indices[other*3+2];
                const auto shares = [&](std::uint32_t u, std::uint32_t v) {
                    return (u==x || u==y || u==z) && (v==x || v==y || v==z);
                };
                if (shares(a,b) || shares(b,c) || shares(c,a)) pending.push_back(other);
            }
        }
        check(reached.size() == members.size(), "every emitted connected cluster is edge-connected");
        check(cluster.bounds.geometricError == 0.0f, "connected leaves remain lossless");
    }
    check(connectedSeen.size() == grid.indices.size()/3,
          "connected clusters cover all source triangles exactly once");

    // Tail-quality fixture: one open fan is a simple edge-connected chain of
    // 35 triangles. Greedily filling cap-16 clusters creates a tiny 3-triangle
    // tail; a balanced connected partition should keep all three groups near
    // the component average without exceeding the hard cap.
    black::MeshData chain;
    chain.vertices.push_back({{0,0,0},{1,1,1}});
    constexpr std::uint32_t chainTriangles = 35;
    for (std::uint32_t i = 0; i <= chainTriangles; ++i) {
        const float angle = -1.2f + 2.4f * static_cast<float>(i) /
            static_cast<float>(chainTriangles);
        chain.vertices.push_back({{std::cos(angle),std::sin(angle),0.0f},{1,1,1}});
    }
    for (std::uint32_t i = 0; i < chainTriangles; ++i)
        chain.indices.insert(chain.indices.end(), {0u,i+1u,i+2u});

    black::mesh::ClusteredMesh balancedChain;
    const auto balancedChainResult = black::mesh::BuildConnectedClusters(
        chain, balancedChain, {16,false});
    check(static_cast<bool>(balancedChainResult) &&
          balancedChain.clusters.size() == 3,
          "35-triangle connected chain partitions into exactly three cap-16 clusters");
    std::uint32_t smallestChainCluster = UINT32_MAX;
    std::uint32_t largestChainCluster = 0;
    for (const auto& cluster : balancedChain.clusters) {
        smallestChainCluster = (std::min)(smallestChainCluster, cluster.triangleCount);
        largestChainCluster = (std::max)(largestChainCluster, cluster.triangleCount);
    }
    check(smallestChainCluster >= 11 && largestChainCluster <= 12,
          "connected clustering balances the final component tail instead of emitting a tiny cluster");

    // Representative procedural quality corpus. These are not substitutes for
    // imported production assets; they lock down distinct topology classes so
    // future clustering changes cannot improve one shape by silently
    // regressing another.
    const std::vector<std::pair<const char*,black::MeshData>> qualityCorpus{
        {"wavy-terrain",MakeWavyGrid(23)},
        {"thin-ribbon",MakeThinRibbon(101)},
        {"high-valence-fan",MakeHighValenceFan(131)}
    };
    for (const auto& [name,mesh] : qualityCorpus) {
        black::mesh::ClusteredMesh qualityClusters, qualityRepeat;
        const auto qualityResult = black::mesh::BuildConnectedClusters(
            mesh, qualityClusters, {16,true});
        check(static_cast<bool>(qualityResult),
              "representative quality fixture clusters successfully");
        if (!qualityResult) continue;
        const auto quality = MeasureClusterQuality(mesh,qualityClusters,16);
        PrintQuality(name,quality);

        black::mesh::ClusteredMesh mortonBaseline;
        const auto mortonResult = black::mesh::BuildClusters(
            mesh,mortonBaseline,{16,true});
        check(static_cast<bool>(mortonResult),
              "representative Morton baseline clusters successfully");
        const auto mortonQuality =
            MeasureClusterQuality(mesh,mortonBaseline,16);
        std::cout << "MORTON_QUALITY " << name
                  << " clusters=" << mortonQuality.clusterCount
                  << " fill=" << mortonQuality.averageFill
                  << " min=" << mortonQuality.minimumTriangles
                  << " max=" << mortonQuality.maximumTriangles
                  << " vertexAmp=" << mortonQuality.vertexAmplification
                  << " cutRatio=" << mortonQuality.boundaryCutRatio
                  << " radiusEdge=" << mortonQuality.averageRadiusOverMaxEdge
                  << '\n';

        check(quality.minimumTriangles >= 8,
              "representative connected clusters avoid sub-half-full tails");
        check(quality.maximumTriangles <= 16,
              "representative connected clusters stay within the hard cap");
        check(quality.averageFill >= 0.88,
              "representative connected clusters maintain high triangle occupancy");
        check(quality.vertexAmplification <=
                  mortonQuality.vertexAmplification * 1.20,
              "connected clustering keeps duplicated-vertex cost near Morton baseline");
        check(quality.boundaryCutRatio <=
                  mortonQuality.boundaryCutRatio * 1.20 + 1.0e-9,
              "connected clustering keeps adjacency cuts near Morton baseline");
        const auto qualityRepeatResult = black::mesh::BuildConnectedClusters(
            mesh, qualityRepeat, {16,true});
        check(static_cast<bool>(qualityRepeatResult) &&
              qualityRepeat.sourceTriangleIds == qualityClusters.sourceTriangleIds,
              "representative connected partition remains deterministic");
    }

    black::MeshData disconnected;
    disconnected.vertices = {
        {{0,0,0},{1,1,1}}, {{1,0,0},{1,1,1}}, {{1,1,0},{1,1,1}}, {{0,1,0},{1,1,1}},
        {{4,0,0},{1,1,1}}, {{5,0,0},{1,1,1}}, {{5,1,0},{1,1,1}}, {{4,1,0},{1,1,1}}
    };
    disconnected.indices = {0,1,2,0,2,3,4,5,6,4,6,7};
    black::mesh::ClusteredMesh disconnectedClusters;
    auto disconnectedResult = black::mesh::BuildConnectedClusters(disconnected, disconnectedClusters, {16,false});
    check(static_cast<bool>(disconnectedResult) && disconnectedClusters.clusters.size() == 2,
          "disconnected islands become separate connected clusters");

    black::MeshData nonManifold;
    nonManifold.vertices = {
        {{0,0,0},{1,1,1}}, {{1,0,0},{1,1,1}}, {{0,1,0},{1,1,1}},
        {{0,-1,0},{1,1,1}}, {{0,0,1},{1,1,1}}
    };
    nonManifold.indices = {0,1,2, 1,0,3, 0,1,4};
    const auto priorClusterCount = connected.clusters.size();
    const auto rejectedNonManifold = black::mesh::BuildConnectedClusters(nonManifold, connected, {16,false});
    check(rejectedNonManifold.error == black::mesh::ClusterBuildError::nonManifoldEdge,
          "non-manifold source edges are rejected");
    check(connected.clusters.size() == priorClusterCount,
          "connected clustering preserves prior output on failure");

    auto invalid = grid;
    invalid.indices[7] = static_cast<std::uint32_t>(invalid.vertices.size()+3);
    result = black::mesh::BuildClusters(invalid, second);
    check(result.error == black::mesh::ClusterBuildError::indexOutOfRange, "reject invalid index");
    invalid = grid;
    invalid.vertices[0].position[0] = std::numeric_limits<float>::quiet_NaN();
    result = black::mesh::BuildClusters(invalid, second);
    check(result.error == black::mesh::ClusterBuildError::nonFinitePosition, "reject non-finite position");
    invalid = grid;
    invalid.normals.pop_back();
    result = black::mesh::BuildClusters(invalid, second);
    check(result.error == black::mesh::ClusterBuildError::invalidAttributeData,
          "reject misaligned optional vertex attribute stream");
    invalid = grid;
    invalid.texcoords0[0][0] = std::numeric_limits<float>::quiet_NaN();
    result = black::mesh::BuildConnectedClusters(invalid, second, {16,false});
    check(result.error == black::mesh::ClusterBuildError::invalidAttributeData,
          "reject non-finite optional attribute data");
    invalid = grid;
    invalid.jointWeights[0] = {0.4f,0.4f,0.0f,0.0f};
    result = black::mesh::BuildClusters(invalid, second);
    check(result.error == black::mesh::ClusterBuildError::invalidAttributeData,
          "reject non-normalized skin weights");
    invalid = grid;
    invalid.triangleMaterialIds.pop_back();
    result = black::mesh::BuildClusters(invalid, second);
    check(result.error == black::mesh::ClusterBuildError::invalidAttributeData,
          "reject misaligned per-triangle material IDs");
    result = black::mesh::BuildClusters(grid, second, {127});
    check(result.error == black::mesh::ClusterBuildError::invalidOptions, "reject oversized cluster limit");

    // BEP004: bit-identical output, not merely equal triangle counts.
    const auto same=[](const black::mesh::ClusteredMesh& a,const black::mesh::ClusteredMesh& b){
        if(a.indices!=b.indices||a.sourceTriangleIds!=b.sourceTriangleIds||
            a.normals!=b.normals||a.tangents!=b.tangents||a.texcoords0!=b.texcoords0||
            a.jointIndices!=b.jointIndices||a.jointWeights!=b.jointWeights||
            a.triangleMaterialIds!=b.triangleMaterialIds||a.vertices.size()!=b.vertices.size()||
            a.clusters.size()!=b.clusters.size())return false;
        for(std::size_t i=0;i<a.vertices.size();++i)
            if(std::memcmp(&a.vertices[i],&b.vertices[i],sizeof(black::MeshVertex)))return false;
        for(std::size_t i=0;i<a.clusters.size();++i){
            const auto& x=a.clusters[i];const auto& y=b.clusters[i];
            if(x.vertexOffset!=y.vertexOffset||x.vertexCount!=y.vertexCount||
                x.indexOffset!=y.indexOffset||x.indexCount!=y.indexCount||
                x.sourceTriangleOffset!=y.sourceTriangleOffset||x.triangleCount!=y.triangleCount||
                std::memcmp(&x.bounds,&y.bounds,sizeof(x.bounds)))return false;
        }
        return true;
    };
    for(unsigned cap:{1u,16u,64u,126u})for(bool spatial:{false,true}){
        black::mesh::ClusteredMesh a,b;
        check(bool(black::mesh::BuildClusters(grid,a,{cap,spatial,false}))&&
              bool(black::mesh::BuildClusters(grid,b,{cap,spatial,true}))&&same(a,b),
              "BEP004 attributes and partition exact");
    }
    // Equal Morton keys and adversarial remap collisions. All triangles
    // have identical centroid; first-use local index order must survive.
    black::MeshData tied;
    for(unsigned i=0;i<384;++i){
        const unsigned n=static_cast<unsigned>(tied.vertices.size());
        tied.vertices.push_back({{1,0,0},{1,0,0}});
        tied.vertices.push_back({{0,1,0},{0,1,0}});
        tied.vertices.push_back({{-1,-1,0},{0,0,1}});
        tied.indices.insert(tied.indices.end(),{n,n+1,n+2});
    }
    black::mesh::ClusteredMesh tiedA,tiedB;
    check(bool(black::mesh::BuildClusters(tied,tiedA,{126,true,false}))&&
        bool(black::mesh::BuildClusters(tied,tiedB,{126,true,true}))&&same(tiedA,tiedB),
        "BEP004 equal Morton keys remain stable");
    auto large=MakeWavyGrid(736);
    double oldMs=0,newMs=0;
    for(int run=0;run<4;++run){
        const bool fast=run==1||run==2;
        black::mesh::ClusteredMesh a;
        const auto start=std::chrono::steady_clock::now();
        const auto ok=black::mesh::BuildClusters(large,a,{64,true,fast});
        const double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        check(bool(ok),"BEP004 million triangle partition");
        if(run==0)tiedA=std::move(a);else check(same(tiedA,a),"BEP004 million triangle exact");
        (fast?newMs:oldMs)+=elapsed;
        std::cout<<"BEP004 run="<<run<<" fast="<<fast<<" triangles="<<large.indices.size()/3
            <<" ms="<<elapsed<<"\n";
    }
    std::cout<<"BEP004 mean_reference_ms="<<oldMs/2<<" mean_fast_ms="<<newMs/2<<"\n";
    std::cout << (failures ? "Black-Mesh cluster tests FAILED\n" : "Black-Mesh cluster tests passed\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
