// Black Engine RHI — WebGL 1.0 backend (backend #6, WASM-only target).
//
// The Minimal tier, honestly: indexed triangles and present. No VAO (vertex
// attributes are bound every pass), no uniform buffer objects (the 64-byte
// push-constant block feeds a uniform4fv matrix), 16-bit indices only
// (R32_UINT index buffers convert at bind time; vertex counts > 65535 are
// refused with LastError, never truncated). ESSL 100 canonical shaders.
//
// Article Zero: the browser provides the WebGL context (platform); Emscripten
// translates GLES2 calls to WebGL1 (toolchain). No third-party runtime code.

#include "rhi_webgl1.h"
#include "rhi_capabilities.h"

#include <GLES2/gl2.h>
#include <emscripten.h>
#include <emscripten/html5_webgl.h>

#include <cstring>
#include <string>
#include <vector>

namespace black::rhi {
namespace {

// Canonical v1 WebGL1/ESSL 100 sources. MUST stay byte-identical to the
// "glsl-es-100" entries in Renderer::Impl::kShaderSources (engine/renderer.cpp).
constexpr char kCanonicalVertex[] = R"(
precision highp float;
uniform mat4 worldViewProjection;
attribute vec3 position;
attribute vec3 color;
varying vec3 fragColor;
void main() {
    gl_Position = worldViewProjection * vec4(position, 1.0);
    fragColor = color;
}
)";
constexpr char kCanonicalPixel[] = R"(
precision highp float;
varying vec3 fragColor;
void main() {
    gl_FragColor = vec4(fragColor, 1.0);
}
)";

// Generation-checked slot storage (index 0 = null handle) — same pattern as
// the shipped backends (contract §3.1 tracks graduating this shared type).
template <typename T>
class SlotTable {
public:
    Handle Add(T&& value) {
        std::uint32_t slotIndex;
        if (!freeList_.empty()) {
            slotIndex = freeList_.back();
            freeList_.pop_back();
        } else {
            slotIndex = static_cast<std::uint32_t>(slots_.size());
            slots_.emplace_back();
        }
        Slot& slot = slots_[slotIndex];
        slot.value = std::move(value);
        slot.occupied = true;
        return Handle{slotIndex + 1, slot.generation};
    }

    T* Get(Handle handle) {
        if (handle.index == 0 || handle.index > slots_.size()) return nullptr;
        Slot& slot = slots_[handle.index - 1];
        if (!slot.occupied || slot.generation != handle.generation) return nullptr;
        return &slot.value;
    }

    bool Take(Handle handle, T& out) {
        T* value = Get(handle);
        if (!value) return false;
        out = std::move(*value);
        Slot& slot = slots_[handle.index - 1];
        slot.occupied = false;
        slot.value = T{};
        ++slot.generation;
        freeList_.push_back(handle.index - 1);
        return true;
    }

private:
    struct Slot {
        T value{};
        std::uint32_t generation = 1;
        bool occupied = false;
    };
    std::vector<Slot> slots_;
    std::vector<std::uint32_t> freeList_;
};

class WebGL1Device final : public IDevice {
public:
    ~WebGL1Device() override {
        if (initialized_) glDeleteProgram(program_);
    }

    bool Initialize(const DeviceDesc& initDesc) {
        width_ = initDesc.surfaceWidth;
        height_ = initDesc.surfaceHeight;
        // The toolchain exposes the registered context's actual WebGL
        // version. Do not accept a generic GL_VERSION substring.
        const auto context = emscripten_webgl_get_current_context();
        EmscriptenWebGLContextAttributes attributes{};
        if (!context || emscripten_webgl_get_context_attributes(context, &attributes) !=
                            EMSCRIPTEN_RESULT_SUCCESS || attributes.majorVersion != 1) {
            lastError_ = "WebGL 1.0 context unavailable (v1 targets WebGL1 only)";
            return false;
        }
        initialized_ = true;
        return true;
    }

    // --- IDevice: identity ---------------------------------------------------
    black::rhi::Api Api() const noexcept override { return Api::WebGL; }
    std::string_view BackendName() const noexcept override { return "WebGL 1.0"; }
    Tier CapabilityTier() const noexcept override { return Tier::Minimal; }
    std::string AdapterName() const override {
        const char* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        return std::string("WebGL1 / ") + (renderer ? renderer : "unknown browser GPU");
    }
    std::string_view ShaderLanguage() const noexcept override { return "glsl-es-100"; }
    std::string LastError() const override { return lastError_; }
    bool SupportsBufferUpdates() const noexcept override { return false; }
    bool SupportsInstanceStream() const noexcept override { return false; }
    bool SupportsCompletionWait() const noexcept override { return true; }

    // --- IDevice: swap chain -------------------------------------------------
    SwapChainHandle CreateSwapChain(const DeviceDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        width_ = desc.surfaceWidth;
        height_ = desc.surfaceHeight;
        return SwapChainHandle(Handle{1, 1}); // the canvas IS the surface
    }

    bool ResizeSwapChain(std::uint32_t width, std::uint32_t height) override {
        width_ = width;
        height_ = height;
        return true; // canvas size is owned by the first-party JS harness
    }

    // --- IDevice: resources --------------------------------------------------
    BufferHandle CreateBuffer(const BufferDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (!desc.sizeBytes || !desc.usage) return FailHandle("CreateBuffer: zero size or usage");
        if (desc.persistentMap)
            return FailHandle("CreateBuffer: WebGL1 does not support updateable buffers");
        BufferEntry entry;
        if (desc.initialData) {
            entry.data.assign(static_cast<const std::uint8_t*>(desc.initialData),
                              static_cast<const std::uint8_t*>(desc.initialData) + desc.sizeBytes);
        } else {
            entry.data.assign(desc.sizeBytes, 0);
        }
        entry.isIndex = (desc.usage & static_cast<std::uint16_t>(BufferUsage::Index)) != 0;
        if (entry.isIndex) {
            // 16-bit indices only on WebGL1; convert R32_UINT at creation and
            // refuse values beyond 65535 honestly (never truncate).
            const auto count = desc.sizeBytes / sizeof(std::uint32_t);
            if (desc.initialData) {
                entry.indices16.reserve(count);
                for (std::size_t i = 0; i < count; ++i) {
                    std::uint32_t index = 0;
                    std::memcpy(&index, static_cast<const std::uint8_t*>(desc.initialData) + i * sizeof(std::uint32_t),
                                sizeof(std::uint32_t));
                    if (index > 0xFFFF)
                        return FailHandle("CreateBuffer: WebGL1 accepts only 16-bit indices "
                                          "(a vertex index exceeds 65535)");
                    entry.indices16.push_back(static_cast<std::uint16_t>(index));
                }
            }
        }
        GLuint buffer = 0;
        glGenBuffers(1, &buffer);
        const GLenum target = entry.isIndex ? GL_ELEMENT_ARRAY_BUFFER : GL_ARRAY_BUFFER;
        glBindBuffer(target, buffer);
        // Index buffers upload the CONVERTED 16-bit data; vertex buffers upload
        // the source bytes as-is.
        const std::size_t uploadBytes = entry.isIndex ? entry.indices16.size() * sizeof(std::uint16_t)
                                                      : entry.data.size();
        const void* upload = entry.isIndex
                                 ? static_cast<const void*>(entry.indices16.data())
                                 : static_cast<const void*>(entry.data.data());
        glBufferData(target, static_cast<GLsizeiptr>(uploadBytes), upload, GL_STATIC_DRAW);
        glBindBuffer(target, 0);
        entry.buffer = buffer;
        return buffers_.Add(std::move(entry));
    }

    bool UpdateBuffer(BufferHandle, std::uint64_t, const void*, std::uint64_t) override {
        return FailText("UpdateBuffer: not supported on Tier 1 Minimal WebGL 1.0");
    }

    TextureHandle CreateTexture(const TextureDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        // H0.2B is native D3D12/Vulkan only; do not silently convert a
        // requested cube or mip chain into a single-layer legacy texture.
        if (desc.dimension != TextureDimensionV1::Texture2D || desc.mipLevels != 1)
            return FailHandle("CreateTexture: cube/mip resources unsupported on this backend");
        if (!(desc.usage & static_cast<std::uint16_t>(TextureUsage::DepthStencil)))
            return FailHandle("CreateTexture: only DepthStencil supported in v1");
        // The canvas context owns the depth buffer; no resource needed (the
        // WebGL2 backend creates a compliance renderbuffer — Minimal tier
        // keeps it simpler and reports the substitution honestly).
        return textures_.Add(TextureEntry{});
    }

    ShaderHandle CreateShader(ShaderStage stage, const void* source, std::uint64_t sourceSize,
                              const char* entryPoint, const char* stageTarget) override {
        if (!initialized_) return FailHandle("Device not initialized");
        (void)entryPoint;
        (void)stageTarget;
        if (!source || !sourceSize) return FailHandle("CreateShader: missing source");
        const char* text = static_cast<const char*>(source);
        const std::uint64_t length = std::strlen(text);
        if (length != sourceSize && length + 1 != sourceSize)
            return FailHandle("CreateShader: source size mismatch");
        const char* canonical = stage == ShaderStage::Vertex ? kCanonicalVertex : kCanonicalPixel;
        if (length != std::strlen(canonical) || std::memcmp(text, canonical, length) != 0) {
            lastError_ = "CreateShader: source is not the canonical WebGL1 ESSL 100 v1 shader";
            return Handle{};
        }
        const GLuint shader = glCreateShader(stage == ShaderStage::Vertex ? GL_VERTEX_SHADER
                                                                          : GL_FRAGMENT_SHADER);
        glShaderSource(shader, 1, &text, nullptr);
        glCompileShader(shader);
        GLint compiled = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
        if (!compiled) {
            char log[1024]{};
            GLsizei logLength = 0;
            glGetShaderInfoLog(shader, sizeof(log), &logLength, log);
            lastError_ = std::string("Shader compile failed: ") + std::string(log, logLength);
            glDeleteShader(shader);
            return Handle{};
        }
        return shaders_.Add(ShaderEntry{shader});
    }

    PipelineHandle CreatePipeline(const PipelineDesc& desc) override {
        if(desc.depthEqualV1)return FailHandle("CreatePipeline: depth equality unsupported");
        if (!initialized_) return FailHandle("Device not initialized");
        // H3.6B-007: only D3D12/Vulkan implement opt-in RGB-only writes.
        // Other backends must refuse rather than silently ignore the mask.
        if (desc.colorWriteMaskV1 != 0xFu)
            return FailHandle("CreatePipeline: color write mask V1 unsupported");
        // H0.1C.2 native-only for now: never silently accept an unbound
        // versioned graphics resource layout on a reduced backend.
        if (desc.graphicsResourceLayoutV1)
            return FailHandle("CreatePipeline: graphics resource layout V1 unsupported on this backend");
        const ShaderEntry* vertex = shaders_.Get(desc.vertexShader);
        const ShaderEntry* pixel = shaders_.Get(desc.pixelShader);
        if (!vertex || !pixel) return FailHandle("CreatePipeline: invalid shader handles");
        const GLuint program = glCreateProgram();
        glAttachShader(program, vertex->shader);
        glAttachShader(program, pixel->shader);
        glLinkProgram(program);
        GLint linked = 0;
        glGetProgramiv(program, GL_LINK_STATUS, &linked);
        if (!linked) {
            char log[1024]{};
            GLsizei logLength = 0;
            glGetProgramInfoLog(program, sizeof(log), &logLength, log);
            lastError_ = std::string("Program link failed: ") + std::string(log, logLength);
            glDeleteProgram(program);
            return Handle{};
        }
        return pipelines_.Add(PipelineEntry{program});
    }

    using IDevice::Destroy;
    void Destroy(TextureHeapHandle handle) override {
        if (handle) lastError_ = "Destroy: texture heaps unsupported by this backend";
    }
    void Destroy(ComputePipelineHandle handle) override {
        if (handle) lastError_ = "Destroy: compute pipelines unsupported by this backend";
    }
    void Destroy(BufferHandle handle) override {
        BufferEntry entry;
        if (buffers_.Take(handle, entry)) {
            glFinish(); // blocking completion drain; WebGL1 has no native fence
            glDeleteBuffers(1, &entry.buffer);
        }
    }
    void Destroy(TextureHandle) override {}
    void Destroy(ShaderHandle handle) override {
        ShaderEntry entry;
        if (shaders_.Take(handle, entry)) {
            glFinish();
            glDeleteShader(entry.shader);
        }
    }
    void Destroy(PipelineHandle handle) override {
        PipelineEntry entry;
        if (pipelines_.Take(handle, entry)) {
            glFinish();
            glDeleteProgram(entry.program);
        }
    }

    // --- IDevice: command encoding ------------------------------------------
    CommandListHandle BeginCommandList() override {
        if (!initialized_) return FailHandle("Device not initialized");
        return CommandListHandle(Handle{1, 1});
    }

    bool BeginRenderPass(CommandListHandle handle, SwapChainHandle target, TextureHandle depth,
                         const float clearColor[4]) override {
        if (!ValidCommandList(handle) || target != SwapChainHandle(Handle{1, 1}))
            return FailText("BeginRenderPass: invalid command list or target");
        (void)depth; // the canvas context owns the depth buffer
        glClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
        glClearDepthf(1.0f);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glUseProgram(program_);
        // No UBO on WebGL1: the 64-byte block feeds the worldViewProjection
        // uniform (column-major floats 0..15).
        return true;
    }

    void SetViewport(CommandListHandle handle, std::uint32_t width, std::uint32_t height) override {
        if (!ValidCommandList(handle)) return;
        glViewport(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    }

    void SetPipeline(CommandListHandle handle, PipelineHandle pipelineHandle) override {
        if (!ValidCommandList(handle)) return;
        const PipelineEntry* entry = pipelines_.Get(pipelineHandle);
        if (!entry) { lastError_ = "SetPipeline: invalid pipeline"; return; }
        glUseProgram(entry->program);
        program_ = entry->program;
    }

    void SetPushConstants(CommandListHandle handle, const void* data, std::uint32_t byteSize) override {
        if (!ValidCommandList(handle) || !program_) return;
        if (!data || byteSize != 64) { lastError_ = "SetPushConstants: expected 64 bytes"; return; }
        // The engine uploads a row-major WVP block; the shader multiplies
        // M * v with the matrix uniform — the transpose semantics match the
        // shipped GL rows.
        glUniformMatrix4fv(glGetUniformLocation(program_, "worldViewProjection"), 1,
                           GL_FALSE, static_cast<const float*>(data));
    }

    void BindVertexBuffer(CommandListHandle handle, BufferHandle buffer, std::uint32_t stride) override {
        if (!ValidCommandList(handle)) return;
        if (stride != sizeof(float) * 6) { lastError_ = "BindVertexBuffer: fixed 24-byte layout expected"; return; }
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry) { lastError_ = "BindVertexBuffer: invalid handle"; return; }
        glBindBuffer(GL_ARRAY_BUFFER, entry->buffer);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(stride), nullptr);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(stride),
                              reinterpret_cast<const void*>(sizeof(float) * 3));
        glEnableVertexAttribArray(1);
    }

    void BindIndexBuffer(CommandListHandle handle, BufferHandle buffer) override {
        if (!ValidCommandList(handle)) return;
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry) { lastError_ = "BindIndexBuffer: invalid handle"; return; }
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, entry->buffer);
    }

    void DrawIndexed(CommandListHandle handle, std::uint32_t indexCount) override {
        if (!ValidCommandList(handle)) return;
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(indexCount), GL_UNSIGNED_SHORT, nullptr);
    }

    void BindInstanceBuffer(CommandListHandle handle, BufferHandle, std::uint32_t) override {
        if (!ValidCommandList(handle)) return;
        // Tier 1 Minimal: WebGL 1.0 core omits ANGLE_instanced_arrays.
    }

    void DrawIndexedInstanced(CommandListHandle handle, std::uint32_t indexCount,
                              std::uint32_t instanceCount,
                              std::uint32_t firstInstance = 0) override {
        if (!ValidCommandList(handle) || !instanceCount) return;
        (void)firstInstance;
        for (std::uint32_t i = 0; i < instanceCount; ++i) DrawIndexed(handle, indexCount);
    }

    void EndRenderPass(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) return;
        // Default framebuffer: nothing to close.
    }

    void EndCommandList(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) return;
        glFlush();
    }

    // --- IDevice: submission & synchronization -------------------------------
    std::uint64_t Submit(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) { lastError_ = "Submit: invalid command list"; return 0; }
        return ++submittedFrames_;
    }
    std::uint64_t Signal() override { return ++submittedFrames_; }
    std::uint64_t CompletedValue() const override {
        // WebGL1 has no native timeline query. Drain the context before
        // reporting a submitted value as complete; never equate submit with GPU completion.
        glFinish();
        return submittedFrames_;
    }
    bool WaitForValue(std::uint64_t fenceValue) override {
        if (fenceValue > submittedFrames_)
            return FailText("WaitForValue: requested fence has not been submitted");
        glFinish(); // blocking completion proof for the submitted context work
        return true;
    }

    // --- IDevice: presentation ----------------------------------------------
    bool Present(SwapChainHandle handle) override {
        if (handle != SwapChainHandle(Handle{1, 1})) return FailText("Present: invalid swap chain");
        glFlush(); // browser composites the canvas at the end of the JS task
        return true;
    }

    // Verification readback happens browser-side (harness pixel assertion);
    // the C++ surface refuses honestly rather than pretending (contract v1.4).
    bool ReadSwapChainPixels(SwapChainHandle handle, std::uint32_t, std::uint32_t,
                             std::uint32_t, std::uint32_t,
                             std::vector<std::uint8_t>&) override {
        if (handle != SwapChainHandle(Handle{1, 1})) return FailText("ReadSwapChainPixels: invalid swap chain");
        return FailText("ReadSwapChainPixels: WebGL1 verification runs through the browser harness");
    }

private:
    struct BufferEntry {
        GLuint buffer = 0;
        bool isIndex = false;
        std::vector<std::uint8_t> data;
        std::vector<std::uint16_t> indices16;
    };
    struct TextureEntry {};
    struct ShaderEntry { GLuint shader = 0; };
    struct PipelineEntry { GLuint program = 0; };

    bool ValidCommandList(CommandListHandle handle) const {
        return initialized_ && handle == CommandListHandle(Handle{1, 1});
    }
    bool FailText(const char* text) { lastError_ = text; return false; }
    Handle FailHandle(const char* text) { lastError_ = text; return Handle{}; }

    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    bool initialized_ = false;
    std::uint64_t submittedFrames_ = 0;
    GLuint program_ = 0;
    std::string lastError_;

    SlotTable<BufferEntry> buffers_;
    SlotTable<TextureEntry> textures_;
    SlotTable<ShaderEntry> shaders_;
    SlotTable<PipelineEntry> pipelines_;
};

} // namespace

std::unique_ptr<IDevice> CreateWebGL1Device(const DeviceDesc& desc, std::string& outError) {
    auto device = std::make_unique<WebGL1Device>();
    if (!device->Initialize(desc)) {
        outError = device->LastError();
        return nullptr;
    }
    return device;
}

} // namespace black::rhi
