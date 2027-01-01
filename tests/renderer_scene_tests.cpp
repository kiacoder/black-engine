#include "camera.h"
#include "mesh.h"
#include "renderer.h"
#include "render_extent.h"
#include "scene.h"
#include "rhi_test_common.h"
#include "rhi/rhi_device.h"

#include <windows.h>

#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <string>

namespace {

std::string EnvironmentVariable(const char* name) {
    char* value = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&value, &length, name) != 0 || !value) return {};
    std::string result(value);
    std::free(value);
    return result;
}

struct MeshOwner {
    black::MeshData mesh;
    int tag = 7;
};

std::shared_ptr<black::MeshData> Triangle(float xOffset = 0.0f) {
    auto mesh = std::make_shared<black::MeshData>();
    mesh->vertices = {
        {{xOffset + 0.0f, 0.6f, 0.0f}, {1.0f, 0.2f, 0.1f}},
        {{xOffset + 0.6f, -0.4f, 0.0f}, {0.1f, 0.8f, 0.3f}},
        {{xOffset - 0.6f, -0.4f, 0.0f}, {0.2f, 0.4f, 1.0f}},
    };
    mesh->indices = {0, 1, 2};
    return mesh;
}

std::shared_ptr<black::MeshData> Grid() {
    auto mesh = std::make_shared<black::MeshData>();
    constexpr std::uint32_t width = 16, height = 8;
    for (std::uint32_t y = 0; y <= height; ++y) {
        for (std::uint32_t x = 0; x <= width; ++x) {
            black::MeshVertex vertex{};
            vertex.position[0] = static_cast<float>(x) - 8.0f;
            vertex.position[1] = static_cast<float>(y) - 4.0f;
            vertex.position[2] = 0.0f;
            vertex.color[0] = 0.3f;
            vertex.color[1] = 0.6f;
            vertex.color[2] = 0.9f;
            mesh->vertices.push_back(vertex);
        }
    }
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::uint32_t a = y * (width + 1) + x;
            const std::uint32_t b = a + 1;
            const std::uint32_t c = a + width + 1;
            const std::uint32_t d = c + 1;
            mesh->indices.insert(mesh->indices.end(), {a,b,d,a,d,c});
        }
    }
    return mesh;
}

int RunExtentValidation() {
    int failures=0;
    auto check=[&](bool v,const char* name){if(!v){std::cerr<<"FAIL: "<<name<<'\n';++failures;}};
    SetEnvironmentVariableW(L"BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS",L"1");
    const wchar_t* className=L"BlackEngineRendererExtentTest";
    HWND hwnd=rhi_test::CreateHiddenWindow(className);
    if(!hwnd)return EXIT_FAILURE;
    RECT rect{};GetClientRect(hwnd,&rect);
    const auto w=static_cast<std::uint32_t>(rect.right),h=static_cast<std::uint32_t>(rect.bottom);
    {
        black::Renderer renderer;
        renderer.SetDirect3DGeneration({11,0});
        renderer.SetVsync(false);
        const auto hint=EnvironmentVariable("BLACK_ENGINE_GPU");
        if(!hint.empty())renderer.SetGpuHint(hint.c_str());
        // Do not run allocation attempts at extreme sizes. The renderer must
        // reject them before touching a native window or device.
        check(!renderer.Initialize(nullptr,0,240,black::rhi::Api::Direct3D)&&
              renderer.LastError().find("extent")!=std::string::npos,"zero startup extent rejected");
        check(!renderer.Initialize(nullptr,320,0,black::rhi::Api::Direct3D)&&
              renderer.LastError().find("extent")!=std::string::npos,"zero startup height rejected");
        check(!renderer.Initialize(nullptr,black::render::kMaxSurfaceDimension+1,240,black::rhi::Api::Direct3D)&&
              renderer.LastError().find("extent")!=std::string::npos,"oversized startup refused before device creation");
        const bool ready=renderer.Initialize(hwnd,w,h,black::rhi::Api::Direct3D);
        check(ready,"valid renderer initializes after input refusal");
        if(ready){
            black::Scene scene;
            check(bool(scene.Add(black::MeshInstance{Triangle()})),"reference triangle added");
            black::Camera camera;
            renderer.SetView(camera.View());
            const auto renderAt=[&](std::uint32_t width,std::uint32_t height){
                renderer.SetProjection(black::math::PerspectiveFovRH(1.0471975512f,float(width)/height,0.1f,100.f));
                if(!renderer.Render(scene)){std::cerr<<renderer.LastError()<<'\n';return false;}
                const auto diag=renderer.Diagnostics();
                return diag.width==width&&diag.height==height&&diag.instancesSubmitted==1;
            };
            check(renderAt(w,h),"initial reference frame");
            check(renderer.Resize(0,0)&&renderAt(w,h),"zero resize retains live surface and draws");
            check(!renderer.Resize(black::render::kMaxSurfaceDimension+1,h)&&
                  renderer.LastError().find("extent")!=std::string::npos,"oversized resize safely refused");
            check(renderAt(w,h),"original surface still renders after refusal");
            check(renderer.Resize(320,240)&&renderAt(320,240),"valid smaller surface recovers");
        }
    }
    check(DestroyWindow(hwnd)!=FALSE,"hidden window destroyed after renderer");
    check(UnregisterClassW(className,GetModuleHandleW(nullptr))!=FALSE,"window class unregistered");
    std::cout<<(failures?"Renderer extent regression FAILED\n":"Renderer extent regression PASS\n");
    return failures?EXIT_FAILURE:EXIT_SUCCESS;
}
int RunResizeFailureTransactionValidation() {
    using namespace black;
    SetEnvironmentVariableW(L"BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS", L"1");
    const wchar_t* className = L"BlackEngineResizeFailureTransactionTest";
    HWND hwnd = rhi_test::CreateHiddenWindow(className);
    if (!hwnd) return EXIT_FAILURE;
    RECT rect{};
    GetClientRect(hwnd, &rect);
    const auto width = static_cast<std::uint32_t>(rect.right);
    const auto height = static_cast<std::uint32_t>(rect.bottom);
    int failures = 0;
    auto check = [&](bool ok, const char* label) {
        if (!ok) { std::cerr << "FAIL: " << label << '\n'; ++failures; }
    };
    {
        Renderer renderer;
        renderer.SetVsync(false);
        const auto hint = EnvironmentVariable("BLACK_ENGINE_GPU");
        if (!hint.empty()) renderer.SetGpuHint(hint.c_str());
        const auto previousFrameGraph = EnvironmentVariable("BLACK_ENGINE_FRAME_GRAPH");
        SetEnvironmentVariableA("BLACK_ENGINE_FRAME_GRAPH", "1");
        const bool initialized = renderer.Initialize(
            hwnd, width, height, black::rhi::Api::Direct3D);
        SetEnvironmentVariableA("BLACK_ENGINE_FRAME_GRAPH",
            previousFrameGraph.empty() ? nullptr : previousFrameGraph.c_str());
        check(initialized, "renderer initializes for resize rollback");
        if (initialized) {
            Scene scene;
            check(static_cast<bool>(scene.Add(MeshInstance{Triangle()})),
                  "resize rollback reference triangle added");
            Camera camera;
            renderer.SetView(camera.View());
            renderer.SetProjection(black::math::PerspectiveFovRH(
                1.0471975512f, float(width) / height, .1f, 100.f));
            check(renderer.Render(scene), "initial renderer frame renders");
            const auto before = renderer.Diagnostics();
            check(before.width == width && before.height == height,
                  "initial renderer dimensions are published");
            const bool armed = SetEnvironmentVariableW(
                L"BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE", L"1") != FALSE;
            check(armed, "resize failure injection armed");
            const bool resized = armed && renderer.Resize(width + 8, height + 8);
            const std::string resizeError = renderer.LastError();
            SetEnvironmentVariableW(L"BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE", nullptr);
            check(!resized && resizeError.find("injected D3D12 device loss") != std::string::npos,
                  "device resize failure is reported");
            const auto after = renderer.Diagnostics();
            check(after.width == width && after.height == height,
                  "failed renderer resize retains published dimensions");
            const bool renderedAfterFailure = renderer.Render(scene);
            check(renderedAfterFailure, "failed renderer resize preserves the old render path");
            const bool allocationFailureArmed = SetEnvironmentVariableW(
                L"BLACK_ENGINE_TEST_RESIZE_TARGET_ALLOCATION_FAIL_ONCE", L"1") != FALSE;
            check(allocationFailureArmed, "resize target allocation failure injection armed");
            const bool allocationResize = allocationFailureArmed &&
                renderer.Resize(width + 16, height + 16);
            SetEnvironmentVariableW(L"BLACK_ENGINE_TEST_RESIZE_TARGET_ALLOCATION_FAIL_ONCE", nullptr);
            check(!allocationResize, "injected resize target allocation failure is reported");
            check(renderer.Render(scene), "target allocation failure preserves old renderer frame");
            const auto afterAllocationFailure = renderer.Diagnostics();
            check(afterAllocationFailure.width == width && afterAllocationFailure.height == height,
                  "target allocation failure preserves published dimensions");
        }
    }
    DestroyWindow(hwnd);
    UnregisterClassW(className, GetModuleHandleW(nullptr));
    std::cout << (failures ? "Renderer resize failure regression FAILED\n"
                           : "Renderer resize failure regression PASS\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

int RunReplayDelayValidation() {
    // All three phases consume one budget, including a zero/disabled phase.
    constexpr auto policy = [] {
        black::renderer_detail::ReplayDiagnosticDelayBudgetV1 budget;
        return budget.Take(0) == 0 && budget.Take(300) == 300 &&
               budget.Take(600) == 600 && budget.Take(600) == 100 &&
               budget.Take(1) == 0 && budget.Applied() == 1000 && budget.limited;
    };
    static_assert(policy());
    const wchar_t* className=L"BlackEngineReplayDelayTest";
    HWND hwnd=rhi_test::CreateHiddenWindow(className);
    if(!hwnd)return EXIT_FAILURE;
    RECT rect{};
    GetClientRect(hwnd,&rect);
    const auto w=static_cast<std::uint32_t>(rect.right),h=static_cast<std::uint32_t>(rect.bottom);
    bool ok=false;
    {
        black::Renderer renderer;
        renderer.SetVsync(false);
        renderer.SetDirect3DGeneration({11,0});
        black::Scene scene;
        scene.Add(black::MeshInstance{Triangle()});
        black::Camera camera;
        if(renderer.Initialize(hwnd,w,h,black::rhi::Api::Direct3D)) {
            renderer.SetView(camera.View());
            renderer.SetProjection(black::math::PerspectiveFovRH(1.0471975512f,float(w)/h,0.1f,100.f));
            ok=renderer.Render(scene) && renderer.Diagnostics().replayDiagnosticDelayMsV1==0 &&
               !renderer.Diagnostics().replayDiagnosticDelayLimitedV1;
            renderer.SetReplayWarmupDiagnosticsV1(false,false,600,600);
            ok=ok && renderer.Render(scene) && renderer.Diagnostics().replayDiagnosticDelayMsV1==1000 &&
               renderer.Diagnostics().replayDiagnosticDelayLimitedV1;
            renderer.SetReplayWarmupDiagnosticsV1(false,false);
            ok=ok && renderer.Render(scene) && renderer.Diagnostics().replayDiagnosticDelayMsV1==0 &&
               !renderer.Diagnostics().replayDiagnosticDelayLimitedV1;
        }
        if(!ok)std::cerr<<"Replay diagnostic validation: "<<renderer.LastError()<<'\n';
    }
    ok=DestroyWindow(hwnd)!=FALSE&&ok;
    ok=UnregisterClassW(className,GetModuleHandleW(nullptr))!=FALSE&&ok;
    std::cout<<(ok?"Replay diagnostic delay budget PASS\n":"Replay diagnostic delay budget FAIL\n");
    return ok?EXIT_SUCCESS:EXIT_FAILURE;
}

int RunEncoderAbortValidation() {
    SetEnvironmentVariableA("BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS","1");
    const wchar_t* className=L"BlackEngineEncoderAbortTest";
    HWND hwnd=rhi_test::CreateHiddenWindow(className);
    if (!hwnd) return EXIT_FAILURE;
    RECT rect{};
    GetClientRect(hwnd,&rect);
    const auto w=static_cast<std::uint32_t>(rect.right),h=static_cast<std::uint32_t>(rect.bottom);
    const auto hint=EnvironmentVariable("BLACK_ENGINE_GPU");
    const auto api=EnvironmentVariable("BLACK_ENGINE_BACKEND")=="vulkan"
        ? black::rhi::Api::Vulkan : black::rhi::Api::Direct3D;
    black::Scene scene;
    scene.Add(black::MeshInstance{Triangle()});
    black::Camera camera;
    auto setup=[&](black::Renderer& renderer) {
        renderer.SetVsync(false);
        if (!hint.empty()) renderer.SetGpuHint(hint.c_str());
        if (!renderer.Initialize(hwnd,w,h,api)) return false;
        renderer.SetView(camera.View());
        renderer.SetProjection(black::math::PerspectiveFovRH(1.0471975512f,float(w)/h,0.1f,100.f));
        return true;
    };
    bool ok=false;
    {
        black::Renderer renderer;
        if (setup(renderer) && renderer.Render(scene)) {
            const auto serial=renderer.Diagnostics().lastSubmittedSerial;
            SetEnvironmentVariableA("BLACK_ENGINE_TEST_ABORT_ENCODER_ONCE","1");
            ok=serial!=0 && !renderer.Render(scene) &&
               renderer.LastError().find("Injected pre-submit encoder failure")!=std::string::npos &&
               renderer.Diagnostics().lastSubmittedSerial==serial &&
               !renderer.Render(scene) &&
               renderer.LastError().find("recreation required")!=std::string::npos;
            SetEnvironmentVariableA("BLACK_ENGINE_TEST_ABORT_ENCODER_ONCE",nullptr);
        } else std::cerr<<renderer.LastError()<<'\n';
    }
    if (ok) {
        black::Renderer fresh;
        ok=setup(fresh) && fresh.Render(scene) && fresh.Diagnostics().instancesSubmitted==1;
        if(!ok)std::cerr<<fresh.LastError()<<'\n';
    }
    ok=DestroyWindow(hwnd)!=FALSE && ok;
    ok=UnregisterClassW(className,GetModuleHandleW(nullptr))!=FALSE && ok;
    std::cout<<(ok?"Renderer encoder abort/recreation PASS\n":"Renderer encoder abort/recreation FAILED\n");
    return ok?EXIT_SUCCESS:EXIT_FAILURE;
}

int RunMultiRendererTransformValidation() {
    int failures=0;
    const auto check=[&](bool ok,const char* label) {
        if(!ok){ std::cerr<<"FAIL: "<<label<<'\n'; ++failures; }
        return ok;
    };
    SetEnvironmentVariableA("BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS","1");
    // The culling switch is read through the CRT environment; updating only
    // Win32's environment leaves _dupenv_s with the original inherited value.
    if(_putenv_s("BLACK_ENGINE_GPU_CULLING","0")!=0||
       _putenv_s("BLACK_ENGINE_BLACK_HORIZON","0")!=0||
       !SetEnvironmentVariableA("BLACK_ENGINE_GPU_CULLING","0")||
       !SetEnvironmentVariableA("BLACK_ENGINE_BLACK_HORIZON","0")) {
        std::cerr<<"Could not configure isolated legacy renderer fixture\n";
        return EXIT_FAILURE;
    }
    const auto backend=EnvironmentVariable("BLACK_ENGINE_BACKEND");
    const auto hint=EnvironmentVariable("BLACK_ENGINE_GPU");
    const auto api=backend=="vulkan"?black::rhi::Api::Vulkan:black::rhi::Api::Direct3D;
    if(!backend.empty()&&backend!="d3d11"&&backend!="d3d12"&&backend!="vulkan") {
        std::cerr<<"Multi-renderer test requires d3d11, d3d12 or vulkan\n";
        return EXIT_FAILURE;
    }
    const bool useD3D11=backend.empty()||backend=="d3d11";
    const wchar_t* classA=L"BlackEngineMultiRendererTransformA";
    const wchar_t* classB=L"BlackEngineMultiRendererTransformB";
    HWND hwndA=rhi_test::CreateHiddenWindow(classA);
    HWND hwndB=rhi_test::CreateHiddenWindow(classB);
    constexpr std::uint32_t width=160,height=120;
    // Keep real separate swap chains and exact equal small view extents.
    const auto sizeWindow=[&](HWND window){
        RECT rect{0,0,static_cast<LONG>(width),static_cast<LONG>(height)};
        if(!window || !AdjustWindowRectEx(&rect,WS_OVERLAPPEDWINDOW,FALSE,0) ||
           !SetWindowPos(window,nullptr,0,0,rect.right-rect.left,rect.bottom-rect.top,
                         SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE))return false;
        RECT client{};
        return GetClientRect(window,&client)&&client.right==static_cast<LONG>(width)&&
               client.bottom==static_cast<LONG>(height);
    };
    if(check(sizeWindow(hwndA)&&sizeWindow(hwndB),"two equal small hidden renderer windows")) {
        const auto run=[&]() {
            black::Camera camera;
            const auto view=camera.View();
            const auto projection=black::math::PerspectiveFovRH(
                1.0471975512f,float(width)/height,0.1f,100.f);
            const auto create=[&](HWND window)->std::unique_ptr<black::Renderer> {
                auto renderer=std::make_unique<black::Renderer>();
                renderer->SetVsync(false);
                renderer->SetVerificationReadbackEnabled(true);
                if(useD3D11)renderer->SetDirect3DGeneration({11,0});
                if(!hint.empty())renderer->SetGpuHint(hint.c_str());
                if(!renderer->Initialize(window,width,height,api)) {
                    std::cerr<<"Renderer initialization: "<<renderer->LastError()<<'\n';
                    return {};
                }
                renderer->SetView(view);
                renderer->SetProjection(projection);
                return renderer;
            };
            auto a=create(hwndA),b=create(hwndB);
            if(!check(bool(a)&&bool(b),"both independent renderers initialize"))return false;
            const auto render=[&](black::Renderer& renderer,const black::Scene& scene,
                                  std::vector<std::uint8_t>& pixels){
                if(!renderer.Render(scene)) {
                    std::cerr<<"Renderer frame: "<<renderer.LastError()<<'\n';return false;
                }
                const auto diag=renderer.Diagnostics();
                const bool readback=renderer.LastVerificationFramePixels(pixels);
                const auto expectedBytes=std::size_t(width)*height*4u;
                const bool drawCounts=diag.instancesSubmitted==scene.Size()&&
                    diag.gpuIndirectDrawCalls==0u&&
                    (useD3D11?(diag.directDrawCalls==2u&&diag.instancedDrawCalls==0u):
                               (diag.instancedDrawCalls==1u&&diag.directDrawCalls==0u));
                if(!readback||pixels.size()!=expectedBytes||!drawCounts) {
                    std::cerr<<"Frame validation: backend="<<(backend.empty()?"d3d11":backend)
                        <<" readback="<<readback<<" bytes="<<pixels.size()<<"/"<<expectedBytes
                        <<" submitted="<<diag.instancesSubmitted<<"/"<<scene.Size()
                        <<" direct="<<diag.directDrawCalls<<" instanced="<<diag.instancedDrawCalls
                        <<" indirect="<<diag.gpuIndirectDrawCalls
                        <<" horizon="<<diag.blackHorizonClassicEnabled
                        <<" sceneReconciliations="<<diag.sceneReconciliations
                        <<" transformRefreshes="<<diag.transformRefreshes<<'\n';
                }
                return readback&&pixels.size()==expectedBytes&&drawCounts;
            };
            const auto compare=[](const std::vector<std::uint8_t>& lhs,
                                  const std::vector<std::uint8_t>& rhs,bool expectSame) {
                if(lhs.size()!=rhs.size()||lhs.size()%4u!=0u||lhs.empty()) {
                    std::cerr<<"Incomplete pixel comparison: "<<lhs.size()<<" vs "<<rhs.size()<<" bytes\n";
                    return false;
                }
                std::size_t changed=0;
                int maxDifference=0;
                for(std::size_t i=0;i<lhs.size();i+=4u) {
                    bool any=false;
                    for(std::size_t c=0;c<4u;++c) {
                        const int delta=std::abs(int(lhs[i+c])-int(rhs[i+c]));
                        if(delta>maxDifference)maxDifference=delta;
                        any|=delta!=0;
                    }
                    if(any)++changed;
                }
                const bool ok=expectSame?changed==0:changed!=0;
                if(!ok||!expectSame) {
                    std::cerr<<"Pixel comparison: expected "<<(expectSame?"identical":"changed")
                             <<", differing pixels="<<changed<<"/"<<lhs.size()/4u
                             <<", max channel difference="<<maxDifference<<'\n';
                }
                return ok;
            };
            black::Scene scene;
            const auto mesh=Triangle();
            auto left=black::math::Identity();left.at(3,0)=-0.65f;
            auto right=black::math::Identity();right.at(3,0)=0.65f;
            const auto x=scene.Add({mesh,left}),y=scene.Add({mesh,right});
            if(!check(bool(x)&&bool(y),"two shared-mesh transform entities"))return false;
            std::vector<std::uint8_t> firstA,firstB,nextA,nextB,priorA,priorB;
            if(!check(render(*a,scene,firstA)&&render(*b,scene,firstB)&&compare(firstA,firstB,true),
                    "both observers render identical initial pixels"))return false;
            const auto initialA=a->Diagnostics(),initialB=b->Diagnostics();
            left.at(3,0)=-0.85f;
            if(!check(scene.UpdateTransform(x,left),"first slot modified"))return false;
            left.at(3,0)=-1.05f;
            if(!check(scene.UpdateTransform(x,left),"first slot modified twice"))return false;
            const auto firstEditRevision=scene.Revision();
            std::vector<std::uint32_t> dirtyBefore,dirtyAfter;
            scene.GetDirtyTransforms(dirtyBefore);
            if(!check(dirtyBefore==std::vector<std::uint32_t>{x.index}&&
                     render(*a,scene,nextA),"first observer renders transform mutation"))return false;
            scene.GetDirtyTransforms(dirtyAfter);
            if(!check(dirtyBefore==dirtyAfter&&scene.Revision()==firstEditRevision,
                      "first observer never changes legacy dirtiness or scene revision"))return false;
            if(!check(render(*b,scene,nextB)&&compare(nextA,nextB,true)&&compare(nextA,firstA,false),
                      "second observer independently receives updated, changed pixels"))return false;
            const auto updatedA=a->Diagnostics(),updatedB=b->Diagnostics();
            if(!check(updatedA.sceneReconciliations==initialA.sceneReconciliations&&
                      updatedB.sceneReconciliations==initialB.sceneReconciliations&&
                      updatedA.transformRefreshes==initialA.transformRefreshes+1u&&
                      updatedB.transformRefreshes==initialB.transformRefreshes+1u,
                      "both renderers take transform-only fast path"))return false;
            priorA=nextA;
            // Deliberately consume the separate public legacy bitset before
            // either renderer sees the next update.
            scene.ConsumeDirtyTransforms(dirtyAfter);
            right.at(3,0)=0.95f;
            if(!check(scene.UpdateTransform(y,right),"second slot modified"))return false;
            scene.ConsumeDirtyTransforms(dirtyAfter);
            if(!check(dirtyAfter==std::vector<std::uint32_t>{y.index}&&
                      render(*b,scene,nextB)&&render(*a,scene,nextA)&&
                      compare(nextA,nextB,true)&&compare(nextA,priorA,false),
                      "legacy consume cannot steal either observer's revision updates"))return false;
            priorA=nextA;
            const auto unchangedA=a->Diagnostics(),unchangedB=b->Diagnostics();
            if(!check(render(*a,scene,nextA)&&render(*b,scene,nextB)&&compare(nextA,priorA,true)&&compare(nextB,priorA,true)&&
                      a->Diagnostics().transformRefreshes==unchangedA.transformRefreshes&&
                      b->Diagnostics().transformRefreshes==unchangedB.transformRefreshes,
                      "unchanged revision neither refreshes nor changes pixels"))return false;
            // Observer B lags a whole edit while A consumes it. Both must
            // still produce the same final state after another slot changes.
            left.at(3,1)=0.35f;
            if(!check(scene.UpdateTransform(x,left)&&render(*a,scene,nextA)&&compare(nextA,priorA,false),
                      "first renderer advances while second lags"))return false;
            right.at(3,1)=-0.35f;
            if(!check(scene.UpdateTransform(y,right)&&render(*a,scene,nextA)&&
                      render(*b,scene,nextB)&&compare(nextA,nextB,true),
                      "lagging renderer catches up both slots"))return false;
            // A genuinely const scene copy still has an outstanding dirty
            // list. Rendering it must neither mutate the list nor revisions.
            const black::Scene immutable=scene;
            const auto immutableRevision=immutable.Revision();
            immutable.GetDirtyTransforms(dirtyBefore);
            if(!check(!dirtyBefore.empty()&&render(*a,immutable,nextA)&&render(*b,immutable,nextB)&&
                      compare(nextA,nextB,true),"both renderers reconcile genuinely const scene"))return false;
            immutable.GetDirtyTransforms(dirtyAfter);
            if(!check(dirtyAfter==dirtyBefore&&immutable.Revision()==immutableRevision,
                      "const scene reconciliation leaves all observable dirty state intact"))return false;

            // Re-establish the mutable identity, then fail A before submit
            // on a transform-only frame. B must receive that same update.
            if(!check(render(*a,scene,priorA)&&render(*b,scene,priorB)&&compare(priorA,priorB,true),
                      "both observers restore mutable identity"))return false;
            left.at(3,1)=-0.25f;
            if(!check(scene.UpdateTransform(x,left),"mutation before injected encoder abort"))return false;
            scene.GetDirtyTransforms(dirtyBefore);
            const auto beforeAbort=a->Diagnostics().lastSubmittedSerial;
            SetEnvironmentVariableA("BLACK_ENGINE_TEST_ABORT_ENCODER_ONCE","1");
            const bool failed=!a->Render(scene)&&
                a->LastError().find("Injected pre-submit encoder failure")!=std::string::npos;
            SetEnvironmentVariableA("BLACK_ENGINE_TEST_ABORT_ENCODER_ONCE",nullptr);
            if(!check(failed&&a->Diagnostics().lastSubmittedSerial==beforeAbort&&
                      !a->Render(scene)&&a->LastError().find("recreation required")!=std::string::npos,
                      "aborted renderer cannot continue or claim a submitted frame"))return false;
            scene.GetDirtyTransforms(dirtyAfter);
            if(!check(dirtyAfter==dirtyBefore&&render(*b,scene,nextB)&&compare(nextB,priorB,false),
                      "other renderer receives mutation despite abandoned encoder"))return false;
            a.reset();
            a=create(hwndA);
            if(!check(bool(a)&&render(*a,scene,nextA)&&compare(nextA,nextB,true),
                      "recreated renderer reconciles latest transform and matches surviving view"))return false;
            std::cout<<"Both views produced matching changed pixels, final "
                     <<width<<'x'<<height<<", "<<(useD3D11?"direct draws":"instanced draws")<<"\n";
            return true;
        };
        (void)run();
    }
    if(hwndA)check(DestroyWindow(hwndA)!=FALSE,"first hidden window destroyed");
    if(hwndB)check(DestroyWindow(hwndB)!=FALSE,"second hidden window destroyed");
    if(hwndA)check(UnregisterClassW(classA,GetModuleHandleW(nullptr))!=FALSE,"first class unregistered");
    if(hwndB)check(UnregisterClassW(classB,GetModuleHandleW(nullptr))!=FALSE,"second class unregistered");
    std::cout<<(failures?"Multi-renderer transform regression FAILED\n":"Multi-renderer transform regression PASS\n");
    return failures?EXIT_FAILURE:EXIT_SUCCESS;
}

} // namespace

int main(int argc,char** argv) {
    if(argc==2&&std::strcmp(argv[1],"--replay-delay-only")==0)return RunReplayDelayValidation();
    if(argc==2&&std::strcmp(argv[1],"--encoder-abort-only")==0)return RunEncoderAbortValidation();
    if(argc==2&&std::strcmp(argv[1],"--extent-only")==0)return RunExtentValidation();
    if(argc==2&&std::strcmp(argv[1],"--resize-failure-only")==0)return RunResizeFailureTransactionValidation();
    if(argc==2&&std::strcmp(argv[1],"--multi-renderer-transforms-only")==0)return RunMultiRendererTransformValidation();
    int failures = 0;
    auto check = [&](bool value, const char* message) {
        if (!value) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
    };

    black::Scene scene;
    auto sharedMesh = Triangle();
    constexpr int kInstances = 256;
    black::EntityHandle first{};
    for (int i = 0; i < kInstances; ++i) {
        black::MeshInstance instance{sharedMesh};
        instance.world.at(3, 0) = (static_cast<float>(i % 16) - 7.5f) * 1.2f;
        instance.world.at(3, 2) = (static_cast<float>(i / 16) - 7.5f) * 1.2f;
        const auto handle = scene.Add(instance);
        check(static_cast<bool>(handle), "large shared-mesh scene entity added");
        if (i == 0) first = handle;
    }

    const wchar_t* className = L"BlackEngineRendererSceneTest";
    HWND hwnd = rhi_test::CreateHiddenWindow(className);
    check(hwnd != nullptr, "hidden renderer window created");
    if (!hwnd) return EXIT_FAILURE;
    RECT client{};
    GetClientRect(hwnd, &client);
    const std::uint32_t width = static_cast<std::uint32_t>(client.right);
    const std::uint32_t height = static_cast<std::uint32_t>(client.bottom);

    black::Renderer renderer;
    const std::string gpuHint = EnvironmentVariable("BLACK_ENGINE_GPU");
    if (!gpuHint.empty()) renderer.SetGpuHint(gpuHint.c_str());
    renderer.SetVsync(false);
    black::rhi::Api api = black::rhi::Api::Direct3D;
    const std::string backend = EnvironmentVariable("BLACK_ENGINE_BACKEND");
    if (backend == "vulkan") {
        api = black::rhi::Api::Vulkan;
    } else if (backend == "opengl") {
        api = black::rhi::Api::OpenGL;
    } else if (backend == "d3d11") {
        renderer.SetDirect3DGeneration({11, 0});
    }
    const bool initialized = renderer.Initialize(hwnd, width, height, api);
    check(initialized, "renderer initializes");
    if (!initialized) {
        std::cerr << "renderer init error: " << renderer.LastError() << '\n';
        DestroyWindow(hwnd);
        return EXIT_FAILURE;
    }
    black::Camera camera;
    camera.position = {0.0f, 1.5f, 28.0f};
    renderer.SetView(camera.View());
    renderer.SetProjection(black::math::PerspectiveFovRH(1.0471975512f,
        height ? static_cast<float>(width) / static_cast<float>(height) : 1.0f, 0.1f, 100.0f));

    const bool initialRendered = renderer.Render(scene);
    if (!initialRendered)
        std::cerr << "initial renderer error: " << renderer.LastError() << '\n';
    check(initialRendered, "initial structure reconciliation renders");
    auto diagnostics = renderer.Diagnostics();
    if (diagnostics.frameGraphEnabled) {
        check(diagnostics.transientTextureSlots == 3,
              "D3D12/Vulkan renderer creates a three-slot transient color target ring");
        check(diagnostics.transientTexturePerSlotBytes > 0 &&
              diagnostics.transientTextureBytes == diagnostics.transientTexturePerSlotBytes * 3 &&
              diagnostics.transientTextureAlignmentBytes > 0,
              "transient pool reports native allocation size and alignment");
    } else {
        check(diagnostics.transientTextureSlots == 0,
              "backends without native offscreen barriers retain the direct swap-chain path");
    }
    check(diagnostics.instancesSubmitted == kInstances, "initial frame submits every scene instance");
    const bool expectsInstancing =
        (api == black::rhi::Api::Vulkan) ||
        (api == black::rhi::Api::Direct3D && diagnostics.backendName == "Direct3D 12");
    if (expectsInstancing)
        check(diagnostics.instancedDrawCalls == 1 && diagnostics.directDrawCalls == 0,
              "shared mesh grid batches into one instance draw");
    else
        check(diagnostics.directDrawCalls == kInstances && diagnostics.instancedDrawCalls == 0,
              "backend without a safe instance update path uses direct draws");

    // A distinct control block with an aliasing pointer to the same MeshData
    // address is a distinct cache owner, matching owner_before semantics.
    auto aliasOwnerA = std::make_shared<MeshOwner>();
    auto aliasOwnerB = std::make_shared<MeshOwner>();
    aliasOwnerA->mesh.vertices.push_back({{0.02f, 0.6f, 0.0f}, {1.0f, 0.2f, 0.1f}});
    aliasOwnerA->mesh.vertices.push_back({{0.62f, -0.4f, 0.0f}, {0.1f, 0.8f, 0.3f}});
    aliasOwnerA->mesh.vertices.push_back({{-0.58f, -0.4f, 0.0f}, {0.2f, 0.4f, 1.0f}});
    aliasOwnerA->mesh.indices = {0, 1, 2};
    std::shared_ptr<const black::MeshData> aliasA(aliasOwnerA, &aliasOwnerA->mesh);
    std::shared_ptr<const black::MeshData> aliasB(aliasOwnerB, &aliasOwnerA->mesh);
    check(aliasA.get() == aliasB.get() &&
          (aliasA.owner_before(aliasB) || aliasB.owner_before(aliasA)), 
          "aliasing pointers share an address but have distinct ownership identities");
    black::MeshInstance aliasInstanceA{aliasA};
    aliasInstanceA.world.at(3, 0) = 0.0f;
    const auto aliasHandleA = scene.Add(aliasInstanceA);
    black::MeshInstance aliasInstanceB{aliasB};
    aliasInstanceB.world.at(3, 0) = 1.0f;
    const auto aliasHandleB = scene.Add(aliasInstanceB);
    check(aliasHandleA && aliasHandleB, "alias-owner entities added");
    check(renderer.Render(scene), "distinct alias owners reconcile independently");
    check(scene.Remove(aliasHandleA), "remove first alias owner entity");
    check(renderer.Render(scene), "remaining alias owner survives reconciliation");
    check(aliasB.get() == &aliasOwnerA->mesh, "remaining alias pointer remains valid");
    check(scene.Remove(aliasHandleB), "remove second alias owner entity");
    check(renderer.Render(scene), "final alias owner removal reconciles");

    // Many independently-owned meshes exercise the unique-owner map path.
    std::vector<std::shared_ptr<black::MeshData>> uniqueOwners;
    std::vector<black::EntityHandle> uniqueHandles;
    uniqueOwners.reserve(64);
    uniqueHandles.reserve(64);
    for (int i = 0; i < 64; ++i) {
        uniqueOwners.push_back(Triangle(static_cast<float>(i) * 0.001f));
        black::MeshInstance uniqueInstance{uniqueOwners.back()};
        uniqueInstance.world.at(3, 0) = (static_cast<float>(i % 8) - 3.5f) * 1.0f;
        uniqueInstance.world.at(3, 2) = (static_cast<float>(i / 8) - 3.5f) * 1.0f;
        uniqueHandles.push_back(scene.Add(uniqueInstance));
        check(static_cast<bool>(uniqueHandles.back()), "unique-owner entity added");
    }
    check(renderer.Render(scene), "many unique owners reconcile");
    auto replacedUnique = Triangle(0.03f);
    black::MeshInstance uniqueReplacement{replacedUnique};
    check(scene.GetTransform(uniqueHandles.front(), uniqueReplacement.world), "GetTransform for unique replacement");
    check(scene.Update(uniqueHandles.front(), uniqueReplacement), "unique owner replaced");
    check(renderer.Render(scene), "unique mesh replacement reconciles");
    for (const auto handle : uniqueHandles) check(scene.Remove(handle), "remove unique-owner entity");
    check(renderer.Render(scene), "many unique-owner removals reconcile");

    const std::uint64_t initialStructure = scene.StructureRevision();
    const std::uint64_t initialMesh = scene.MeshRevision();
    const std::uint64_t initialTransform = scene.TransformRevision();
    black::math::Mat4 moved{};
    check(scene.GetTransform(first, moved), "GetTransform succeeds for live entity");
    moved.at(3, 0) += 0.25f;
    check(scene.UpdateTransform(first, moved), "transform-only scene update accepted");
    check(scene.StructureRevision() == initialStructure && scene.MeshRevision() == initialMesh &&
          scene.TransformRevision() == initialTransform + 1, "transform-only update classified precisely");
    check(renderer.Render(scene), "transform-only refresh renders without full reconcile");

    auto replacement = Triangle(0.05f);
    black::MeshInstance replaced{replacement};
    replaced.world = moved;
    check(scene.Update(first, replaced), "mesh replacement update accepted");
    check(scene.MeshRevision() == initialMesh + 1, "mesh replacement classified for reconciliation");
    check(renderer.Render(scene), "mesh replacement triggers full reconciliation");

    black::MeshInstance added{sharedMesh};
    added.world.at(3, 0) = 0.0f;
    const auto extra = scene.Add(added);
    check(static_cast<bool>(extra), "entity addition accepted");
    check(renderer.Render(scene), "entity addition triggers full reconciliation");
    check(scene.Remove(extra), "entity removal accepted");
    check(renderer.Render(scene), "entity removal triggers full reconciliation");

    // Exercise several transform-only frames across the renderer's three-slot
    // instance buffer ring. A repeated edit to the same entity forces the dirty
    // history to deduplicate while inactive slots still have to catch up.
    for (int frame = 0; frame < 8; ++frame) {
        black::math::Mat4 ringWorld{};
        check(scene.GetTransform(first, ringWorld), "ring test reads live transform");
        ringWorld.at(3, 0) += (frame & 1) ? -0.03125f : 0.0625f;
        check(scene.UpdateTransform(first, ringWorld), "ring test transform mutation accepted");
        if ((frame & 1) == 0) {
            ringWorld.at(3, 1) += 0.015625f;
            check(scene.UpdateTransform(first, ringWorld), "ring test repeated same-entity mutation accepted");
        }
        check(renderer.Render(scene), "ring slot catches up to current transform snapshot");
        diagnostics = renderer.Diagnostics();
        check(diagnostics.instancesSubmitted == scene.Size(), "ring frame submits all live scene instances");
        if (expectsInstancing) {
            check(diagnostics.instancedDrawCalls == 2 && diagnostics.directDrawCalls == 0,
                  "D3D12/Vulkan ring frame keeps both distinct mesh runs instanced");
            if (frame >= 3) {
                check(diagnostics.bufferUpdateBytes == sizeof(black::math::Mat4),
                      "one dirty entity uploads exactly one matrix after ring warm-up");
            }
        } else {
            check(diagnostics.directDrawCalls == scene.Size() && diagnostics.instancedDrawCalls == 0,
                  "backend without a safe instance path keeps using direct draws");
            check(diagnostics.bufferUpdateBytes == 0,
                  "direct-draw fallback does not update instance buffers");
        }
    }

    auto runtimeLodMesh = Grid();
    black::Scene runtimeLodScene;
    const auto runtimeLodEntity = runtimeLodScene.Add(black::MeshInstance{runtimeLodMesh});
    check(static_cast<bool>(runtimeLodEntity), "direct-path runtime LOD entity is accepted");
    check(runtimeLodScene.SetBlackMeshLodEnabled(runtimeLodEntity, true),
          "direct-path scene enables Black-Mesh LOD");
    renderer.SetProjection(black::math::PerspectiveFovRH(
        0.7853981634f, static_cast<float>(width) / static_cast<float>(height), 0.1f, 5000.0f));
    renderer.SetView(black::math::LookAtRH(
        {0.0f, 0.0f, 6.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
    check(renderer.Render(runtimeLodScene), "renderer-owned LOD renders on the regular scene draw path");
    auto lodDiagnostics = renderer.Diagnostics();
    check(lodDiagnostics.blackMeshLodEntities == 1 &&
          lodDiagnostics.blackMeshLodSourceLeaves > 0 &&
          lodDiagnostics.blackMeshLodSelectedTriangles == runtimeLodMesh->indices.size() / 3,
          "regular draw path receives lossless source-resolution LOD geometry");
    if (!lodDiagnostics.gpuCullingEnabled) {
        check(lodDiagnostics.directDrawCalls == 1,
              "non-GPU-culling backend directly draws selected LOD geometry");
    } else {
        check(lodDiagnostics.gpuCullingOracleValidated,
              "GPU-culling backend validates selected LOD geometry");
    }
    renderer.SetView(black::math::LookAtRH(
        {0.0f, 0.0f, 1000.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
    check(renderer.Render(runtimeLodScene), "regular draw path coarsens the LOD after camera movement");
    lodDiagnostics = renderer.Diagnostics();
    check(lodDiagnostics.blackMeshLodSelectedTriangles < runtimeLodMesh->indices.size() / 3,
          "regular draw path consumes the coarser selected mesh");
    check(renderer.LastError().empty(), "renderer has no recorded failures");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
