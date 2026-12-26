#pragma once
#include "black_mesh_clusters.h"
#include <cstring>
#include <limits>
#include <new>

namespace black::mesh {
// Lossless base-cluster raster adapter, not a simplified hierarchy or
// resident-page selector. Preserve original triangle/corner order while
// using cluster-local vertex storage, expanded to ordinary uint32 indices.
inline bool PackNativeClusterRasterV1(const MeshData& source,const ClusteredMesh& clusters,MeshData& out){
    const auto n=source.indices.size()/3;
    if(!n||source.indices.size()%3||!ValidateMeshAttributeStreams(source)||
       !source.material||source.normals.empty()||source.texcoords0.empty()||
       !source.jointIndices.empty()||!source.jointWeights.empty()||
       clusters.vertices.empty()||clusters.vertices.size()>UINT32_MAX||
       clusters.indices.size()!=source.indices.size()||clusters.sourceTriangleIds.size()!=n||
       clusters.normals.size()!=clusters.vertices.size()||clusters.texcoords0.size()!=clusters.vertices.size()||
       (source.tangents.empty()? !clusters.tangents.empty():clusters.tangents.size()!=clusters.vertices.size())||
       clusters.triangleMaterialIds.size()!=source.triangleMaterialIds.size()||
       clusters.RequiresExtendedSkinning()||!clusters.jointIndices.empty()||!clusters.jointWeights.empty())return false;
    if(!source.triangleMaterialIds.empty())for(auto id:source.triangleMaterialIds)
        if(id!=source.triangleMaterialIds.front())return false;
    try {
        MeshData next;next.vertices=clusters.vertices;next.normals=clusters.normals;
        next.texcoords0=clusters.texcoords0;next.tangents=clusters.tangents;
        next.material=source.material;next.pbrMetallic=source.pbrMetallic;next.pbrRoughness=source.pbrRoughness;
        next.triangleMaterialIds=source.triangleMaterialIds;
        next.indices.resize(source.indices.size());
        std::vector<std::uint8_t> seen(n,0);
        std::uint64_t nextVertex=0,nextIndex=0,nextTriangle=0;
        for(const auto& c:clusters.clusters){
            if(!c.vertexCount||!c.triangleCount||c.vertexOffset!=nextVertex||c.indexOffset!=nextIndex||
               c.sourceTriangleOffset!=nextTriangle||std::uint64_t(c.triangleCount)*3!=c.indexCount||
               nextVertex+c.vertexCount>clusters.vertices.size()||nextIndex+c.indexCount>clusters.indices.size()||
               nextTriangle+c.triangleCount>n)return false;
            for(unsigned t=0;t<c.triangleCount;++t){
                const auto slot=c.sourceTriangleOffset+t,src=clusters.sourceTriangleIds[slot];
                if(src>=n||seen[src]++)return false;
                if(!source.triangleMaterialIds.empty()&&clusters.triangleMaterialIds[slot]!=source.triangleMaterialIds[src])return false;
                for(unsigned k=0;k<3;++k){
                    const auto local=clusters.indices[c.indexOffset+t*3+k];
                    const auto original=source.indices[std::size_t(src)*3+k];
                    if(local>=c.vertexCount||original>=source.vertices.size())return false;
                    const auto v=c.vertexOffset+local;
                    // Exact byte-equivalence at every original triangle corner,
                    // including authored tangent handedness and UV seams.
                    if(std::memcmp(&source.vertices[original],&next.vertices[v],sizeof(MeshVertex))||
                       source.normals[original]!=next.normals[v]||source.texcoords0[original]!=next.texcoords0[v]||
                       (!source.tangents.empty()&&source.tangents[original]!=next.tangents[v]))return false;
                    next.indices[std::size_t(src)*3+k]=v;
                }
            }
            nextVertex+=c.vertexCount;nextIndex+=c.indexCount;nextTriangle+=c.triangleCount;
        }
        if(nextVertex!=clusters.vertices.size()||nextIndex!=clusters.indices.size()||nextTriangle!=n||
           !ValidateMeshAttributeStreams(next))return false;
        out=std::move(next);return true;
    }catch(const std::bad_alloc&){return false;}
}
}
