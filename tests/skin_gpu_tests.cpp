#include "skin_gpu.h"
#include "rhi/rhi_device.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <type_traits>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {
using namespace black;
constexpr float kTolerance=5e-5f;
static_assert(!std::is_copy_constructible_v<SkinGpuDeformerV1>);
static_assert(!std::is_copy_assignable_v<SkinGpuDeformerV1>);
static_assert(!std::is_move_constructible_v<SkinGpuDeformerV1>);
static_assert(!std::is_move_assignable_v<SkinGpuDeformerV1>);

MeshData fixture(bool directions=true) {
    MeshData mesh;
    constexpr std::size_t count=67;
    for(std::size_t i=0;i<count;++i) {
        const auto x=static_cast<float>(i%7u), y=static_cast<float>(i%11u);
        mesh.vertices.push_back({{x*.17f-.3f,y*.11f-.1f,.12f*x},{1.f,.5f,.2f}});
        if(directions) {
            mesh.normals.push_back({0.f,.6f,.8f});
            mesh.tangents.push_back({1.f,0.f,0.f,-1.f});
        }
        mesh.texcoords0.push_back({x/7.f,y/11.f});
        if(i%5u==0u) {
            mesh.jointIndices.push_back({3,0,1,2});
            mesh.jointWeights.push_back({1.f,0.f,0.f,0.f});
        } else {
            mesh.jointIndices.push_back({0,1,2,3});
            mesh.jointWeights.push_back({.41f,.34f,.25f,0.f});
        }
    }
    for(std::uint32_t i=0;i+2u<count;i+=3u)
        mesh.indices.insert(mesh.indices.end(),{i,i+1u,i+2u});
    return mesh;
}
std::array<math::Mat4,4> transforms(float time) {
    std::array<math::Mat4,4> palette={math::Identity(),math::Identity(),
                                     math::Identity(),math::Identity()};
    const float s=std::sin(time), c=std::cos(time);
    palette[0].at(0,0)=c;
    palette[0].at(0,1)=s;
    palette[0].at(1,0)=-s;
    palette[0].at(1,1)=c;
    palette[0].at(3,0)=.7f*time;
    palette[1].at(0,0)=1.3f;
    palette[1].at(1,1)=.8f;
    palette[1].at(2,2)=1.4f;
    palette[1].at(3,2)=-.72f;
    palette[2].at(1,2)=.2f;
    palette[2].at(3,1)=time;
    palette[3].at(0,0)=-1.2f;
    palette[3].at(1,1)=1.1f;
    palette[3].at(2,2)=.75f;
    palette[3].at(3,0)=1.5f-time;
    return palette;
}

bool match(const MeshData& a,const MeshData& b,float& maxAbs) {
    if(a.indices!=b.indices||a.texcoords0!=b.texcoords0||
       a.vertices.size()!=b.vertices.size()||a.normals.size()!=b.normals.size()||
       a.tangents.size()!=b.tangents.size()||
       !b.jointIndices.empty()||!b.jointWeights.empty()||
       !b.jointIndices1.empty()||!b.jointWeights1.empty())return false;
    const auto closeEnough=[&](float x,float y) {
        if(!std::isfinite(y))return false;
        const auto delta=std::abs(x-y);
        maxAbs=(std::max)(maxAbs,delta);
        return delta<=kTolerance*(1.f+std::abs(x));
    };
    for(std::size_t i=0;i<a.vertices.size();++i) {
        for(std::size_t axis=0;axis<3;++axis) {
            if(!closeEnough(a.vertices[i].position[axis],b.vertices[i].position[axis])||
               a.vertices[i].color[axis]!=b.vertices[i].color[axis])return false;
            if(!a.normals.empty()&&!closeEnough(a.normals[i][axis],b.normals[i][axis]))return false;
            if(!a.tangents.empty()&&!closeEnough(a.tangents[i][axis],b.tangents[i][axis]))return false;
        }
        if(!a.tangents.empty()&&a.tangents[i][3]!=b.tangents[i][3])return false;
    }
    return true;
}
}

int main(int argc,char** argv) {
    using namespace black;
    using namespace black::rhi;
    std::cout<<std::unitbuf;
    if(argc<2){std::cerr<<"usage: skin_gpu_tests <d3d12|vulkan> [adapter hint]\n";return 2;}
    const std::string_view mode=argv[1];
    if(mode!="d3d12"&&mode!="vulkan")return 2;
    DeviceDesc desc{};
#ifdef _WIN32
    WNDCLASSW cls{};
    cls.hInstance=GetModuleHandleW(nullptr);
    cls.lpfnWndProc=DefWindowProcW;
    cls.lpszClassName=L"BlackEngineGpuSkinParity";
    if(!RegisterClassW(&cls))return 1;
    struct Window {
        HWND handle{};
        ~Window(){if(handle)DestroyWindow(handle);}
    } window{CreateWindowW(cls.lpszClassName,L"GPU skin parity",WS_OVERLAPPEDWINDOW,
                 0,0,64,64,nullptr,nullptr,cls.hInstance,nullptr)};
    if(!window.handle)return 1;
    desc.nativeWindow=window.handle;
#endif
    desc.surfaceWidth=64;
    desc.surfaceHeight=64;
    desc.vsync=false;
    desc.gpuHint=argc>2?argv[2]:"nvidia";
    std::string error;
    auto gpu=CreateDevice(mode=="d3d12"?Api::Direct3D:Api::Vulkan,desc,error);
    if(!gpu||!gpu->SupportsCompute()) {
        std::cerr<<mode<<" compute unavailable: "<<(gpu?gpu->LastError():error)<<'\n';
        return 77; // CTest caller should mark this return code as skipped.
    }
    if(std::string_view(desc.gpuHint)=="warp") {
        if(mode!="d3d12"||!gpu->IsVerifiedSoftwareAdapterV1()) {
            std::cerr<<"Explicit WARP software adapter identity not verified\n";return 1;
        }
        std::cout<<"GPU skin WARP verified software adapter\n";
    }
    std::cout<<"backend="<<mode<<" adapter="<<gpu->AdapterName()<<" hint="<<desc.gpuHint;
    const auto fp=gpu->FloatingPointDiagnosticsV1();
    if(!fp.empty()) std::cout<<" "<<fp;
    std::cout<<'\n';
    float maxAbs=0;
    // The borrowed device outlives every scoped context. Exercise both
    // an unused context and repeated resource-owning contexts, then prove
    // the same device still supports the one-shot and reusable paths.
    { SkinGpuDeformerV1 unused(*gpu); }
    for(float time:{.15f,.45f,.9f}) {
        const auto mesh=fixture();
        const auto palette=transforms(time);
        MeshData expected,actual;
        if(!DeformSkinMeshWorldV1(mesh,palette,expected,error))return 1;
        {
            SkinGpuDeformerV1 scoped(*gpu);
            if(!scoped.Deform(mesh,palette,actual,error)||!match(expected,actual,maxAbs)) {
                std::cerr<<"Scoped GPU skin context failed: "<<error<<'\n';return 1;
            }
        }
        if(!DeformSkinMeshGpuWorldV1(*gpu,mesh,palette,actual,error)||!match(expected,actual,maxAbs)) {
            std::cerr<<"GPU skin device reuse after context destruction failed: "<<error<<'\n';return 1;
        }
    }
    std::cout<<"GPU skin scoped context teardown and device reuse PASS\n";
    SkinGpuDeformerV1 deformer(*gpu);
    for(const auto time:{0.f,.55f,1.1f}) {
        const auto mesh=fixture(time!=1.1f);
        const auto palette=transforms(time);
        MeshData cpu,out;
        if(!DeformSkinMeshWorldV1(mesh,palette,cpu,error)) {
            std::cerr<<"CPU oracle rejected fixture: "<<error<<'\n';return 1;
        }
        if(!deformer.Deform(mesh,palette,out,error)) {
            std::cerr<<"GPU dispatch failed: "<<error<<'\n';return 1;
        }
        if(!match(cpu,out,maxAbs)){std::cerr<<"parity mismatch "<<maxAbs<<'\n';return 1;}
    }
#ifdef _WIN32
    // Both native ordered-upload backends roll back the complete batch when
    // staging fails. The same synchronous deformer must remain reusable.
    {
        const auto mesh=fixture();
        const auto first=transforms(.25f), next=transforms(.75f);
        MeshData warm, expected, sentinel;
        sentinel.vertices.push_back({{42,0,0},{1,1,1}});
        if(!deformer.Deform(mesh,first,warm,error)||
           !DeformSkinMeshWorldV1(mesh,next,expected,error))return 1;
        for(unsigned attempt=0;attempt<2;++attempt) {
            if(!SetEnvironmentVariableA("BLACK_ENGINE_TEST_ORDERED_UPLOAD_FAIL","1"))return 1;
            const bool accepted=deformer.Deform(mesh,next,sentinel,error);
            const bool restored=SetEnvironmentVariableA("BLACK_ENGINE_TEST_ORDERED_UPLOAD_FAIL",nullptr)!=0;
            if(!restored||accepted||sentinel.vertices.size()!=1||
               sentinel.vertices[0].position[0]!=42.f||
               error.find("GPU skin buffer refresh failed")==std::string::npos) {
                std::cerr<<"Ordered skin refresh failure not transactional: "<<error<<'\n';return 1;
            }
        }
        if(!deformer.Deform(mesh,next,sentinel,error)||!match(expected,sentinel,maxAbs)) {
            std::cerr<<"Same deformer did not recover from rolled-back ordered refresh: "<<error<<'\n';return 1;
        }
        std::cout<<"Ordered GPU skin refresh rollback and retry PASS\n";
    }
#endif
    // Genuine eight positive weights, including four distinct added joints.
    // The second set changes every output; merely accepting the stream fails.
    auto eightMesh=fixture();
    for(std::size_t i=0;i<eightMesh.vertices.size();++i) {
        eightMesh.jointIndices[i]={0,1,2,3};
        eightMesh.jointWeights[i]={.125f,.125f,.125f,.125f};
        eightMesh.jointIndices1.push_back({4,5,6,7});
        eightMesh.jointWeights1.push_back({.125f,.125f,.125f,.125f});
    }
    std::array<math::Mat4,8> eightPalette{};
    for(std::size_t j=0;j<eightPalette.size();++j) {
        eightPalette[j]=math::Identity();
        eightPalette[j].at(3,0)=float(j)*.25f;
        eightPalette[j].at(3,1)=float(j)*-.04f;
    }
    MeshData eightCpu,eightGpu;
    if(!DeformSkinMeshWorldV1(eightMesh,eightPalette,eightCpu,error)||
       !deformer.Deform(eightMesh,eightPalette,eightGpu,error)||
       !match(eightCpu,eightGpu,maxAbs)||
       std::abs(eightGpu.vertices[0].position[0]-eightMesh.vertices[0].position[0]-.875f)>kTolerance) {
        std::cerr<<"Eight-influence GPU parity failed: "<<error<<'\n';return 1;
    }
    MeshData unchanged;
    unchanged.vertices.push_back({{42,0,0},{1,1,1}});
    auto badEight=eightMesh;badEight.jointIndices1[0][3]=99u;
    if(deformer.Deform(badEight,eightPalette,unchanged,error)||unchanged.vertices[0].position[0]!=42.f) {
        std::cerr<<"Invalid second-set joint not transactional\n";return 1;
    }
    badEight=eightMesh;badEight.jointWeights1[0][0]=.5f;
    if(deformer.Deform(badEight,eightPalette,unchanged,error)||unchanged.vertices[0].position[0]!=42.f)return 1;
    auto invalid=fixture();
    auto joints=transforms(0.f);
    invalid.jointIndices[1][3]=99u; // invalid even on zero influence
    if(deformer.Deform(invalid,joints,unchanged,error)||
       unchanged.vertices[0].position[0]!=42.f) {
        std::cerr<<"invalid joint was not transactional\n";return 1;
    }
    invalid=fixture();
    joints[3].at(0,0)=0.f; // shader-side failure under positive weight
    if(DeformSkinMeshGpuWorldV1(*gpu,invalid,joints,unchanged,error)||
       unchanged.vertices[0].position[0]!=42.f) {
        std::cerr<<"singular GPU transform was not transactional\n";return 1;
    }
    // Per-mesh DQS must use the same GPU variant for both secondary lanes and
    // mixed hemisphere rotations. A nonrigid palette must not alter output.
    auto dqMesh=eightMesh;dqMesh.dualQuaternionSkinning=true;
    for(float t:{0.f,.85f,1.7f}) {
        auto dqPalette=eightPalette;
        for(std::size_t j=0;j<dqPalette.size();++j) {
            const float angle=t*(float(j)-3.4f);
            const float si=std::sin(angle),co=std::cos(angle);
            dqPalette[j].at(0,0)=co;dqPalette[j].at(0,1)=si;
            dqPalette[j].at(1,0)=-si;dqPalette[j].at(1,1)=co;
        }
        MeshData cpu,out;
        if(!DeformSkinMeshWorldV1(dqMesh,dqPalette,cpu,error)||!deformer.Deform(dqMesh,dqPalette,out,error)||
           !match(cpu,out,maxAbs)||out.dualQuaternionSkinning) {
            std::cerr<<"DQS GPU parity failed: "<<error<<'\n';return 1;
        }
        dqPalette[0].at(2,2)=1.2f;
        if(DeformSkinMeshWorldV1(dqMesh,dqPalette,unchanged,error)||deformer.Deform(dqMesh,dqPalette,unchanged,error)||
           unchanged.vertices[0].position[0]!=42.f){std::cerr<<"DQS nonrigid palette was not transactional\n";return 1;}
    }
    std::cout<<"Native DQS 3 eight-influence GPU poses and nonrigid rejection PASS\n";
    std::cout<<"GPU skin parity PASS: 3 four-influence poses and one eight-influence pose x 67 vertices, max_abs="<<maxAbs
             <<", mirrored tangent signs, invalid joint and singular transform rejected\n";
}
