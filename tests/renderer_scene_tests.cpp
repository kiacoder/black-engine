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
} // namespace

int main(int argc,char** argv) {
    if(argc==2&&std::strcmp(argv[1],"--encoder-abort-only")==0)return RunEncoderAbortValidation();
    if(argc==2&&std::strcmp(argv[1],"--extent-only")==0)return RunExtentValidation();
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
        std::cerr << "renderer init error: " << renderer.LastError() << '\\n';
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
