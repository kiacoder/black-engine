#include "black_mesh_recursive_spatial_lod.h"
#include "black_mesh_hierarchy.h"
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <vector>
namespace {
int failures = 0;
void Check(bool value, const char* message) { if (!value) { std::cerr << "FAIL: " << message << '\n'; ++failures; } }
black::MeshData MakeGrid(std::uint32_t width, std::uint32_t height) {
    black::MeshData mesh;
    for (std::uint32_t y=0;y<=height;++y) for (std::uint32_t x=0;x<=width;++x)
        mesh.vertices.push_back({{static_cast<float>(x),static_cast<float>(y),0.0f},{0.2f,0.6f,0.9f}});
    const auto stride=width+1;
    for (std::uint32_t y=0;y<height;++y) for (std::uint32_t x=0;x<width;++x) {
        const auto a=y*stride+x,b=a+1,c=a+stride,d=c+1;
        mesh.indices.insert(mesh.indices.end(),{a,b,d,a,d,c});
    }
    mesh.normals.resize(mesh.vertices.size(),{0.0f,0.0f,1.0f});
    mesh.tangents.resize(mesh.vertices.size(),{1.0f,0.0f,0.0f,1.0f});
    mesh.texcoords0.resize(mesh.vertices.size());
    mesh.jointIndices.resize(mesh.vertices.size(),{2u,7u,0u,0u});
    mesh.jointWeights.resize(mesh.vertices.size(),{0.75f,0.25f,0.0f,0.0f});
    for(std::uint32_t y=0;y<=height;++y) for(std::uint32_t x=0;x<=width;++x) {
        const auto i=y*stride+x;
        mesh.texcoords0[i]={
            static_cast<float>(x)/static_cast<float>(width),
            static_cast<float>(y)/static_cast<float>(height)};
    }
    mesh.triangleMaterialIds.resize(mesh.indices.size()/3,9u);
    return mesh;
}
black::MeshData MakeTerrainGrid(std::uint32_t resolution) {
    black::MeshData mesh;
    constexpr float extent = 80.0f;
    for (std::uint32_t z = 0; z < resolution; ++z) {
        const float fz = (static_cast<float>(z) / static_cast<float>(resolution - 1) - 0.5f) * extent;
        for (std::uint32_t x = 0; x < resolution; ++x) {
            const float fx = (static_cast<float>(x) / static_cast<float>(resolution - 1) - 0.5f) * extent;
            const float h = 0.65f * std::sin(fx * 0.12f) * std::cos(fz * 0.09f) +
                            0.22f * std::sin((fx + fz) * 0.31f) +
                            0.08f * std::cos((fx - fz) * 0.53f);
            const float blend = std::clamp(h * 0.5f + 0.5f, 0.0f, 1.0f);
            mesh.vertices.push_back({{fx, h, fz},
                {0.08f + blend * 0.18f, 0.24f + blend * 0.48f, 0.12f + blend * 0.22f}});
        }
    }
    for (std::uint32_t z = 0; z + 1 < resolution; ++z) {
        for (std::uint32_t x = 0; x + 1 < resolution; ++x) {
            const std::uint32_t a = z * resolution + x;
            const std::uint32_t b = a + 1u;
            const std::uint32_t c = a + resolution;
            const std::uint32_t d = c + 1u;
            mesh.indices.insert(mesh.indices.end(), {a, c, b, b, c, d});
        }
    }
    return mesh;
}
bool SameMesh(const black::MeshData& a,const black::MeshData& b) {
    if(a.indices!=b.indices || a.vertices.size()!=b.vertices.size()) return false;
    for(std::size_t i=0;i<a.vertices.size();++i) for(int c=0;c<3;++c)
        if(a.vertices[i].position[c]!=b.vertices[i].position[c] || a.vertices[i].color[c]!=b.vertices[i].color[c]) return false;
    return true;
}
}
int main() {
    using namespace black::mesh;
    const auto source=MakeGrid(16,8);
    RecursiveSpatialLodOptions options;
    options.maximumLevels=2; options.minimumTriangles=8;
    options.mergedClustering.maxTrianglesPerCluster=16;
    options.spatial.maximumTrianglesPerGroup=32; options.spatial.targetTriangleRatio=0.6;
    options.spatial.parent.parentClustering.maxTrianglesPerCluster=16;
    options.spatial.parent.geometricError.subdivisionDepth=2;

    RecursiveSpatialLodHierarchy first,second;
    const auto built=BuildRecursiveSpatialLodHierarchy(source,first,options);
    if (!built) std::cerr << "BUILD ERROR: " << RecursiveSpatialLodErrorMessage(built.error) << " level=" << built.offendingLevel << " spatial=" << SpatialLodErrorMessage(built.spatialError) << " parent=" << static_cast<int>(built.parentError) << " groupTriangles=" << built.failedGroupSourceTriangles << " parentTriangles=" << built.failedGroupParentTriangles << std::endl;
    Check(static_cast<bool>(built),"recursive spatial hierarchy builds");
    if(built) {
        Check(first.levels.size()==2,"two recursive spatial levels generated");
        Check(first.levels[0].inputTriangleCount==256 && first.levels[0].outputTriangleCount<256,"first level reduces triangles");
        Check(first.levels[1].inputTriangleCount==first.levels[0].outputTriangleCount && first.levels[1].outputTriangleCount<first.levels[1].inputTriangleCount,"second level reduces merged triangles");
        for (const auto& level : first.levels) {
            Check(!level.mergedGeometry.clusters.empty(), "recursive merged level has connected clusters");
            Check(level.mergedGeometry.clusters.size() < level.outputTriangleCount,
                  "recursive merged level avoids one-triangle cluster explosion");
            for (const auto& cluster : level.mergedGeometry.clusters)
                Check(cluster.triangleCount <= options.mergedClustering.maxTrianglesPerCluster,
                      "recursive connected cluster respects configured triangle budget");
        }
        Check(ValidateRecursiveSpatialLodHierarchy(source,first),"hierarchy and ancestry validator");
        auto extendedBase=first;
        extendedBase.baseGeometry.jointIndices1.assign(extendedBase.baseGeometry.vertices.size(),{8,9,10,11});
        extendedBase.baseGeometry.jointWeights1.assign(extendedBase.baseGeometry.vertices.size(),{0,0,0,0});
        Check(!ValidateRecursiveSpatialLodHierarchy(source,extendedBase),
              "legacy recursive spatial validator rejects extended base sidecars");
        for(const auto& level:first.levels) {
            Check(!level.groups.empty(),"each level has spatial parent groups");
            if (level.level == 1) Check(level.groups.size()>1,"finest parent level has multiple spatial groups");
            Check(level.triangleSourceAncestry.size()==level.outputTriangleCount,"every merged triangle has ancestry");
            std::vector<bool> covered(first.baseTriangleCount,false);
            for(const auto& ids:level.triangleSourceAncestry) for(auto id:ids) if(id<covered.size()) covered[id]=true;
            Check(std::all_of(covered.begin(),covered.end(),[](bool v){return v;}),"all original triangles remain represented");
        }
        const auto again=BuildRecursiveSpatialLodHierarchy(source,second,options);
        Check(static_cast<bool>(again),"deterministic rebuild succeeds");
        Check(first.levels.size()==second.levels.size(),"deterministic level count");
        if(first.levels.size()==second.levels.size()) for(std::size_t i=0;i<first.levels.size();++i) {
            Check(SameMesh(first.levels[i].mergedMesh,second.levels[i].mergedMesh),"deterministic merged mesh");
            Check(first.levels[i].triangleSourceAncestry==second.levels[i].triangleSourceAncestry,"deterministic ancestry");
        }
    }

    if (built) {
        std::vector<RecursiveSpatialLodGroupLink> links;
        const auto linked = BuildRecursiveSpatialLodGroupLinks(first, links);
        if (!linked) std::cerr << "GROUP LINK ERROR: " << RecursiveSpatialLodGroupLinkErrorMessage(linked.error)
                               << " level=" << linked.offendingLevel
                               << " group=" << linked.offendingGroup << std::endl;
        Check(static_cast<bool>(linked), "recursive spatial parent/child group links build");
        Check(links.size() == first.levels[0].groups.size(),
              "each fine group maps to exactly one next-level parent group");
        std::vector<std::vector<RecursiveSpatialLodGroupView>> realViews(first.levels.size());
        std::vector<std::vector<RepresentationState>> realStates(first.levels.size());
        for (std::size_t level = 0; level < first.levels.size(); ++level) {
            realViews[level].resize(first.levels[level].groups.size());
            realStates[level].assign(first.levels[level].groups.size(), RepresentationState::parent);
            for (auto& view : realViews[level]) {
                view.worldSpaceErrorScale = 1.0;
                view.cameraDistanceToBoundsCenter = 1.0;
                view.boundsRadius = 0.0;
                view.verticalFovRadians = 1.0;
                view.viewportHeightPixels = 1080;
                view.nearPlane = 0.1;
            }
        }
        std::vector<RecursiveSpatialLodFrontierGroup> realFrontier;
        const auto refinedFrontier = SelectRecursiveSpatialLodFrontier(
            first, links, realViews, realStates, {}, realFrontier);
        Check(static_cast<bool>(refinedFrontier), "generated hierarchy refines from camera projected error");
        Check(realFrontier.size() == first.levels[0].groups.size(),
              "high projected error selects every finest spatial region");
        if (refinedFrontier) {
            Check(std::all_of(realFrontier.begin(), realFrontier.end(),
                              [&first](const auto& group) {
                if (group.level == 0) return true;
                if (group.level > first.levels.size() || group.groupId >= first.levels[group.level - 1].groups.size()) return false;
                const auto& representation = first.levels[group.level - 1].groups[group.groupId].representation;
                return representation.simplification.inputTriangles == representation.simplification.outputTriangles;
            }),
                  "high projected error reaches lossless leaves or exact identity parents");
            std::vector<black::MeshData> sourceLeafMeshes;
            const auto sourceLeafStitch = StitchRecursiveSpatialLodFrontier(
                first, realFrontier, refinedFrontier, sourceLeafMeshes);
            if(!sourceLeafStitch)
                std::cerr<<"SOURCE LEAF STITCH ERROR="
                         <<static_cast<int>(sourceLeafStitch.error)
                         <<" transition="<<static_cast<int>(sourceLeafStitch.transitionError)
                         <<" seam="<<sourceLeafStitch.offendingSeam<<'\n';
            Check(static_cast<bool>(sourceLeafStitch),
                  "lossless source-resolution frontier materializes through the stitch path");
            black::MeshData mergedSourceLeaves;
            const auto sourceLeafMerge = MergeRecursiveSpatialLodFrontierMeshes(
                realFrontier, sourceLeafMeshes, mergedSourceLeaves);
            Check(static_cast<bool>(sourceLeafMerge) &&
                  sourceLeafMerge.triangleCount == first.baseTriangleCount,
                  "lossless mixed-level frontier reconstructs exact source triangle coverage");
            Check(mergedSourceLeaves.normals.size()==mergedSourceLeaves.vertices.size() &&
                  mergedSourceLeaves.tangents.size()==mergedSourceLeaves.vertices.size() &&
                  mergedSourceLeaves.texcoords0.size()==mergedSourceLeaves.vertices.size() &&
                  mergedSourceLeaves.jointIndices.size()==mergedSourceLeaves.vertices.size() &&
                  mergedSourceLeaves.jointWeights.size()==mergedSourceLeaves.vertices.size() &&
                  mergedSourceLeaves.triangleMaterialIds.size()==mergedSourceLeaves.indices.size()/3,
                  "lossless stitched frontier preserves aligned optional attributes");
            for(const auto material:mergedSourceLeaves.triangleMaterialIds)
                Check(material==9u,
                      "lossless stitched frontier preserves source material identity");
        }
        realStates[1][0] = RepresentationState::children;
        realViews[1][0].cameraDistanceToBoundsCenter = 100000.0;
        const auto coarsenedFrontier = SelectRecursiveSpatialLodFrontier(
            first, links, realViews, realStates, {}, realFrontier);
        Check(static_cast<bool>(coarsenedFrontier), "generated hierarchy coarsens with hysteresis");
        Check(realFrontier.size() == 1 && realFrontier[0].level == 2,
              "low projected error selects the coarse LOD2 root");
        realStates[1][0] = RepresentationState::parent;
        for (std::size_t group = 0; group < realStates[0].size(); ++group) {
            realStates[0][group] = RepresentationState::parent;
            realViews[0][group].cameraDistanceToBoundsCenter = 1000.0;
        }
        realViews[1][0].cameraDistanceToBoundsCenter = 1000.0;
        realViews[1][0].worldSpaceErrorScale = 100.0;
        realViews[0][0].worldSpaceErrorScale = 1000.0;
        const auto mixedFrontierResult = SelectRecursiveSpatialLodFrontier(
            first, links, realViews, realStates, {}, realFrontier);
        Check(static_cast<bool>(mixedFrontierResult),
              "camera selects a mixed lossless/coarse frontier");
        if (mixedFrontierResult) {
            Check(std::any_of(realFrontier.begin(), realFrontier.end(),
                              [](const auto& group) { return group.level == 0; }) &&
                  std::any_of(realFrontier.begin(), realFrontier.end(),
                              [](const auto& group) { return group.level == 1; }),
                  "mixed frontier contains both source leaves and simplified parents");
            Check(mixedFrontierResult.maximumNeighborLevelDelta <= 1,
                  "mixed source/parent frontier remains 2:1 balanced");
            std::vector<black::MeshData> mixedMeshes;
            const auto mixedStitch = StitchRecursiveSpatialLodFrontier(
                first, realFrontier, mixedFrontierResult, mixedMeshes);
            Check(static_cast<bool>(mixedStitch),
                  "source-resolution leaves stitch transactionally against LOD1 parents");
            Check(mixedStitch.tJunctionsAfter == 0,
                  "mixed source/parent seam has no remaining T-junctions");
            for(const auto& mesh:mixedMeshes) {
                Check(mesh.normals.size()==mesh.vertices.size() &&
                      mesh.tangents.size()==mesh.vertices.size() &&
                      mesh.texcoords0.size()==mesh.vertices.size() &&
                      mesh.jointIndices.size()==mesh.vertices.size() &&
                      mesh.jointWeights.size()==mesh.vertices.size() &&
                      mesh.triangleMaterialIds.size()==mesh.indices.size()/3,
                      "mixed source/parent stitched mesh preserves optional attributes");
                for(const auto material:mesh.triangleMaterialIds)
                    Check(material==9u,
                          "mixed source/parent stitched mesh preserves material identity");
            }
        }
        if (linked) {
            for (const auto& link : links) {
                Check(link.childLevel == 1 && link.parentLevel == 2,
                      "group links identify adjacent recursive LOD levels");
                Check(link.parentGroupId == 0,
                      "every fine group maps to the single coarse root group");
            }
        }

        auto nonNested = first;
        auto& coarseGroups = nonNested.levels[1].groups;
        const auto& fineOwnership =
            nonNested.levels[0].groups.front().representation.representedSourceTriangleIds;
        std::vector<std::uint32_t> splitOwnership(
            fineOwnership.begin(), fineOwnership.begin() + fineOwnership.size() / 2);
        std::vector<std::uint32_t> parentA, parentB;
        for (std::uint32_t triangle = 0; triangle < nonNested.baseTriangleCount; ++triangle) {
            if (std::binary_search(splitOwnership.begin(), splitOwnership.end(), triangle))
                parentB.push_back(triangle);
            else
                parentA.push_back(triangle);
        }
        coarseGroups[0].representation.parentTriangleSourceIds = {std::move(parentA)};
        auto secondParent = coarseGroups[0];
        secondParent.groupId = 1;
        secondParent.representation.parentTriangleSourceIds = {std::move(parentB)};
        coarseGroups.push_back(std::move(secondParent));

        std::vector<RecursiveSpatialLodGroupLink> preservedLinks{{77, 88, 99, 111}};
        const auto rejectedLinks = BuildRecursiveSpatialLodGroupLinks(nonNested, preservedLinks);
        Check(!rejectedLinks &&
              rejectedLinks.error == RecursiveSpatialLodGroupLinkError::nonNestedGroups,
              "a fine region split across coarse parents is rejected");
        Check(preservedLinks.size() == 1 && preservedLinks[0].parentGroupId == 111,
              "failed cross-level link build preserves previous output");
    }

    // Synthetic three-level tree: one coarse root region is deliberately kept
    // while its adjacent sibling refines to LOD1. The selector must refine the
    // coarse side once more to enforce a 2:1 neighbor-level bound.
    RecursiveSpatialLodHierarchy synthetic;
    synthetic.baseTriangleCount = 4;
    const auto noNeighbor = UINT32_MAX;
    synthetic.baseTriangleNeighbors = {
        {1, noNeighbor, noNeighbor},
        {0, 2, noNeighbor},
        {1, 3, noNeighbor},
        {2, noNeighbor, noNeighbor}
    };
    auto makeGroup = [](std::uint32_t id, std::vector<std::uint32_t> ancestry, double error = 0.0) {
        SpatialParentGroup group;
        group.groupId = id;
        group.representation.parentTriangleSourceIds.push_back(std::move(ancestry));
        group.representation.geometricErrorUpperBound = error;
        return group;
    };
    RecursiveSpatialLodLevel syntheticL1, syntheticL2, syntheticL3;
    syntheticL1.level = 1;
    syntheticL1.cumulativeGeometricErrorUpperBoundMeshUnits = 0.1;
    for (std::uint32_t i = 0; i < 4; ++i) syntheticL1.groups.push_back(makeGroup(i, {i}, 0.1));
    syntheticL2.level = 2;
    syntheticL2.cumulativeGeometricErrorUpperBoundMeshUnits = 1.0;
    syntheticL2.groups.push_back(makeGroup(0, {0,1}, 0.0));
    syntheticL2.groups.push_back(makeGroup(1, {2,3}, 1.0));
    syntheticL3.level = 3;
    syntheticL3.cumulativeGeometricErrorUpperBoundMeshUnits = 5.0;
    syntheticL3.groups.push_back(makeGroup(0, {0,1}, 0.0));
    syntheticL3.groups.push_back(makeGroup(1, {2,3}, 5.0));
    synthetic.levels = {syntheticL1, syntheticL2, syntheticL3};

    std::vector<RecursiveSpatialLodGroupLink> syntheticLinks;
    const auto syntheticLinked = BuildRecursiveSpatialLodGroupLinks(synthetic, syntheticLinks);
    Check(static_cast<bool>(syntheticLinked), "synthetic three-level group links build");
    std::vector<std::vector<RecursiveSpatialLodGroupView>> views(3);
    std::vector<std::vector<RepresentationState>> states(3);
    for (std::size_t level = 0; level < synthetic.levels.size(); ++level) {
        views[level].resize(synthetic.levels[level].groups.size());
        states[level].assign(synthetic.levels[level].groups.size(), RepresentationState::parent);
        for (auto& view : views[level]) {
            view.worldSpaceErrorScale = 1.0;
            view.cameraDistanceToBoundsCenter = 100.0;
            view.boundsRadius = 0.0;
            view.verticalFovRadians = 1.0;
            view.viewportHeightPixels = 100;
            view.nearPlane = 1.0;
        }
    }
    views[2][0].worldSpaceErrorScale = 0.0; // keep coarse root 0 unless balancing forces it
    states[2][1] = RepresentationState::children;
    views[1][0].worldSpaceErrorScale = 0.0; // balanced child remains at LOD2
    views[1][1].worldSpaceErrorScale = 2.0;
    states[1][1] = RepresentationState::children;
    std::vector<RecursiveSpatialLodFrontierGroup> frontier;
    const auto selected = SelectRecursiveSpatialLodFrontier(
        synthetic, syntheticLinks, views, states, {}, frontier);
    Check(static_cast<bool>(selected), "camera-driven frontier selection and neighbor balancing succeed");
    Check(frontier.size() == 3, "balanced frontier contains one LOD2 and two LOD1 groups");
    if (selected) {
        Check(frontier[0].level == 2 && frontier[0].groupId == 0,
              "neighbor balancing refines the coarse LOD3 root to its LOD2 child");
        Check(frontier[1].level == 1 && frontier[1].groupId == 2 &&
              frontier[2].level == 1 && frontier[2].groupId == 3,
              "fine sibling remains at LOD1");
        Check(selected.balanceRefinements == 1, "one coarse group refined for 2:1 balance");
        Check(selected.maximumNeighborLevelDelta == 1, "selected frontier enforces maximum neighbor level delta of one");
        Check(selected.transitionSeams.size() == 1 &&
              selected.transitionSeams[0].sharedSourceEdgeCount == 1,
              "mixed-level frontier reports the exact source seam for stitching");
    }

    black::MeshData coarseSeamMesh;
    coarseSeamMesh.vertices = {
        {{0,0,0},{1,1,1}}, {{0,2,0},{1,1,1}}, {{1,1,0},{1,1,1}}
    };
    coarseSeamMesh.indices = {0,1,2};
    black::MeshData fineSeamMesh;
    fineSeamMesh.vertices = {
        {{0,0,0},{1,1,1}}, {{0,1,0},{1,1,1}}, {{0,2,0},{1,1,1}},
        {{-1,0,0},{1,1,1}}, {{-1,2,0},{1,1,1}}
    };
    fineSeamMesh.indices = {0,1,3, 1,2,4};
    black::MeshData unrelatedMesh;
    unrelatedMesh.vertices = {
        {{5,0,0},{1,1,1}}, {{6,0,0},{1,1,1}}, {{5,1,0},{1,1,1}}
    };
    unrelatedMesh.indices = {0,1,2};
    synthetic.levels[1].groups[0].representation.parentMesh = coarseSeamMesh;
    synthetic.levels[0].groups[2].representation.parentMesh = fineSeamMesh;
    synthetic.levels[0].groups[3].representation.parentMesh = unrelatedMesh;
    std::vector<black::MeshData> stitchedFrontier;
    const auto frontierStitch = StitchRecursiveSpatialLodFrontier(
        synthetic, frontier, selected, stitchedFrontier);
    Check(static_cast<bool>(frontierStitch), "selected mixed-LOD frontier stitches its reported seam");
    Check(stitchedFrontier.size() == frontier.size(), "stitched meshes preserve frontier ordering");
    Check(frontierStitch.insertedVertices > 0 && frontierStitch.sharedBoundaryEdges > 0,
          "frontier seam stitch inserts the missing coarse-side boundary vertex");
    Check(frontierStitch.tJunctionsBefore == 1 && frontierStitch.tJunctionsAfter == 0,
          "frontier stitching removes the mixed-LOD T-junction");

    // Multi-patch curved corner: one coarse patch shares two different
    // boundary edges meeting at the same vertex with two finer neighbors.
    // Each fine seam bends out of the coarse plane. Sequential seam
    // application must preserve the first repair while applying the second,
    // regardless of seam order.
    black::MeshData coarseCorner;
    coarseCorner.vertices = {
        {{0,0,0},{1,1,1}}, {{0,2,0},{1,1,1}}, {{2,0,0},{1,1,1}}
    };
    coarseCorner.indices = {0,1,2};

    black::MeshData fineCornerA;
    fineCornerA.vertices = {
        {{0,0,0},{1,1,1}}, {{0.15f,1,0.10f},{1,1,1}}, {{0,2,0},{1,1,1}},
        {{-1,0,0},{1,1,1}}, {{-1,1,0.10f},{1,1,1}}, {{-1,2,0},{1,1,1}}
    };
    fineCornerA.indices = {0,3,4, 0,4,1, 1,4,5, 1,5,2};

    black::MeshData fineCornerB;
    fineCornerB.vertices = {
        {{0,0,0},{1,1,1}}, {{1,0.15f,-0.10f},{1,1,1}}, {{2,0,0},{1,1,1}},
        {{0,-1,0},{1,1,1}}, {{1,-1,-0.10f},{1,1,1}}, {{2,-1,0},{1,1,1}}
    };
    fineCornerB.indices = {0,3,4, 0,4,1, 1,4,5, 1,5,2};

    black::MeshData fineCornerC;
    fineCornerC.vertices = {
        {{0,2,0},{1,1,1}}, {{1.1f,1.1f,0.12f},{1,1,1}}, {{2,0,0},{1,1,1}},
        {{0.7f,2.7f,0},{1,1,1}}, {{1.7f,1.7f,0.12f},{1,1,1}}, {{2.7f,0.7f,0},{1,1,1}}
    };
    fineCornerC.indices = {0,3,4, 0,4,1, 1,4,5, 1,5,2};

    synthetic.levels[1].groups[0].representation.parentMesh = coarseCorner;
    synthetic.levels[0].groups[2].representation.parentMesh = fineCornerA;
    synthetic.levels[0].groups[3].representation.parentMesh = fineCornerB;

    auto cornerSelection = selected;
    cornerSelection.transitionSeams = {{0,1,1}, {0,2,1}};
    std::vector<black::MeshData> cornerStitched;
    const auto cornerResult = StitchRecursiveSpatialLodFrontier(
        synthetic, frontier, cornerSelection, cornerStitched);
    Check(static_cast<bool>(cornerResult),
          "two curved seams sharing one coarse corner stitch transactionally");
    Check(cornerResult.insertedVertices == 2 &&
          cornerResult.sharedBoundaryEdges == 4 &&
          cornerResult.tJunctionsAfter == 0,
          "multi-patch corner inserts both bends and leaves four exact shared seam edges");

    const auto hasPosition = [](const black::MeshData& mesh, float x, float y, float z) {
        for (const auto& vertex : mesh.vertices)
            if (std::abs(vertex.position[0] - x) < 1.0e-6f &&
                std::abs(vertex.position[1] - y) < 1.0e-6f &&
                std::abs(vertex.position[2] - z) < 1.0e-6f)
                return true;
        return false;
    };
    if (cornerResult && cornerStitched.size() == frontier.size()) {
        Check(hasPosition(cornerStitched[0], 0.15f, 1.0f, 0.10f) &&
              hasPosition(cornerStitched[0], 1.0f, 0.15f, -0.10f),
              "coarse corner retains both exact curved fine-boundary bend points");
        black::MeshData mergedCorner;
        const auto mergedCornerResult = MergeRecursiveSpatialLodFrontierMeshes(
            frontier, cornerStitched, mergedCorner);
        Check(static_cast<bool>(mergedCornerResult),
              "multi-patch curved corner merges into one renderer scene mesh");
        black::mesh::ClusteredMesh cornerClusters;
        Check(static_cast<bool>(black::mesh::BuildClusters(
                  mergedCorner, cornerClusters, {16, true})),
              "merged multi-patch curved corner remains valid renderer cluster input");
    }

    auto reverseCornerSelection = cornerSelection;
    std::reverse(reverseCornerSelection.transitionSeams.begin(),
                 reverseCornerSelection.transitionSeams.end());
    std::vector<black::MeshData> reverseCornerStitched;
    const auto reverseCornerResult = StitchRecursiveSpatialLodFrontier(
        synthetic, frontier, reverseCornerSelection, reverseCornerStitched);
    Check(static_cast<bool>(reverseCornerResult),
          "multi-patch curved corner succeeds with reversed seam processing order");
    if (reverseCornerResult && reverseCornerStitched.size() == frontier.size()) {
        Check(hasPosition(reverseCornerStitched[0], 0.15f, 1.0f, 0.10f) &&
              hasPosition(reverseCornerStitched[0], 1.0f, 0.15f, -0.10f),
              "reversed seam order preserves both curved corner repairs");
    }

    // Three-neighbor stress: every edge of the coarse triangle now borders a
    // different finer patch. This extends the two-seam corner case into a
    // complete three-edge transaction and verifies that later seam repairs do
    // not invalidate the exact edges produced by earlier repairs.
    synthetic.levels[0].groups[1].representation.parentMesh = fineCornerC;
    const std::vector<RecursiveSpatialLodFrontierGroup> threeCornerFrontier{
        {2,0}, {1,1}, {1,2}, {1,3}
    };
    auto threeCornerSelection=cornerSelection;
    threeCornerSelection.maximumNeighborLevelDelta=1;
    threeCornerSelection.transitionSeams={{0,1,1}, {0,2,1}, {0,3,1}};
    std::vector<black::MeshData> threeCornerStitched;
    const auto threeCornerResult=StitchRecursiveSpatialLodFrontier(
        synthetic,threeCornerFrontier,threeCornerSelection,threeCornerStitched);
    Check(static_cast<bool>(threeCornerResult),
          "three fine neighbors stitch all coarse-triangle edges transactionally");
    Check(threeCornerResult.insertedVertices==3 &&
          threeCornerResult.sharedBoundaryEdges==6 &&
          threeCornerResult.tJunctionsAfter==0,
          "three-neighbor stitch inserts all bends and leaves six exact shared seam edges");
    if(threeCornerResult && threeCornerStitched.size()==threeCornerFrontier.size()){
        Check(hasPosition(threeCornerStitched[0],0.15f,1.0f,0.10f) &&
              hasPosition(threeCornerStitched[0],1.0f,0.15f,-0.10f) &&
              hasPosition(threeCornerStitched[0],1.1f,1.1f,0.12f),
              "coarse triangle retains all three independent fine-boundary bend points");
        black::MeshData mergedThreeCorner;
        const auto mergedThreeCornerResult=MergeRecursiveSpatialLodFrontierMeshes(
            threeCornerFrontier,threeCornerStitched,mergedThreeCorner);
        Check(static_cast<bool>(mergedThreeCornerResult),
              "three-neighbor stitched frontier merges into one renderer scene mesh");
        black::mesh::ClusteredMesh threeCornerClusters;
        Check(static_cast<bool>(black::mesh::BuildClusters(
                  mergedThreeCorner,threeCornerClusters,{16,true})),
              "merged three-neighbor frontier remains valid renderer cluster input");
    }

    auto reverseThreeCornerSelection=threeCornerSelection;
    std::reverse(reverseThreeCornerSelection.transitionSeams.begin(),
                 reverseThreeCornerSelection.transitionSeams.end());
    std::vector<black::MeshData> reverseThreeCornerStitched;
    const auto reverseThreeCornerResult=StitchRecursiveSpatialLodFrontier(
        synthetic,threeCornerFrontier,reverseThreeCornerSelection,
        reverseThreeCornerStitched);
    Check(static_cast<bool>(reverseThreeCornerResult) &&
          reverseThreeCornerResult.tJunctionsAfter==0 &&
          reverseThreeCornerResult.sharedBoundaryEdges==6,
          "three-neighbor stitch survives reversed seam processing order");
    if(reverseThreeCornerResult &&
       reverseThreeCornerStitched.size()==threeCornerFrontier.size()){
        Check(hasPosition(reverseThreeCornerStitched[0],0.15f,1.0f,0.10f) &&
              hasPosition(reverseThreeCornerStitched[0],1.0f,0.15f,-0.10f) &&
              hasPosition(reverseThreeCornerStitched[0],1.1f,1.1f,0.12f),
              "reversed three-seam order preserves every curved repair");
    }

    // Restore the original single-seam fixtures for the remaining legacy
    // merge/error checks below.
    synthetic.levels[1].groups[0].representation.parentMesh = coarseSeamMesh;
    synthetic.levels[0].groups[2].representation.parentMesh = fineSeamMesh;
    synthetic.levels[0].groups[3].representation.parentMesh = unrelatedMesh;

    black::MeshData frontierMesh;
    const auto mergedFrontier = MergeRecursiveSpatialLodFrontierMeshes(
        frontier, stitchedFrontier, frontierMesh);
    Check(static_cast<bool>(mergedFrontier), "stitched frontier merges into one renderer scene mesh");
    Check(mergedFrontier.triangleCount == 7 && mergedFrontier.vertexCount == 13,
          "renderer scene mesh preserves every selected patch triangle and vertex");
    black::mesh::ClusteredMesh frontierClusters;
    const auto clusteredFrontier = black::mesh::BuildClusters(frontierMesh, frontierClusters, {16, true});
    Check(static_cast<bool>(clusteredFrontier), "merged frontier passes the renderer cluster builder");
    black::mesh::ClusterHierarchy frontierHierarchy;
    const auto builtFrontierHierarchy =
        black::mesh::BuildClusterHierarchy(frontierClusters, frontierHierarchy, 4);
    Check(static_cast<bool>(builtFrontierHierarchy),
          "merged frontier produces a GPU-culling hierarchy payload");

    std::vector<black::MeshData> invalidMeshArray;
    black::MeshData preservedFrontierMesh = unrelatedMesh;
    const auto rejectedMerge = MergeRecursiveSpatialLodFrontierMeshes(
        frontier, invalidMeshArray, preservedFrontierMesh);
    Check(!rejectedMerge && rejectedMerge.error == RecursiveSpatialLodFrontierMeshError::invalidFrontier,
          "frontier mesh merge rejects mismatched mesh arrays");
    Check(preservedFrontierMesh.indices == unrelatedMesh.indices,
          "failed frontier mesh merge preserves previous output");

    auto invalidSeamSelection = selected;
    invalidSeamSelection.transitionSeams[0].frontierGroupB = 999;
    std::vector<black::MeshData> preservedStitched(1);
    preservedStitched[0] = unrelatedMesh;
    const auto rejectedStitch = StitchRecursiveSpatialLodFrontier(
        synthetic, frontier, invalidSeamSelection, preservedStitched);
    Check(!rejectedStitch && rejectedStitch.error == RecursiveSpatialLodFrontierStitchError::invalidSeam,
          "invalid selected-frontier seam is rejected");
    Check(preservedStitched.size() == 1 && preservedStitched[0].indices == unrelatedMesh.indices,
          "failed frontier stitch preserves previous mesh output");

    auto corruptLinks = syntheticLinks;
    corruptLinks.front().parentGroupId = 99;
    std::vector<RecursiveSpatialLodFrontierGroup> preservedFrontier{{77, 88}};
    const auto rejectedSelection = SelectRecursiveSpatialLodFrontier(
        synthetic, corruptLinks, views, states, {}, preservedFrontier);
    Check(!rejectedSelection && rejectedSelection.error == RecursiveSpatialLodFrontierError::invalidLinks,
          "corrupt parent/child links are rejected");
    Check(preservedFrontier.size() == 1 && preservedFrontier[0].groupId == 88,
          "failed frontier selection preserves prior output");

    // Larger procedural terrain regression: Morton chunking used to produce
    // disconnected leaf clusters here, and some valid connected parent groups
    // form bow-tie boundary vertices that must be preserved as exact patches.
    const auto terrain = MakeTerrainGrid(64);
    RecursiveSpatialLodOptions terrainOptions;
    terrainOptions.maximumLevels = 2;
    terrainOptions.minimumTriangles = 8;
    terrainOptions.mergedClustering.maxTrianglesPerCluster = 16;
    terrainOptions.spatial.maximumTrianglesPerGroup = 128;
    terrainOptions.spatial.targetTriangleRatio = 0.5;
    terrainOptions.spatial.parent.parentClustering.maxTrianglesPerCluster = 16;
    terrainOptions.spatial.parent.geometricError.subdivisionDepth = 2;
    RecursiveSpatialLodHierarchy terrainHierarchy;
    const auto terrainBuildStart = std::chrono::steady_clock::now();
    const auto terrainBuilt = BuildRecursiveSpatialLodHierarchy(
        terrain, terrainHierarchy, terrainOptions);
    const auto terrainBuildMilliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - terrainBuildStart).count();
    if (!terrainBuilt) {
        std::cerr << "TERRAIN BUILD ERROR: "
                  << RecursiveSpatialLodErrorMessage(terrainBuilt.error)
                  << " level=" << terrainBuilt.offendingLevel
                  << " spatial=" << SpatialLodErrorMessage(terrainBuilt.spatialError)
                  << " parent=" << ParentBuildErrorMessage(terrainBuilt.parentError)
                  << " simplification=" << SimplificationErrorMessage(terrainBuilt.simplificationError)
                  << " groupTriangles=" << terrainBuilt.failedGroupSourceTriangles
                  << " parentTriangles=" << terrainBuilt.failedGroupParentTriangles << '\n';
    }
    Check(static_cast<bool>(terrainBuilt), "64x64 terrain builds a recursive spatial hierarchy");
    std::cout << "TERRAIN_BUILD_MS " << terrainBuildMilliseconds << '\n';
    if (terrainBuilt) {
        const auto validationStart = std::chrono::steady_clock::now();
        const bool terrainValid = ValidateRecursiveSpatialLodHierarchy(terrain, terrainHierarchy);
        const auto validationMilliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - validationStart).count();
        std::cout << "TERRAIN_VALIDATE_MS " << validationMilliseconds << '\n';
        Check(terrainValid,
              "64x64 terrain hierarchy preserves exact source ancestry");
        Check(!terrainHierarchy.levels.empty() &&
              terrainHierarchy.levels[0].outputTriangleCount < terrainHierarchy.baseTriangleCount,
              "64x64 terrain produces a genuinely reduced parent level");
        std::uint32_t identityPatches = 0;
        std::uint32_t reducedPatches = 0;
        for (const auto& group : terrainHierarchy.levels[0].groups) {
            if (group.representation.simplification.outputTriangles ==
                group.representation.simplification.inputTriangles)
                ++identityPatches;
            else
                ++reducedPatches;
        }
        Check(reducedPatches > 0,
              "64x64 terrain simplifies at least some parent patches");
        std::cout << "TERRAIN " << terrainHierarchy.baseTriangleCount << " -> "
                  << terrainHierarchy.levels[0].outputTriangleCount
                  << " triangles; identity patches=" << identityPatches
                  << "; reduced patches=" << reducedPatches << '\n';
    }

    auto eight=source;
    eight.jointIndices.assign(eight.vertices.size(),{0,1,2,3});
    eight.jointWeights.assign(eight.vertices.size(),{0.125f,0.125f,0.125f,0.125f});
    eight.jointIndices1.assign(eight.vertices.size(),{4,5,6,7});
    eight.jointWeights1.assign(eight.vertices.size(),{0.125f,0.125f,0.125f,0.125f});
    eight.dualQuaternionSkinning=true;
    auto eightOptions=options;
    eightOptions.mergedClustering.preserveSecondarySkinning=true;
    eightOptions.spatial.parent.parentClustering.preserveSecondarySkinning=true;
    RecursiveSpatialLodHierarchy skinHierarchy;
    skinHierarchy.baseTriangleCount=777;
    Check(!BuildRecursiveSpatialLodHierarchy(eight,skinHierarchy,options) &&
          skinHierarchy.baseTriangleCount==777,"default spatial hierarchy rejects extended data");
    auto halfOpt=eightOptions;
    halfOpt.spatial.parent.parentClustering.preserveSecondarySkinning=false;
    Check(!BuildRecursiveSpatialLodHierarchy(eight,skinHierarchy,halfOpt) &&
          skinHierarchy.baseTriangleCount==777,"inconsistent extended options reject transactionally");
    const auto skinBuilt=BuildRecursiveSpatialLodHierarchy(eight,skinHierarchy,eightOptions);
    Check(static_cast<bool>(skinBuilt) && skinHierarchy.levels.size()==2,
          "opt-in eight-influence spatial hierarchy builds two levels");
    auto exactSkin=[&](const black::MeshData& mesh) {
        if(!black::ValidateMeshAttributeStreams(mesh) || !mesh.dualQuaternionSkinning ||
           mesh.jointIndices1.size()!=mesh.vertices.size() ||
           mesh.jointIndices.size()!=mesh.vertices.size()) return false;
        for(std::size_t i=0;i<mesh.vertices.size();++i)
            if(mesh.jointIndices[i]!=eight.jointIndices[0] || mesh.jointWeights[i]!=eight.jointWeights[0] ||
               mesh.jointIndices1[i]!=eight.jointIndices1[0] || mesh.jointWeights1[i]!=eight.jointWeights1[0])
                return false;
        return true;
    };
    if(skinBuilt && skinHierarchy.levels.size()==2) {
        Check(ValidateRecursiveSpatialLodHierarchy(eight,skinHierarchy),
              "independent spatial validator accepts full extended hierarchy");
        Check(ValidateClusterSkinningAgainstMesh(eight,skinHierarchy.baseGeometry),
              "lossless base exact eight-influence corner mapping");
        for(const auto& level:skinHierarchy.levels) {
            Check(level.outputTriangleCount<level.inputTriangleCount &&
                  exactSkin(level.mergedMesh) &&
                  ValidateClusterSkinningAgainstMesh(level.mergedMesh,level.mergedGeometry),
                  "welded recursive level reduces triangles and preserves both streams and policy");
            for(const auto& group:level.groups)
                Check(exactSkin(group.representation.parentMesh) &&
                      ValidateClusterSkinningAgainstMesh(group.representation.parentMesh,
                                                        group.representation.parentGeometry),
                      "each spatial parent retains exact skinning");
        }
        std::vector<SpatialLodNeighbor> skinNeighbors;
        Check(static_cast<bool>(BuildSpatialLodNeighborGraph(eight,skinHierarchy.baseGeometry,
              skinHierarchy.levels[0].groups,skinNeighbors)) && !skinNeighbors.empty(),
              "extended input builds actual spatial neighbor graph");
        auto tampered=skinHierarchy;
        tampered.baseGeometry.jointIndices1[0][0]=42;
        Check(!ValidateRecursiveSpatialLodHierarchy(eight,tampered),
              "incorrect base secondary corner is rejected");
        tampered=skinHierarchy;
        tampered.levels[1].mergedGeometry.jointIndices1[0][0]=42;
        Check(!ValidateRecursiveSpatialLodHierarchy(eight,tampered),
              "incorrect merged-level secondary corner is rejected");
        tampered=skinHierarchy;
        tampered.levels[0].groups[0].representation.parentMesh.dualQuaternionSkinning=false;
        Check(!ValidateRecursiveSpatialLodHierarchy(eight,tampered),
              "changed group deformation policy is rejected");
        std::vector<RecursiveSpatialLodGroupLink> skinLinks;
        Check(static_cast<bool>(BuildRecursiveSpatialLodGroupLinks(skinHierarchy,skinLinks)),
              "extended levels retain nested group ownership");
        std::vector<std::vector<RecursiveSpatialLodGroupView>> skinViews(skinHierarchy.levels.size());
        std::vector<std::vector<RepresentationState>> skinStates(skinHierarchy.levels.size());
        for(std::size_t i=0;i<skinHierarchy.levels.size();++i) {
            skinViews[i].resize(skinHierarchy.levels[i].groups.size());
            skinStates[i].assign(skinHierarchy.levels[i].groups.size(),RepresentationState::parent);
            for(auto& view:skinViews[i]) {
                view.worldSpaceErrorScale=1.0; view.cameraDistanceToBoundsCenter=1000.0;
                view.verticalFovRadians=1.0; view.viewportHeightPixels=1080; view.nearPlane=0.1;
            }
        }
        skinViews[1][0].worldSpaceErrorScale=100.0;
        skinViews[0][0].worldSpaceErrorScale=1000.0;
        std::vector<RecursiveSpatialLodFrontierGroup> skinFrontier;
        const auto skinSelection=SelectRecursiveSpatialLodFrontier(
            skinHierarchy,skinLinks,skinViews,skinStates,{},skinFrontier);
        Check(static_cast<bool>(skinSelection) && !skinSelection.transitionSeams.empty(),
              "camera selects extended mixed-level frontier with actual seams");
        std::vector<black::MeshData> skinPatches;
        const auto stitched=StitchRecursiveSpatialLodFrontier(
            skinHierarchy,skinFrontier,skinSelection,skinPatches);
        Check(static_cast<bool>(stitched) && stitched.tJunctionsAfter==0 && !skinPatches.empty(),
              "mixed-level extended frontier stitches without remaining T-junctions");
        for(const auto& patch:skinPatches) Check(exactSkin(patch),"stitched patch keeps eight weights");
        black::MeshData skinMerged;
        Check(static_cast<bool>(MergeRecursiveSpatialLodFrontierMeshes(skinFrontier,skinPatches,skinMerged)) &&
              exactSkin(skinMerged),"frontier assembly preserves complete skinning");
        if(skinPatches.size()>1) {
            auto mismatch=skinPatches;
            mismatch[1].dualQuaternionSkinning=false;
            const auto prior=skinMerged.indices;
            Check(!MergeRecursiveSpatialLodFrontierMeshes(skinFrontier,mismatch,skinMerged) &&
                  skinMerged.indices==prior && exactSkin(skinMerged),
                  "incompatible patch policy refuses merge and leaves output unchanged");
        }
        std::cout<<"EIGHT SPATIAL "<<skinHierarchy.baseTriangleCount<<" -> "
                 <<skinHierarchy.levels[0].outputTriangleCount<<" -> "
                 <<skinHierarchy.levels[1].outputTriangleCount<<" triangles; mixed seams="
                 <<skinSelection.transitionSeams.size()<<'\n';
    }

    RecursiveSpatialLodHierarchy preserved; preserved.baseTriangleCount=42;
    auto invalid=options; invalid.maximumLevels=0;
    const auto rejected=BuildRecursiveSpatialLodHierarchy(source,preserved,invalid);
    Check(!rejected && rejected.error==RecursiveSpatialLodError::invalidOptions,"invalid options rejected");
    Check(preserved.baseTriangleCount==42 && preserved.levels.empty(),"output unchanged on failure");
    if(failures){std::cerr<<failures<<" recursive spatial LOD tests failed\n";return 1;}
    std::cout << "FIXTURE " << first.baseTriangleCount << " -> " << first.levels[0].outputTriangleCount << " -> " << first.levels[1].outputTriangleCount << " triangles; group counts " << first.levels[0].groups.size() << ", " << first.levels[1].groups.size() << "; cumulative error " << first.levels.back().cumulativeGeometricErrorUpperBoundMeshUnits << " mesh units\n";
    std::cout<<"PASS: recursive spatial hierarchy, welded seams, ancestry, determinism, transactional failure\n";
    return 0;
}
