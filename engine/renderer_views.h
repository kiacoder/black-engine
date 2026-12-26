#pragma once
#include "renderer.h"

namespace black {
// The Renderer retains Scene ownership; these views group device setup and
// Horizon controls without exposing the internal RHI device or transferring
// renderer lifetime. As with a reference, a view must not outlive its Renderer.
class RendererDeviceViewV1 {
public:
    explicit RendererDeviceViewV1(Renderer& renderer) noexcept : owner_(renderer) {}
    void SetGpuHint(const char* hint){owner_.SetGpuHint(hint);}
    void SetDirect3DGeneration(rhi::ApiVersion version){owner_.SetDirect3DGeneration(version);}
    void SetVsync(bool enabled){owner_.SetVsync(enabled);}
    bool Initialize(HWND window,std::uint32_t width,std::uint32_t height,rhi::Api api,
                    const RendererOptionsV1& options={}){
        return owner_.Initialize(window,width,height,api,options);
    }
    bool Resize(std::uint32_t width,std::uint32_t height){return owner_.Resize(width,height);}
    rhi::RuntimeCapabilitiesV1 Capabilities() const noexcept {return owner_.RuntimeCapabilities();}
    const std::string& LastError() const {return owner_.LastError();}
private:
    Renderer& owner_;
};
class RendererHorizonViewV1 {
public:
    explicit RendererHorizonViewV1(Renderer& renderer) noexcept : owner_(renderer) {}
    bool SetTime(float seconds) noexcept {return owner_.SetWeatherTimeSecondsV1(seconds);}
    bool SetLocalLightPolicy(LocalLightPolicyV1 policy) noexcept {return owner_.SetLocalLightPolicyV1(policy);}
    bool SetAerialPerspective(bool enabled) noexcept {return owner_.SetAtmosphericAerialPerspectiveV1(enabled);}
    bool SetJointSky(bool enabled) noexcept {return owner_.SetAtmosphericJointSkyV1(enabled);}
    void SetAdaptiveMarch(bool enabled) noexcept {owner_.SetWeatherAdaptiveMarchV1(enabled);}
    void SetDensityCache(bool enabled) noexcept {owner_.SetWeatherDensityCacheV1(enabled);}
    void InvalidateSunShadowCache() noexcept {owner_.InvalidateSunShadowCacheV1();}
private:
    Renderer& owner_;
};
inline RendererDeviceViewV1 Renderer::DeviceV1() noexcept {return RendererDeviceViewV1(*this);}
inline RendererHorizonViewV1 Renderer::HorizonV1() noexcept {return RendererHorizonViewV1(*this);}

} // namespace black
