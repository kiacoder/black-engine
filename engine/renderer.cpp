#include "renderer.h"

#include "deferred_retirement.h"
#include "geometry_validation.h"
#include "mesh.h"

#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace black {

namespace {

constexpr UINT kFrameCount = 2;

using Vertex = MeshVertex;

struct GeometryMesh {
    ComPtr<ID3D12Resource> buffer;
    D3D12_VERTEX_BUFFER_VIEW view{};
    UINT vertexCount = 0;
    ComPtr<ID3D12Resource> indexBuffer;
    D3D12_INDEX_BUFFER_VIEW indexView{};
    UINT indexCount = 0;
};

struct GeometryBatch {
    std::shared_ptr<GeometryMesh> mesh;
    math::Mat4 world = math::Identity();
};

} // namespace

struct Renderer::Impl {
    ComPtr<IDXGIFactory6> factory;
    ComPtr<IDXGIAdapter1> adapter;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<IDXGISwapChain3> swapChain;
    ComPtr<ID3D12DescriptorHeap> rtvHeap;
    ComPtr<ID3D12DescriptorHeap> dsvHeap;
    ComPtr<ID3D12Resource> depthTarget;
    std::array<ComPtr<ID3D12Resource>, kFrameCount> targets;
    std::array<ComPtr<ID3D12CommandAllocator>, kFrameCount> allocators;
    std::array<UINT64, kFrameCount> frameFenceValues{};
    ComPtr<ID3D12GraphicsCommandList> commandList;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12RootSignature> rootSignature;
    ComPtr<ID3D12PipelineState> pipelineState;
    std::vector<GeometryBatch> geometryBatches;
    struct MeshCacheEntry { std::weak_ptr<const MeshData> owner; std::shared_ptr<GeometryMesh> gpu; };
    std::vector<MeshCacheEntry> meshCache;
    // Meshes a scene reconciliation stopped using are retired instead of
    // destroyed immediately: submitted command lists may still reference them.
    DeferredRetirement<std::shared_ptr<GeometryMesh>> retiredMeshes;
    std::uint64_t renderedSceneRevision = 0;
    HANDLE fenceEvent = nullptr;
    UINT rtvStride = 0;
    UINT frameIndex = 0;
    UINT64 fenceValue = 0;
    UINT width = 0;
    UINT height = 0;
    math::Mat4 view = math::Identity();
    math::Mat4 projection = math::Identity();
    std::wstring adapterName = L"Unknown adapter";
    UINT64 localBudget = 0;
    UINT64 localUsage = 0;
    bool initialized = false;

    Impl() = default;
    ~Impl() {
        if (initialized) WaitGpu();
        // The GPU is idle after the wait, so everything can be released now.
        if (fence) retiredMeshes.Sweep(fence->GetCompletedValue());
        retiredMeshes.Clear();
        if (fenceEvent) CloseHandle(fenceEvent);
    }

    bool Init(HWND hwnd, UINT w, UINT h) {
        width = w;
        height = h;
        HRESULT hr = CreateDXGIFactory2(0, IID_PPV_ARGS(&factory));
        if (FAILED(hr)) return Fail(L"CreateDXGIFactory2", hr);

        for (UINT i = 0; factory->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                                                              IID_PPV_ARGS(&adapter)) != DXGI_ERROR_NOT_FOUND; ++i) {
            DXGI_ADAPTER_DESC1 desc{};
            adapter->GetDesc1(&desc);
            if ((desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0 &&
                SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), nullptr))) {
                adapterName = desc.Description;
                break;
            }
            adapter.Reset();
        }
        if (!adapter) return Fail(L"No hardware D3D12 adapter found", E_FAIL);
        if (FAILED(hr = D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))))
            return Fail(L"D3D12CreateDevice", hr);

        D3D12_COMMAND_QUEUE_DESC qd{};
        qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        if (FAILED(hr = device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue)))) return Fail(L"CreateCommandQueue", hr);

        DXGI_SWAP_CHAIN_DESC1 sd{};
        sd.Width = w; sd.Height = h;
        sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.SampleDesc.Count = 1;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount = kFrameCount;
        sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        ComPtr<IDXGISwapChain1> baseSwap;
        if (FAILED(hr = factory->CreateSwapChainForHwnd(queue.Get(), hwnd, &sd, nullptr, nullptr, &baseSwap)))
            return Fail(L"CreateSwapChainForHwnd", hr);
        if (FAILED(hr = baseSwap.As(&swapChain))) return Fail(L"Query IDXGISwapChain3", hr);
        factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);

        D3D12_DESCRIPTOR_HEAP_DESC hd{};
        hd.NumDescriptors = kFrameCount; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        if (FAILED(hr = device->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&rtvHeap)))) return Fail(L"Create RTV heap", hr);
        rtvStride = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        if (!CreateTargets()) return false;
        if (!CreateDepthTarget(w, h)) return false;
        for (auto& frameAllocator : allocators) {
            if (FAILED(hr = device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&frameAllocator))))
                return Fail(L"CreateCommandAllocator", hr);
        }
        if (FAILED(hr = device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocators[0].Get(), nullptr,
                                                  IID_PPV_ARGS(&commandList)))) return Fail(L"CreateCommandList", hr);
        commandList->Close();
        if (!CreateTrianglePipeline()) return false;
        if (FAILED(hr = device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) return Fail(L"CreateFence", hr);
        fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!fenceEvent) return Fail(L"CreateEvent", HRESULT_FROM_WIN32(GetLastError()));

        frameIndex = swapChain->GetCurrentBackBufferIndex();
        initialized = true;
        return true;
    }

    bool CreateTargets() {
        D3D12_CPU_DESCRIPTOR_HANDLE handle = rtvHeap->GetCPUDescriptorHandleForHeapStart();
        for (UINT i = 0; i < kFrameCount; ++i) {
            HRESULT hr = swapChain->GetBuffer(i, IID_PPV_ARGS(&targets[i]));
            if (FAILED(hr)) return Fail(L"Get swap-chain buffer", hr);
            device->CreateRenderTargetView(targets[i].Get(), nullptr, handle);
            handle.ptr += rtvStride;
        }
        return true;
    }

    bool CreateDepthTarget(UINT targetWidth, UINT targetHeight) {
        HRESULT hr = S_OK;
        if (!dsvHeap) {
            D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
            heapDesc.NumDescriptors = 1;
            heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
            if (FAILED(hr = device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&dsvHeap))))
                return Fail(L"Create DSV heap", hr);
        }
        depthTarget.Reset();
        D3D12_HEAP_PROPERTIES heapProps{D3D12_HEAP_TYPE_DEFAULT};
        D3D12_RESOURCE_DESC resourceDesc{};
        resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        resourceDesc.Width = targetWidth;
        resourceDesc.Height = targetHeight;
        resourceDesc.DepthOrArraySize = 1;
        resourceDesc.MipLevels = 1;
        resourceDesc.Format = DXGI_FORMAT_D32_FLOAT;
        resourceDesc.SampleDesc.Count = 1;
        resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        resourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
        D3D12_CLEAR_VALUE clearValue{};
        clearValue.Format = DXGI_FORMAT_D32_FLOAT;
        clearValue.DepthStencil.Depth = 1.0f;
        clearValue.DepthStencil.Stencil = 0;
        if (FAILED(hr = device->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &resourceDesc,
                D3D12_RESOURCE_STATE_DEPTH_WRITE, &clearValue, IID_PPV_ARGS(&depthTarget))))
            return Fail(L"Create depth target", hr);
        device->CreateDepthStencilView(depthTarget.Get(), nullptr, dsvHeap->GetCPUDescriptorHandleForHeapStart());
        return true;
    }

    bool CreateTrianglePipeline() {
        static constexpr char shaderSource[] = R"(
struct VertexInput { float3 position : POSITION; float3 color : COLOR; };
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
cbuffer Transform : register(b0) { row_major float4x4 worldViewProjection; }
PixelInput VSMain(VertexInput input) {
    PixelInput output;
    output.position = mul(float4(input.position, 1.0), worldViewProjection);
    output.color = input.color;
    return output;
}
float4 PSMain(PixelInput input) : SV_TARGET {
    return float4(input.color, 1.0);
}
)";
        ComPtr<ID3DBlob> vertexShader;
        ComPtr<ID3DBlob> pixelShader;
        ComPtr<ID3DBlob> errors;
        HRESULT hr = D3DCompile(shaderSource, sizeof(shaderSource) - 1, "BlackEngineTriangle", nullptr, nullptr,
                                "VSMain", "vs_5_0", D3DCOMPILE_ENABLE_STRICTNESS, 0, &vertexShader, &errors);
        if (FAILED(hr)) return FailShader(L"Compile triangle vertex shader", hr, errors.Get());
        errors.Reset();
        hr = D3DCompile(shaderSource, sizeof(shaderSource) - 1, "BlackEngineTriangle", nullptr, nullptr,
                        "PSMain", "ps_5_0", D3DCOMPILE_ENABLE_STRICTNESS, 0, &pixelShader, &errors);
        if (FAILED(hr)) return FailShader(L"Compile triangle pixel shader", hr, errors.Get());

        D3D12_ROOT_PARAMETER rootParameter{};
        rootParameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        rootParameter.Constants.ShaderRegister = 0;
        rootParameter.Constants.RegisterSpace = 0;
        rootParameter.Constants.Num32BitValues = 16;
        rootParameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
        D3D12_ROOT_SIGNATURE_DESC rootDesc{};
        rootDesc.NumParameters = 1;
        rootDesc.pParameters = &rootParameter;
        rootDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        ComPtr<ID3DBlob> signature;
        errors.Reset();
        hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, &errors);
        if (FAILED(hr)) return FailShader(L"Serialize triangle root signature", hr, errors.Get());
        if (FAILED(hr = device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(),
                                                   IID_PPV_ARGS(&rootSignature))))
            return Fail(L"Create triangle root signature", hr);

        const D3D12_INPUT_ELEMENT_DESC inputLayout[] = {
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        };
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
        pso.InputLayout = {inputLayout, static_cast<UINT>(std::size(inputLayout))};
        pso.pRootSignature = rootSignature.Get();
        pso.VS = {vertexShader->GetBufferPointer(), vertexShader->GetBufferSize()};
        pso.PS = {pixelShader->GetBufferPointer(), pixelShader->GetBufferSize()};
        pso.RasterizerState = {D3D12_FILL_MODE_SOLID, D3D12_CULL_MODE_NONE, FALSE, D3D12_DEFAULT_DEPTH_BIAS,
                               D3D12_DEFAULT_DEPTH_BIAS_CLAMP, D3D12_DEFAULT_SLOPE_SCALED_DEPTH_BIAS, TRUE, FALSE,
                               FALSE, 0, D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF};
        pso.BlendState.AlphaToCoverageEnable = FALSE;
        pso.BlendState.IndependentBlendEnable = FALSE;
        D3D12_RENDER_TARGET_BLEND_DESC blend{};
        blend.BlendEnable = FALSE;
        blend.LogicOpEnable = FALSE;
        blend.SrcBlend = D3D12_BLEND_ONE;
        blend.DestBlend = D3D12_BLEND_ZERO;
        blend.BlendOp = D3D12_BLEND_OP_ADD;
        blend.SrcBlendAlpha = D3D12_BLEND_ONE;
        blend.DestBlendAlpha = D3D12_BLEND_ZERO;
        blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        blend.LogicOp = D3D12_LOGIC_OP_NOOP;
        blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        for (auto& target : pso.BlendState.RenderTarget) target = blend;
        pso.SampleMask = UINT_MAX;
        pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pso.NumRenderTargets = 1;
        pso.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
        pso.SampleDesc.Count = 1;
        pso.DepthStencilState.DepthEnable = TRUE;
        pso.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
        pso.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        pso.DepthStencilState.StencilEnable = FALSE;
        pso.DSVFormat = DXGI_FORMAT_D32_FLOAT;
        pso.NodeMask = 0;
        pso.Flags = D3D12_PIPELINE_STATE_FLAG_NONE;
        if (FAILED(hr = device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(&pipelineState))))
            return Fail(L"Create triangle pipeline state", hr);
        return true;
    }

    bool CreateIndexedMesh(const Vertex* vertices, size_t vertexCount, const UINT* indices,
                           size_t indexCount, std::shared_ptr<GeometryMesh>& mesh) {
        const auto validation = geometry::ValidateMesh(
            {vertexCount, sizeof(Vertex), indices, indexCount, UINT_MAX, UINT_MAX, vertices != nullptr});
        if (!validation) return Fail(geometry::ErrorMessage(validation.error), E_INVALIDARG);
        mesh = std::make_shared<GeometryMesh>();
        const UINT vertexBytes = static_cast<UINT>(vertexCount * sizeof(Vertex));
        const UINT indexBytes = static_cast<UINT>(indexCount * sizeof(UINT));
        const D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_UPLOAD};
        const D3D12_RESOURCE_DESC vertexDesc{D3D12_RESOURCE_DIMENSION_BUFFER, 0, vertexBytes, 1, 1,
            1, DXGI_FORMAT_UNKNOWN, {1, 0}, D3D12_TEXTURE_LAYOUT_ROW_MAJOR, D3D12_RESOURCE_FLAG_NONE};
        HRESULT hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &vertexDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&mesh->buffer));
        if (FAILED(hr)) return Fail(L"Create geometry vertex buffer", hr);
        void* mapped = nullptr;
        const D3D12_RANGE readRange{0, 0};
        if (FAILED(hr = mesh->buffer->Map(0, &readRange, &mapped))) return Fail(L"Map geometry vertex buffer", hr);
        std::memcpy(mapped, vertices, vertexBytes);
        mesh->buffer->Unmap(0, nullptr);
        mesh->view = {mesh->buffer->GetGPUVirtualAddress(), vertexBytes, sizeof(Vertex)};
        mesh->vertexCount = static_cast<UINT>(vertexCount);

        const D3D12_RESOURCE_DESC indexDesc{D3D12_RESOURCE_DIMENSION_BUFFER, 0, indexBytes, 1, 1,
            1, DXGI_FORMAT_UNKNOWN, {1, 0}, D3D12_TEXTURE_LAYOUT_ROW_MAJOR, D3D12_RESOURCE_FLAG_NONE};
        if (FAILED(hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &indexDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&mesh->indexBuffer))))
            return Fail(L"Create geometry index buffer", hr);
        if (FAILED(hr = mesh->indexBuffer->Map(0, &readRange, &mapped))) return Fail(L"Map geometry index buffer", hr);
        std::memcpy(mapped, indices, indexBytes);
        mesh->indexBuffer->Unmap(0, nullptr);
        mesh->indexView = {mesh->indexBuffer->GetGPUVirtualAddress(), indexBytes, DXGI_FORMAT_R32_UINT};
        mesh->indexCount = static_cast<UINT>(indexCount);
        return true;
    }

    bool ReconcileScene(const Scene& scene) {
        auto entities = scene.Enumerate();
        std::vector<GeometryBatch> nextBatches;
        nextBatches.reserve(entities.size());
        std::vector<MeshCacheEntry> nextCache;
        nextCache.reserve(entities.size());
        for (const auto& entity : entities) {
            auto found = std::find_if(meshCache.begin(), meshCache.end(), [&](const auto& entry) {
                return !entry.owner.owner_before(entity.instance.mesh) && !entity.instance.mesh.owner_before(entry.owner);
            });
            std::shared_ptr<GeometryMesh> gpuMesh;
            if (found != meshCache.end()) gpuMesh = found->gpu;
            else {
                auto pending = std::find_if(nextCache.begin(), nextCache.end(), [&](const auto& entry) {
                    return !entry.owner.owner_before(entity.instance.mesh) && !entity.instance.mesh.owner_before(entry.owner);
                });
                if (pending != nextCache.end()) gpuMesh = pending->gpu;
                else if (!CreateIndexedMesh(entity.instance.mesh->vertices.data(), entity.instance.mesh->vertices.size(),
                                             entity.instance.mesh->indices.data(), entity.instance.mesh->indices.size(), gpuMesh)) return false;
            }
            nextCache.push_back({entity.instance.mesh, gpuMesh});
            nextBatches.push_back({std::move(gpuMesh), entity.instance.world});
        }
        // Meshes no longer referenced by any upcoming batch may still be
        // referenced by submitted command lists. Tag them as pending here;
        // Render() tags them with the fence value of the next submitted frame
        // and releases them once that fence completes.
        for (auto& entry : meshCache) {
            const bool stillUsed = std::any_of(nextCache.begin(), nextCache.end(),
                [&](const auto& next) { return next.gpu == entry.gpu; });
            if (entry.gpu && !stillUsed) retiredMeshes.Retire(std::move(entry.gpu));
        }
        meshCache.swap(nextCache);
        geometryBatches.swap(nextBatches);
        renderedSceneRevision = scene.Revision();
        return true;
    }

    void ClearTargets() { for (auto& target : targets) target.Reset(); }

    bool Resize(UINT w, UINT h) {
        if (!w || !h) return true;
        if (!WaitGpu()) return false;
        if (fence) retiredMeshes.Sweep(fence->GetCompletedValue());
        for (auto& value : frameFenceValues) value = 0;
        ClearTargets();
        depthTarget.Reset();
        HRESULT hr = swapChain->ResizeBuffers(kFrameCount, w, h, DXGI_FORMAT_R8G8B8A8_UNORM, 0);
        if (FAILED(hr)) { width = height = 0; return Fail(L"ResizeBuffers", hr); }
        width = w; height = h;
        if (!CreateTargets()) return false;
        if (!CreateDepthTarget(w, h)) return false;
        frameIndex = swapChain->GetCurrentBackBufferIndex();
        return true;
    }

    void RefreshMemoryInfo() {
        ComPtr<IDXGIAdapter3> adapter3;
        if (FAILED(adapter.As(&adapter3))) return;
        DXGI_QUERY_VIDEO_MEMORY_INFO info{};
        if (FAILED(adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info))) return;
        localBudget = info.Budget;
        localUsage = info.CurrentUsage;
    }

    bool Render(const Scene& scene) {
        if (scene.Revision() != renderedSceneRevision && !ReconcileScene(scene)) return false;
        if (fence->GetCompletedValue() < frameFenceValues[frameIndex]) {
            HRESULT waitHr = fence->SetEventOnCompletion(frameFenceValues[frameIndex], fenceEvent);
            if (FAILED(waitHr)) return Fail(L"Wait for frame allocator", waitHr);
            WaitForSingleObject(fenceEvent, INFINITE);
        }
        HRESULT hr = allocators[frameIndex]->Reset();
        if (FAILED(hr)) return Fail(L"Reset allocator", hr);
        if (FAILED(hr = commandList->Reset(allocators[frameIndex].Get(), nullptr))) return Fail(L"Reset command list", hr);
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = targets[frameIndex].Get();
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        commandList->ResourceBarrier(1, &barrier);
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = rtvHeap->GetCPUDescriptorHandleForHeapStart();
        rtv.ptr += static_cast<SIZE_T>(frameIndex) * rtvStride;
        const D3D12_CPU_DESCRIPTOR_HANDLE dsv = dsvHeap->GetCPUDescriptorHandleForHeapStart();
        commandList->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
        constexpr float color[] = {0.025f, 0.035f, 0.055f, 1.0f};
        commandList->ClearRenderTargetView(rtv, color, 0, nullptr);
        commandList->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
        const D3D12_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f};
        const D3D12_RECT scissor{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
        commandList->RSSetViewports(1, &viewport);
        commandList->RSSetScissorRects(1, &scissor);
        commandList->SetGraphicsRootSignature(rootSignature.Get());
        commandList->SetPipelineState(pipelineState.Get());
        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        for (const auto& batch : geometryBatches) {
            if (!batch.mesh) continue;
            const math::Mat4 worldViewProjection = math::Multiply(
                math::Multiply(batch.world, view), projection);
            commandList->SetGraphicsRoot32BitConstants(0, 16, worldViewProjection.values.data(), 0);
            commandList->IASetVertexBuffers(0, 1, &batch.mesh->view);
            commandList->IASetIndexBuffer(&batch.mesh->indexView);
            commandList->DrawIndexedInstanced(batch.mesh->indexCount, 1, 0, 0, 0);
        }
        std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
        commandList->ResourceBarrier(1, &barrier);
        if (FAILED(hr = commandList->Close())) return Fail(L"Close command list", hr);
        ID3D12CommandList* lists[] = {commandList.Get()};
        queue->ExecuteCommandLists(1, lists);
        if (FAILED(hr = swapChain->Present(1, 0))) return Fail(L"Present", hr);
        const UINT submittedFrame = frameIndex;
        const UINT64 submittedFence = ++fenceValue;
        // Retired meshes are only referenced by command lists submitted
        // before this frame's list (batches already exclude them), so once
        // this frame's fence completes they are provably safe to release.
        retiredMeshes.TagPendingWith(submittedFence);
        frameFenceValues[submittedFrame] = submittedFence;
        if (FAILED(hr = queue->Signal(fence.Get(), submittedFence))) return Fail(L"Signal frame fence", hr);
        // Non-blocking: anything not yet complete stays held until a later sweep.
        retiredMeshes.Sweep(fence->GetCompletedValue());
        frameIndex = swapChain->GetCurrentBackBufferIndex();
        return true;
    }

    bool WaitGpu() {
        if (!queue || !fence) return true;
        const UINT64 value = ++fenceValue;
        HRESULT hr = queue->Signal(fence.Get(), value);
        if (FAILED(hr)) return Fail(L"Signal fence", hr);
        if (fence->GetCompletedValue() < value) {
            if (FAILED(hr = fence->SetEventOnCompletion(value, fenceEvent))) return Fail(L"Fence event", hr);
            WaitForSingleObject(fenceEvent, INFINITE);
        }
        return true;
    }

    static bool FailShader(const wchar_t* stage, HRESULT hr, ID3DBlob* errors) {
        std::wstring message = stage;
        message += L" failed (HRESULT 0x";
        wchar_t code[16]{};
        swprintf_s(code, L"%08X", static_cast<unsigned>(hr));
        message += code;
        message += L")";
        if (errors && errors->GetBufferPointer()) {
            const char* text = static_cast<const char*>(errors->GetBufferPointer());
            const int length = MultiByteToWideChar(CP_UTF8, 0, text, static_cast<int>(errors->GetBufferSize()), nullptr, 0);
            if (length > 0) {
                std::wstring diagnostic(static_cast<size_t>(length), L'\0');
                MultiByteToWideChar(CP_UTF8, 0, text, static_cast<int>(errors->GetBufferSize()), diagnostic.data(), length);
                message += L"\n\n" + diagnostic;
            }
        }
        MessageBoxW(nullptr, message.c_str(), L"Black Engine — shader/pipeline error", MB_OK | MB_ICONERROR);
        return false;
    }

    static bool Fail(const wchar_t* what, HRESULT hr) {
        wchar_t message[256]{};
        swprintf_s(message, L"%ls failed (HRESULT 0x%08X)", what, static_cast<unsigned>(hr));
        MessageBoxW(nullptr, message, L"Black Engine — startup/runtime error", MB_OK | MB_ICONERROR);
        return false;
    }
};

Renderer::Renderer() : impl_(std::make_unique<Impl>()) {}
Renderer::~Renderer() = default;

bool Renderer::Initialize(HWND hwnd, std::uint32_t width, std::uint32_t height) {
    return impl_->Init(hwnd, static_cast<UINT>(width), static_cast<UINT>(height));
}

bool Renderer::Resize(std::uint32_t width, std::uint32_t height) {
    return impl_->Resize(static_cast<UINT>(width), static_cast<UINT>(height));
}

bool Renderer::Render(const Scene& scene) { return impl_->Render(scene); }

void Renderer::SetView(const math::Mat4& view) noexcept { impl_->view = view; }

void Renderer::SetProjection(const math::Mat4& projection) noexcept { impl_->projection = projection; }

void Renderer::RefreshMemoryInfo() { impl_->RefreshMemoryInfo(); }

RendererDiagnostics Renderer::Diagnostics() const {
    RendererDiagnostics diagnostics;
    diagnostics.adapterName = impl_->adapterName;
    diagnostics.localBudget = impl_->localBudget;
    diagnostics.localUsage = impl_->localUsage;
    diagnostics.width = impl_->width;
    diagnostics.height = impl_->height;
    return diagnostics;
}

} // namespace black
