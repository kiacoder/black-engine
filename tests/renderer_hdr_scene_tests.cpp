// H0.2C.3B: real Renderer HDR scene -> sampled tone map -> swapchain.
// GPU readback proves a foreground triangle and the background use
// different *screen-space* scene texels, and resize preserves the path.
#include "renderer.h"
#include "camera.h"
#include "scene.h"
#include "mesh.h"
#include "black_horizon_textured_pbr.h"
#include "black_horizon_normal.h"
#include "black_horizon_gpu.h"
#include "black_horizon_atmosphere.h"
#include "gltf_import.h"
#include "gltf_render_fixture.h"
#include "rhi_test_common.h"

#include <windows.h>
#include <array>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;
    int failures = 0;
    auto check=[&](bool ok,const char* message) {
        if(!ok){std::cerr<<"FAIL: "<<message<<"\n";++failures;}
    };
    const std::string mode = argc>1 ? std::string(argv[1]) : std::string{};
    const bool materialOnly = mode=="vulkan-material";
    const bool hdrOnly = mode=="vulkan-hdr";
    const bool vk = mode=="vulkan" || materialOnly || hdrOnly;
    _putenv_s("BLACK_ENGINE_CPU_PROFILE","1");
    _putenv_s("BLACK_ENGINE_FRAME_GRAPH","1");
    _putenv_s("BLACK_ENGINE_HDR_SCENE","1");
    _putenv_s("BLACK_ENGINE_HDR_EXPOSURE","4");
    _putenv_s("BLACK_ENGINE_GPU_CULLING","0");
    _putenv_s("BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS","1");
    const wchar_t* className=vk
        ? L"BlackEngineHdrSceneVulkanTest"
        : L"BlackEngineHdrSceneD3D12Test";
    HWND hwnd=rhi_test::CreateHiddenWindow(className);
    check(hwnd!=nullptr,"HDR renderer hidden window");
    if(!hwnd)return EXIT_FAILURE;
    RECT rect{};
    GetClientRect(hwnd,&rect);
    const auto width=static_cast<std::uint32_t>(rect.right);
    const auto height=static_cast<std::uint32_t>(rect.bottom);

    black::Scene scene;
    auto mesh=std::make_shared<black::MeshData>();
    constexpr float R=1.0f,G=0.25f,B=0.0625f;
    mesh->vertices={
        {{ 0.0f,  0.9f,0.0f},{R,G,B}},
        {{ 0.9f, -0.8f,0.0f},{R,G,B}},
        {{-0.9f, -0.8f,0.0f},{R,G,B}}
    };
    mesh->indices={0,1,2};
    check(static_cast<bool>(scene.Add(black::MeshInstance{mesh})),
          "HDR test triangle in scene");

    if(!materialOnly) {
        black::Renderer renderer;
        renderer.SetVsync(false);
        renderer.SetVerificationReadbackEnabled(true);
        if(!renderer.Initialize(hwnd,width,height,
                vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D)) {
            std::cerr<<"HDR init failed: "<<renderer.LastError()<<"\n";
            ++failures;
        } else {
            black::Camera cam;
            cam.position={0,0,3};
            renderer.SetView(cam.View());
            auto projection=[&](std::uint32_t w,std::uint32_t h) {
                renderer.SetProjection(black::math::PerspectiveFovRH(
                    1.0471975512f,static_cast<float>(w)/h,0.1f,100.0f));
            };
            projection(width,height);
            auto verify=[&](std::uint32_t w,std::uint32_t h) {
                for(int pass=0;pass<3;++pass) {
                    if(!renderer.Render(scene)) {
                        std::cerr<<"HDR renderer frame failed: "
                                 <<renderer.LastError()<<"\n";
                        ++failures;
                        return;
                    }
                }
                const auto diag=renderer.Diagnostics();
                check(diag.frameGraphEnabled && diag.hdrSceneGraphEnabled,
                      "actual HDR scene graph branch executed");
                check(diag.transientTextureSlots==3 &&
                      diag.transientTexturePerSlotBytes>0 &&
                      diag.transientTextureBytes==3*diag.transientTexturePerSlotBytes,
                      "native sampled HDR transient textures are fence-pooled");
                std::vector<std::uint8_t> data;
                check(renderer.LastVerificationFramePixels(data) &&
                      data.size()>=static_cast<std::size_t>(w)*h*4u,
                      "actual swapchain pixels read back after HDR scene composite");
                if(data.size()<static_cast<std::size_t>(w)*h*4u)return;
                const auto pixel=[&](std::uint32_t x,std::uint32_t y) {
                    const auto at=(static_cast<std::size_t>(y)*w+x)*4u;
                    return std::array<int,3>{data[at],data[at+1],data[at+2]};
                };
                const auto center=pixel(w/2,h/2);
                const auto corner=pixel(4,4);
                const std::array<int,3> expectedCenter{204,128,51};
                const std::array<int,3> expectedCorner{23,31,46};
                for (std::size_t ch=0;ch<3;++ch) {
                    check(std::abs(center[ch]-expectedCenter[ch])<=5,
                          "HDR triangle: 1,0.25,0.0625 radiance at exposure 4");
                    check(std::abs(corner[ch]-expectedCorner[ch])<=5,
                          "HDR background: known linear clear at exposure 4");
                }
                std::cout<<"H0.2C.3B "<<(vk?"Vulkan":"D3D12")
                         <<" "<<w<<"x"<<h<<" foreground="
                         <<center[0]<<","<<center[1]<<","<<center[2]
                         <<" background="
                         <<corner[0]<<","<<corner[1]<<","<<corner[2]
                         <<" HDR graph="
                         <<diag.hdrSceneGraphEnabled<<"\n";
            };
            verify(width,height);
            // BEP002: same-scene off/on full-frame equality, then timing
            // with verification readback disabled.
            std::vector<std::uint8_t> graphReference,graphCached;
            renderer.SetFrameGraphCacheV1(false);
            check(renderer.Render(scene)&&renderer.LastVerificationFramePixels(graphReference),"BEP002 uncached reference frame");
            renderer.SetFrameGraphCacheV1(true);
            check(renderer.Render(scene)&&renderer.LastVerificationFramePixels(graphCached)&&
                graphReference==graphCached,"BEP002 cached full-frame exact RGBA");
            renderer.SetVerificationReadbackEnabled(false);
            const auto median=[](std::vector<std::uint64_t> a){
                std::sort(a.begin(),a.end());return double(a[a.size()/2])/1000.;
            };
            for(int run=0;run<4;++run){
                const bool enabled=run==1||run==2;
                renderer.SetFrameGraphCacheV1(enabled);
                bool ok=true;
                for(int i=0;i<4;++i)if(!renderer.Render(scene)){ok=false;break;}
                const auto before=renderer.Diagnostics();
                std::vector<std::uint64_t> resolve,prep,render;
                if(ok)for(int i=0;i<32;++i){
                    const auto start=std::chrono::steady_clock::now();
                    if(!renderer.Render(scene)){ok=false;break;}
                    render.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(
                        std::chrono::steady_clock::now()-start).count());
                    const auto d=renderer.Diagnostics();
                    resolve.push_back(d.cpuFrameGraphResolveNanoseconds);
                    prep.push_back(d.cpuFrameGraphPrepNanoseconds);
                }
                const auto after=renderer.Diagnostics();
                check(ok&&resolve.size()==32,"BEP002 timing frames");
                check(after.frameGraphCacheCompiles==before.frameGraphCacheCompiles&&
                    after.frameGraphCacheHits-before.frameGraphCacheHits==(enabled?32u:0u),"BEP002 live cache hit accounting");
                if(ok)std::cout<<"BEP002 LIVE "<<(vk?"Vulkan":"D3D12")<<" run="<<run
                    <<" enabled="<<enabled<<" resolve_us="<<median(resolve)
                    <<" prep_us="<<median(prep)<<" render_us="<<median(render)<<"\n";
            }
            renderer.SetVerificationReadbackEnabled(true);
            renderer.SetFrameGraphCacheV1(true);
            check(renderer.Render(scene)&&renderer.LastVerificationFramePixels(graphCached)&&
                graphReference==graphCached,"BEP002 exact output after timing");


            // Post-H3.4: real Renderer/FrameGraph atmosphere integration.
            // Keep the scene empty so the center sample is pure sky. Engine
            // world stays meter-scale; worldGroundY maps camera Y to the
            // physical atmosphere altitude used by the accepted H3 LUTs.
            black::Scene atmosphereScene;
            auto atmosphere=atmosphereScene.AtmosphereV1();
            atmosphere.enabled=true;
            atmosphere.worldGroundY=-100.0f; // camera y=0 -> 100 m altitude
            check(atmosphereScene.SetAtmosphereV1(atmosphere),
                  "H3 renderer atmosphere scene enabled");
            check(atmosphereScene.SetSunAnglesV1(
                      1.57079632679f,0.52359877559f),
                  "H3 renderer atmosphere daytime Sun authored");

            const auto reconciliationsBeforeAtmosphere=
                renderer.Diagnostics().sceneReconciliations;
            const auto transformsBeforeAtmosphere=
                renderer.Diagnostics().transformRefreshes;
            bool atmosphereFrameOk=renderer.Render(atmosphereScene);
            check(atmosphereFrameOk,
                  "H3 renderer atmosphere first frame submitted");
            if(!atmosphereFrameOk)
                std::cerr<<"H3 renderer atmosphere first frame failed: "
                         <<renderer.LastError()<<"\n";

            auto atmosphereDiag=renderer.Diagnostics();
            check(atmosphereDiag.atmosphereEnabled,
                  "H3 renderer atmosphere diagnostics enabled");
            check(atmosphereDiag.atmosphereTransmittanceBuilds==1 &&
                  atmosphereDiag.atmosphereMultipleScatteringBuilds==1 &&
                  atmosphereDiag.atmosphereSkyViewBuilds==1,
                  "H3 first atmosphere frame builds transmittance/MS/sky once");
            check(std::abs(
                      atmosphereDiag.atmosphereCameraAltitudeMeters-
                      100.0f)<0.01f,
                  "H3 renderer maps world ground to 100m camera altitude");

            std::vector<std::uint8_t> atmospherePixels;
            check(atmosphereFrameOk &&
                  renderer.LastVerificationFramePixels(atmospherePixels) &&
                  atmospherePixels.size()>=
                      static_cast<std::size_t>(width)*height*4u,
                  "H3 physical sky swapchain pixels read back");
            if(atmospherePixels.size()>=
               static_cast<std::size_t>(width)*height*4u) {
                const auto at=(
                    static_cast<std::size_t>(height/2u)*width+
                    width/2u)*4u;
                const std::array<int,3> actual{
                    int(atmospherePixels[at]),
                    int(atmospherePixels[at+1]),
                    int(atmospherePixels[at+2])};

                const black::horizon::Float3 cameraPosition{
                    0.0f,
                    atmosphere.settings.planetRadiusMeters+100.0f,
                    0.0f};
                const black::horizon::Float3 centerView{0.0f,0.0f,-1.0f};
                black::horizon::Float3 cpuRadiance{};
                check(black::horizon::
                          EvaluateAtmosphereBackgroundRadianceLutApproxV1(
                              atmosphere.settings,
                              atmosphereScene.LightingV1().sun,
                              cameraPosition,centerView,cpuRadiance),
                      "H3 renderer atmosphere CPU background oracle");
                std::array<int,3> expected{};
                for(std::size_t ch=0;ch<3;++ch) {
                    const float linear=(std::max)(
                        0.0f,cpuRadiance[ch])*4.0f;
                    const float mapped=linear/(1.0f+linear);
                    expected[ch]=static_cast<int>(std::lround(
                        (std::clamp)(mapped,0.0f,1.0f)*255.0f));
                    check(std::abs(actual[ch]-expected[ch])<=6,
                          "H3 Renderer physical sky matches CPU/tone-map oracle");
                }
                std::cout<<"H3 Renderer "<<(vk?"Vulkan":"D3D12")
                         <<" atmosphere center="
                         <<actual[0]<<","<<actual[1]<<","<<actual[2]
                         <<" expected="<<expected[0]<<","<<expected[1]
                         <<","<<expected[2]
                         <<" builds="
                         <<atmosphereDiag.atmosphereTransmittanceBuilds<<"/"
                         <<atmosphereDiag.atmosphereMultipleScatteringBuilds<<"/"
                         <<atmosphereDiag.atmosphereSkyViewBuilds<<"\n";
            }

            const auto steadyBefore=renderer.Diagnostics();
            check(renderer.Render(atmosphereScene),
                  "H3 renderer atmosphere steady frame");
            const auto steadyAfter=renderer.Diagnostics();
            check(steadyAfter.atmosphereTransmittanceBuilds==
                      steadyBefore.atmosphereTransmittanceBuilds &&
                  steadyAfter.atmosphereMultipleScatteringBuilds==
                      steadyBefore.atmosphereMultipleScatteringBuilds &&
                  steadyAfter.atmosphereSkyViewBuilds==
                      steadyBefore.atmosphereSkyViewBuilds,
                  "H3 steady atmosphere frame reuses all LUTs");

            const auto beforeSunEdit=renderer.Diagnostics();
            check(atmosphereScene.SetSunAnglesV1(
                      -1.57079632679f,0.26179938779f),
                  "H3 renderer atmosphere Sun-only edit");
            check(renderer.Render(atmosphereScene),
                  "H3 renderer atmosphere Sun-edit frame");
            const auto afterSunEdit=renderer.Diagnostics();
            check(afterSunEdit.atmosphereTransmittanceBuilds==
                      beforeSunEdit.atmosphereTransmittanceBuilds &&
                  afterSunEdit.atmosphereMultipleScatteringBuilds==
                      beforeSunEdit.atmosphereMultipleScatteringBuilds &&
                  afterSunEdit.atmosphereSkyViewBuilds==
                      beforeSunEdit.atmosphereSkyViewBuilds+1,
                  "H3 Sun-only edit rebuilds sky-view only");
            check(afterSunEdit.sceneReconciliations==
                      beforeSunEdit.sceneReconciliations &&
                  afterSunEdit.transformRefreshes==
                      beforeSunEdit.transformRefreshes,
                  "H3 Sun-only edit avoids scene/transform rebuild");

            const auto beforePhysicsEdit=renderer.Diagnostics();
            auto changedAtmosphere=atmosphereScene.AtmosphereV1();
            changedAtmosphere.settings.rayleighScaleHeightMeters+=100.0f;
            check(atmosphereScene.SetAtmosphereV1(changedAtmosphere),
                  "H3 renderer atmosphere physics edit");
            check(renderer.Render(atmosphereScene),
                  "H3 renderer atmosphere physics-edit frame");
            const auto afterPhysicsEdit=renderer.Diagnostics();
            check(afterPhysicsEdit.atmosphereTransmittanceBuilds==
                      beforePhysicsEdit.atmosphereTransmittanceBuilds+1 &&
                  afterPhysicsEdit.atmosphereMultipleScatteringBuilds==
                      beforePhysicsEdit.atmosphereMultipleScatteringBuilds+1 &&
                  afterPhysicsEdit.atmosphereSkyViewBuilds==
                      beforePhysicsEdit.atmosphereSkyViewBuilds+1,
                  "H3 atmosphere physics edit rebuilds full LUT dependency chain");
            check(afterPhysicsEdit.sceneReconciliations==
                      beforePhysicsEdit.sceneReconciliations &&
                  afterPhysicsEdit.transformRefreshes==
                      beforePhysicsEdit.transformRefreshes,
                  "H3 atmosphere-only edit avoids scene/transform rebuild");
            check(afterPhysicsEdit.sceneReconciliations>=
                      reconciliationsBeforeAtmosphere &&
                  afterPhysicsEdit.transformRefreshes>=
                      transformsBeforeAtmosphere,
                  "H3 atmosphere diagnostics remain monotonic");

            const auto beforeAltitudeEdit=renderer.Diagnostics();
            cam.position.y=20.0f;
            renderer.SetView(cam.View());
            check(renderer.Render(atmosphereScene),
                  "H3 renderer atmosphere camera-altitude frame");
            const auto afterAltitudeEdit=renderer.Diagnostics();
            check(afterAltitudeEdit.atmosphereTransmittanceBuilds==
                      beforeAltitudeEdit.atmosphereTransmittanceBuilds &&
                  afterAltitudeEdit.atmosphereMultipleScatteringBuilds==
                      beforeAltitudeEdit.atmosphereMultipleScatteringBuilds &&
                  afterAltitudeEdit.atmosphereSkyViewBuilds==
                      beforeAltitudeEdit.atmosphereSkyViewBuilds+1,
                  "H3 camera-altitude edit rebuilds sky-view only");
            check(std::abs(
                      afterAltitudeEdit.atmosphereCameraAltitudeMeters-
                      120.0f)<0.01f,
                  "H3 camera altitude updates atmosphere view state");
            check(afterAltitudeEdit.sceneReconciliations==
                      beforeAltitudeEdit.sceneReconciliations &&
                  afterAltitudeEdit.transformRefreshes==
                      beforeAltitudeEdit.transformRefreshes,
                  "H3 camera-altitude edit avoids scene/transform rebuild");
            cam.position.y=0.0f;
            renderer.SetView(cam.View());

            const auto newWidth=(std::max)(width/2u,128u);
            const auto newHeight=(std::max)(height/2u,96u);
            if(renderer.Resize(newWidth,newHeight)) {
                projection(newWidth,newHeight);
                const auto beforeResizeGraph=renderer.Diagnostics().frameGraphCacheCompiles;
                verify(newWidth,newHeight);
                check(renderer.Diagnostics().frameGraphCacheCompiles>beforeResizeGraph,
                    "BEP002 resized resource shape requires new plan");
            } else {
                std::cerr<<"HDR resize failed: "<<renderer.LastError()<<"\n";
                ++failures;
            }
        }
    }

    // H1.0B.4: real immutable scene material -> CPU RGBA8 sRGB upload ->
    // UV0/normal GGX draw in the actual Renderer HDR path.
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","1");
    const wchar_t* materialClassName=vk
        ? L"BlackEngineHdrMaterialVulkanTest"
        : L"BlackEngineHdrMaterialD3D12Test";
    HWND materialHwnd=hdrOnly ? nullptr :
        rhi_test::CreateHiddenWindow(materialClassName);
    check(hdrOnly || materialHwnd!=nullptr,
          "H1.0B.4 material renderer hidden window");
    if(materialHwnd) {
        RECT materialRect{};
        GetClientRect(materialHwnd,&materialRect);
        const auto materialWidth=static_cast<std::uint32_t>(materialRect.right);
        const auto materialHeight=static_cast<std::uint32_t>(materialRect.bottom);
        black::Scene texturedScene;
        auto texturedMesh=std::make_shared<black::MeshData>();
        texturedMesh->vertices={
            {{ 0.0f,  0.9f,0.0f},{1,1,1}},
            {{ 0.9f, -0.8f,0.0f},{1,1,1}},
            {{-0.9f, -0.8f,0.0f},{1,1,1}}
        };
        // H1.0F.3: keep the legacy material test front-facing under the
        // glTF/native CCW convention.
        texturedMesh->indices={0,2,1};
        texturedMesh->normals={{0,0,1},{0,0,1},{0,0,1}};
        texturedMesh->texcoords0={{0.5f,0.5f},{0.5f,0.5f},{0.5f,0.5f}};
        auto material=std::make_shared<black::horizon::MaterialAssetV1>();
        material->baseColorFactor={0.75f,0.5f,1.0f,1.0f};
        material->metallicFactor=0.2f;
        material->roughnessFactor=0.45f;
        material->wrapU=black::horizon::TextureAddressV1::Clamp;
        material->wrapV=black::horizon::TextureAddressV1::Clamp;
        material->baseColor.width=1;
        material->baseColor.height=1;
        material->baseColor.encoding=black::horizon::ColorEncodingV1::SRGB;
        material->baseColor.rgba={188,137,89,255};
        texturedMesh->material=material;
        const auto texturedEntity=texturedScene.Add(black::MeshInstance{texturedMesh});
        check(static_cast<bool>(texturedEntity),
              "H1.0B.4 textured material triangle in scene");

        {
        black::Renderer renderer;
        renderer.SetVsync(false);
        renderer.SetVerificationReadbackEnabled(true);
        if(!renderer.Initialize(materialHwnd,materialWidth,materialHeight,
                vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D)) {
            std::cerr<<"H1.0B.4 renderer init failed: "<<renderer.LastError()<<"\n";
            ++failures;
        } else {
            black::Camera cam;
            cam.position={0,0,3};
            renderer.SetView(cam.View());
            renderer.SetProjection(black::math::PerspectiveFovRH(
                1.0471975512f,static_cast<float>(materialWidth)/materialHeight,
                0.1f,100.0f));
            for(int pass=0;pass<3;++pass) {
                if(!renderer.Render(texturedScene)) {
                    std::cerr<<"H1.0B.4 renderer frame failed: "
                             <<renderer.LastError()<<"\n";
                    ++failures;
                    break;
                }
            }
            const auto diag=renderer.Diagnostics();
            check(diag.blackHorizonLitDrawCalls>0,
                  "H1.0B.4 actual Black-Horizon material draw submitted");
            const auto b4SceneLighting=texturedScene.LightingV1();
            std::vector<std::uint8_t> data;
            check(renderer.LastVerificationFramePixels(data) &&
                  data.size()>=static_cast<std::size_t>(materialWidth)*materialHeight*4u,
                  "H1.0B.4 textured swapchain pixels read back");
            if(data.size()>=static_cast<std::size_t>(materialWidth)*materialHeight*4u) {
                const auto at=(static_cast<std::size_t>(materialHeight/2u)*materialWidth+
                               materialWidth/2u)*4u;
                black::horizon::TexturedPbrMaterialV1 expectedMaterial{};
                expectedMaterial.baseColorFactor={0.75f,0.5f,1.0f};
                expectedMaterial.metallic=0.2f;
                expectedMaterial.perceptualRoughness=0.45f;
                const auto& light=b4SceneLighting.sun.directional;
                const black::horizon::Float3 texel{
                    black::horizon::SrgbUnormToLinearV1(188),
                    black::horizon::SrgbUnormToLinearV1(137),
                    black::horizon::SrgbUnormToLinearV1(89)};
                const auto radiance=black::horizon::EvaluateTexturedPbrV1(
                    expectedMaterial,light,{0,0,1},{0,0,1},texel,{0,0,0});
                std::array<int,3> expected{};
                for(std::size_t ch=0;ch<3;++ch) {
                    const float exposed=radiance[ch]*4.0f;
                    expected[ch]=static_cast<int>(std::lround(
                        255.0f*exposed/(1.0f+exposed)));
                    check(std::abs(int(data[at+ch])-expected[ch])<=8,
                          "H1.0B.4 scene material GPU/CPU HDR parity");
                }
                std::cout<<"H1.0B.4 "<<(vk?"Vulkan":"D3D12")
                         <<" scene material center="
                         <<int(data[at])<<","<<int(data[at+1])<<","<<int(data[at+2])
                         <<" expected="<<expected[0]<<","<<expected[1]<<","<<expected[2]
                         <<"\n";
            }

            // H1.0B.5: switch the live scene to a Repeat/Repeat material with
            // UV=(1.25,1.25). A 2x2 linear image must wrap to its top-left
            // texel center instead of clamping to bottom-right.
            check(texturedScene.Remove(texturedEntity),
                  "H1.0B.5 remove Clamp material entity");
            auto repeatMesh=std::make_shared<black::MeshData>();
            repeatMesh->vertices=texturedMesh->vertices;
            repeatMesh->indices=texturedMesh->indices;
            repeatMesh->normals=texturedMesh->normals;
            repeatMesh->texcoords0={{1.25f,1.25f},{1.25f,1.25f},{1.25f,1.25f}};
            auto repeatMaterial=std::make_shared<black::horizon::MaterialAssetV1>();
            repeatMaterial->baseColorFactor={1,1,1,1};
            repeatMaterial->metallicFactor=0.0f;
            repeatMaterial->roughnessFactor=0.5f;
            repeatMaterial->wrapU=black::horizon::TextureAddressV1::Repeat;
            repeatMaterial->wrapV=black::horizon::TextureAddressV1::Repeat;
            repeatMaterial->baseColor.width=2;
            repeatMaterial->baseColor.height=2;
            repeatMaterial->baseColor.encoding=black::horizon::ColorEncodingV1::Linear;
            repeatMaterial->baseColor.rgba={
                64,192,32,255, 230,20,10,255,
                10,30,220,255, 250,240,20,255
            };
            repeatMesh->material=repeatMaterial;
            const auto repeatEntity=texturedScene.Add(black::MeshInstance{repeatMesh});
            check(static_cast<bool>(repeatEntity),
                  "H1.0B.5 Repeat/Repeat material triangle in scene");
            bool repeatFramesOk=true;
            for(int pass=0;pass<3;++pass) {
                if(!renderer.Render(texturedScene)) {
                    std::cerr<<"H1.0B.5 Repeat renderer frame failed: "
                             <<renderer.LastError()<<"\n";
                    ++failures;
                    repeatFramesOk=false;
                    break;
                }
            }
            data.clear();
            check(repeatFramesOk && renderer.LastVerificationFramePixels(data) &&
                  data.size()>=static_cast<std::size_t>(materialWidth)*materialHeight*4u,
                  "H1.0B.5 Repeat material swapchain pixels read back");
            if(repeatFramesOk &&
               data.size()>=static_cast<std::size_t>(materialWidth)*materialHeight*4u) {
                const auto at=(static_cast<std::size_t>(materialHeight/2u)*materialWidth+
                               materialWidth/2u)*4u;
                black::horizon::TexturedPbrMaterialV1 expectedMaterial{};
                expectedMaterial.baseColorFactor={1,1,1};
                expectedMaterial.metallic=0.0f;
                expectedMaterial.perceptualRoughness=0.5f;
                black::horizon::DirectionalLight light{};
                light.directionToLight={0.45f,0.78f,0.55f};
                light.illuminanceLux=3.6f;
                const black::horizon::Float3 wrappedTexel{
                    64.0f/255.0f,192.0f/255.0f,32.0f/255.0f};
                const auto radiance=black::horizon::EvaluateTexturedPbrV1(
                    expectedMaterial,light,{0,0,1},{0,0,1},
                    wrappedTexel,{0,0,0});
                std::array<int,3> expected{};
                for(std::size_t ch=0;ch<3;++ch) {
                    const float exposed=radiance[ch]*4.0f;
                    expected[ch]=static_cast<int>(std::lround(
                        255.0f*exposed/(1.0f+exposed)));
                    check(std::abs(int(data[at+ch])-expected[ch])<=8,
                          "H1.0B.5 Renderer Repeat/Repeat GPU/CPU parity");
                }
                std::cout<<"H1.0B.5 "<<(vk?"Vulkan":"D3D12")
                         <<" Repeat/Repeat center="
                         <<int(data[at])<<","<<int(data[at+1])<<","<<int(data[at+2])
                         <<" expected="<<expected[0]<<","<<expected[1]<<","<<expected[2]
                         <<"\n";
            }

            // H1.0C.3: real GLB -> first-party JSON/accessor import ->
            // first-party PNG/DEFLATE decode -> immutable MaterialAsset ->
            // the same native HDR material path. Delete the source file
            // before rendering to prove the scene owns all imported bytes.
            check(texturedScene.Remove(repeatEntity),
                  "H1.0C.3 remove prior Repeat material entity");
            const auto glbPath=std::filesystem::temp_directory_path()/
                (vk ? "black_engine_h1_0c2_vulkan.glb" :
                      "black_engine_h1_0c2_d3d12.glb");
            check(gltf_render_fixture::WriteGlb(glbPath),
                  "H1.0C.3 generated GLB fixture written");
            black::MeshData importedData;
            std::string importError;
            const auto importResult=black::ImportGlbMeshV1(
                glbPath.wstring(),importedData,importError);
            check(static_cast<bool>(importResult),
                  "H1.0C.3 first-party GLB+PNG import succeeds");
            std::error_code removeError;
            std::filesystem::remove(glbPath,removeError);
            check(!importResult || (importedData.material &&
                  importedData.material->baseColor.width==2 &&
                  importedData.material->baseColor.height==2 &&
                  importedData.material->baseColor.encoding==
                      black::horizon::ColorEncodingV1::SRGB &&
                  importedData.material->metallicRoughness.width==2 &&
                  importedData.material->metallicRoughness.height==2 &&
                  importedData.material->metallicRoughness.encoding==
                      black::horizon::ColorEncodingV1::Linear),
                  "H1.0C.3 imported sRGB base + linear metallic/roughness owned by material");

            bool importedFramesOk=static_cast<bool>(importResult);
            black::EntityHandle importedEntity{};
            std::shared_ptr<black::MeshData> importedMesh;
            if(importedFramesOk) {
                importedMesh=std::make_shared<black::MeshData>(
                    std::move(importedData));
                importedEntity=texturedScene.Add(
                    black::MeshInstance{importedMesh});
                check(static_cast<bool>(importedEntity),
                      "H1.0C.3 imported GLB mesh accepted by Scene");
                importedFramesOk=static_cast<bool>(importedEntity);
            }
            for(int pass=0;importedFramesOk && pass<3;++pass) {
                if(!renderer.Render(texturedScene)) {
                    std::cerr<<"H1.0C.3 imported renderer frame failed: "
                             <<renderer.LastError()<<"\n";
                    ++failures;
                    importedFramesOk=false;
                }
            }
            data.clear();
            check(importedFramesOk && renderer.LastVerificationFramePixels(data) &&
                  data.size()>=static_cast<std::size_t>(materialWidth)*materialHeight*4u,
                  "H1.0C.3 imported GLB swapchain pixels read back");
            if(importedFramesOk &&
               data.size()>=static_cast<std::size_t>(materialWidth)*materialHeight*4u) {
                const auto at=(static_cast<std::size_t>(materialHeight/2u)*materialWidth+
                               materialWidth/2u)*4u;
                black::horizon::TexturedPbrMaterialV1 expectedMaterial{};
                expectedMaterial.baseColorFactor={0.5f,0.25f,1.0f};
                // The fixture deliberately reuses encoded bytes for both
                // textures. Base color is sRGB-decoded; packed MR remains
                // linear UNORM with glTF G=roughness, B=metallic semantics.
                expectedMaterial.metallic=0.7f*(30.0f/255.0f);
                expectedMaterial.perceptualRoughness=0.8f*(20.0f/255.0f);
                black::horizon::DirectionalLight light{};
                light.directionToLight={0.45f,0.78f,0.55f};
                light.illuminanceLux=3.6f;
                const black::horizon::Float3 importedTexel{
                    black::horizon::SrgbUnormToLinearV1(10),
                    black::horizon::SrgbUnormToLinearV1(20),
                    black::horizon::SrgbUnormToLinearV1(30)};
                const auto radiance=black::horizon::EvaluateTexturedPbrV1(
                    expectedMaterial,light,{0,0,1},{0,0,1},
                    importedTexel,{0,0,0});
                std::array<int,3> expected{};
                for(std::size_t ch=0;ch<3;++ch) {
                    const float exposed=radiance[ch]*4.0f;
                    expected[ch]=static_cast<int>(std::lround(
                        255.0f*exposed/(1.0f+exposed)));
                    check(std::abs(int(data[at+ch])-expected[ch])<=8,
                          "H1.0C.3 imported GLB GPU/CPU HDR parity");
                }
                std::cout<<"H1.0C.3 "<<(vk?"Vulkan":"D3D12")
                         <<" imported GLB center="
                         <<int(data[at])<<","<<int(data[at+1])<<","<<int(data[at+2])
                         <<" expected="<<expected[0]<<","<<expected[1]<<","<<expected[2]
                         <<"\n";
            }

            // H1.0F.2: MASK coverage uses factor alpha * sampled base
            // alpha. Capture the empty HDR/tone-map background, then prove a
            // rejected fragment leaves it unchanged and a kept fragment
            // preserves the accepted C.3 RGB shading.
            check(!importedEntity || texturedScene.Remove(importedEntity),
                  "H1.0F.2 remove C.3 imported material entity");
            std::array<int,3> maskBackground{};
            bool maskFramesOk=importedFramesOk && importedMesh &&
                static_cast<bool>(importedMesh->material);
            for(int pass=0;maskFramesOk && pass<3;++pass) {
                if(!renderer.Render(texturedScene)) {
                    std::cerr<<"H1.0F.2 background frame failed: "
                             <<renderer.LastError()<<"\n";
                    ++failures;
                    maskFramesOk=false;
                }
            }
            data.clear();
            check(maskFramesOk && renderer.LastVerificationFramePixels(data) &&
                  data.size()>=static_cast<std::size_t>(materialWidth)*
                              materialHeight*4u,
                  "H1.0F.2 empty material background read back");
            if(maskFramesOk &&
               data.size()>=static_cast<std::size_t>(materialWidth)*
                            materialHeight*4u) {
                const auto at=(
                    static_cast<std::size_t>(materialHeight/2u)*
                    materialWidth+materialWidth/2u)*4u;
                maskBackground={
                    int(data[at]),int(data[at+1]),int(data[at+2])};
            }

            const auto runMaskCase=[&](float factorAlpha,float cutoff,
                                      bool expectVisible,const char* label) {
                if(!maskFramesOk || !importedMesh) return;
                auto maskedMesh=std::make_shared<black::MeshData>(*importedMesh);
                auto maskedMaterial=
                    std::make_shared<black::horizon::MaterialAssetV1>(
                        *importedMesh->material);
                maskedMaterial->alphaMode=black::horizon::AlphaModeV1::Mask;
                maskedMaterial->alphaCutoff=cutoff;
                maskedMaterial->baseColorFactor[3]=factorAlpha;
                maskedMesh->material=maskedMaterial;
                const auto entity=texturedScene.Add(
                    black::MeshInstance{maskedMesh});
                check(static_cast<bool>(entity),label);
                bool ok=static_cast<bool>(entity);
                for(int pass=0;ok && pass<3;++pass) {
                    if(!renderer.Render(texturedScene)) {
                        std::cerr<<"H1.0F.2 "<<label<<" frame failed: "
                                 <<renderer.LastError()<<"\n";
                        ++failures;
                        ok=false;
                    }
                }
                data.clear();
                check(ok && renderer.LastVerificationFramePixels(data) &&
                      data.size()>=static_cast<std::size_t>(materialWidth)*
                                  materialHeight*4u,
                      "H1.0F.2 MASK pixels read back");
                if(ok && data.size()>=
                         static_cast<std::size_t>(materialWidth)*
                         materialHeight*4u) {
                    const auto at=(
                        static_cast<std::size_t>(materialHeight/2u)*
                        materialWidth+materialWidth/2u)*4u;
                    const std::array<int,3> actual{
                        int(data[at]),int(data[at+1]),int(data[at+2])};
                    if(expectVisible) {
                        const std::array<int,3> expected{1,1,7};
                        for(std::size_t ch=0;ch<3;++ch)
                            check(std::abs(actual[ch]-expected[ch])<=1,
                                  "H1.0F.2 visible MASK preserves opaque C.3 shading");
                    } else {
                        for(std::size_t ch=0;ch<3;++ch)
                            check(actual[ch]==maskBackground[ch],
                                  "H1.0F.2 rejected MASK preserves background exactly");
                    }
                    std::cout<<"H1.0F.2 "<<(vk?"Vulkan":"D3D12")
                             <<" "<<label<<" center="
                             <<actual[0]<<","<<actual[1]<<","<<actual[2]
                             <<" background="<<maskBackground[0]<<","
                             <<maskBackground[1]<<","<<maskBackground[2]
                             <<"\n";
                }
                if(entity) check(texturedScene.Remove(entity),
                                 "H1.0F.2 remove MASK entity");
            };
            runMaskCase(0.25f,0.5f,false,"mask-reject");
            runMaskCase(0.75f,0.5f,true,"mask-keep");

            // H1.0F.3: reverse the accepted C.3 triangle winding without
            // changing its authored +Z normals. Core glTF single-sided
            // material must cull it; double-sided must rasterize it and flip
            // the true back-face shading normal before lighting.
            const auto runSidedCase=[&](bool doubleSided,
                                        const char* label) {
                bool framesOk=importedFramesOk && importedMesh &&
                    static_cast<bool>(importedMesh->material) &&
                    importedMesh->indices.size()>=3u;
                black::EntityHandle entity{};
                if(framesOk) {
                    auto mesh=std::make_shared<black::MeshData>(*importedMesh);
                    std::swap(mesh->indices[1],mesh->indices[2]);
                    auto sidedMaterial=
                        std::make_shared<black::horizon::MaterialAssetV1>(
                            *importedMesh->material);
                    sidedMaterial->alphaMode=
                        black::horizon::AlphaModeV1::Opaque;
                    sidedMaterial->baseColorFactor[3]=1.0f;
                    sidedMaterial->doubleSided=doubleSided;
                    mesh->material=sidedMaterial;
                    entity=texturedScene.Add(black::MeshInstance{mesh});
                    check(static_cast<bool>(entity),
                          "H1.0F.3 reversed-winding material accepted by Scene");
                    framesOk=static_cast<bool>(entity);
                }
                for(int pass=0;framesOk && pass<3;++pass) {
                    if(!renderer.Render(texturedScene)) {
                        std::cerr<<"H1.0F.3 "<<label
                                 <<" renderer frame failed: "
                                 <<renderer.LastError()<<"\n";
                        ++failures;
                        framesOk=false;
                    }
                }
                data.clear();
                check(framesOk &&
                      renderer.LastVerificationFramePixels(data) &&
                      data.size()>=static_cast<std::size_t>(materialWidth)*
                                  materialHeight*4u,
                      "H1.0F.3 sidedness pixels read back");
                if(framesOk &&
                   data.size()>=static_cast<std::size_t>(materialWidth)*
                                materialHeight*4u) {
                    const auto at=(
                        static_cast<std::size_t>(materialHeight/2u)*
                        materialWidth+materialWidth/2u)*4u;
                    const std::array<int,3> actual{
                        int(data[at]),int(data[at+1]),int(data[at+2])};
                    if(doubleSided) {
                        for(std::size_t ch=0;ch<3;++ch)
                            check(actual[ch]<=1,
                                  "H1.0F.3 double-sided back face flips normal and rejects direct light");
                    } else {
                        for(std::size_t ch=0;ch<3;++ch)
                            check(actual[ch]==maskBackground[ch],
                                  "H1.0F.3 single-sided back face is culled");
                    }
                    std::cout<<"H1.0F.3 "<<(vk?"Vulkan":"D3D12")
                             <<" "<<label<<" center="
                             <<actual[0]<<","<<actual[1]<<","<<actual[2]
                             <<" background="<<maskBackground[0]<<","
                             <<maskBackground[1]<<","<<maskBackground[2]
                             <<"\n";
                }
                if(entity) check(texturedScene.Remove(entity),
                                 "H1.0F.3 remove sidedness entity");
            };
            runSidedCase(false,"single-sided-backface");
            runSidedCase(true,"double-sided-backface");

            // H1.0F.4: BLEND draws are separated from OPAQUE/MASK, sorted
            // back-to-front, depth-tested with depth writes disabled, then
            // straight-alpha blended in linear HDR. Deliberately add the near
            // green triangle first and the far red triangle second so scene
            // insertion order is wrong. Correct output requires sorting.
            bool blendFramesOk=importedFramesOk && importedMesh &&
                static_cast<bool>(importedMesh->material);
            black::EntityHandle blendNearEntity{};
            black::EntityHandle blendFarEntity{};
            if(blendFramesOk) {
                const auto makeBlendMesh=[&](
                    const std::array<float,3>& emissive) {
                    auto mesh=std::make_shared<black::MeshData>(*importedMesh);
                    mesh->normals.assign(mesh->vertices.size(),
                                         black::MeshNormal{0,0,-1});
                    auto blendMaterial=
                        std::make_shared<black::horizon::MaterialAssetV1>(
                            *importedMesh->material);
                    blendMaterial->alphaMode=
                        black::horizon::AlphaModeV1::Blend;
                    blendMaterial->baseColorFactor[3]=0.5f;
                    blendMaterial->doubleSided=false;
                    blendMaterial->emissiveFactor=emissive;
                    // Factor-only emissive isolates blend/order math.
                    blendMaterial->emissive={};
                    mesh->material=blendMaterial;
                    return mesh;
                };

                auto nearMesh=makeBlendMesh({0.0f,0.20f,0.0f});
                auto farMesh=makeBlendMesh({0.20f,0.0f,0.0f});
                blendNearEntity=texturedScene.Add(
                    black::MeshInstance{nearMesh});
                blendFarEntity=texturedScene.Add(
                    black::MeshInstance{farMesh});
                check(static_cast<bool>(blendNearEntity) &&
                      static_cast<bool>(blendFarEntity),
                      "H1.0F.4 near/far BLEND meshes accepted by Scene");

                auto nearWorld=black::math::Identity();
                nearWorld.at(3,2)=0.30f;
                auto farWorld=black::math::Identity();
                farWorld.at(3,2)=-0.50f;
                check(!blendNearEntity ||
                      texturedScene.UpdateTransform(
                          blendNearEntity,nearWorld),
                      "H1.0F.4 near BLEND transform accepted");
                check(!blendFarEntity ||
                      texturedScene.UpdateTransform(
                          blendFarEntity,farWorld),
                      "H1.0F.4 far BLEND transform accepted");
                blendFramesOk=static_cast<bool>(blendNearEntity) &&
                              static_cast<bool>(blendFarEntity);
            }
            for(int pass=0;blendFramesOk && pass<3;++pass) {
                if(!renderer.Render(texturedScene)) {
                    std::cerr<<"H1.0F.4 BLEND renderer frame failed: "
                             <<renderer.LastError()<<"\n";
                    ++failures;
                    blendFramesOk=false;
                }
            }
            data.clear();
            check(blendFramesOk &&
                  renderer.LastVerificationFramePixels(data) &&
                  data.size()>=static_cast<std::size_t>(materialWidth)*
                              materialHeight*4u,
                  "H1.0F.4 BLEND pixels read back");
            if(blendFramesOk &&
               data.size()>=static_cast<std::size_t>(materialWidth)*
                            materialHeight*4u) {
                const auto at=(
                    static_cast<std::size_t>(materialHeight/2u)*
                    materialWidth+materialWidth/2u)*4u;

                // HDR clear=(0.025,0.035,0.055). Far red alpha .5 first,
                // then near green alpha .5:
                // C1=far*.5+clear*.5; C2=near*.5+C1*.5.
                const std::array<float,3> clear{
                    0.025f,0.035f,0.055f};
                const std::array<float,3> farRadiance{
                    0.20f,0.0f,0.0f};
                const std::array<float,3> nearRadiance{
                    0.0f,0.20f,0.0f};
                std::array<int,3> expected{};
                for(std::size_t ch=0;ch<3;++ch) {
                    const float afterFar=
                        farRadiance[ch]*0.5f+clear[ch]*0.5f;
                    const float hdr=
                        nearRadiance[ch]*0.5f+afterFar*0.5f;
                    const float exposed=hdr*4.0f;
                    expected[ch]=static_cast<int>(std::lround(
                        255.0f*exposed/(1.0f+exposed)));
                    check(std::abs(int(data[at+ch])-expected[ch])<=3,
                          "H1.0F.4 sorted straight-alpha HDR parity");
                }
                std::cout<<"H1.0F.4 "<<(vk?"Vulkan":"D3D12")
                         <<" sorted BLEND center="
                         <<int(data[at])<<","<<int(data[at+1])<<","
                         <<int(data[at+2])<<" expected="
                         <<expected[0]<<","<<expected[1]<<","
                         <<expected[2]<<"\n";
            }
            check(!blendNearEntity ||
                  texturedScene.Remove(blendNearEntity),
                  "H1.0F.4 remove near BLEND entity");
            check(!blendFarEntity ||
                  texturedScene.Remove(blendFarEntity),
                  "H1.0F.4 remove far BLEND entity");

            // H1.0F.4 depth-write probe. Object-center sorting is
            // deliberately made to draw near-green first and far-red second,
            // while the center pixel is physically nearer on green. The
            // farther red fragment can still contribute only if the first
            // transparent draw did not write depth.
            bool blendDepthFramesOk=importedFramesOk && importedMesh &&
                static_cast<bool>(importedMesh->material) &&
                importedMesh->vertices.size()==3u;
            black::EntityHandle blendDepthNear{};
            black::EntityHandle blendDepthFar{};
            if(blendDepthFramesOk) {
                const auto makeDepthProbe=[&](
                    bool nearProbe,
                    const std::array<float,3>& emissive) {
                    auto mesh=std::make_shared<black::MeshData>(*importedMesh);
                    mesh->normals.assign(mesh->vertices.size(),
                                         black::MeshNormal{0,0,-1});
                    // Deliberately make object-center sorting and
                    // center-pixel depth disagree. At x=y=0 the triangle
                    // barycentrics are (0.3,0.3,0.4):
                    // green center Z = +0.08 (physically nearer) while its
                    // AABB center Z = -0.10, so object sorting draws it first;
                    // red center Z = -0.08 (farther) while its AABB center
                    // Z = +0.10, so it draws second.
                    if(nearProbe) {
                        mesh->vertices[0].position[2]=-1.0f;
                        mesh->vertices[1].position[2]=0.2f;
                        mesh->vertices[2].position[2]=0.8f;
                    } else {
                        mesh->vertices[0].position[2]=1.0f;
                        mesh->vertices[1].position[2]=-0.2f;
                        mesh->vertices[2].position[2]=-0.8f;
                    }
                    auto material=
                        std::make_shared<black::horizon::MaterialAssetV1>(
                            *importedMesh->material);
                    material->alphaMode=black::horizon::AlphaModeV1::Blend;
                    material->baseColorFactor[3]=0.5f;
                    material->doubleSided=false;
                    material->emissiveFactor=emissive;
                    material->emissive={};
                    mesh->material=material;
                    return mesh;
                };
                blendDepthNear=texturedScene.Add(black::MeshInstance{
                    makeDepthProbe(true,{0.0f,0.20f,0.0f})});
                blendDepthFar=texturedScene.Add(black::MeshInstance{
                    makeDepthProbe(false,{0.20f,0.0f,0.0f})});
                check(static_cast<bool>(blendDepthNear) &&
                      static_cast<bool>(blendDepthFar),
                      "H1.0F.4 depth-write probe meshes accepted by Scene");
                blendDepthFramesOk=static_cast<bool>(blendDepthNear) &&
                                   static_cast<bool>(blendDepthFar);
            }
            for(int pass=0;blendDepthFramesOk && pass<3;++pass) {
                if(!renderer.Render(texturedScene)) {
                    std::cerr<<"H1.0F.4 depth-write probe frame failed: "
                             <<renderer.LastError()<<"\n";
                    ++failures;
                    blendDepthFramesOk=false;
                }
            }
            data.clear();
            check(blendDepthFramesOk &&
                  renderer.LastVerificationFramePixels(data) &&
                  data.size()>=static_cast<std::size_t>(materialWidth)*
                              materialHeight*4u,
                  "H1.0F.4 depth-write probe pixels read back");
            if(blendDepthFramesOk &&
               data.size()>=static_cast<std::size_t>(materialWidth)*
                            materialHeight*4u) {
                const auto at=(
                    static_cast<std::size_t>(materialHeight/2u)*
                    materialWidth+materialWidth/2u)*4u;
                // Stable tie order is near green then farther red. If green
                // wrote depth, red would fail and this reference would miss.
                const std::array<float,3> clear{
                    0.025f,0.035f,0.055f};
                const std::array<float,3> nearRadiance{
                    0.0f,0.20f,0.0f};
                const std::array<float,3> farRadiance{
                    0.20f,0.0f,0.0f};
                std::array<int,3> expected{};
                for(std::size_t ch=0;ch<3;++ch) {
                    const float afterNear=
                        nearRadiance[ch]*0.5f+clear[ch]*0.5f;
                    const float hdr=
                        farRadiance[ch]*0.5f+afterNear*0.5f;
                    const float exposed=hdr*4.0f;
                    expected[ch]=static_cast<int>(std::lround(
                        255.0f*exposed/(1.0f+exposed)));
                    check(std::abs(int(data[at+ch])-expected[ch])<=3,
                          "H1.0F.4 transparent depth writes are disabled");
                }
                std::cout<<"H1.0F.4 "<<(vk?"Vulkan":"D3D12")
                         <<" depth-write-off center="
                         <<int(data[at])<<","<<int(data[at+1])<<","
                         <<int(data[at+2])<<" expected="
                         <<expected[0]<<","<<expected[1]<<","
                         <<expected[2]<<"\n";
            }
            check(!blendDepthNear ||
                  texturedScene.Remove(blendDepthNear),
                  "H1.0F.4 remove near depth-write probe");
            check(!blendDepthFar ||
                  texturedScene.Remove(blendDepthFar),
                  "H1.0F.4 remove far depth-write probe");

            // H1.0G / H2: the Scene owns the sun. Render the accepted C.3
            // material with the default scene sun, then rotate only the sun
            // behind its +Z surface. The live edit must repack the material
            // UBO without reconciling geometry.
            const auto defaultSceneLighting=texturedScene.LightingV1();
            bool sunFramesOk=importedFramesOk && importedMesh &&
                static_cast<bool>(importedMesh->material);
            black::EntityHandle sunEntity{};
            if(sunFramesOk) {
                auto sunMesh=std::make_shared<black::MeshData>(*importedMesh);
                auto sunMaterial=
                    std::make_shared<black::horizon::MaterialAssetV1>(
                        *importedMesh->material);
                sunMaterial->alphaMode=black::horizon::AlphaModeV1::Opaque;
                sunMaterial->baseColorFactor[3]=1.0f;
                sunMaterial->doubleSided=false;
                sunMaterial->emissiveFactor={0.0f,0.0f,0.0f};
                sunMaterial->emissive={};
                sunMesh->material=sunMaterial;
                sunEntity=texturedScene.Add(black::MeshInstance{sunMesh});
                check(static_cast<bool>(sunEntity),
                      "H1.0G scene-sun material accepted by Scene");
                sunFramesOk=static_cast<bool>(sunEntity);
            }
            for(int pass=0;sunFramesOk && pass<3;++pass) {
                if(!renderer.Render(texturedScene)) {
                    std::cerr<<"H1.0G default scene-sun frame failed: "
                             <<renderer.LastError()<<"\n";
                    ++failures;
                    sunFramesOk=false;
                }
            }
            data.clear();
            check(sunFramesOk &&
                  renderer.LastVerificationFramePixels(data) &&
                  data.size()>=static_cast<std::size_t>(materialWidth)*
                              materialHeight*4u,
                  "H1.0G default scene-sun pixels read back");
            if(sunFramesOk &&
               data.size()>=static_cast<std::size_t>(materialWidth)*
                            materialHeight*4u) {
                const auto at=(
                    static_cast<std::size_t>(materialHeight/2u)*
                    materialWidth+materialWidth/2u)*4u;
                const std::array<int,3> expected{1,1,7};
                for(std::size_t ch=0;ch<3;++ch)
                    check(std::abs(int(data[at+ch])-expected[ch])<=1,
                          "H1.0G default Scene sun preserves C.3 shading");
                std::cout<<"H1.0G "<<(vk?"Vulkan":"D3D12")
                         <<" default-sun center="
                         <<int(data[at])<<","<<int(data[at+1])<<","
                         <<int(data[at+2])<<"\n";
            }

            const auto beforeSunEdit=renderer.Diagnostics();
            check(!sunEntity || texturedScene.SetSunAnglesV1(
                      3.14159265359f,0.0f),
                  "H1.0G rotate Scene sun behind surface");
            bool rotatedSunOk=sunFramesOk && static_cast<bool>(sunEntity);
            if(rotatedSunOk && !renderer.Render(texturedScene)) {
                std::cerr<<"H1.0G rotated scene-sun frame failed: "
                         <<renderer.LastError()<<"\n";
                ++failures;
                rotatedSunOk=false;
            }
            const auto afterSunEdit=renderer.Diagnostics();
            check(!rotatedSunOk ||
                  afterSunEdit.sceneReconciliations==
                      beforeSunEdit.sceneReconciliations,
                  "H1.0G lighting-only edit avoids geometry reconciliation");
            check(!rotatedSunOk ||
                  afterSunEdit.transformRefreshes==
                      beforeSunEdit.transformRefreshes,
                  "H1.0G lighting-only edit avoids transform refresh");
            check(!rotatedSunOk ||
                  afterSunEdit.bufferUpdateBytes==
                      sizeof(black::horizon::GpuDirectionalLightingV1),
                  "H1.0G lighting-only edit updates one 64-byte Scene-light UBO");
            data.clear();
            check(rotatedSunOk &&
                  renderer.LastVerificationFramePixels(data) &&
                  data.size()>=static_cast<std::size_t>(materialWidth)*
                              materialHeight*4u,
                  "H1.0G rotated scene-sun pixels read back");
            if(rotatedSunOk &&
               data.size()>=static_cast<std::size_t>(materialWidth)*
                            materialHeight*4u) {
                const auto at=(
                    static_cast<std::size_t>(materialHeight/2u)*
                    materialWidth+materialWidth/2u)*4u;
                const std::array<int,3> actual{
                    int(data[at]),int(data[at+1]),int(data[at+2])};
                for(std::size_t ch=0;ch<3;++ch)
                    check(actual[ch]<=1,
                          "H1.0G rotated Scene sun removes direct lighting");
                std::cout<<"H1.0G "<<(vk?"Vulkan":"D3D12")
                         <<" rotated-sun center="
                         <<actual[0]<<","<<actual[1]<<","<<actual[2]
                         <<" reconciles="
                         <<afterSunEdit.sceneReconciliations-
                            beforeSunEdit.sceneReconciliations
                         <<" UBO-bytes="<<afterSunEdit.bufferUpdateBytes
                         <<"\n";
            }
            check(texturedScene.SetLightingV1(defaultSceneLighting),
                  "H1.0G restore default Scene lighting");
            check(!sunEntity || texturedScene.Remove(sunEntity),
                  "H1.0G remove scene-sun material entity");

            // H1.0E.2a: factor-only emissive stays inside the existing
            // 256-byte PBR UBO. Use a front-facing triangle with authored -Z
            // shading normals so direct light is zero without involving F.3
            // culling/determinant semantics.
            bool emissiveFramesOk=importedFramesOk && importedMesh &&
                static_cast<bool>(importedMesh->material);
            black::EntityHandle emissiveEntity{};
            if(emissiveFramesOk) {
                auto emissiveMesh=std::make_shared<black::MeshData>(*importedMesh);
                auto emissiveMaterial=
                    std::make_shared<black::horizon::MaterialAssetV1>(
                        *importedMesh->material);
                emissiveMaterial->emissiveFactor={0.10f,0.25f,0.50f};
                // Factor-only gate: no emissive texture/resource yet.
                emissiveMaterial->emissive={};
                for(auto& normal:emissiveMesh->normals)
                    normal={0.0f,0.0f,-1.0f};
                emissiveMesh->material=emissiveMaterial;
                emissiveEntity=texturedScene.Add(
                    black::MeshInstance{emissiveMesh});
                check(static_cast<bool>(emissiveEntity),
                      "H1.0E.2a factor-only emissive mesh accepted by Scene");
                emissiveFramesOk=static_cast<bool>(emissiveEntity);
            }
            for(int pass=0;emissiveFramesOk && pass<3;++pass) {
                if(!renderer.Render(texturedScene)) {
                    std::cerr<<"H1.0E.2a emissive renderer frame failed: "
                             <<renderer.LastError()<<"\n";
                    ++failures;
                    emissiveFramesOk=false;
                }
            }
            data.clear();
            check(emissiveFramesOk &&
                  renderer.LastVerificationFramePixels(data) &&
                  data.size()>=static_cast<std::size_t>(materialWidth)*
                              materialHeight*4u,
                  "H1.0E.2a factor-only emissive pixels read back");
            if(emissiveFramesOk &&
               data.size()>=static_cast<std::size_t>(materialWidth)*
                            materialHeight*4u) {
                const auto at=(
                    static_cast<std::size_t>(materialHeight/2u)*
                    materialWidth+materialWidth/2u)*4u;
                black::horizon::TexturedPbrMaterialV1 expectedMaterial{};
                expectedMaterial.baseColorFactor={0.5f,0.25f,1.0f};
                expectedMaterial.metallic=0.7f*(30.0f/255.0f);
                expectedMaterial.perceptualRoughness=0.8f*(20.0f/255.0f);
                expectedMaterial.emissiveFactor={0.10f,0.25f,0.50f};
                black::horizon::DirectionalLight light{};
                light.directionToLight={0.45f,0.78f,0.55f};
                light.illuminanceLux=3.6f;
                const black::horizon::Float3 importedTexel{
                    black::horizon::SrgbUnormToLinearV1(10),
                    black::horizon::SrgbUnormToLinearV1(20),
                    black::horizon::SrgbUnormToLinearV1(30)};
                const auto radiance=black::horizon::EvaluateTexturedPbrV1(
                    expectedMaterial,light,{0,0,1},{0,0,-1},
                    importedTexel,{0,0,0});
                std::array<int,3> expected{};
                for(std::size_t ch=0;ch<3;++ch) {
                    const float exposed=radiance[ch]*4.0f;
                    expected[ch]=static_cast<int>(std::lround(
                        255.0f*exposed/(1.0f+exposed)));
                    check(std::abs(int(data[at+ch])-expected[ch])<=3,
                          "H1.0E.2a factor-only emissive GPU/CPU HDR parity");
                }
                std::cout<<"H1.0E.2a "<<(vk?"Vulkan":"D3D12")
                         <<" factor-only unlit center="
                         <<int(data[at])<<","<<int(data[at+1])<<","
                         <<int(data[at+2])<<" expected="
                         <<expected[0]<<","<<expected[1]<<","<<expected[2]
                         <<"\n";
            }
            check(!emissiveEntity ||
                  texturedScene.Remove(emissiveEntity),
                  "H1.0E.2b remove factor-only emissive entity");

            // H1.0E.2b: actual GLB emissiveTexture -> sRGB GPU texture ->
            // binding 8. The fixture authors -Z shading normals so this remains
            // an emissive-only oracle independent of F.3 raster policy.
            const auto emissiveGlbPath=std::filesystem::temp_directory_path()/
                (vk ? "black_engine_h1_0e2b_vulkan.glb" :
                      "black_engine_h1_0e2b_d3d12.glb");
            check(gltf_render_fixture::WriteEmissiveGlb(emissiveGlbPath),
                  "H1.0E.2b generated emissive GLB fixture written");
            black::MeshData emissiveImportedData;
            std::string emissiveImportError;
            const auto emissiveImport=black::ImportGlbMeshV1(
                emissiveGlbPath.wstring(),emissiveImportedData,
                emissiveImportError);
            check(static_cast<bool>(emissiveImport),
                  "H1.0E.2b first-party emissive GLB import succeeds");
            std::filesystem::remove(emissiveGlbPath,removeError);
            check(!emissiveImport || (emissiveImportedData.material &&
                  emissiveImportedData.material->emissive.width==2u &&
                  emissiveImportedData.material->emissive.height==2u &&
                  emissiveImportedData.material->emissive.encoding==
                      black::horizon::ColorEncodingV1::SRGB &&
                  emissiveImportedData.material->emissiveFactor==
                      std::array<float,3>{0.25f,0.5f,1.0f}),
                  "H1.0E.2b imported sRGB emissive texture/factor owned by scene");
            bool emissiveTextureFramesOk=static_cast<bool>(emissiveImport);
            black::EntityHandle emissiveTextureEntity{};
            if(emissiveTextureFramesOk) {
                auto emissiveTextureMesh=std::make_shared<black::MeshData>(
                    std::move(emissiveImportedData));
                emissiveTextureEntity=texturedScene.Add(
                    black::MeshInstance{emissiveTextureMesh});
                check(static_cast<bool>(emissiveTextureEntity),
                      "H1.0E.2b emissive GLB mesh accepted by Scene");
                emissiveTextureFramesOk=
                    static_cast<bool>(emissiveTextureEntity);
            }
            for(int pass=0;emissiveTextureFramesOk && pass<3;++pass) {
                if(!renderer.Render(texturedScene)) {
                    std::cerr<<"H1.0E.2b emissive texture renderer failed: "
                             <<renderer.LastError()<<"\n";
                    ++failures;
                    emissiveTextureFramesOk=false;
                }
            }
            data.clear();
            check(emissiveTextureFramesOk &&
                  renderer.LastVerificationFramePixels(data) &&
                  data.size()>=static_cast<std::size_t>(materialWidth)*
                              materialHeight*4u,
                  "H1.0E.2b emissive texture pixels read back");
            if(emissiveTextureFramesOk &&
               data.size()>=static_cast<std::size_t>(materialWidth)*
                            materialHeight*4u) {
                const auto at=(
                    static_cast<std::size_t>(materialHeight/2u)*
                    materialWidth+materialWidth/2u)*4u;
                black::horizon::TexturedPbrMaterialV1 expectedMaterial{};
                expectedMaterial.baseColorFactor={0.5f,0.25f,1.0f};
                expectedMaterial.metallic=0.7f*(192.0f/255.0f);
                expectedMaterial.perceptualRoughness=0.0f;
                expectedMaterial.emissiveFactor={0.25f,0.5f,1.0f};
                black::horizon::DirectionalLight light{};
                light.directionToLight={0.45f,0.78f,0.55f};
                light.illuminanceLux=3.6f;
                const black::horizon::Float3 sampled{
                    black::horizon::SrgbUnormToLinearV1(255),
                    black::horizon::SrgbUnormToLinearV1(0),
                    black::horizon::SrgbUnormToLinearV1(192)};
                const auto radiance=black::horizon::EvaluateTexturedPbrV1(
                    expectedMaterial,light,{0,0,1},{0,0,-1},
                    sampled,{0,0,0},sampled);
                std::array<int,3> expected{};
                for(std::size_t ch=0;ch<3;++ch) {
                    const float exposed=radiance[ch]*4.0f;
                    expected[ch]=static_cast<int>(std::lround(
                        255.0f*exposed/(1.0f+exposed)));
                    check(std::abs(int(data[at+ch])-expected[ch])<=3,
                          "H1.0E.2b textured emissive GPU/CPU HDR parity");
                }
                std::cout<<"H1.0E.2b "<<(vk?"Vulkan":"D3D12")
                         <<" textured unlit center="
                         <<int(data[at])<<","<<int(data[at+1])<<","
                         <<int(data[at+2])<<" expected="
                         <<expected[0]<<","<<expected[1]<<","<<expected[2]
                         <<"\n";
            }
            check(!emissiveTextureEntity ||
                  texturedScene.Remove(emissiveTextureEntity),
                  "H1.0E.2b remove textured emissive entity");

            // H1.0D.2: imported TANGENT + linear normalTexture -> tangent
            // frame transform -> native 5-resource PBR draw.
            const auto normalGlbPath=std::filesystem::temp_directory_path()/
                (vk ? "black_engine_h1_0d2_vulkan.glb" :
                      "black_engine_h1_0d2_d3d12.glb");
            check(gltf_render_fixture::WriteNormalMappedGlb(normalGlbPath),
                  "H1.0D.2 generated normal-mapped GLB fixture written");
            black::MeshData normalMappedData;
            std::string normalImportError;
            const auto normalImport=black::ImportGlbMeshV1(
                normalGlbPath.wstring(),normalMappedData,normalImportError);
            check(static_cast<bool>(normalImport),
                  "H1.0D.2 authored tangent/normal-map GLB imports");
            std::filesystem::remove(normalGlbPath,removeError);
            check(!normalImport || (normalMappedData.material &&
                  normalMappedData.tangents.size()==3u &&
                  normalMappedData.material->normalMap.width==2u &&
                  normalMappedData.material->normalMap.height==2u &&
                  normalMappedData.material->normalMap.encoding==
                      black::horizon::ColorEncodingV1::Linear &&
                  std::abs(normalMappedData.material->normalScale-0.5f)<1.0e-6f),
                  "H1.0D.2 imported tangent basis + linear normal map owned by scene");

            bool normalFramesOk=static_cast<bool>(normalImport);
            black::EntityHandle normalEntity{};
            std::shared_ptr<black::MeshData> normalMappedMesh;
            if(normalFramesOk) {
                normalMappedMesh=std::make_shared<black::MeshData>(
                    std::move(normalMappedData));
                normalEntity=texturedScene.Add(
                    black::MeshInstance{normalMappedMesh});
                check(static_cast<bool>(normalEntity),
                      "H1.0D.2 normal-mapped GLB mesh accepted by Scene");
                normalFramesOk=static_cast<bool>(normalEntity);
            }

            const auto verifyNormalMapped=[&](
                const black::math::Mat4& world,const char* label) {
                if(!normalFramesOk || !normalMappedMesh) return;
                check(texturedScene.UpdateTransform(normalEntity,world),label);
                for(int pass=0;pass<3;++pass) {
                    if(!renderer.Render(texturedScene)) {
                        std::cerr<<"H1.0D.2 renderer frame failed: "
                                 <<renderer.LastError()<<"\n";
                        ++failures;
                        normalFramesOk=false;
                        return;
                    }
                }
                data.clear();
                check(renderer.LastVerificationFramePixels(data) &&
                      data.size()>=static_cast<std::size_t>(materialWidth)*
                                  materialHeight*4u,
                      "H1.0D.2 normal-mapped swapchain pixels read back");
                if(data.size()<static_cast<std::size_t>(materialWidth)*
                               materialHeight*4u) return;
                const auto at=(static_cast<std::size_t>(materialHeight/2u)*
                               materialWidth+materialWidth/2u)*4u;

                black::horizon::Float3 perturbed{};
                const black::horizon::Float3 normalSample{
                    1.0f,0.0f,192.0f/255.0f};
                check(black::horizon::PerturbNormalTangentSpaceV1(
                          {0,0,1},{1,0,0,1},world,normalSample,0.5f,
                          perturbed),
                      "H1.0D.2 CPU tangent-space normal oracle valid");

                black::horizon::TexturedPbrMaterialV1 expectedMaterial{};
                expectedMaterial.baseColorFactor={0.5f,0.25f,1.0f};
                expectedMaterial.metallic=0.7f*(192.0f/255.0f);
                expectedMaterial.perceptualRoughness=0.0f;
                expectedMaterial.normalScale=0.5f;
                black::horizon::DirectionalLight light{};
                light.directionToLight={0.45f,0.78f,0.55f};
                light.illuminanceLux=3.6f;
                const black::horizon::Float3 baseTexel{
                    black::horizon::SrgbUnormToLinearV1(255),
                    black::horizon::SrgbUnormToLinearV1(0),
                    black::horizon::SrgbUnormToLinearV1(192)};
                const auto radiance=black::horizon::EvaluateTexturedPbrV1(
                    expectedMaterial,light,{0,0,1},perturbed,
                    baseTexel,{0,0,0});
                std::array<int,3> expected{};
                for(std::size_t ch=0;ch<3;++ch) {
                    const float exposed=radiance[ch]*4.0f;
                    expected[ch]=static_cast<int>(std::lround(
                        255.0f*exposed/(1.0f+exposed)));
                    check(std::abs(int(data[at+ch])-expected[ch])<=8,
                          "H1.0D.2 normal-map GPU/CPU HDR parity");
                }
                std::cout<<"H1.0D.2 "<<(vk?"Vulkan":"D3D12")
                         <<" "<<label<<" center="
                         <<int(data[at])<<","<<int(data[at+1])<<","
                         <<int(data[at+2])<<" expected="
                         <<expected[0]<<","<<expected[1]<<","<<expected[2]
                         <<" normal="<<perturbed[0]<<","<<perturbed[1]<<","
                         <<perturbed[2]<<"\n";
            };

            const auto identity=black::math::Identity();
            verifyNormalMapped(identity,"identity");
            auto reflected=black::math::Identity();
            reflected.at(0,0)=-1.0f;
            verifyNormalMapped(reflected,"reflected-X");

            // H1.0E.2b six-resource proof: retain the imported tangent/normal
            // basis, add an sRGB emissive texture + factor, then draw through
            // the dedicated normal+emissive layout.
            check(!normalEntity || texturedScene.Remove(normalEntity),
                  "H1.0E.2b remove D.2 normal-only entity");
            bool combinedFramesOk=normalFramesOk && normalMappedMesh &&
                static_cast<bool>(normalMappedMesh->material);
            black::EntityHandle combinedEntity{};
            if(combinedFramesOk) {
                auto combinedMesh=
                    std::make_shared<black::MeshData>(*normalMappedMesh);
                auto combinedMaterial=
                    std::make_shared<black::horizon::MaterialAssetV1>(
                        *normalMappedMesh->material);
                combinedMaterial->emissiveFactor={0.25f,0.5f,1.0f};
                combinedMaterial->emissive=combinedMaterial->baseColor;
                combinedMaterial->emissiveWrapU=
                    black::horizon::TextureAddressV1::Clamp;
                combinedMaterial->emissiveWrapV=
                    black::horizon::TextureAddressV1::Clamp;
                combinedMesh->material=combinedMaterial;
                combinedEntity=texturedScene.Add(
                    black::MeshInstance{combinedMesh});
                check(static_cast<bool>(combinedEntity),
                      "H1.0E.2b normal+emissive mesh accepted by Scene");
                combinedFramesOk=static_cast<bool>(combinedEntity);
            }
            for(int pass=0;combinedFramesOk && pass<3;++pass) {
                if(!renderer.Render(texturedScene)) {
                    std::cerr<<"H1.0E.2b six-resource renderer failed: "
                             <<renderer.LastError()<<"\n";
                    ++failures;
                    combinedFramesOk=false;
                }
            }
            data.clear();
            check(combinedFramesOk &&
                  renderer.LastVerificationFramePixels(data) &&
                  data.size()>=static_cast<std::size_t>(materialWidth)*
                              materialHeight*4u,
                  "H1.0E.2b six-resource pixels read back");
            if(combinedFramesOk &&
               data.size()>=static_cast<std::size_t>(materialWidth)*
                            materialHeight*4u) {
                const auto at=(
                    static_cast<std::size_t>(materialHeight/2u)*
                    materialWidth+materialWidth/2u)*4u;
                black::horizon::Float3 perturbed{};
                const black::horizon::Float3 normalSample{
                    1.0f,0.0f,192.0f/255.0f};
                check(black::horizon::PerturbNormalTangentSpaceV1(
                          {0,0,1},{1,0,0,1},identity,normalSample,0.5f,
                          perturbed),
                      "H1.0E.2b six-resource tangent oracle valid");
                black::horizon::TexturedPbrMaterialV1 expectedMaterial{};
                expectedMaterial.baseColorFactor={0.5f,0.25f,1.0f};
                expectedMaterial.metallic=0.7f*(192.0f/255.0f);
                expectedMaterial.perceptualRoughness=0.0f;
                expectedMaterial.normalScale=0.5f;
                expectedMaterial.emissiveFactor={0.25f,0.5f,1.0f};
                black::horizon::DirectionalLight light{};
                light.directionToLight={0.45f,0.78f,0.55f};
                light.illuminanceLux=3.6f;
                const black::horizon::Float3 sampled{
                    black::horizon::SrgbUnormToLinearV1(255),
                    black::horizon::SrgbUnormToLinearV1(0),
                    black::horizon::SrgbUnormToLinearV1(192)};
                const auto radiance=black::horizon::EvaluateTexturedPbrV1(
                    expectedMaterial,light,{0,0,1},perturbed,
                    sampled,{0,0,0},sampled);
                std::array<int,3> expected{};
                for(std::size_t ch=0;ch<3;++ch) {
                    const float exposed=radiance[ch]*4.0f;
                    expected[ch]=static_cast<int>(std::lround(
                        255.0f*exposed/(1.0f+exposed)));
                    check(std::abs(int(data[at+ch])-expected[ch])<=8,
                          "H1.0E.2b six-resource GPU/CPU HDR parity");
                }
                std::cout<<"H1.0E.2b "<<(vk?"Vulkan":"D3D12")
                         <<" normal+emissive center="
                         <<int(data[at])<<","<<int(data[at+1])<<","
                         <<int(data[at+2])<<" expected="
                         <<expected[0]<<","<<expected[1]<<","<<expected[2]
                         <<"\n";
            }
        }
        }
        DestroyWindow(materialHwnd);
    }
    _putenv_s("BLACK_ENGINE_BLACK_HORIZON","0");

    // Feature gating must be explicit. Disabling frame-graph execution
    // while demanding the HDR pass must never quietly fall back to SDR.
    if (!vk) {
    _putenv_s("BLACK_ENGINE_FRAME_GRAPH","0");
    {
        black::Renderer incompatible;
        incompatible.SetVsync(false);
        check(!incompatible.Initialize(hwnd,width,height,
                vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D) &&
              incompatible.LastError().find("requires")!=std::string::npos,
              "HDR mode refuses an explicitly disabled frame graph");
    }
    _putenv_s("BLACK_ENGINE_FRAME_GRAPH","1");
    _putenv_s("BLACK_ENGINE_HDR_EXPOSURE","not-a-number");
    {
        black::Renderer invalidExposure;
        invalidExposure.SetVsync(false);
        check(!invalidExposure.Initialize(hwnd,width,height,
                vk?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D) &&
              invalidExposure.LastError().find("EXPOSURE")!=std::string::npos,
              "HDR mode refuses invalid exposure before GPU drawing");
    }
    }
    DestroyWindow(hwnd);
    return failures?EXIT_FAILURE:EXIT_SUCCESS;
}
