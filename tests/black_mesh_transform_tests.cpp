#include "black_mesh_clusters.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <vector>

namespace {

bool SameVertex(const black::MeshVertex& a,const black::MeshVertex& b) {
    return std::memcmp(&a,&b,sizeof(a))==0;
}

black::MeshVertex Reference(black::MeshVertex input,const black::math::Mat4& world) {
    const float x=input.position[0],y=input.position[1],z=input.position[2];
    input.position[0]=x*world.at(0,0)+y*world.at(1,0)+z*world.at(2,0)+world.at(3,0);
    input.position[1]=x*world.at(0,1)+y*world.at(1,1)+z*world.at(2,1)+world.at(3,1);
    input.position[2]=x*world.at(0,2)+y*world.at(1,2)+z*world.at(2,2)+world.at(3,2);
    return input;
}

} // namespace

int main() {
    int failures=0;
    auto check=[&](bool condition,const char* message) {
        if(!condition){std::cerr<<"FAIL: "<<message<<'\n';++failures;}
    };

    black::MeshData source;
    source.vertices={
        {{1,2,3},{0.1f,0.2f,0.3f}},
        {{-4,0.5f,2},{0.4f,0.5f,0.6f}},
        {{0,-3,7},{0.7f,0.8f,0.9f}}};
    black::math::Mat4 world{};
    world.values={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    world.at(0,0)=2;world.at(1,0)=0.5f;world.at(2,0)=-1;world.at(3,0)=10;
    world.at(0,1)=-3;world.at(1,1)=1.5f;world.at(2,1)=0.25f;world.at(3,1)=-2;
    world.at(0,2)=0.75f;world.at(1,2)=2;world.at(2,2)=-0.5f;world.at(3,2)=4;
    // Unused projective coefficients do not participate in a point transform.
    world.at(0,3)=std::numeric_limits<float>::quiet_NaN();

    black::mesh::MeshTransformV1 transform;
    check(black::mesh::MeshTransformV1::FromMat4(world,transform),
          "used world coefficients convert");
    std::vector<black::MeshVertex> output(source.vertices.size());
    std::vector<std::uint32_t> dirty{99};
    check(black::mesh::TransformMeshVerticesV1(source,transform,output,7,&dirty),
          "initial transform succeeds");
    for(std::size_t i=0;i<source.vertices.size();++i)
        check(SameVertex(output[i],Reference(source.vertices[i],world)),
              "initial transform is bit-exact and copies color");
    check(dirty==std::vector<std::uint32_t>({99,7,8,9}),
          "dirty indices append with the destination base");

    std::vector<black::MeshVertex> appended;
    check(black::mesh::TransformMeshVerticesV1Append(source,transform,appended),
          "append transform succeeds");
    check(appended.size()==source.vertices.size(),"append transform emits every vertex");
    for(std::size_t i=0;i<source.vertices.size();++i)
        check(SameVertex(appended[i],Reference(source.vertices[i],world)),
              "append transform is bit-exact and copies color");

    std::vector<black::MeshVertex> refit=output;
    for(auto& vertex:refit){
        vertex.color[0]=9;vertex.color[1]=8;vertex.color[2]=7;
    }
    const auto colors=refit;
    dirty={3};
    check(black::mesh::TransformMeshVerticesV1(source,transform,refit,11,&dirty,false),
          "incremental refit succeeds");
    for(std::size_t i=0;i<source.vertices.size();++i) {
        auto expected=Reference(source.vertices[i],world);
        for(int axis=0;axis<3;++axis)expected.color[axis]=colors[i].color[axis];
        check(SameVertex(refit[i],expected),"refit changes positions but preserves attributes");
    }
    check(dirty==std::vector<std::uint32_t>({3,11,12,13}),
          "refit dirty indices append");

    // Same shared dirty vector as Renderer::TryRefitGpuDrivenScene, with
    // hundreds of separately moved meshes. Count capacity changes rather
    // than timing allocation noise. Exact reservation grows on every object.
    constexpr std::uint32_t objectCount=256;
    std::vector<std::uint32_t> allDirty;
    std::vector<black::MeshVertex> many(source.vertices.size()*objectCount);
    std::uint32_t capacityChanges=0;
    for(std::uint32_t object=0;object<objectCount;++object) {
        auto moved=world;
        moved.at(3,0)+=static_cast<float>(object);
        black::mesh::MeshTransformV1 itemTransform;
        check(black::mesh::MeshTransformV1::FromMat4(moved,itemTransform),
              "independent object transform succeeds");
        const auto base=object*static_cast<std::uint32_t>(source.vertices.size());
        auto destination=std::span<black::MeshVertex>(many).subspan(base,source.vertices.size());
        for(auto& vertex:destination)vertex.color[0]=9;
        const auto capacity=allDirty.capacity();
        check(black::mesh::TransformMeshVerticesV1(source,itemTransform,destination,
                  base,&allDirty,false),"multi-object refit succeeds");
        if(allDirty.capacity()!=capacity)++capacityChanges;
        for(std::size_t i=0;i<destination.size();++i) {
            const auto expected=Reference(source.vertices[i],moved);
            check(std::memcmp(destination[i].position,expected.position,
                      sizeof(expected.position))==0 && destination[i].color[0]==9,
                  "multi-object refit preserves attributes and exact positions");
        }
    }
    check(allDirty.size()==many.size(),"all dirty indices appended");
    for(std::size_t i=0;i<allDirty.size();++i)
        check(allDirty[i]==i,"multi-object dirty index order preserved");
    check(capacityChanges<=10,"dirty capacity grows logarithmically across objects");
    std::cout<<"Multi-object refit: "<<objectCount<<" objects, "<<capacityChanges
             <<" dirty capacity changes\n";

    const auto before=output;
    const auto dirtyBefore=dirty;
    check(!black::mesh::TransformMeshVerticesV1(source,transform,
            std::span<black::MeshVertex>(output).first(2),7,&dirty),
          "short destination is rejected");
    check(std::memcmp(before.data(),output.data(),before.size()*sizeof(black::MeshVertex))==0 &&
          dirty==dirtyBefore,"invalid destination is transactional");

    auto invalidWorld=world;
    invalidWorld.at(1,1)=std::numeric_limits<float>::quiet_NaN();
    const auto coefficients=transform.coefficients;
    check(!black::mesh::MeshTransformV1::FromMat4(invalidWorld,transform) &&
          transform.coefficients==coefficients,"invalid used coefficient is transactional");

    black::MeshData two=source;
    two.vertices.resize(2);
    output.resize(2);
    dirty.clear();
    check(!black::mesh::TransformMeshVerticesV1(two,transform,output,
            std::numeric_limits<std::uint32_t>::max(),&dirty),
          "dirty index overflow is rejected");
    check(dirty.empty(),"overflow does not append dirty indices");

    std::cout<<(failures?"FAIL":"PASS")<<" Black-Mesh transform checks\n";
    return failures?1:0;
}
