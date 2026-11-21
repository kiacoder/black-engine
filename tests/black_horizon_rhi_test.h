#pragma once
// BH-001C: read back two real GPU frames to prove fragment lighting parameters
// affect pixels. Fixed +Z test normal (not yet general mesh-normal shading).
#include "rhi_test_common.h"
#include "../engine/black_horizon_gpu.h"
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace rhi_test {
inline bool CheckBlackHorizonLighting(
    black::rhi::IDevice& device,
    black::rhi::SwapChainHandle swap,
    black::rhi::TextureHandle depth,
    black::rhi::PipelineHandle pipeline,
    black::rhi::BufferHandle vb,
    black::rhi::BufferHandle ib,
    std::uint32_t width, std::uint32_t height,
    bool flipY, std::string& error) {
    using namespace black;
    const float identity[16] = {
        1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1
    };
    horizon::DirectionalLight light{};
    light.directionToLight={0,0,1};
    horizon::LightingEnvironment environment{};
    std::array<int,3> bright{}, dark{};
    for (int frame=0;frame<2;++frame) {
        if(frame==1) light.directionToLight={0,0,-1};
        horizon::GpuDirectionalLightingV1 gpu{};
        if(!horizon::PackDirectionalLightingV1(light,environment,true,gpu)) {
            error="lighting pack failed";return false;
        }
        const auto command=device.BeginCommandList();
        if(!command) {error="begin command: "+device.LastError();return false;}
        if(!device.BeginRenderPass(command,swap,depth,ReferenceTriangle::clearColor)) {
            error="begin render: "+device.LastError();return false;
        }
        device.SetViewport(command,width,height);
        device.SetPipeline(command,pipeline);
        device.SetPushConstants(command,identity,64);
        if(!device.SetDirectionalLightingV1(command,&gpu,sizeof(gpu))) {
            error="lighting bind: "+device.LastError();return false;
        }
        device.BindVertexBuffer(command,vb,sizeof(ReferenceTriangle::Vertex));
        device.BindIndexBuffer(command,ib);
        device.DrawIndexed(command,3);
        device.EndRenderPass(command);
        device.EndCommandList(command);
        const auto fence=device.Submit(command);
        if(!fence || !device.WaitForValue(fence)) {
            error="submit/fence: "+device.LastError();return false;
        }
        std::uint32_t x=0,y=0;
        ReferenceTriangle::CentroidPixel(width,height,flipY,x,y);
        std::vector<std::uint8_t> rgba;
        if(!device.ReadSwapChainPixels(swap,x,y,1,1,rgba) || rgba.size()<3) {
            error="readback: "+device.LastError();return false;
        }
        auto& sample=frame==0?bright:dark;
        for(int i=0;i<3;++i) sample[i]=rgba[i];
        if(!device.Present(swap)) {error="present: "+device.LastError();return false;}
    }
    // Frontlit triangle has visible color; backlit triangle is dark.
    // Fixed normal +Z and zero ambient, so signal must change decisively.
    const int brightSum=bright[0]+bright[1]+bright[2];
    const int darkSum=dark[0]+dark[1]+dark[2];
    if(brightSum<175 || darkSum>15 || brightSum-darkSum<150) {
        error="lighting pixel mismatch bright="+std::to_string(brightSum)+
              " dark="+std::to_string(darkSum);
        return false;
    }
    return true;
}
} // namespace rhi_test

namespace rhi_test {
// BH-001C.3: proves the vertex normal stream (binding 2) reaches fragment
// shading. The light stays +Z while the mesh normal switches +Z to -Z.
inline bool CheckBlackHorizonMeshNormals(
    black::rhi::IDevice& device, black::rhi::SwapChainHandle swap,
    black::rhi::TextureHandle depth, black::rhi::PipelineHandle pipeline,
    black::rhi::BufferHandle vertices, black::rhi::BufferHandle indices,
    std::uint32_t width, std::uint32_t height, bool flipY,
    std::string& error) {
    using namespace black;
    constexpr float front[9]={0,0,1, 0,0,1, 0,0,1};
    constexpr float back[9]={0,0,-1, 0,0,-1, 0,0,-1};
    auto makeNormalBuffer=[&](const float* data){
        rhi::BufferDesc desc{};
        desc.sizeBytes=sizeof(front);
        desc.usage=static_cast<std::uint16_t>(rhi::BufferUsage::Vertex);
        desc.residency=rhi::MemoryResidency::HostVisible;
        desc.initialData=data;
        return device.CreateBuffer(desc);
    };
    const auto frontBuffer=makeNormalBuffer(front);
    const auto backBuffer=makeNormalBuffer(back);
    if(!frontBuffer || !backBuffer) {
        error="normal buffer allocation failed: "+device.LastError();
        if(frontBuffer)device.Destroy(frontBuffer);
        if(backBuffer)device.Destroy(backBuffer);
        return false;
    }
    bool ok=true;
    constexpr float identity[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    horizon::DirectionalLight light{};
    light.directionToLight={0,0,1};
    horizon::LightingEnvironment ambient{};
    horizon::GpuDirectionalLightingV1 gpu{};
    if(!horizon::PackDirectionalLightingV1(light,ambient,true,gpu)) {
        error="normal test lighting pack failed";
        ok=false;
    }
    std::array<int,3> samples[2]{};
    for(int frame=0;frame<2 && ok;++frame) {
        auto command=device.BeginCommandList();
        if(!command) {error="begin command failed: "+device.LastError();ok=false;break;}
        if(!device.BeginRenderPass(command,swap,depth,ReferenceTriangle::clearColor)){
            error="begin render failed: "+device.LastError();ok=false;break;
        }
        device.SetViewport(command,width,height);
        device.SetPipeline(command,pipeline);
        device.SetPushConstants(command,identity,64);
        if(!device.SetDirectionalLightingV1(command,&gpu,sizeof(gpu)) ||
           !device.BindNormalBuffer(command,frame==0?frontBuffer:backBuffer,12)){
            error="lit normal binding failed: "+device.LastError();ok=false;break;
        }
        device.BindVertexBuffer(command,vertices,sizeof(ReferenceTriangle::Vertex));
        device.BindIndexBuffer(command,indices);
        device.DrawIndexed(command,3);
        device.EndRenderPass(command);
        device.EndCommandList(command);
        const auto fence=device.Submit(command);
        if(!fence || !device.WaitForValue(fence)){
            error="submit/fence failed: "+device.LastError();ok=false;break;
        }
        std::uint32_t x=0,y=0;
        ReferenceTriangle::CentroidPixel(width,height,flipY,x,y);
        std::vector<std::uint8_t> rgba;
        if(!device.ReadSwapChainPixels(swap,x,y,1,1,rgba) || rgba.size()<3) {
            error="normal pixel readback failed: "+device.LastError();ok=false;break;
        }
        for(int i=0;i<3;++i)samples[frame][i]=rgba[i];
        if(!device.Present(swap)) {
            error="normal test present failed: "+device.LastError();ok=false;break;
        }
    }
    if(ok){
        int frontSum=0,backSum=0;
        for(int i=0;i<3;++i){frontSum+=samples[0][i];backSum+=samples[1][i];}
        if(frontSum<175 || backSum>15 || frontSum-backSum<150){
            error="mesh normal pixel mismatch front="+std::to_string(frontSum)+
                  " back="+std::to_string(backSum);
            ok=false;
        }
    }
    device.Destroy(frontBuffer);
    device.Destroy(backBuffer);
    return ok;
}
} // namespace rhi_test

#include "../engine/black_horizon_normal.h"
namespace rhi_test {
// BH-001C.4: GPU inverse-transpose normals. Verify reflection, rotation and
// nonuniform scale using normal streams and real pixel readback.
inline bool CheckBlackHorizonNormalMatrix(
    black::rhi::IDevice& device, black::rhi::SwapChainHandle swap,
    black::rhi::TextureHandle depth, black::rhi::PipelineHandle pipeline,
    black::rhi::BufferHandle vertices, black::rhi::BufferHandle indices,
    std::uint32_t width, std::uint32_t height, bool flipY,
    std::string& error) {
    using namespace black;
    constexpr float normals[9]={0,0,1,0,0,1,0,0,1};
    constexpr float tilted[9]={1,0,1,1,0,1,1,0,1};
    rhi::BufferDesc desc{};
    desc.sizeBytes=sizeof(normals);
    desc.usage=static_cast<std::uint16_t>(rhi::BufferUsage::Vertex);
    desc.residency=rhi::MemoryResidency::HostVisible;
    desc.initialData=normals;
    const auto normalBuffer=device.CreateBuffer(desc);
    if(!normalBuffer){error="matrix test buffer creation failed";return false;}
    desc.initialData=tilted;
    const auto tiltedBuffer=device.CreateBuffer(desc);
    if(!tiltedBuffer){
        device.Destroy(normalBuffer);
        error="tilted matrix test buffer creation failed";
        return false;
    }
    horizon::DirectionalLight light{};
    light.directionToLight={0,0,1};
    horizon::LightingEnvironment ambient{};
    horizon::GpuDirectionalLightingV1 lighting{};
    bool ok=horizon::PackDirectionalLightingV1(light,ambient,true,lighting);
    if(!ok) error="matrix test light pack failed";
    constexpr float identity[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    int sums[5]={0,0,0,0,0};
    for(int frame=0;frame<5 && ok;++frame) {
        auto world=math::Identity();
        if(frame==1)world.at(2,2)=-1;
        if(frame==2)world.at(2,2)=2;
        if(frame==4){
            world.at(0,0)=0; world.at(0,2)=-1;
            world.at(2,0)=1; world.at(2,2)=0;
        }
        horizon::GpuNormalMatrixV1 matrix{};
        if(!horizon::PackNormalMatrixV1(world,matrix)){
            error="normal matrix pack failed";ok=false;break;
        }
        const auto command=device.BeginCommandList();
        if(!command){error="normal matrix begin: "+device.LastError();ok=false;break;}
        if(!device.BeginRenderPass(command,swap,depth,ReferenceTriangle::clearColor)){
            error="normal matrix render pass: "+device.LastError();ok=false;break;
        }
        device.SetViewport(command,width,height);
        device.SetPipeline(command,pipeline);
        device.SetPushConstants(command,identity,64);
        if(!device.SetDirectionalLightingV1(command,&lighting,sizeof(lighting)) ||
           !device.SetNormalMatrixV1(command,&matrix,sizeof(matrix)) ||
           !device.BindNormalBuffer(command,(frame==2 || frame==3)?tiltedBuffer:normalBuffer,12)){
            error="normal matrix GPU binding: "+device.LastError();ok=false;break;
        }
        device.BindVertexBuffer(command,vertices,sizeof(ReferenceTriangle::Vertex));
        device.BindIndexBuffer(command,indices);
        device.DrawIndexed(command,3);
        device.EndRenderPass(command);
        device.EndCommandList(command);
        const auto fence=device.Submit(command);
        if(!fence || !device.WaitForValue(fence)){
            error="normal matrix GPU fence: "+device.LastError();ok=false;break;
        }
        std::uint32_t x=0,y=0;
        ReferenceTriangle::CentroidPixel(width,height,flipY,x,y);
        std::vector<std::uint8_t> pixels;
        if(!device.ReadSwapChainPixels(swap,x,y,1,1,pixels) || pixels.size()<3){
            error="normal matrix readback: "+device.LastError();ok=false;break;
        }
        for(int i=0;i<3;++i)sums[frame]+=pixels[i];
        if(!device.Present(swap)){
            error="normal matrix present: "+device.LastError();ok=false;break;
        }
    }
    if(ok && (sums[0]<175 || sums[1]>15 || sums[0]-sums[1]<150)){
        error="normal-matrix pixels front="+std::to_string(sums[0])+
              " reflected="+std::to_string(sums[1]);
        ok=false;
    }
    // Equal tilted normals: z-stretch reduces the z-component after
    // inverse-transpose, compared with identity. Rotation sends +Z to +X.
    if(ok && !(sums[2]>75 && sums[3]>sums[2]+35 && sums[3]<sums[0] && sums[4]<15)){
        error="normal-matrix scale/rotation mismatch stretched="+
              std::to_string(sums[2])+" identityTilted="+
              std::to_string(sums[3])+" rotated="+std::to_string(sums[4]);
        ok=false;
    }
    device.Destroy(normalBuffer);
    device.Destroy(tiltedBuffer);
    return ok;
}
} // namespace rhi_test
