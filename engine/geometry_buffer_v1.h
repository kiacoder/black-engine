#pragma once
#include "transient_texture_allocator.h"
#include "frame_graph.h"
#include <array>
namespace black {
// A bounded independent three-plane resource set. No history or sharing
// between simultaneously live planes. One lease per frame; device outlives set.
class GeometryBufferV1 {
public:
    using Handles=std::array<rhi::TextureHandle,3>;
    static std::array<rhi::TextureDesc,3> Descriptors(unsigned w,unsigned h) {
        using namespace rhi;
        std::array<TextureDesc,3> d{};
        for(auto& x:d){x.width=w;x.height=h;x.usage=static_cast<unsigned short>(TextureUsage::RenderTarget)|
            static_cast<unsigned short>(TextureUsage::Sampled)|static_cast<unsigned short>(TextureUsage::CopySource);}
        d[0].format=TextureFormat::RGBA8_Unorm;d[1].format=TextureFormat::RGBA16_Float;
        d[2].format=TextureFormat::Depth32_Float;
        d[2].usage=static_cast<unsigned short>(TextureUsage::DepthStencil)|
            static_cast<unsigned short>(TextureUsage::Sampled)|static_cast<unsigned short>(TextureUsage::CopySource);
        return d;
    }
    bool Initialize(rhi::IDevice& dev,unsigned w,unsigned h,unsigned slots,std::uint64_t budget,std::string& err){
        if(active_){err="GBuffer: active lease";return false;}
        if(!dev.SupportsTextureMrtV1()||!w||!h||!slots||slots>3){err="GBuffer: unsupported device or dimensions";return false;}
        auto d=Descriptors(w,h);std::uint64_t bytes=0;
        for(auto& x:d){rhi::TextureMemoryRequirements r{};
            if(!dev.GetTextureMemoryRequirements(x,r)||r.dedicatedAllocationRequired||
                !r.sizeBytes||r.sizeBytes>(budget-bytes)/slots){err="GBuffer: allocation budget or requirements";return false;}
            bytes+=r.sizeBytes*slots;
        }
        for(unsigned i=0;i<3;++i)if(!planes_[i].Initialize(dev,d[i],slots,err)){Reset();return false;}
        bytes_=bytes;ready_=true;return true;
    }
    bool Acquire(Handles& out,std::string& err){
        out={};if(!ready_||active_){err="GBuffer: unavailable or active lease";return false;}
        for(unsigned i=0;i<3;++i)if(!planes_[i].Acquire(out[i],err)){
            for(unsigned j=0;j<i;++j)planes_[j].CancelAcquire(out[j]);
            out={};return false;
        }
        lease_=out;active_=true;return true;
    }
    bool MarkSubmitted(const Handles& h,std::uint64_t fence){
        if(!active_||h!=lease_||!fence)return false;
        for(unsigned i=0;i<3;++i)if(!planes_[i].CanMarkSubmitted(h[i],fence))return false;
        for(unsigned i=0;i<3;++i)if(!planes_[i].MarkSubmitted(h[i],fence))return false;
        active_=false;lease_={};return true;
    }
    bool Cancel(const Handles& h){
        if(!active_||h!=lease_)return false;
        for(unsigned i=0;i<3;++i)planes_[i].CancelAcquire(h[i]);
        active_=false;lease_={};return true;
    }
    std::uint64_t AllocatedBytes()const noexcept{return bytes_;}
private:
    void Reset(){for(auto& p:planes_)p.Reset();ready_=false;bytes_=0;}
    std::array<TransientTextureAllocator,3> planes_;
    Handles lease_{};
    bool ready_=false,active_=false;
    std::uint64_t bytes_=0;
};
}
