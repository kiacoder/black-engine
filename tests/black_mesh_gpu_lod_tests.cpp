#include "black_mesh_gpu_lod.h"
#include "black_mesh_asset.h"
#include "black_mesh_page_residency.h"
#include "render_animated_page_culling.h"
#include <limits>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <cstring>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>

namespace {
int failures = 0;
void Check(bool value, const char* message) {
    if (!value) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
}

black::MeshData MakeGrid(std::uint32_t width, std::uint32_t height) {
    black::MeshData mesh;
    for (std::uint32_t y = 0; y <= height; ++y) {
        for (std::uint32_t x = 0; x <= width; ++x) {
            mesh.vertices.push_back({{static_cast<float>(x), static_cast<float>(y), 0.0f},
                                     {0.2f, 0.6f, 0.9f}});
        }
    }
    const std::uint32_t stride = width + 1;
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::uint32_t a = y * stride + x;
            const std::uint32_t b = a + 1;
            const std::uint32_t c = a + stride;
            const std::uint32_t d = c + 1;
            mesh.indices.insert(mesh.indices.end(), {a, b, d, a, d, c});
        }
    }
    mesh.normals.resize(mesh.vertices.size(), {0.0f,0.0f,1.0f});
    mesh.tangents.resize(mesh.vertices.size(), {1.0f,0.0f,0.0f,1.0f});
    mesh.texcoords0.resize(mesh.vertices.size());
    mesh.jointIndices.resize(mesh.vertices.size(), {2u,7u,0u,0u});
    mesh.jointWeights.resize(mesh.vertices.size(), {0.75f,0.25f,0.0f,0.0f});
    for(std::uint32_t y=0;y<=height;++y)
        for(std::uint32_t x=0;x<=width;++x) {
            const auto i=y*stride+x;
            mesh.texcoords0[i]={
                static_cast<float>(x)/static_cast<float>(width),
                static_cast<float>(y)/static_cast<float>(height)};
        }
    mesh.triangleMaterialIds.resize(mesh.indices.size()/3, 5u);
    return mesh;
}

bool Contains(const black::mesh::ClusterBounds& outer,
              const black::mesh::ClusterBounds& inner) {
    constexpr float epsilon = 1.0e-4f;
    for (int axis = 0; axis < 3; ++axis) {
        if (outer.min[axis] > inner.min[axis] + epsilon ||
            outer.max[axis] < inner.max[axis] - epsilon) return false;
    }
    return true;
}
}

int main() {
    using namespace black::mesh;
    const std::array<float,3> movedLo{-2.4f,-.2f,.3f},movedHi{-1.6f,.2f,.6f};
    const std::array<float,3> bindLo{-.4f,-.2f,.3f},bindHi{.4f,.2f,.6f};
    auto world=black::math::Identity();world.at(3,0)=2.f;
    Check(black::render::AnimatedPageOutsideFrustumV1(bindLo,bindHi,world) &&
          !black::render::AnimatedPageOutsideFrustumV1(movedLo,movedHi,world),
          "posed page moves into view where bind-pose bounds would wrongly cull");
    world.at(3,0)=20.f;
    Check(black::render::AnimatedPageOutsideFrustumV1(movedLo,movedHi,world),
          "posed page wholly outside clip plane is conservatively culled");
    world.at(3,0)=std::numeric_limits<float>::quiet_NaN();
    Check(!black::render::AnimatedPageOutsideFrustumV1(movedLo,movedHi,world),
          "nonfinite transform fails open in bounds classifier");
    const black::MeshData source = MakeGrid(16, 8);
    RecursiveSpatialLodOptions options;
    options.maximumLevels = 2;
    options.minimumTriangles = 8;
    options.mergedClustering.maxTrianglesPerCluster = 16;
    options.spatial.maximumTrianglesPerGroup = 32;
    options.spatial.targetTriangleRatio = 0.6;
    options.spatial.parent.parentClustering.maxTrianglesPerCluster = 16;
    options.spatial.parent.geometricError.subdivisionDepth = 2;

    RecursiveSpatialLodHierarchy recursive;
    const auto built = BuildRecursiveSpatialLodHierarchy(source, recursive, options);
    Check(static_cast<bool>(built), "recursive source and parent LOD hierarchy builds");
    if (!built) return 1;
    Check(recursive.baseGeometry.normals.size()==recursive.baseGeometry.vertices.size() &&
          recursive.baseGeometry.tangents.size()==recursive.baseGeometry.vertices.size() &&
          recursive.baseGeometry.texcoords0.size()==recursive.baseGeometry.vertices.size() &&
          recursive.baseGeometry.jointIndices.size()==recursive.baseGeometry.vertices.size() &&
          recursive.baseGeometry.jointWeights.size()==recursive.baseGeometry.vertices.size() &&
          recursive.baseGeometry.triangleMaterialIds.size()==
              recursive.baseGeometry.sourceTriangleIds.size(),
          "recursive base geometry preserves all optional attribute streams");
    for(const auto& level:recursive.levels)
        for(const auto& group:level.groups) {
            const auto& parent=group.representation.parentMesh;
            Check(parent.normals.size()==parent.vertices.size() &&
                  parent.tangents.size()==parent.vertices.size() &&
                  parent.texcoords0.size()==parent.vertices.size() &&
                  parent.jointIndices.size()==parent.vertices.size() &&
                  parent.jointWeights.size()==parent.vertices.size() &&
                  parent.triangleMaterialIds.size()==parent.indices.size()/3,
                  "recursive parent representation preserves aligned attributes");
            for(const auto material:parent.triangleMaterialIds)
                Check(material==5u,"recursive parent representation preserves material identity");
        }
    std::vector<RecursiveSpatialLodGroupLink> links;
    const auto linked = BuildRecursiveSpatialLodGroupLinks(recursive, links);
    Check(static_cast<bool>(linked), "recursive parent/child links build");
    if (!linked) return 1;

    GpuLodHierarchy gpu;
    const auto result = BuildGpuLodHierarchy(recursive, links, gpu);
    if (!result) {
        std::cerr << "BUILD ERROR: " << GpuLodHierarchyErrorMessage(result.error)
                  << " level=" << result.offendingLevel
                  << " group=" << result.offendingGroup << '\n';
    }
    Check(static_cast<bool>(result), "persistent GPU LOD cluster atlas builds");
    if (!result) return 1;
    Check(ValidateGpuLodHierarchy(gpu), "GPU LOD hierarchy validator accepts generated tree");
    Check(ValidateGpuLodHierarchySource(source,gpu),"lossless base matches exact source corners");
    {
        auto foreign=source;
        foreign.vertices[foreign.indices.front()].position[0]+=.125f;
        Check(!ValidateGpuLodHierarchySource(foreign,gpu),"same-count foreign position rejected");
        foreign=source; foreign.vertices[foreign.indices.front()].color[0]+=.125f;
        Check(!ValidateGpuLodHierarchySource(foreign,gpu),"same-count foreign vertex color rejected");
        foreign=source; std::swap(foreign.indices[0],foreign.indices[1]);
        Check(!ValidateGpuLodHierarchySource(foreign,gpu),"same-count reversed winding rejected");
        foreign=source; foreign.normals[foreign.indices.front()][0]=.125f;
        Check(!ValidateGpuLodHierarchySource(foreign,gpu),"same-count foreign normal rejected");
        foreign=source; foreign.tangents[foreign.indices.front()][3]=-1.f;
        Check(!ValidateGpuLodHierarchySource(foreign,gpu),"same-count foreign tangent rejected");
        foreign=source; foreign.texcoords0[foreign.indices.front()][0]+=.125f;
        Check(!ValidateGpuLodHierarchySource(foreign,gpu),"same-count foreign UV rejected");
        foreign=source; foreign.jointIndices[foreign.indices.front()][0]=1u;
        Check(!ValidateGpuLodHierarchySource(foreign,gpu),"same-count foreign joint rejected");
        foreign=source; foreign.jointWeights[foreign.indices.front()]={.5f,.5f,0.f,0.f};
        Check(!ValidateGpuLodHierarchySource(foreign,gpu),"same-count foreign weight rejected");
        foreign=source; foreign.triangleMaterialIds.front()=42u;
        Check(!ValidateGpuLodHierarchySource(foreign,gpu),"same-count foreign material ID rejected");
        foreign=source; foreign.texcoords0.clear();
        Check(!ValidateGpuLodHierarchySource(foreign,gpu),"missing source stream rejected");
        auto mismatched=gpu;
        const auto& c=mismatched.geometry.clusters.front();
        mismatched.geometry.sourceTriangleIds[c.sourceTriangleOffset]=
            (mismatched.geometry.sourceTriangleIds[c.sourceTriangleOffset]+1u)%gpu.sourceTriangleCount;
        Check(ValidateGpuLodHierarchy(mismatched)&&
              !ValidateGpuLodHierarchySource(source,mismatched),"base geometry/ancestry mismatch rejected");
    }
    // Legacy callers must still refuse extended streams: only explicitly
    // opted-in CPU atlas assembly supports the full payload.
    {
        auto extended=recursive;
        auto& g=extended.baseGeometry;
        for(auto& w:g.jointWeights) for(auto& value:w) value*=.5f;
        g.jointIndices1.assign(g.vertices.size(),{8,9,10,11});
        g.jointWeights1.assign(g.vertices.size(),{.125f,.125f,.125f,.125f});
        GpuLodHierarchy untouched=gpu;
        Check(!BuildGpuLodHierarchy(extended,links,untouched)&&
              untouched.geometry.indices==gpu.geometry.indices&&
              untouched.geometry.jointIndices1.empty(),
              "GPU atlas refuses secondary streams rather than dropping them");
        auto injected=gpu;
        injected.geometry.jointIndices1.assign(injected.geometry.vertices.size(),{8,9,10,11});
        injected.geometry.jointWeights1.assign(injected.geometry.vertices.size(),{0,0,0,0});
        Check(!ValidateGpuLodHierarchy(injected),"GPU atlas validator rejects unsupported secondary sidecars");
    }
    auto eight=source;
    eight.jointIndices.assign(eight.vertices.size(),{0,1,2,3});
    eight.jointWeights.assign(eight.vertices.size(),{.125f,.125f,.125f,.125f});
    eight.jointIndices1.assign(eight.vertices.size(),{4,5,6,7});
    eight.jointWeights1.assign(eight.vertices.size(),{.125f,.125f,.125f,.125f});
    eight.dualQuaternionSkinning=true;
    auto eightOptions=options;
    eightOptions.mergedClustering.preserveSecondarySkinning=true;
    eightOptions.spatial.parent.parentClustering.preserveSecondarySkinning=true;
    RecursiveSpatialLodHierarchy eightRecursive;
    Check(static_cast<bool>(BuildRecursiveSpatialLodHierarchy(eight,eightRecursive,eightOptions)),
          "build complete extended recursive spatial hierarchy");
    std::vector<RecursiveSpatialLodGroupLink> eightLinks;
    Check(static_cast<bool>(BuildRecursiveSpatialLodGroupLinks(eightRecursive,eightLinks)),
          "build extended group links");
    GpuLodHierarchy eightAtlas;
    Check(static_cast<bool>(BuildGpuLodHierarchy(eightRecursive,eightLinks,eightAtlas,true)),
          "explicit CPU atlas assembly preserves extended data");
    Check(ValidateGpuLodHierarchy(eightAtlas,true) && !ValidateGpuLodHierarchy(eightAtlas),
          "extended CPU validator succeeds while legacy GPU validator refuses");
    if(!eightAtlas.geometry.vertices.empty()) {
        const auto& g=eightAtlas.geometry;
        Check(g.dualQuaternionSkinning && g.jointIndices1.size()==g.vertices.size() &&
              g.jointWeights1.size()==g.vertices.size(),"atlas stores both streams and policy");
        std::size_t cursor=0;
        auto exactAppend=[&](const ClusteredMesh& input) {
            for(std::size_t i=0;i<input.vertices.size();++i,++cursor) {
                if(cursor>=g.vertices.size() ||
                   g.jointIndices[cursor]!=input.jointIndices[i] ||
                   g.jointWeights[cursor]!=input.jointWeights[i] ||
                   g.jointIndices1[cursor]!=input.jointIndices1[i] ||
                   g.jointWeights1[cursor]!=input.jointWeights1[i]) return false;
            }
            return true;
        };
        bool exact=exactAppend(eightRecursive.baseGeometry);
        for(const auto& level:eightRecursive.levels)
            for(const auto& group:level.groups)
                exact=exactAppend(group.representation.parentGeometry) && exact;
        Check(exact && cursor==g.vertices.size(),"every base and parent atlas vertex matches both streams");
        auto invalid=eightAtlas;
        invalid.geometry.jointWeights1[0][0]=.5f;
        Check(!ValidateGpuLodHierarchy(invalid,true),"validator rejects invalid combined weight total");
        invalid=eightAtlas;
        invalid.geometry.jointWeights1.pop_back();
        Check(!ValidateGpuLodHierarchy(invalid,true),"validator rejects short secondary stream");
        auto bad=eightRecursive;
        bad.levels[0].groups[0].representation.parentGeometry.jointIndices1[0][0]=42;
        const auto prior=eightAtlas.geometry.jointIndices1;
        Check(!BuildGpuLodHierarchy(bad,eightLinks,eightAtlas,true) &&
              eightAtlas.geometry.jointIndices1==prior,
              "bad parent corner is rejected without changing existing atlas");
        std::cout<<"EIGHT ATLAS "<<g.vertices.size()<<" vertices, "<<g.clusters.size()
                 <<" clusters, "<<eightAtlas.nodes.size()<<" nodes\n";
        // Actual disk round-trip, still entirely CPU-only. Keep legacy
        // readers and page consumers fail-closed and use a unique temp file.
        const auto token=std::chrono::steady_clock::now().time_since_epoch().count();
        const auto path=std::filesystem::temp_directory_path()/
            ("black_mesh_extended_atlas_"+std::to_string(token)+".bsx");
        struct RemoveTemp {
            std::filesystem::path path;
            ~RemoveTemp(){std::error_code ec;std::filesystem::remove(path,ec);}
        } cleanup{path};
        std::string error;
        const auto saved=WriteBlackMeshAsset(path.wstring(),eight,eightAtlas,error);
        if(!saved) std::cerr<<"EXTENDED BSX WRITE: "<<error<<'\n';
        Check(static_cast<bool>(saved),"write complete unpaged eight-influence BSX");
        if(saved) {
            black::MappedBsxAsset mapped;
            const auto open=mapped.Open(path.wstring(),error);
            if(!open) std::cerr<<"EXTENDED BSX MAP: "<<error<<'\n';
            Check(open,"map extended BSX v3 envelope");
            if(open) {
                Check(mapped.Header()->version==black::kBsxVersion3 &&
                      mapped.JointIndices1() && mapped.JointWeights1() &&
                      mapped.FindSection(black::BsxSectionType::blackMeshGeometryJointIndices1) &&
                      mapped.FindSection(black::BsxSectionType::blackMeshGeometryJointWeights1),
                      "BSX stores both source and atlas secondary streams");
                GpuLodHierarchy preserved=gpu;
                Check(!LoadBlackMeshGpuLodHierarchy(mapped,preserved,error) &&
                      preserved.geometry.indices==gpu.geometry.indices,
                      "legacy atlas loader rejects v3 and preserves output");
                BlackMeshRuntimeAsset loaded;
                Check(!LoadBlackMeshRuntimeAsset(mapped,loaded,error) && !loaded,
                      "legacy runtime refuses extended asset");
                const auto loadedOk=LoadBlackMeshRuntimeAsset(mapped,loaded,error,true);
                if(!loadedOk) std::cerr<<"EXTENDED BSX LOAD: "<<error<<'\n';
                Check(static_cast<bool>(loadedOk) && loaded && !loaded.pageLayout,
                      "explicit CPU runtime round-trip reconstructs unpaged asset");
                if(loadedOk && loaded) {
                    Check(loaded.sourceMesh->jointIndices==eight.jointIndices &&
                          loaded.sourceMesh->jointWeights==eight.jointWeights &&
                          loaded.sourceMesh->jointIndices1==eight.jointIndices1 &&
                          loaded.sourceMesh->jointWeights1==eight.jointWeights1 &&
                          loaded.sourceMesh->dualQuaternionSkinning &&
                          loaded.sourceMesh->indices==eight.indices,
                          "BSX source restores exact eight influences, topology and policy");
                    const auto& restored=loaded.hierarchy->geometry;
                    Check(restored.jointIndices==g.jointIndices && restored.jointWeights==g.jointWeights &&
                          restored.jointIndices1==g.jointIndices1 && restored.jointWeights1==g.jointWeights1 &&
                          restored.dualQuaternionSkinning && restored.indices==g.indices &&
                          loaded.hierarchy->clusterSourceTriangleIds==eightAtlas.clusterSourceTriangleIds &&
                          loaded.hierarchy->clusterSourceTriangleOffsets==eightAtlas.clusterSourceTriangleOffsets,
                          "BSX atlas restores all streams and ancestry exactly");
                }
                BlackMeshPageLayout noPages;
                const auto* entry=mapped.FindSection(black::BsxSectionType::blackMeshGeometryJointWeights1);
                const auto weightOffset=entry?entry->offset:0;
                mapped.Close();
                Check(!WriteBlackMeshAsset(path.wstring(),eight,eightAtlas,error,&noPages),
                      "extended writer refuses unsupported legacy page layout");
                auto mismatched=eight;
                mismatched.jointIndices1[0][0]=42;
                Check(!WriteBlackMeshAsset(path.wstring(),mismatched,eightAtlas,error),
                      "writer rejects source/atlas mismatch");
                Check(mapped.Open(path.wstring(),error),"failed writes preserve valid previous disk file");
                mapped.Close();
                if(weightOffset) {
                    std::fstream file(path,std::ios::in|std::ios::out|std::ios::binary);
                    const float wrong=.5f;
                    file.seekp(static_cast<std::streamoff>(weightOffset));
                    file.write(reinterpret_cast<const char*>(&wrong),sizeof(wrong));
                    file.close();
                    Check(!file.fail(),"write controlled invalid weight fixture");
                    if(mapped.Open(path.wstring(),error)) {
                        const auto prior=loaded.hierarchy;
                        Check(!LoadBlackMeshRuntimeAsset(mapped,loaded,error,true) && loaded.hierarchy==prior,
                              "invalid persisted atlas weight fails transactionally");
                        mapped.Close();
                    } else Check(false,"generic mapping accepts bounded atlas section for semantic validation");
                }
            }
        }
        BlackMeshPageLayout layout;
        BlackMeshPageLayoutOptions pageOptions;
        pageOptions.targetPageBytes=2048;
        Check(!BuildBlackMeshPageLayout(eightAtlas,layout,pageOptions),
              "legacy page planner refuses extended atlas");
        pageOptions.preserveSecondarySkinning=true;
        const auto planned=BuildBlackMeshPageLayout(eightAtlas,layout,pageOptions);
        Check(static_cast<bool>(planned) && layout.extendedSkinning &&
              layout.dualQuaternionSkinning && layout.pages.size()>1,
              "extended CPU page planner creates bounded independent chunks");
        if(planned) {
            std::uint64_t expectedBytes=0;
            for(std::size_t cid=0;cid<g.clusters.size();++cid) {
                const auto& c=g.clusters[cid];
                const auto bytes=sizeof(MeshCluster)+static_cast<std::uint64_t>(c.vertexCount)*
                    (sizeof(black::MeshVertex)+sizeof(black::MeshNormal)+sizeof(black::MeshTangent)+
                     sizeof(black::MeshTexcoord)+2*sizeof(black::MeshJointIndices)+2*sizeof(black::MeshJointWeights))+
                    static_cast<std::uint64_t>(c.indexCount)*sizeof(std::uint16_t)+
                    static_cast<std::uint64_t>(c.triangleCount)*2*sizeof(std::uint32_t);
                Check(layout.clusterPayloadBytes[cid]==bytes,"resident bytes include both joint sidecars");
                expectedBytes+=bytes;
            }
            Check(layout.totalPayloadBytes==expectedBytes,"extended byte accounting exact across atlas");
            std::vector<std::uint32_t> fallback;
            Check(!BuildBlackMeshPinnedFallbackClusterSet(eightAtlas,layout,fallback) &&
                  static_cast<bool>(BuildBlackMeshPinnedFallbackClusterSet(eightAtlas,layout,fallback,true)) &&
                  !fallback.empty(),"CPU opt-in verifies exact pinned fallback coverage");
            const auto pagedSaved=WriteBlackMeshAsset(path.wstring(),eight,eightAtlas,error,&layout);
            if(!pagedSaved) std::cerr<<"PAGED BSX WRITE: "<<error<<'\n';
            Check(static_cast<bool>(pagedSaved),"write versioned extended streamable BSX");
            if(pagedSaved) {
                black::MappedBsxAsset mapped;
                Check(mapped.Open(path.wstring(),error),"map paged BSX v3");
                BlackMeshRuntimeAsset loaded;
                Check(!LoadBlackMeshRuntimeAsset(mapped,loaded,error),"legacy runtime still refuses paged v3");
                const auto read=LoadBlackMeshRuntimeAsset(mapped,loaded,error,true);
                if(!read) std::cerr<<"PAGED BSX LOAD: "<<error<<'\n';
                Check(static_cast<bool>(read) && loaded.pageLayout &&
                      loaded.pageLayout->extendedSkinning &&
                      loaded.pageLayout->totalPayloadBytes==expectedBytes &&
                      loaded.pageLayout->clusterPayloadBytes==layout.clusterPayloadBytes,
                      "explicit CPU runtime reconstructs extended page topology");
                if(read && loaded.pageLayout) {
                    const auto& stored=*loaded.pageLayout;
                    std::size_t exactVertices=0;
                    std::vector<std::uint8_t> firstRaw;
                    BlackMeshPagePayload firstDecoded;
                    for(std::uint32_t pageId=0;pageId<stored.pages.size();++pageId) {
                        BlackMeshPageFileRange range;
                        Check(static_cast<bool>(GetBlackMeshPagePayloadFileRange(mapped,stored,pageId,range,error)),
                              "extended page has independent exact file range");
                        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(range.sizeBytes));
                        std::ifstream file(path,std::ios::binary);
                        file.seekg(static_cast<std::streamoff>(range.offset));
                        file.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
                        Check(static_cast<bool>(file),"read only the selected page bytes");
                        BlackMeshPagePayload decoded,mappedDecoded;
                        const auto decodedOk=DecodeBlackMeshPagePayload(bytes,stored,pageId,decoded,error);
                        if(!decodedOk) std::cerr<<"PAGE DECODE: "<<error<<'\n';
                        Check(static_cast<bool>(decodedOk) &&
                              static_cast<bool>(LoadBlackMeshPagePayload(mapped,stored,pageId,mappedDecoded,error)),
                              "raw and mapped independent page decode");
                        if(!decodedOk) continue;
                        Check(ValidateBlackMeshPageAgainstHierarchy(decoded,stored,*loaded.hierarchy),
                              "exact decoded extended page atlas ownership");
                        if(pageId==0){
                            auto changed=decoded;changed.geometry.vertices.front().color[0]+=.125f;
                            Check(!ValidateBlackMeshPageAgainstHierarchy(changed,stored,*loaded.hierarchy),
                                  "same-size foreign page color rejected");
                            changed=decoded;changed.geometry.jointIndices1.front()[0]^=1u;
                            Check(!ValidateBlackMeshPageAgainstHierarchy(changed,stored,*loaded.hierarchy),
                                  "same-size foreign secondary joint rejected");
                            changed=decoded;changed.geometry.clusters.front().bounds.sphereRadius+=.125f;
                            Check(!ValidateBlackMeshPageAgainstHierarchy(changed,stored,*loaded.hierarchy),
                                  "same-size foreign cluster bounds rejected");
                            changed=decoded;changed.geometry.texcoords0.clear();
                            Check(!ValidateBlackMeshPageAgainstHierarchy(changed,stored,*loaded.hierarchy),
                                  "missing page sidecar rejected");
                        }
                        const auto& pg=decoded.geometry;
                        Check(pg.dualQuaternionSkinning && decoded.residentBytes==range.residentBytes &&
                              mappedDecoded.geometry.jointIndices1==pg.jointIndices1 &&
                              mappedDecoded.geometry.jointWeights1==pg.jointWeights1,
                              "independent decode retains policy and secondary pair");
                        for(std::size_t i=0;i<decoded.clusterIds.size();++i) {
                            const auto& src=g.clusters[decoded.clusterIds[i]];
                            const auto& dst=pg.clusters[i];
                            Check(src.vertexCount==dst.vertexCount,"decoded cluster vertex count exact");
                            for(std::size_t j=0;j<dst.vertexCount;++j) {
                                const auto a=static_cast<std::size_t>(src.vertexOffset)+j;
                                const auto b=static_cast<std::size_t>(dst.vertexOffset)+j;
                                Check(pg.jointIndices[b]==g.jointIndices[a] &&
                                      pg.jointWeights[b]==g.jointWeights[a] &&
                                      pg.jointIndices1[b]==g.jointIndices1[a] &&
                                      pg.jointWeights1[b]==g.jointWeights1[a],
                                      "each streamed vertex preserves all eight slots");
                                ++exactVertices;
                            }
                        }
                        if(pageId==0) {firstRaw=std::move(bytes);firstDecoded=std::move(decoded);}
                    }
                    Check(exactVertices==g.vertices.size(),"all atlas vertices covered by independent page reads");
                    mapped.Close();
                    if(firstRaw.size()>=160u) {
                        auto badRaw=firstRaw;
                        std::uint64_t weightOffset=0;
                        std::memcpy(&weightOffset,badRaw.data()+152u,sizeof(weightOffset));
                        Check(weightOffset<=badRaw.size()-sizeof(float),"secondary stream offset bounded");
                        if(weightOffset<=badRaw.size()-sizeof(float)) {
                            const float wrong=.5f;
                            std::memcpy(badRaw.data()+weightOffset,&wrong,sizeof(wrong));
                            const auto before=firstDecoded.geometry.jointWeights1;
                            Check(!DecodeBlackMeshPagePayload(badRaw,stored,0,firstDecoded,error) &&
                                  firstDecoded.geometry.jointWeights1==before,
                                  "invalid page combined weights reject transactionally");
                        }
                        badRaw=firstRaw;
                        std::uint64_t wrongOffset=1;
                        std::memcpy(badRaw.data()+144u,&wrongOffset,sizeof(wrongOffset));
                        Check(!DecodeBlackMeshPagePayload(badRaw,stored,0,firstDecoded,error),
                              "invalid secondary stream offset rejected");
                        badRaw=firstRaw;
                        badRaw.resize(159);
                        Check(!DecodeBlackMeshPagePayload(badRaw,stored,0,firstDecoded,error),
                              "truncated extended header rejected");
                        auto legacy=stored;
                        legacy.extendedSkinning=false;
                        legacy.dualQuaternionSkinning=false;
                        Check(!DecodeBlackMeshPagePayload(firstRaw,legacy,0,firstDecoded,error),
                              "legacy layout cannot decode extended payload");
                    }
                    std::cout<<"EIGHT PAGED "<<stored.pages.size()<<" pages, "<<exactVertices
                             <<" vertices, "<<stored.totalPayloadBytes<<" resident bytes\n";
                }
            }
        }
    }
    Check(gpu.baseClusterCount == recursive.baseGeometry.clusters.size(),
          "base cluster range remains first and contiguous");
    Check(gpu.geometry.clusters.size() > gpu.baseClusterCount,
          "atlas includes simplified parent clusters in addition to source clusters");
    Check(gpu.geometry.normals.size()==gpu.geometry.vertices.size() &&
          gpu.geometry.tangents.size()==gpu.geometry.vertices.size() &&
          gpu.geometry.texcoords0.size()==gpu.geometry.vertices.size() &&
          gpu.geometry.jointIndices.size()==gpu.geometry.vertices.size() &&
          gpu.geometry.jointWeights.size()==gpu.geometry.vertices.size() &&
          gpu.geometry.triangleMaterialIds.size()==gpu.geometry.sourceTriangleIds.size(),
          "combined GPU LOD atlas preserves all optional attribute streams");
    for(const auto material:gpu.geometry.triangleMaterialIds)
        Check(material==5u,"GPU LOD atlas preserves material identity across base and parent clusters");
    Check(gpu.nodes.size() == recursive.levels[0].groups.size() +
                              recursive.levels[1].groups.size(),
          "one GPU node exists for every spatial parent group");
    Check(gpu.rootNodes.size() == recursive.levels.back().groups.size(),
          "all top-level spatial groups are exposed as roots");

    std::vector<std::uint32_t> baseCoverage(gpu.baseClusterCount, 0u);
    std::vector<std::uint32_t> parentCoverage(gpu.geometry.clusters.size(), 0u);
    for (const auto& node : gpu.nodes) {
        Check(!node.children.empty(), "every parent node has finer children");
        Check(!node.coarseClusterIds.empty(), "every parent node has a renderable coarse representation");
        Check(node.cumulativeGeometricError + 1.0e-9 >= node.localGeometricError,
              "cumulative error includes local simplification error");
        for (const auto cluster : node.coarseClusterIds) {
            Check(cluster >= gpu.baseClusterCount && cluster < gpu.geometry.clusters.size(),
                  "coarse representation points into appended parent cluster range");
            if (cluster < parentCoverage.size()) ++parentCoverage[cluster];
            if (cluster < gpu.geometry.clusters.size())
                Check(Contains(node.bounds, gpu.geometry.clusters[cluster].bounds),
                      "parent node bounds enclose its coarse clusters");
        }
        for (const auto& child : node.children) {
            if (child.kind == HierarchyChildKind::cluster) {
                Check(child.index < gpu.baseClusterCount,
                      "level-one node children reference only lossless base clusters");
                if (child.index < baseCoverage.size()) ++baseCoverage[child.index];
                if (child.index < gpu.geometry.clusters.size())
                    Check(Contains(node.bounds, gpu.geometry.clusters[child.index].bounds),
                          "parent node bounds enclose its base-cluster children");
            } else {
                Check(child.index < gpu.nodes.size(), "coarser node references a valid finer node");
                if (child.index < gpu.nodes.size()) {
                    Check(gpu.nodes[child.index].level + 1 == node.level,
                          "parent and child nodes are adjacent LOD levels");
                    Check(Contains(node.bounds, gpu.nodes[child.index].bounds),
                          "coarse node bounds enclose every finer child node");
                    Check(node.cumulativeGeometricError + 1.0e-9 >=
                              gpu.nodes[child.index].cumulativeGeometricError,
                          "coarse cumulative error never drops below child error");
                }
            }
        }
    }
    for (const auto count : baseCoverage)
        Check(count == 1u, "each lossless base cluster belongs to exactly one finest parent");
    for (std::size_t cluster = gpu.baseClusterCount; cluster < parentCoverage.size(); ++cluster)
        Check(parentCoverage[cluster] == 1u,
              "every simplified parent cluster is owned by exactly one LOD node");

    // Frontier-capacity invariant: if every active node descends, the number
    // of emitted node children is exactly the size of the next finer level.
    // This is what makes the renderer's per-level frontier allocations exact
    // rather than heuristic.
    std::uint32_t maximumLevel = 0;
    for (const auto& node : gpu.nodes) maximumLevel = (std::max)(maximumLevel, node.level);
    std::vector<std::uint32_t> nodesPerLevel(maximumLevel + 1u, 0u);
    std::vector<std::uint32_t> nodeChildrenPerLevel(maximumLevel + 1u, 0u);
    std::uint32_t finestBaseChildren = 0;
    for (const auto& node : gpu.nodes) {
        ++nodesPerLevel[node.level];
        for (const auto& child : node.children) {
            if (child.kind == HierarchyChildKind::node)
                ++nodeChildrenPerLevel[node.level];
            else if (child.kind == HierarchyChildKind::cluster)
                ++finestBaseChildren;
        }
    }
    Check(finestBaseChildren == gpu.baseClusterCount,
          "full finest-level descent emits exactly the base-cluster capacity");
    for (std::uint32_t level = 2; level <= maximumLevel; ++level)
        Check(nodeChildrenPerLevel[level] == nodesPerLevel[level - 1u],
              "full node descent exactly fits the next-frontier capacity");

    for (const auto root : gpu.rootNodes) {
        Check(root < gpu.nodes.size(), "root node index is valid");
        if (root < gpu.nodes.size())
            Check(gpu.nodes[root].level == recursive.levels.back().level,
                  "root nodes use the coarsest built LOD level");
    }

    // Adversarial validator coverage: malformed GPU records must fail closed
    // before any renderer/upload path can consume them.
    {
        auto malformed = gpu;
        malformed.rootNodes.front() = UINT32_MAX;
        Check(!ValidateGpuLodHierarchy(malformed),
              "out-of-range GPU LOD root is rejected");
    }
    {
        auto malformed = gpu;
        malformed.rootNodes.push_back(malformed.rootNodes.front());
        Check(!ValidateGpuLodHierarchy(malformed),
              "duplicate GPU LOD root is rejected");
    }
    {
        auto malformed = gpu;
        malformed.nodes.front().coarseClusterIds.front() = 0u;
        Check(!ValidateGpuLodHierarchy(malformed),
              "coarse node cannot reference the lossless base-cluster range");
    }
    {
        auto malformed = gpu;
        bool corrupted = false;
        for (auto& node : malformed.nodes) {
            if (node.level != 1) continue;
            for (auto& child : node.children) {
                if (child.kind != HierarchyChildKind::cluster) continue;
                child.index = malformed.baseClusterCount;
                corrupted = true;
                break;
            }
            if (corrupted) break;
        }
        Check(corrupted && !ValidateGpuLodHierarchy(malformed),
              "out-of-range finest-level base-cluster child is rejected");
    }
    {
        auto malformed = gpu;
        bool corrupted = false;
        for (std::uint32_t nodeIndex = 0; nodeIndex < malformed.nodes.size(); ++nodeIndex) {
            auto& node = malformed.nodes[nodeIndex];
            if (node.level <= 1) continue;
            for (auto& child : node.children) {
                if (child.kind != HierarchyChildKind::node) continue;
                child.index = nodeIndex;
                corrupted = true;
                break;
            }
            if (corrupted) break;
        }
        Check(corrupted && !ValidateGpuLodHierarchy(malformed),
              "self-referential GPU LOD node child is rejected");
    }

    GpuLodHierarchy deterministic;
    const auto rebuilt = BuildGpuLodHierarchy(recursive, links, deterministic);
    Check(static_cast<bool>(rebuilt), "deterministic GPU LOD atlas rebuild succeeds");
    Check(deterministic.geometry.vertices.size() == gpu.geometry.vertices.size() &&
          deterministic.geometry.indices.size() == gpu.geometry.indices.size() &&
          deterministic.geometry.clusters.size() == gpu.geometry.clusters.size() &&
          deterministic.nodes.size() == gpu.nodes.size(),
          "deterministic rebuild preserves atlas and hierarchy sizes");
    if (deterministic.nodes.size() == gpu.nodes.size()) {
        for (std::size_t i = 0; i < gpu.nodes.size(); ++i) {
            Check(deterministic.nodes[i].level == gpu.nodes[i].level &&
                  deterministic.nodes[i].children.size() == gpu.nodes[i].children.size() &&
                  deterministic.nodes[i].coarseClusterIds == gpu.nodes[i].coarseClusterIds &&
                  deterministic.nodes[i].cumulativeGeometricError ==
                      gpu.nodes[i].cumulativeGeometricError,
                  "deterministic rebuild preserves node topology and errors");
        }
    }

    auto invalidLinks = links;
    if (!invalidLinks.empty()) invalidLinks.front().parentGroupId = UINT32_MAX;
    const auto preservedNodeCount = gpu.nodes.size();
    const auto preservedClusterCount = gpu.geometry.clusters.size();
    const auto rejected = BuildGpuLodHierarchy(recursive, invalidLinks, gpu);
    Check(!rejected, "invalid parent link is rejected");
    Check(gpu.nodes.size() == preservedNodeCount &&
          gpu.geometry.clusters.size() == preservedClusterCount,
          "failed rebuild leaves the previous GPU LOD hierarchy untouched");

    auto incomplete = recursive;
    incomplete.levels[0].groups[0].representation.childClusterIds[0] =
        incomplete.levels[0].groups[1].representation.childClusterIds[0];
    GpuLodHierarchy rejectedCoverage;
    const auto coverageResult = BuildGpuLodHierarchy(incomplete, links, rejectedCoverage);
    Check(!coverageResult && coverageResult.error == GpuLodHierarchyError::invalidGroupCoverage,
          "duplicate base-cluster ownership is rejected before publication");

    auto invalidBaseTriangles = recursive;
    invalidBaseTriangles.baseGeometry.sourceTriangleIds[0] =
        invalidBaseTriangles.baseGeometry.sourceTriangleIds[1];
    GpuLodHierarchy rejectedTriangles;
    const auto triangleCoverageResult = BuildGpuLodHierarchy(
        invalidBaseTriangles, links, rejectedTriangles);
    Check(!triangleCoverageResult &&
          triangleCoverageResult.error == GpuLodHierarchyError::invalidGroupCoverage,
          "duplicate source-triangle ownership in the base atlas is rejected");

    // Static PBR boundary prerequisite for a mixed resident frontier. This
    // is an independent ordinary grid fixture, not a crafted file parser test.
    {
        auto staticSource=MakeGrid(16,8);
        staticSource.jointIndices.clear();staticSource.jointWeights.clear();staticSource.triangleMaterialIds.clear();
        RecursiveSpatialLodHierarchy staticRecursive;
        std::vector<RecursiveSpatialLodGroupLink> staticLinks;
        GpuLodHierarchy staticAtlas;
        const bool builtStatic=BuildRecursiveSpatialLodHierarchy(staticSource,staticRecursive,options)&&
           BuildRecursiveSpatialLodGroupLinks(staticRecursive,staticLinks)&&
           BuildGpuLodHierarchy(staticRecursive,staticLinks,staticAtlas);
        Check(builtStatic,"static PBR boundary hierarchy builds");
        if(builtStatic){
            using Status=NativePbrNodeBoundaryStatusV1;
            std::vector<NativePbrNodeBoundaryProofV1> proofs,repeat;
            Check(CertifyGpuLodStaticPbrNodeBoundariesV1(staticSource,staticAtlas,proofs)&&proofs.size()==staticAtlas.nodes.size(),
                  "static PBR node boundary scan covers immutable hierarchy");
            Check(CertifyGpuLodStaticPbrNodeBoundariesV1(staticSource,staticAtlas,repeat)&&repeat==proofs,
                  "static PBR boundary proof deterministic");
            const auto exact=std::find_if(proofs.begin(),proofs.end(),[](const auto& proof){return bool(proof)&&proof.sourceBoundaryEdges!=0;});
            Check(exact!=proofs.end(),"at least one real simplified static node preserves its authored boundary");
            if(exact!=proofs.end()){
                const auto id=std::size_t(exact-proofs.begin());
                auto edited=staticAtlas;
                for(auto c:edited.nodes[id].coarseClusterIds){
                    const auto& cluster=edited.geometry.clusters[c];
                    for(std::size_t v=cluster.vertexOffset;v<std::size_t(cluster.vertexOffset)+cluster.vertexCount;++v)
                        edited.geometry.texcoords0[v][0]+=.125f;
                }
                std::vector<NativePbrNodeBoundaryProofV1> changed;
                Check(ValidateGpuLodHierarchySource(staticSource,edited)&&
                      CertifyGpuLodStaticPbrNodeBoundariesV1(staticSource,edited,changed)&&
                      changed.size()==proofs.size()&&changed[id].status==Status::boundaryMismatch,
                      "ordinary coarse-only UV edit refuses exact authored boundary despite valid base provenance");
            }
            // Force one certified non-root node coarse while other nodes
            // remain refined. The returned frontier must cover every source
            // triangle once, with both selected representation kinds.
            std::size_t mixedNode=staticAtlas.nodes.size();
            for(std::size_t i=0;i<proofs.size();++i)
                if(proofs[i]&&proofs[i].coarseTriangles<proofs[i].sourceTriangles&&
                   std::find(staticAtlas.rootNodes.begin(),staticAtlas.rootNodes.end(),i)==staticAtlas.rootNodes.end()){
                    mixedNode=i;break;
                }
            Check(mixedNode<proofs.size(),"mixed selection fixture has a certified non-root reduction");
            if(mixedNode<proofs.size()){
                std::vector<double> errors(proofs.size(),100.0);errors[mixedNode]=0.0;
                std::vector<std::uint8_t> states(proofs.size(),0);
                CertifiedPbrFrontierV1 mixed;
                Check(SelectCertifiedPbrFrontierV1(staticAtlas,proofs,errors,states,2,1,mixed)&&
                      mixed.coarseNodes==1&&mixed.baseClusters>0&&mixed.selectedTriangles<staticSource.indices.size()/3u,
                      "certified mixed frontier selects one coarse patch and lossless neighbors with exact ancestry");
                const auto previous=mixed.clusters;
                if(previous.empty()||!mixed.coarseNodes||!mixed.baseClusters)return 1;
                errors[mixedNode]=1.5;
                Check(SelectCertifiedPbrFrontierV1(staticAtlas,proofs,errors,mixed.coarseStates,2,1,mixed)&&mixed.clusters==previous,
                      "certified mixed frontier preserves coarse node in hysteresis deadband");
                CertifiedPbrFrontierV1 lossless;
                auto uncertified=proofs;uncertified[mixedNode].status=Status::boundaryMismatch;
                Check(SelectCertifiedPbrFrontierV1(staticAtlas,uncertified,errors,mixed.coarseStates,2,1,lossless)&&
                      lossless.coarseNodes==0&&lossless.baseClusters==staticAtlas.baseClusterCount&&
                      lossless.selectedTriangles==staticSource.indices.size()/3u,
                      "uncertified coarse patch refines to lossless even when previously coarse");
                // GPU append order is nondeterministic; validate the proposed
                // complete frontier independently of the CPU selector.
                CertifiedPbrFrontierV1 admitted;
                auto reversed=previous;std::reverse(reversed.begin(),reversed.end());
                Check(ValidateCertifiedPbrFrontierClustersV1(staticAtlas,proofs,reversed,states,admitted)&&
                      admitted.clusters==previous&&admitted.coarseStates==mixed.coarseStates&&
                      admitted.coarseNodes==mixed.coarseNodes&&admitted.baseClusters==mixed.baseClusters&&
                      admitted.selectedTriangles==mixed.selectedTriangles,
                      "unordered proposed mixed frontier reconstructs the exact CPU-selected plan");
                const auto saved=admitted;
                const auto unchanged=[&](){return admitted.clusters==saved.clusters&&
                    admitted.coarseStates==saved.coarseStates&&admitted.coarseNodes==saved.coarseNodes&&
                    admitted.baseClusters==saved.baseClusters&&admitted.selectedTriangles==saved.selectedTriangles;};
                auto bad=reversed;bad.push_back(bad.front());
                Check(!ValidateCertifiedPbrFrontierClustersV1(staticAtlas,proofs,bad,states,admitted)&&unchanged(),
                      "duplicate proposed cluster rejected transactionally");
                bad=reversed;bad.front()=UINT32_MAX;
                Check(!ValidateCertifiedPbrFrontierClustersV1(staticAtlas,proofs,bad,states,admitted)&&unchanged(),
                      "out-of-range proposed cluster rejected transactionally");
                bad=reversed;
                bad.erase(std::find_if(bad.begin(),bad.end(),[&](auto c){return c<staticAtlas.baseClusterCount;}));
                Check(!ValidateCertifiedPbrFrontierClustersV1(staticAtlas,proofs,bad,states,admitted)&&unchanged(),
                      "partial lossless frontier rejected transactionally");
                bad=reversed;
                bad.erase(std::find_if(bad.begin(),bad.end(),[&](auto c){return c>=staticAtlas.baseClusterCount;}));
                Check(!ValidateCertifiedPbrFrontierClustersV1(staticAtlas,proofs,bad,states,admitted)&&unchanged(),
                      "partial or missing coarse node rejected transactionally");
                bad=reversed;
                for(std::uint32_t c=0;c<staticAtlas.baseClusterCount;++c)
                    if(std::find(bad.begin(),bad.end(),c)==bad.end()){bad.push_back(c);break;}
                Check(!ValidateCertifiedPbrFrontierClustersV1(staticAtlas,proofs,bad,states,admitted)&&unchanged(),
                      "overlapping selected ancestor and descendant rejected transactionally");
                Check(!ValidateCertifiedPbrFrontierClustersV1(staticAtlas,uncertified,reversed,states,admitted)&&unchanged(),
                      "uncertified proposed coarse node rejected transactionally");
                auto invalidStates=states;invalidStates[mixedNode]=2;
                Check(!ValidateCertifiedPbrFrontierClustersV1(staticAtlas,proofs,reversed,invalidStates,admitted)&&unchanged(),
                      "invalid previous state rejected transactionally");
                Check(!ValidateCertifiedPbrFrontierClustersV1(staticAtlas,proofs,{},states,admitted)&&unchanged(),
                      "empty proposed frontier rejected transactionally");
                auto badAtlas=staticAtlas;
                const auto badId=badAtlas.clusterSourceTriangleOffsets[previous.front()];
                badAtlas.clusterSourceTriangleIds[static_cast<std::size_t>(badId)]=UINT32_MAX;
                Check(!ValidateCertifiedPbrFrontierClustersV1(badAtlas,proofs,reversed,states,admitted)&&unchanged(),
                      "invalid proposed source ancestry rejected transactionally");
                Check(ValidateCertifiedPbrFrontierClustersV1(staticAtlas,uncertified,lossless.clusters,mixed.coarseStates,admitted)&&
                      admitted.clusters==lossless.clusters&&admitted.coarseStates==lossless.coarseStates&&
                      admitted.selectedTriangles==lossless.selectedTriangles&&admitted.coarseNodes==0,
                      "complete lossless proposed plan accepted with uncertified nodes");
                std::cout<<"PBR proposed frontier admission: unordered mixed and lossless accepted; nine incomplete/invalid plans rejected transactionally\n";
                // GPU selection can compare bitwise nonnegative double keys
                // exactly even on devices lacking shader FP64 arithmetic.
                auto gpuSelection=[&](std::span<const double> projected,std::span<const std::uint8_t> prior,
                    std::span<const NativePbrNodeBoundaryProofV1> certs,const char* label){
                    CertifiedPbrGpuSelectionInputV1 input;
                    CertifiedPbrFrontierV1 cpu,decoded;
                    const bool setup=BuildCertifiedPbrGpuSelectionInputV1(staticAtlas,certs,projected,prior,2,1,input)&&
                        SelectCertifiedPbrFrontierV1(staticAtlas,certs,projected,prior,2,1,cpu);
                    Check(setup,label);
                    if(!setup)return;
                    auto coarse=[&](const CertifiedPbrGpuNodeV1& n){
                        const auto hi=(n.flags&2u)?input.refineHigh:input.coarsenHigh;
                        const auto lo=(n.flags&2u)?input.refineLow:input.coarsenLow;
                        const bool less=n.errorHigh<hi||(n.errorHigh==hi&&n.errorLow<lo);
                        const bool equal=n.errorHigh==hi&&n.errorLow==lo;
                        return (n.flags&1u)!=0u&&(less||((n.flags&2u)!=0u&&equal));
                    };
                    std::vector<std::uint32_t> result;
                    for(std::size_t c=0;c<input.clusters.size();++c){
                        const auto record=input.clusters[c];
                        bool selected=coarse(input.nodes[record.owner])==(record.coarse!=0u);
                        for(auto p=input.nodes[record.owner].parent;selected&&p!=UINT32_MAX;p=input.nodes[p].parent)
                            selected=!coarse(input.nodes[p]);
                        if(selected)result.push_back(static_cast<std::uint32_t>(c));
                    }
                    Check(ValidateCertifiedPbrFrontierClustersV1(staticAtlas,certs,result,prior,decoded)&&
                        decoded.clusters==cpu.clusters&&decoded.coarseStates==cpu.coarseStates&&
                        decoded.selectedTriangles==cpu.selectedTriangles,label);
                };
                for(double e:{-0.0,std::nextafter(1.0,0.0),1.0,std::nextafter(1.0,2.0),
                    std::nextafter(2.0,0.0),2.0,std::nextafter(2.0,3.0),
                    std::numeric_limits<double>::max()}){
                    auto exactErrors=errors;exactErrors[mixedNode]=e;
                    gpuSelection(exactErrors,states,proofs,"GPU key plan exact at coarsen/refine boundary from lossless");
                    gpuSelection(exactErrors,mixed.coarseStates,proofs,"GPU key plan exact at coarsen/refine boundary from coarse");
                }
                gpuSelection(errors,mixed.coarseStates,uncertified,"GPU key plan refines uncertified coarse node");
                CertifiedPbrGpuSelectionInputV1 packed;
                Check(BuildCertifiedPbrGpuSelectionInputV1(staticAtlas,proofs,errors,states,2,1,packed),
                    "GPU selection input valid");
                const auto packedCount=packed.nodes.size();
                auto malformed=staticAtlas;malformed.rootNodes.push_back(malformed.rootNodes.front());
                Check(!BuildCertifiedPbrGpuSelectionInputV1(malformed,proofs,errors,states,2,1,packed)&&
                    packed.nodes.size()==packedCount,"duplicate topology rejected without altering packed input");
                auto nonfinite=errors;nonfinite[mixedNode]=std::numeric_limits<double>::infinity();
                Check(!BuildCertifiedPbrGpuSelectionInputV1(staticAtlas,proofs,nonfinite,states,2,1,packed)&&
                    packed.nodes.size()==packedCount,"nonfinite GPU error input rejected transactionally");
                std::cout<<"PBR GPU integer key plan: 17 CPU-equivalent frontier cases at exact double boundaries; no shader FP64 required\n";
                // Fixed page-local draw-slot permutation and lossless fallback.
                constexpr std::uint32_t maskGuard=0x1234abcdu;
                const auto count=static_cast<std::uint32_t>(staticAtlas.geometry.clusters.size());
                std::vector<CertifiedResidentGpuSlotV1> slots;
                for(std::uint32_t c=count;c>0;--c){
                    const auto id=c-1;const auto& cluster=staticAtlas.geometry.clusters[id];
                    slots.push_back({id,cluster.indexCount,cluster.indexOffset,static_cast<std::int32_t>(cluster.vertexOffset)});
                }
                std::vector<std::uint32_t> membership(count+1,0);membership.back()=maskGuard;
                for(auto id:previous)membership[id]=1;
                std::vector<std::uint32_t> args;std::uint32_t maskStatus=99;
                const auto matchArgs=[&](bool baseOnly){
                    if(args.size()!=slots.size()*5u)return false;
                    for(std::size_t i=0;i<slots.size();++i){
                        const auto& slot=slots[i];
                        const bool show=baseOnly?slot.clusterId<staticAtlas.baseClusterCount:membership[slot.clusterId]==1;
                        if(args[i*5]!=(show?slot.indexCount:0u)||args[i*5+1]!=(show?1u:0u)||
                           args[i*5+2]!=slot.firstIndex||args[i*5+3]!=static_cast<std::uint32_t>(slot.vertexOffset)||args[i*5+4])return false;
                    }return true;
                };
                Check(BuildCertifiedResidentIndirectReferenceV1(slots,count,staticAtlas.baseClusterCount,membership,maskGuard,args,maskStatus)&&
                    maskStatus==0&&matchArgs(false),"shuffled resident indirect slots exact for mixed frontier");
                membership[0]=2;
                Check(BuildCertifiedResidentIndirectReferenceV1(slots,count,staticAtlas.baseClusterCount,membership,maskGuard,args,maskStatus)&&
                    maskStatus==1&&matchArgs(true),"invalid membership selects complete base");
                membership[0]=0;membership.back()=0;
                Check(BuildCertifiedResidentIndirectReferenceV1(slots,count,staticAtlas.baseClusterCount,membership,maskGuard,args,maskStatus)&&
                    maskStatus==1&&matchArgs(true),"invalid guard selects complete base");
                const auto savedArgs=args;const auto savedMaskStatus=maskStatus;
                auto malformedSlots=slots;malformedSlots[0].clusterId=malformedSlots[1].clusterId;
                Check(!BuildCertifiedResidentIndirectReferenceV1(malformedSlots,count,staticAtlas.baseClusterCount,membership,maskGuard,args,maskStatus)&&
                    args==savedArgs&&maskStatus==savedMaskStatus,"duplicate resident slot rejected transactionally");
                malformedSlots=slots;malformedSlots[0].clusterId=count;
                Check(!ValidateCertifiedResidentGpuSlotsV1(malformedSlots,count,staticAtlas.baseClusterCount),"foreign resident slot rejected");
                malformedSlots=slots;malformedSlots[0].firstIndex=UINT32_MAX;
                Check(!ValidateCertifiedResidentGpuSlotsV1(malformedSlots,count,staticAtlas.baseClusterCount),"overflow resident slot rejected");
                malformedSlots=slots;malformedSlots[0].vertexOffset=-1;
                Check(!ValidateCertifiedResidentGpuSlotsV1(malformedSlots,count,staticAtlas.baseClusterCount),"negative resident vertex offset rejected");
                malformedSlots=slots;malformedSlots[0].indexCount=2;
                Check(!ValidateCertifiedResidentGpuSlotsV1(malformedSlots,count,staticAtlas.baseClusterCount),"nontriangle resident range rejected");
                membership.pop_back();
                Check(!BuildCertifiedResidentIndirectReferenceV1(slots,count,staticAtlas.baseClusterCount,membership,maskGuard,args,maskStatus)&&
                    args==savedArgs&&maskStatus==savedMaskStatus,"invalid membership extent rejected transactionally");
                std::vector<CertifiedResidentGpuSlotV1> maximum(16384);
                for(std::size_t i=0;i<maximum.size();++i)maximum[i]={static_cast<std::uint32_t>(i),3,0,0};
                Check(ValidateCertifiedResidentGpuSlotsV1(maximum,16384,8192),"maximum bounded resident slot map accepted");
                maximum.push_back({16384,3,0,0});
                Check(!ValidateCertifiedResidentGpuSlotsV1(maximum,16385,8192),"resident slot map over cap rejected");
                std::cout<<"PBR resident indirect mask: exact shuffled slots, complete base fallback, malformed map/extent rejection and 16384-slot cap\n";
                errors[mixedNode]=std::numeric_limits<double>::quiet_NaN();
                Check(!SelectCertifiedPbrFrontierV1(staticAtlas,proofs,errors,states,2,1,mixed)&&mixed.clusters==previous,
                      "invalid projected error leaves prior certified result unchanged");
                std::cout<<"PBR certified mixed frontier "<<previous.size()<<" clusters, one coarse patch and lossless neighbors\n";
            }
            const auto before=proofs;
            Check(!CertifyGpuLodStaticPbrNodeBoundariesV1(source,gpu,proofs)&&proofs==before,
                  "unsupported skin/material stream leaves prior certificate unchanged");
            std::vector<NativePbrNodeBoundaryProofV1> limited;
            const NativePbrBoundaryLimitsV1 tiny{1,1};
            Check(CertifyGpuLodStaticPbrNodeBoundariesV1(staticSource,staticAtlas,limited,tiny)&&
                  limited.size()==before.size()&&std::all_of(limited.begin(),limited.end(),[](const auto& p){return p.status==Status::budgetExceeded;}),
                  "bounded comparison budget marks all over-limit nodes uncertified");
            std::cout<<"PBR boundary certificates "<<std::count_if(before.begin(),before.end(),[](const auto& p){return bool(p);})
                     <<"/"<<before.size()<<" actual static nodes, exact authored boundaries only\n";
        }
    }

    if (failures) {
        std::cerr << failures << " GPU LOD hierarchy checks failed\n";
        return 1;
    }
    std::cout << "GPU LOD hierarchy: nodes=" << gpu.nodes.size()
              << " roots=" << gpu.rootNodes.size()
              << " baseClusters=" << gpu.baseClusterCount
              << " totalClusters=" << gpu.geometry.clusters.size()
              << " parentClusters=" << (gpu.geometry.clusters.size() - gpu.baseClusterCount)
              << " links=" << links.size() << '\n';
    std::cout << "All GPU LOD hierarchy checks passed\n";
    return 0;
}
