#include "black_mesh_recursive_spatial_lod.h"
#include "black_mesh_hierarchy.h"
#include <algorithm>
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
        Check(realFrontier.size() == 8, "high projected error selects all eight finest spatial regions");
        if (refinedFrontier) {
            Check(std::all_of(realFrontier.begin(), realFrontier.end(),
                              [](const auto& group) { return group.level == 0; }),
                  "high projected error reaches lossless source-resolution leaves");
            std::vector<black::MeshData> sourceLeafMeshes;
            const auto sourceLeafStitch = StitchRecursiveSpatialLodFrontier(
                first, realFrontier, refinedFrontier, sourceLeafMeshes);
            Check(static_cast<bool>(sourceLeafStitch),
                  "lossless source-resolution frontier materializes through the stitch path");
            black::MeshData mergedSourceLeaves;
            const auto sourceLeafMerge = MergeRecursiveSpatialLodFrontierMeshes(
                realFrontier, sourceLeafMeshes, mergedSourceLeaves);
            Check(static_cast<bool>(sourceLeafMerge) &&
                  sourceLeafMerge.triangleCount == first.baseTriangleCount,
                  "LOD0 frontier reconstructs exact source triangle coverage");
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
        }
        if (linked) {
            for (const auto& link : links) {
                Check(link.childLevel == 1 && link.parentLevel == 2,
                      "group links identify adjacent recursive LOD levels");
                Check(link.parentGroupId == 0,
                      "all eight fine groups map to the single coarse root group");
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
