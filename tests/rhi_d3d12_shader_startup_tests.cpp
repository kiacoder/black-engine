// BEP-01: actual offline/online bytecode identity and fallback on D3D12.
#include "rhi/rhi_device.h"
#include "../engine/shaders/generated/black_d3d12_builtin_bytecode.h"
#include "../engine/shaders/black_mesh_topdown_sources.h"
#include "../engine/shaders/black_horizon_normal_mapped_pbr_sources.h"
#include "../engine/shaders/black_horizon_planetary_clean_sources.h"
#include <windows.h>
#include <chrono>
#include <cstring>
#include <iostream>
#include <string>

int main(){
    using namespace black::rhi;
    std::cout<<std::unitbuf;
    std::string error;DeviceDesc desc{};desc.gpuHint="nvidia";
    auto device=CreateDevice(Api::Direct3D,desc,error);
    if(!device){std::cerr<<"D3D12 device unavailable: "<<error<<"\n";return 1;}
    std::cout<<"BEP01 adapter="<<device->AdapterName()<<"\n";
    const auto flag=[](const char* n,bool on){return SetEnvironmentVariableA(n,on?"1":"0")!=0;};
    if(!flag("BLACK_ENGINE_D3D12_OFFLINE_SHADERS",true)||
       !flag("BLACK_ENGINE_D3D12_VERIFY_OFFLINE_SHADERS",false))return 1;
    unsigned count=0;
    for(const auto& e:builtin_dxbc::kEntries){
        const auto stage=e.target[0]=='v'?ShaderStage::Vertex:e.target[0]=='p'?ShaderStage::Pixel:ShaderStage::Compute;
        auto h=device->CreateShader(stage,e.source,e.sourceSize,e.entry,e.target);
        if(!h){std::cerr<<device->LastError()<<"\n";return 1;}
        device->Destroy(h);++count;
    }
    const auto cold=device->ShaderStartupStats();
    if(cold.offlineShaderHits!=count||cold.onlineCompileCalls!=0)return 1;
    std::cout<<"BEP01 all_builtin_hits="<<count<<" lookup_ms="<<double(cold.offlineLookupNs)/1.e6<<"\n";
    const auto verify=[&](ShaderStage stage,const char* src,const char* entry,const char* target){
        if(!flag("BLACK_ENGINE_D3D12_VERIFY_OFFLINE_SHADERS",true))return false;
        auto before=device->ShaderStartupStats();
        auto h=device->CreateShader(stage,src,std::strlen(src),entry,target);
        if(!h){std::cerr<<device->LastError()<<"\n";return false;}
        device->Destroy(h);
        auto after=device->ShaderStartupStats();
        std::cout<<"BEP01 verified "<<target<<" source_bytes="<<std::strlen(src)
            <<" online_ms="<<double(after.onlineCompileNs-before.onlineCompileNs)/1.e6
            <<" lookup_ms="<<double(after.offlineLookupNs-before.offlineLookupNs)/1.e6<<"\n";
        return after.offlineVerified==before.offlineVerified+1&&after.onlineCompileCalls==before.onlineCompileCalls+1;
    };
    using namespace black::horizon::shaders;
    if(!verify(ShaderStage::Vertex,kNormalMappedPbrVertexHlsl,"VSMain","vs_5_0")||
       !verify(ShaderStage::Pixel,kNormalMappedPbrPixelHlsl,"PSMain","ps_5_0")||
       !verify(ShaderStage::Pixel,kPlanetaryCleanHlsl,"PSMain","ps_5_0"))return 1;
    // At least one real geometry compute shader, using its manifest identity.
    bool computeVerified=false;
    for(const auto& e:builtin_dxbc::kEntries)if(e.target[0]=='c'){
        computeVerified=verify(ShaderStage::Compute,e.source,e.entry,e.target);break;
    }
    if(!computeVerified||!flag("BLACK_ENGINE_D3D12_VERIFY_OFFLINE_SHADERS",false))return 1;
    auto before=device->ShaderStartupStats();
    std::string edited=kNormalMappedPbrPixelHlsl;edited+="\n// BEP01 stale source test";
    auto h=device->CreateShader(ShaderStage::Pixel,edited.data(),edited.size(),"PSMain","ps_5_0");
    if(!h){std::cerr<<device->LastError()<<"\n";return 1;}
    device->Destroy(h);
    auto after=device->ShaderStartupStats();
    if(after.onlineCompileCalls!=before.onlineCompileCalls+1||after.offlineShaderHits!=before.offlineShaderHits)return 1;
    if(!flag("BLACK_ENGINE_D3D12_OFFLINE_SHADERS",false))return 1;
    before=after;
    h=device->CreateShader(ShaderStage::Pixel,kNormalMappedPbrPixelHlsl,std::strlen(kNormalMappedPbrPixelHlsl),"PSMain","ps_5_0");
    if(!h)return 1;device->Destroy(h);after=device->ShaderStartupStats();
    if(after.onlineCompileCalls!=before.onlineCompileCalls+1||after.offlineShaderHits!=before.offlineShaderHits)return 1;
    std::cout<<"BEP01 PASS exact DXBC verification, edited-source fallback, disable switch\n";
    return 0;
}
