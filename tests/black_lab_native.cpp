// Black-Lab native renderer probe: real D3D12/Vulkan frames and seeded scene stress.
// Standalone executable; no production Renderer code is modified by this harness.
#include "../apps/engine/black_horizon_showcase.h"
#include "renderer.h"
#include "black_math.h"
#include "rhi_test_common.h"
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <psapi.h>
#include <string>
#include <vector>

namespace {
std::uint32_t next_random(std::uint32_t& state) {
    state ^= state << 13; state ^= state >> 17; state ^= state << 5;
    return state;
}
float unit_random(std::uint32_t& state) {
    return static_cast<float>(next_random(state) & 0xffffu) / 65535.0f;
}
bool write_bmp(const std::filesystem::path& path, const std::vector<std::uint8_t>& rgba,
               std::uint32_t width, std::uint32_t height) {
    if (rgba.size() < std::size_t(width) * height * 4) return false;
    std::ofstream file(path, std::ios::binary);
    if (!file) return false;
    const std::uint32_t stride = (width * 3 + 3) & ~3u;
    auto u16=[&](std::uint16_t v){ file.put(char(v&255));file.put(char((v>>8)&255)); };
    auto u32=[&](std::uint32_t v){for(int k=0;k<4;++k)file.put(char((v>>(8*k))&255));};
    file.put('B');file.put('M');u32(54+stride*height);u16(0);u16(0);u32(54);
    u32(40);u32(width);u32(height);u16(1);u16(24);u32(0);
    u32(stride*height);u32(2835);u32(2835);u32(0);u32(0);
    for(std::uint32_t row=height; row>0; --row) {
        for(std::uint32_t x=0;x<width;++x) {
            const auto i=(std::size_t(row-1)*width+x)*4u;
            file.put(char(rgba[i+2]));file.put(char(rgba[i+1]));file.put(char(rgba[i]));
        }
        for(std::uint32_t pad=width*3;pad<stride;++pad)file.put(0);
    }
    return file.good();
}
bool fail(const std::string& message) { std::cerr<<"BLACK_LAB_FAIL "<<message<<"\n";return false; }
}
int main(int argc, char** argv) {
    std::cout << std::unitbuf;
    // mode backend output-prefix seed extra-objects frames reverse-order
    if(argc!=8) {
        std::cerr<<"Usage: black_lab_native MODE d3d12|vulkan OUTPUT_PREFIX SEED COUNT FRAMES REVERSE\n";
        return 2;
    }
    const std::string mode=argv[1], backend=argv[2];
    if(backend!="d3d12" && backend!="vulkan")return fail("backend")?0:2;
    const std::filesystem::path output=std::filesystem::u8path(argv[3]);
    std::uint32_t seed=0;int count=0,frames=0,reverse=0;
    try {
        seed=static_cast<std::uint32_t>(std::stoul(argv[4]));
        count=std::stoi(argv[5]);frames=std::stoi(argv[6]);reverse=std::stoi(argv[7]);
    } catch (...) { return fail("invalid numeric argument")?0:2; }
    if(seed==0 || count<0 || count>300 || frames<1 || frames>120 || (reverse!=0&&reverse!=1))
        return fail("arguments out of bounds")?0:2;
    // Explicit, bounded loss-recovery mode: the existing RHI seam reports
    // a one-shot failure only AFTER native fence completion. Never remove
    // the adapter or inject an actual driver fault.
    const bool lossRecovery=mode=="loss_recovery";
    if(lossRecovery && (frames!=2 || count!=0 || reverse!=0))
        return fail("loss recovery requires two fixed-scene frames")?0:2;
    if(lossRecovery && _putenv_s("BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE","")!=0)
        return fail("clear inherited loss injection")?0:2;
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    _putenv_s("BLACK_ENGINE_GPU_CULLING","0");
    _putenv_s("BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS","1");
    _putenv_s("BLACK_ENGINE_CPU_PROFILE","1");
    const bool weatherMode=mode=="weather_off" || mode=="weather_fog" ||
        mode=="weather_clouds" || mode=="weather_both" ||
        mode=="weather_toggle";
    if(weatherMode) {
        _putenv_s("BLACK_ENGINE_HEIGHT_FOG",
                  (mode=="weather_fog" || mode=="weather_both")?"1":"0");
        _putenv_s("BLACK_ENGINE_VOLUMETRIC_CLOUDS",
                  (mode=="weather_clouds" || mode=="weather_both")?"1":"0");
    }
    if(mode=="atmosphere_state" || mode=="sun_coupling" ||
       mode=="camera_boundary" || mode=="aerial_on" || mode=="aerial_off" ||
       weatherMode) {
        _putenv_s("BLACK_ENGINE_FRAME_GRAPH","1");
        _putenv_s("BLACK_ENGINE_HDR_SCENE","1");
        _putenv_s("BLACK_ENGINE_HDR_EXPOSURE","4");
    }
    if(mode=="aerial_on")
        _putenv_s("BLACK_ENGINE_AERIAL_WORLD_SCALE","2500");
    if(mode=="aerial_off")
        _putenv_s("BLACK_ENGINE_AERIAL_WORLD_SCALE","");
    HWND window=rhi_test::CreateHiddenWindow(L"BlackLabNativeProbe");
    if(!window)return fail("hidden window creation")?0:1;
    RECT rect{};GetClientRect(window,&rect);
    auto width=static_cast<std::uint32_t>(rect.right);
    auto height=static_cast<std::uint32_t>(rect.bottom);
    black::Scene scene;
    black::EntityHandle primary{};
    if(mode=="aerial_on" || mode=="aerial_off") {
        // Same matte face at two camera distances. The center sample is
        // shielded from sky/geometry variations to isolate optical depth.
        if(!black::showcase::AddMesh(
               scene,black::showcase::Box(3.0f,3.0f,.35f,{.70f,.36f,.17f}),
               0.0f,0.0f,0.0f,&primary))
            return fail("aerial depth probe fixture")?0:1;
        auto atmosphere=scene.AtmosphereV1();
        atmosphere.enabled=true;
        atmosphere.worldGroundY=-101.36f;
        if(!scene.SetAtmosphereV1(atmosphere) ||
           !scene.SetSunAnglesV1(0.35f,0.67f))
            return fail("aerial depth probe physics setup")?0:1;
    } else if(mode=="sun_coupling") {
        // Camera-facing matte geometry isolates direct-Sun surface shading
        // from the sky background, which is drawn behind this object.
        if(!black::showcase::AddMesh(
               scene,black::showcase::Box(3.0f,3.0f,.35f,{.80f,.75f,.70f}),
               0.0f,0.0f,0.0f,&primary))
            return fail("sun coupling fixture")?0:1;
        auto lighting=scene.LightingV1();
        lighting.environment.ambientRadiance={0,0,0};
        lighting.sun.directional.illuminanceLux=3.6f;
        if(!scene.SetLightingV1(lighting) ||
           !scene.SetSunAnglesV1(0.0f,0.40f))
            return fail("sun coupling lighting fixture")?0:1;
    } else if(!black::showcase::Create(scene,primary))return 1;
    if(mode=="author") {
        black::math::Mat4 matrix{};
        if(!scene.GetTransform(primary,matrix))return 1;
        matrix.at(3,0)+=0.25f;
        if(!scene.UpdateTransform(primary,matrix))return 1;
        black::math::Mat4 observed{};
        if(!scene.GetTransform(primary,observed)||
           std::abs(matrix.at(3,0)-observed.at(3,0))>0.00001f)return 1;
        auto temporary=black::showcase::Box(.2f,.2f,.2f,{.8f,.2f,.1f});
        auto added=scene.Add(black::MeshInstance{temporary});
        if(!added || !scene.Remove(added) || scene.IsAlive(added))return 1;
        std::cout<<"BLACK_LAB_AUTHOR create-edit-remove verified\n";
    }
    if(mode=="atmosphere_state" || mode=="camera_boundary" || weatherMode) {
        auto atmosphere=scene.AtmosphereV1();
        atmosphere.enabled=true;
        if(!scene.SetAtmosphereV1(atmosphere) ||
           !scene.SetSunAnglesV1(0.35f,0.67f))
            return fail("atmosphere fixture invalid")?0:1;
    }
    if(mode=="disaster") {
        auto malformed=std::make_shared<black::MeshData>();
        malformed->vertices={{{0,0,0},{1,1,1}}};
        malformed->indices={0,1,9};
        if(scene.Add(black::MeshInstance{malformed}))return fail("malformed mesh accepted")?0:1;
        std::cout<<"BLACK_LAB_DISASTER malformed mesh rejected; testing recovery render\n";
    }
    std::uint32_t rng=seed;
    struct Extra {float x,y,z,size;black::showcase::Color color;};
    std::vector<Extra> extras;
    extras.reserve(static_cast<std::size_t>(count));
    for(int i=0;i<count;++i){
        const auto x=(unit_random(rng)-.5f)*16.0f;
        const auto y=(unit_random(rng)-.5f)*5.0f;
        const auto z=-1.0f-(unit_random(rng)*11.0f);
        const auto sz=.15f+unit_random(rng)*.65f;
        extras.push_back({x,y,z,sz,{unit_random(rng),unit_random(rng),unit_random(rng)}});
    }
    if(reverse)std::reverse(extras.begin(),extras.end());
    for(const auto& e:extras) {
        if(!black::showcase::AddMesh(scene,
            black::showcase::Box(e.size,e.size,e.size,e.color),e.x,e.y,e.z))
            return fail("procedural mesh rejected")?0:1;
    }
    black::Renderer renderer;
    renderer.SetVsync(false);
    renderer.SetVerificationReadbackEnabled(true);
    if(!renderer.Initialize(window,width,height,
        backend=="vulkan"?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D))
        return fail("init: "+renderer.LastError())?0:1;
    renderer.SetProjection(black::math::PerspectiveFovRH(
        .872664626f,float(width)/float(height),.1f,100.0f));
    const float pi=3.14159265358979323846f;
    std::vector<black::EntityHandle> churned;
    std::vector<std::array<int,3>> sunlightSurfaceSamples;
    std::uint32_t churnSeed=seed ^ 0x6a09e667u;
    for(int frame=0;frame<frames;++frame) {
        // Scene churn forces real Renderer reconciliation, geometry uploads,
        // retirement and per-frame GPU submissions. Test is intentionally
        // single-threaded until explicit queue/fence fault seams are added.
        if(mode=="race" || mode=="endurance") {
            if(!churned.empty() && ((frame%2)==0 || mode=="endurance")) {
                const auto victim=churned.front();
                if(!scene.Remove(victim))return fail("retire old entity")?0:1;
                churned.erase(churned.begin());
            }
            const float pos=(unit_random(churnSeed)-.5f)*2.5f;
            auto temporary=black::showcase::Box(.2f,.2f,.2f,{.6f,.3f,.8f});
            auto live=scene.Add(black::MeshInstance{temporary});
            if(!live)return fail("churned scene mesh")?0:1;
            auto world=black::math::Identity();
            world.at(3,0)=pos;world.at(3,1)=.15f;
            if(!scene.UpdateTransform(live,world))return fail("churned scene transform")?0:1;
            churned.push_back(live);
        }
        if(mode=="pixel_family" && frame==1) {
            if(!scene.Remove(primary))return fail("pixel lineage ablation")?0:1;
        }
        if(mode=="weather_toggle") {
            // Exercise the *same renderer and atmosphere ring* across
            // independent live weather toggles, proving that the shader
            // UBO updates without rebuilding physical sky-view LUTs.
            _putenv_s("BLACK_ENGINE_HEIGHT_FOG",
                      (frame==1 || frame==3)?"1":"0");
            _putenv_s("BLACK_ENGINE_VOLUMETRIC_CLOUDS",
                      (frame==2 || frame==3)?"1":"0");
        }
        if(mode=="sun_coupling") {
            if(frame==1) {
                auto atmosphere=scene.AtmosphereV1();
                atmosphere.enabled=true;
                atmosphere.worldGroundY=-101.36f;
                if(!scene.SetAtmosphereV1(atmosphere))
                    return fail("sun coupling atmosphere activation")?0:1;
            }
            if(frame==2 && !scene.SetSunAnglesV1(0.0f,-0.45f))
                return fail("sun coupling planet occlusion")?0:1;
        }
        if(mode=="atmosphere_state") {
            if(frame==2 && !scene.SetSunAnglesV1(.35f, .37f))
                return fail("sun-angle mutation")?0:1;
            if(frame==4) {
                auto atmosphere=scene.AtmosphereV1();
                atmosphere.settings.rayleighScaleHeightMeters=7900.0f;
                if(!scene.SetAtmosphereV1(atmosphere))
                    return fail("physics mutation")?0:1;
            }
        }
        if(mode=="endurance" && frame>0 && frame%4==0) {
            width=(frame%8==0)?624u:608u;
            height=(frame%8==0)?441u:432u;
            if(!renderer.Resize(width,height))return fail("resize under scene churn: "+renderer.LastError())?0:1;
            renderer.SetProjection(black::math::PerspectiveFovRH(
                .872664626f,float(width)/float(height),.1f,100.0f));
        }
        const float t=frames==1?0.0f:float(frame)/float(frames-1);
        const bool orbit=mode=="ghost"||mode=="chaos"||mode=="performance"||mode=="race";
        const float angle=orbit?t*2.0f*pi:0.0f;
        const float distance=mode=="ghost"
            ?2.1f+6.0f*t
            :(mode=="aerial_on" || mode=="aerial_off")
                ?(frame==0?4.0f:25.0f):7.75f;
        // Reproduce an interactive fly-camera entering the PBR spheres and
        // descending below the scene's y=0 planet ground reference. The
        // renderer must preserve the REAL camera transform while clamping
        // only its atmosphere LUT reference altitude.
        const std::array<float,5> boundaryHeights{
            1.36f,0.35f,-0.40f,-1.25f,1.36f};
        const float cameraY=mode=="camera_boundary"
            ? boundaryHeights[static_cast<std::size_t>(frame)%boundaryHeights.size()]
            : 1.36f+std::sin(angle*2.0f)*.5f;
        renderer.SetView(black::math::LookAtRH(
            {std::sin(angle)*distance,cameraY,std::cos(angle)*distance},
            {0.0f,0.03f,0.0f},{0,1,0}));
        if(lossRecovery && frame==1) {
            // The baseline has already rendered successfully; arm the
            // existing completion-proven seam for this single attempt.
            if(_putenv_s("BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE","1")!=0)
                return fail("arm loss injection")?0:1;
            const bool failedRender=renderer.Render(scene);
            const auto reason=renderer.LastError();
            if(_putenv_s("BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE","")!=0)
                return fail("clear loss injection")?0:1;
            if(failedRender || reason.find("injected")==std::string::npos ||
                reason.find("device loss after fence completion")==std::string::npos)
                return fail("expected completed-fence loss report: "+reason)?0:1;
            std::cout<<"BLACK_LAB_LOSS completed_fence_failure_observed\n";
        }
        const auto begin=std::chrono::steady_clock::now();
        if(!renderer.Render(scene))return fail("render: "+renderer.LastError())?0:1;
        if(lossRecovery && frame==1)
            std::cout<<"BLACK_LAB_LOSS recovered_same_renderer\n";
        const auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now()-begin).count();
        const auto diag=renderer.Diagnostics();
        if(mode=="camera_boundary") {
            const float expected=(std::max)(0.0f,cameraY);
            if(!std::isfinite(diag.atmosphereCameraAltitudeMeters) ||
               std::abs(diag.atmosphereCameraAltitudeMeters-expected)>0.02f)
                return fail("renderer altered camera altitude reference unexpectedly")?0:1;
            std::cout<<"BLACK_HORIZON_CAMERA_BOUNDARY frame="<<frame
                     <<" real_camera_y="<<cameraY
                     <<" atmosphere_altitude="<<diag.atmosphereCameraAltitudeMeters
                     <<"\n";
        }
        std::vector<std::uint8_t> pixels;
        if(!renderer.LastVerificationFramePixels(pixels) ||
           pixels.size()<std::size_t(width)*height*4u)return fail("readback")?0:1;
        const auto image=output.string()+"-"+std::to_string(frame)+".bmp";
        if(!write_bmp(image,pixels,width,height))return fail("capture write")?0:1;
        std::size_t visible=0;
        for(std::size_t i=0;i+3<pixels.size();i+=4)
            if(int(pixels[i])+int(pixels[i+1])+int(pixels[i+2])>75)++visible;
        // A physically night-side scene with no ambient light is allowed to
        // become dark; the H3.5 Sun-coupling test verifies its center object
        // explicitly rather than treating night darkness as a render failure.
        if(visible<8 && mode!="sun_coupling")
            return fail("frame unexpectedly dark or blank")?0:1;
        if(mode=="aerial_on" || mode=="aerial_off") {
            const auto sample=(std::size_t(height/2u)*width+width/2u)*4u;
            std::cout<<"BLACK_HORIZON_AERIAL_SAMPLE mode="<<mode
                     <<" distance="<<distance
                     <<" rgb="<<int(pixels[sample])<<","
                     <<int(pixels[sample+1])<<","
                     <<int(pixels[sample+2])<<"\n";
        }
        if(mode=="sun_coupling") {
            const auto center=
                (std::size_t(height/2u)*width+width/2u)*4u;
            sunlightSurfaceSamples.push_back({
                int(pixels[center]),int(pixels[center+1]),int(pixels[center+2])});
            const auto& rgb=sunlightSurfaceSamples.back();
            std::cout<<"BLACK_HORIZON_H35_SURFACE frame="<<frame
                     <<" rgb="<<rgb[0]<<","<<rgb[1]<<","<<rgb[2]<<"\n";
        }
        PROCESS_MEMORY_COUNTERS_EX processMemory{};
        processMemory.cb=sizeof(processMemory);
        const bool hasMemory=GetProcessMemoryInfo(GetCurrentProcess(),
            reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&processMemory),sizeof(processMemory))!=0;
        std::cout<<"{\"frame\":"<<frame<<",\"mode\":\""<<mode
                 <<"\",\"backend\":\""<<backend
                 <<"\",\"scene_entities\":"<<scene.Size()
                 <<",\"visible_pixels\":"<<visible
                 <<",\"draw_calls\":"<<diag.directDrawCalls
                 <<",\"cpu_wall_us\":"<<elapsed
                 <<",\"cpu_renderer_ns\":"<<diag.cpuRenderTotalNanoseconds
                 <<",\"gpu_ns\":"<<diag.gpuTimeNanoseconds
                 <<",\"renderer_frame_serial\":"<<diag.frameSerial
                 <<",\"transient_texture_bytes\":"<<diag.transientTextureBytes
                 <<",\"frame_arena_high_water_bytes\":"<<diag.frameArenaHighWaterBytes
                 <<",\"cpu_private_bytes\":"<<(hasMemory?processMemory.PrivateUsage:0)
                 <<",\"buffer_update_bytes\":"<<diag.bufferUpdateBytes
                 <<",\"atmosphere_transmittance_builds\":"<<diag.atmosphereTransmittanceBuilds
                 <<",\"atmosphere_multiple_builds\":"<<diag.atmosphereMultipleScatteringBuilds
                 <<",\"atmosphere_sky_builds\":"<<diag.atmosphereSkyViewBuilds
                 <<",\"atmosphere_camera_altitude_m\":"<<diag.atmosphereCameraAltitudeMeters
                 <<",\"image\":\"" <<std::filesystem::path(image).filename().string()
                 <<"\"}\n";
    }
    if(mode=="sun_coupling" && sunlightSurfaceSamples.size()==3) {
        // First compare day without an atmosphere, then day with extinction,
        // then night-side planet occlusion. A per-pixel daytime object sample
        // must not be affected by the physical sky behind the opaque box.
        const auto& clear=sunlightSurfaceSamples[0];
        const auto& day=sunlightSurfaceSamples[1];
        const auto& night=sunlightSurfaceSamples[2];
        bool decreased=false;
        for(int c=0;c<3;++c) {
            if(day[c]>clear[c]+2 || night[c]>day[c]+2)
                return fail("H3.5A sunlight brightened after extinction")?0:1;
            if(clear[c]-day[c]>=2)decreased=true;
            if(night[c]>32)
                return fail("H3.5A night-side direct Sun not occluded")?0:1;
        }
        if(!decreased)
            return fail("H3.5A direct-Sun extinction not visible on object")?0:1;
        std::cout<<"BLACK_HORIZON_H35_SURFACE PASS\n";
    }
    DestroyWindow(window);
    return 0;
}
