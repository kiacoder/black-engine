#include "frame_backend2d.h"
#include <iostream>
using namespace black::two_d;
static int checks=0;
static void check(bool ok,const char* msg){++checks;if(!ok)throw std::runtime_error(msg);}
template<class E,class F>static void rejects(F f,const char* msg){
    bool bad=false;try{f();}catch(const E&){bad=true;}check(bad,msg);
}
// Test double only; never a hardware backend or evidence of GPU support.
struct FakeGpu final : FrameBackend2D {
    FrameCapabilities2D caps{true,frame_all_features_2d,4096,4096};
    int calls=0;
    bool fail=false,wrong_extent=false;
    FrameBackendKind2D kind() const noexcept override {return FrameBackendKind2D::gpu;}
    FrameCapabilities2D capabilities() const noexcept override {return caps;}
    void render(ReferenceImage2D& target,const Prepared2D& draws,const TextureStore2D* textures,
                ReferenceRenderBudget2D budget) override {
        ++calls;
        if(fail){target.pixel(0,0)=0;throw std::runtime_error("test failure");}
        if(wrong_extent){target=ReferenceImage2D(1,1);return;}
        render_reference_2d(target,draws,textures,budget);
    }
};
int main() try {
    TextureStore2D textures;
    textures.set(1,Texture2D(2,2,{0xff112233u,0x80556677u,0xffaabbccu,0xffddaa55u}));
    RenderQueue2D queue;Sprite2D s;s.size={6,6};s.pivot={0,0};s.rgba=0xff884422u;
    queue.submit(s,{0,Blend2D::opaque,Filter2D::nearest});
    s.rgba=0xc0ffffffu;
    queue.submit(s,{1,Blend2D::alpha,Filter2D::nearest},1,0,ClipRect2D{1,1,7,7});
    queue.submit(s,{1,Blend2D::additive,Filter2D::linear},2);
    const auto prepared=queue.prepare();
    const ReferenceImage2D original(8,8,0x80445566u);
    auto expected=original;render_reference_2d(expected,prepared,&textures);
    auto target=original;
    FakeGpu gpu;
    auto info=dispatch_frame_2d(target,prepared,FrameBackendPolicy2D::cpu_only,&gpu,&textures);
    check(info.backend==FrameBackendKind2D::cpu&&info.fallback==FrameFallback2D::none&&gpu.calls==0,"CPU explicitly selected");
    check(info.required_features==frame_all_features_2d,"all features detected");
    check(target.pixels()==expected.pixels(),"CPU parity");
    target=original;
    info=dispatch_frame_2d(target,prepared,FrameBackendPolicy2D::gpu_required,&gpu,&textures);
    check(info.backend==FrameBackendKind2D::gpu&&gpu.calls==1,"test adapter selected");
    check(target.pixels()==expected.pixels(),"test adapter output parity");
    target=original;gpu.caps.features&=~std::uint32_t(frame_additive);
    rejects<std::runtime_error>([&]{dispatch_frame_2d(target,prepared,FrameBackendPolicy2D::gpu_required,&gpu,&textures);},"required feature missing");
    check(target.pixels()==original.pixels()&&gpu.calls==1,"required rejection before execution");
    info=dispatch_frame_2d(target,prepared,FrameBackendPolicy2D::gpu_preferred,&gpu,&textures);
    check(info.backend==FrameBackendKind2D::cpu&&info.fallback==FrameFallback2D::gpu_missing_features,"explicit feature fallback");
    check(target.pixels()==expected.pixels(),"fallback parity");
    target=original;
    info=dispatch_frame_2d(target,prepared,FrameBackendPolicy2D::gpu_preferred,nullptr,&textures);
    check(info.fallback==FrameFallback2D::gpu_unavailable&&target.pixels()==expected.pixels(),"missing adapter fallback");
    target=original;gpu.caps={true,frame_all_features_2d,4,4};
    rejects<std::runtime_error>([&]{dispatch_frame_2d(target,prepared,FrameBackendPolicy2D::gpu_required,&gpu,&textures);},"extent limit");
    gpu.caps={true,frame_all_features_2d,4096,4096};
    rejects<std::invalid_argument>([&]{dispatch_frame_2d(target,prepared,FrameBackendPolicy2D::gpu_required,&gpu);},"missing texture preflight");
    rejects<std::length_error>([&]{dispatch_frame_2d(target,prepared,FrameBackendPolicy2D::gpu_required,&gpu,&textures,{2,1024});},"draw budget preflight");
    check(gpu.calls==1&&target.pixels()==original.pixels(),"invalid input never submitted");
    gpu.fail=true;
    rejects<std::runtime_error>([&]{dispatch_frame_2d(target,prepared,FrameBackendPolicy2D::gpu_preferred,&gpu,&textures);},"no runtime error fallback");
    check(target.pixels()==original.pixels()&&gpu.calls==2,"failed execution leaves target intact");
    gpu.fail=false;gpu.wrong_extent=true;
    rejects<std::runtime_error>([&]{dispatch_frame_2d(target,prepared,FrameBackendPolicy2D::gpu_required,&gpu,&textures);},"invalid readback extent");
    check(target.pixels()==original.pixels(),"invalid extent leaves target intact");
    CpuFrameBackend2D cpu;
    rejects<std::invalid_argument>([&]{dispatch_frame_2d(target,prepared,FrameBackendPolicy2D::gpu_required,&cpu,&textures);},"CPU cannot masquerade as GPU adapter");
    rejects<std::invalid_argument>([&]{dispatch_frame_2d(target,prepared,static_cast<FrameBackendPolicy2D>(99),nullptr,&textures);},"invalid policy");
    std::cout<<"PASS: "<<checks<<" checks (GPU adapter is a test double only)\n";return 0;
} catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n';return 1;}
