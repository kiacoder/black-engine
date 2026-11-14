#include "camera.h"
#include "mesh.h"
#include "renderer.h"
#include "scene.h"
#include "rhi_test_common.h"
#include "rhi/rhi_device.h"

#include <windows.h>

#include <cstdlib>
#include <iostream>
#include <memory>

namespace {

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

} // namespace

int main() {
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
    if (const char* gpuHint = std::getenv("BLACK_ENGINE_GPU")) renderer.SetGpuHint(gpuHint);
    renderer.SetVsync(false);
    black::rhi::Api api = black::rhi::Api::Direct3D;
    if (const char* backend = std::getenv("BLACK_ENGINE_BACKEND"); backend && std::string(backend) == "vulkan")
        api = black::rhi::Api::Vulkan;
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

    check(renderer.Render(scene), "initial structure reconciliation renders");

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

    check(renderer.LastError().empty(), "renderer has no recorded failures");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
