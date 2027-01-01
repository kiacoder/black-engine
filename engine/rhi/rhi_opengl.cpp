// Black Engine RHI — OpenGL backend (backend #3).
//
// Platform boundary note (Article Zero): opengl32.dll (WGL + GL 1.1) and the
// driver-provided modern GL entry points are platform components — the same
// category as d3dcompiler_47.dll. <GL/gl.h> is a Windows SDK platform header.
// All declarations in this file are first-party.
//
// v1 scope (honest): renders to the default framebuffer (window surface; its
// depth comes from the pixel format), GL 4.6 core context with 3.3 fallback
// via WGL_ARB_create_context, one VAO (fixed vertex layout), UBO push-constant
// emulation (64-byte block, binding 0), a depth renderbuffer created for
// contract compliance but v1 renders with the window depth buffer. Swap chain
// = the window surface; Present = SwapBuffers.

#include "rhi_opengl.h"
#include "rhi_slot_table.h"
#include "rhi_gl_completion.h"

#include "rhi_capabilities.h"

#include <windows.h>
#include <GL/gl.h>

#include <cstring>
#include <limits>
#include <string>

namespace black::rhi {
namespace {

// --- first-party GL constants (subset actually used) ------------------------
constexpr GLenum kGlArrayBuffer = 0x8892;
constexpr GLenum kGlElementArrayBuffer = 0x8893;
constexpr GLenum kGlStaticDraw = 0x88E4;
constexpr GLenum kGlDynamicDraw = 0x88E8;
constexpr GLenum kGlFloat = 0x1406;
constexpr GLenum kGlUnsignedInt = 0x1405;
constexpr GLenum kGlTriangles = 0x0004;
constexpr GLenum kGlDepthTest = 0x0B71;
constexpr GLenum kGlLess = 0x0201;
constexpr GLenum kGlFragmentShader = 0x8B30;
constexpr GLenum kGlVertexShader = 0x8B31;
constexpr GLenum kGlCompileStatus = 0x8B81;
constexpr GLenum kGlLinkStatus = 0x8B82;
constexpr GLenum kGlUniformBuffer = 0x8A11;
constexpr GLenum kGlRenderbuffer = 0x84D6;
constexpr GLenum kGlDepthComponent32F = 0x8CAC;
constexpr GLenum kGlColorBufferBit = 0x4000;
constexpr GLenum kGlDepthBufferBit = 0x0100;

// GL 2.0-era types <GL/gl.h> (GL 1.1) does not declare.
using GLsizeiptrT = ptrdiff_t;
using GLintptrT = ptrdiff_t;
using GLchar = char;
using GLsyncT = void*;
constexpr GLenum kGlSyncGpuCommandsComplete = 0x9117;
constexpr GLenum kGlAlreadySignaled = 0x911A;
constexpr GLenum kGlTimeoutExpired = 0x911B;
constexpr GLenum kGlConditionSatisfied = 0x911C;

#define BLACK_GL_APIENTRY APIENTRY

// ---------------------------------------------------------------------------
// Generation-checked slot storage. Index 0 is reserved as the null handle.
// (Same policy as the other backends; each backend file owns its copy until
// the slot tables graduate into a shared engine container.)
// ---------------------------------------------------------------------------
using detail::SlotTable;
using detail::InvalidSlotHandle;

// --- first-party WGL bootstrap declarations ---------------------------------
using PFN_wglCreateContextAttribsARB = HGLRC(WINAPI*)(HDC hdc, HGLRC hShareContext,
                                                      const int* attribList);
constexpr int kWglContextMajorVersionArb = 0x2091;
constexpr int kWglContextMinorVersionArb = 0x2092;
constexpr int kWglContextProfileMaskArb = 0x9126;
constexpr int kWglContextCoreProfileBitArb = 0x0001;

// Canonical v1 shader sources. MUST stay byte-identical to the "glsl-gl"
// entries in Renderer::Impl::kShaderSources (engine/renderer.cpp).
constexpr char kCanonicalVertex[] = R"(#version 460 core
layout(std140, binding = 0) uniform Transform { mat4 worldViewProjection; };
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 2) in vec4 instanceRow0;
layout(location = 3) in vec4 instanceRow1;
layout(location = 4) in vec4 instanceRow2;
layout(location = 5) in vec4 instanceRow3;
layout(location = 0) out vec3 fragColor;
void main() {
    mat4 instanceWvp = mat4(instanceRow0, instanceRow1, instanceRow2, instanceRow3);
    mat4 wvp = (instanceRow3.w != 0.0 || instanceRow0.x != 0.0 || instanceRow1.y != 0.0 || instanceRow2.z != 0.0)
        ? instanceWvp : worldViewProjection;
    gl_Position = wvp * vec4(position, 1.0);
    fragColor = color;
}
)";
constexpr char kCanonicalPixel[] = R"(#version 460 core
layout(location = 0) in vec3 fragColor;
out vec4 outColor;
void main() {
    outColor = vec4(fragColor, 1.0);
}
)";

class OpenGLDevice final : public IDevice {
public:
    ~OpenGLDevice() override {
        // Partial bootstrap must be safe too: extension functions and
        // GL objects may not exist yet, and making a context current can fail.
        if (context_ && wglDeleteContext_) {
            if (dc_ && wglMakeCurrent_ && wglMakeCurrent_(dc_, context_)) {
                if (glDeleteSync_) completion_.Clear([this](GLsyncT sync) { glDeleteSync_(sync); });
                if (vao_ && glDeleteVertexArrays_) glDeleteVertexArrays_(1, &vao_);
                if (ubo_ && glDeleteBuffers_) glDeleteBuffers_(1, &ubo_);
                wglMakeCurrent_(nullptr, nullptr);
            }
            wglDeleteContext_(context_);
        }
        if (dc_) ReleaseDC(hwnd_, dc_);
        if (opengl32_) FreeLibrary(opengl32_);
    }

    bool Initialize(const DeviceDesc& desc, detail::WglBootstrapProbe probe = detail::WglBootstrapProbe::None) {
        // Context bootstrap requires the target window up front (GL's swap
        // chain IS the window surface); CreateSwapChain re-enters with the
        // same description and only validates.
        hwnd_ = static_cast<HWND>(desc.nativeWindow);
        width_ = desc.surfaceWidth;
        height_ = desc.surfaceHeight;
        if (!hwnd_) return FailText("OpenGL backend requires a native window");
        if (!CreateContext(probe)) return false;
        // v1.4: the driver identifies the GPU that actually renders — the
        // honest diagnostic WGL itself does not provide (potato-tier checks).
        if (const char* rendererString = reinterpret_cast<const char*>(glGetString(GL_RENDERER)))
            rendererString_ = rendererString;
        initialized_ = true;
        return true;
    }

    // --- IDevice: identity ---------------------------------------------------
    black::rhi::Api Api() const noexcept override { return Api::OpenGL; }
    std::string_view BackendName() const noexcept override { return "OpenGL"; }
    Tier CapabilityTier() const noexcept override { return capabilityTier_; }
    std::string AdapterName() const override {
        // WGL does not expose adapter selection, but the driver does identify
        // itself: GL_RENDERER names the GPU that actually renders (v1.4 —
        // potato-tier verification depends on this honesty).
        const char* renderer = rendererString_.empty() ? nullptr : rendererString_.c_str();
        return "OpenGL " + std::to_string(contextMajor_) + "." + std::to_string(contextMinor_) +
               " core context | " + (renderer ? renderer : "renderer unknown");
    }
    std::string_view ShaderLanguage() const noexcept override { return "glsl-gl"; }
    std::string LastError() const override { return lastError_; }
    bool SupportsBufferUpdates() const noexcept override { return true; }
    bool SupportsInstanceStream() const noexcept override { return false; }
    bool SupportsCompletionWait() const noexcept override { return true; }

    // --- IDevice: swap chain -------------------------------------------------
    SwapChainHandle CreateSwapChain(const DeviceDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (desc.nativeWindow != hwnd_)
            return FailHandle("CreateSwapChain: GL context is bound to the bootstrap window");
        width_ = desc.surfaceWidth;
        height_ = desc.surfaceHeight;
        // v1 honesty: wglSwapIntervalEXT vsync toggling is future work; the
        // driver default applies (the D3D12/Vulkan paths own vsync control).
        return SwapChainHandle(Handle{1, 1});
    }

    bool ResizeSwapChain(std::uint32_t width, std::uint32_t height) override {
        if (!width || !height) return true;
        width_ = width;
        height_ = height;
        return true; // the default framebuffer tracks the window automatically
    }

    // --- IDevice: resources --------------------------------------------------
    BufferHandle CreateBuffer(const BufferDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (!desc.sizeBytes) return FailHandle("CreateBuffer: zero size");
        if (!desc.usage) return FailHandle("CreateBuffer: no usage");
        if (desc.persistentMap && desc.residency != MemoryResidency::HostVisible)
            return FailHandle("CreateBuffer: persistentMap requires HostVisible residency");
        if (desc.persistentMap &&
            (desc.usage & static_cast<std::uint16_t>(BufferUsage::Index)))
            return FailHandle("CreateBuffer: OpenGL dynamic updates are only enabled for vertex buffers");
        if (desc.sizeBytes > static_cast<std::uint64_t>((std::numeric_limits<GLsizeiptrT>::max)()))
            return FailHandle("CreateBuffer: size exceeds GLsizeiptr limit");
        while (glGetError() != GL_NO_ERROR) {}
        char failCreate[2]{};
        if (GetEnvironmentVariableA("BLACK_ENGINE_TEST_GL_BUFFER_CREATE_FAIL_ONCE", failCreate, 2) == 1 &&
            failCreate[0] == '1') {
            SetEnvironmentVariableA("BLACK_ENGINE_TEST_GL_BUFFER_CREATE_FAIL_ONCE", nullptr);
            return FailHandle("CreateBuffer: injected GL allocation failure");
        }
        GLuint buffer = 0;
        glGenBuffers_(1, &buffer);
        if (!buffer || glGetError() != GL_NO_ERROR) {
            if (buffer) glDeleteBuffers_(1, &buffer);
            return FailHandle("CreateBuffer: OpenGL buffer object creation failed");
        }
        const GLenum target = (desc.usage & static_cast<std::uint16_t>(BufferUsage::Index))
                                  ? kGlElementArrayBuffer
                                  : kGlArrayBuffer;
        glBindBuffer_(target, buffer);
        glBufferData_(target, static_cast<GLsizeiptrT>(desc.sizeBytes), desc.initialData,
                      desc.persistentMap ? kGlDynamicDraw : kGlStaticDraw);
        const GLenum storageError = glGetError();
        glBindBuffer_(target, 0);
        const GLenum unbindError = glGetError();
        if (storageError != GL_NO_ERROR || unbindError != GL_NO_ERROR) {
            glDeleteBuffers_(1, &buffer);
            return FailHandle("CreateBuffer: OpenGL buffer storage allocation failed");
        }
        try {
            return buffers_.Add(BufferEntry{buffer, target, desc.sizeBytes, desc.persistentMap});
        } catch (...) {
            glDeleteBuffers_(1, &buffer);
            return FailHandle("CreateBuffer: buffer tracking allocation failed");
        }
    }

    bool UpdateBuffer(BufferHandle handle, std::uint64_t offsetBytes,
                      const void* data, std::uint64_t sizeBytes) override {
        if (!initialized_) return FailText("Device not initialized");
        BufferEntry* entry = buffers_.Get(handle);
        if (!entry || !entry->dynamic)
            return FailText("UpdateBuffer: buffer is not updateable");
        if (!data || !sizeBytes || offsetBytes > entry->sizeBytes ||
            sizeBytes > entry->sizeBytes - offsetBytes ||
            offsetBytes > static_cast<std::uint64_t>((std::numeric_limits<GLintptrT>::max)()) ||
            sizeBytes > static_cast<std::uint64_t>((std::numeric_limits<GLsizeiptrT>::max)()))
            return FailText("UpdateBuffer: invalid range");
        glBindBuffer_(entry->target, entry->buffer);
        glBufferSubData_(entry->target, static_cast<GLintptrT>(offsetBytes),
                         static_cast<GLsizeiptrT>(sizeBytes), data);
        glBindBuffer_(entry->target, 0);
        return true;
    }

    TextureHandle CreateTexture(const TextureDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        // H0.2B is native D3D12/Vulkan only; do not silently convert a
        // requested cube or mip chain into a single-layer legacy texture.
        if (desc.dimension != TextureDimensionV1::Texture2D || desc.mipLevels != 1)
            return FailHandle("CreateTexture: cube/mip resources unsupported on this backend");
        if (!(desc.usage & static_cast<std::uint16_t>(TextureUsage::DepthStencil)))
            return FailHandle("CreateTexture: only DepthStencil textures are supported in v1");
        if (desc.format != TextureFormat::Depth32_Float)
            return FailHandle("CreateTexture: only D32_FLOAT is supported in v1");
        // v1 honesty: the default framebuffer carries window depth from the
        // pixel format; this renderbuffer is created for contract compliance
        // (attach-able later) but does not participate in v1 rendering.
        GLuint renderbuffer = 0;
        glGenRenderbuffers_(1, &renderbuffer);
        glBindRenderbuffer_(kGlRenderbuffer, renderbuffer);
        glRenderbufferStorage_(kGlRenderbuffer, kGlDepthComponent32F,
                               static_cast<GLsizei>(desc.width), static_cast<GLsizei>(desc.height));
        glBindRenderbuffer_(kGlRenderbuffer, 0);
        return textures_.Add(TextureEntry{renderbuffer});
    }

    ShaderHandle CreateShader(ShaderStage stage, const void* source, std::uint64_t sourceSize,
                              const char* entryPoint, const char* stageTarget) override {
        if (!initialized_) return FailHandle("Device not initialized");
        (void)entryPoint; // the driver compiles GLSL; entry is always main()
        (void)stageTarget;
        if (!source || !sourceSize) return FailHandle("CreateShader: missing source");
        const char* text = static_cast<const char*>(source);
        const std::uint64_t length = std::strlen(text);
        if (length != sourceSize && length + 1 != sourceSize)
            return FailHandle("CreateShader: source size does not match the NUL-terminated source");

        // v1 ingests exactly the canonical pair (identity by content); the
        // general shader-cache contract arrives later.
        const char* canonical = stage == ShaderStage::Vertex ? kCanonicalVertex : kCanonicalPixel;
        if (length != std::strlen(canonical) || std::memcmp(text, canonical, length) != 0) {
            lastError_ = "CreateShader: source is not the canonical OpenGL v1 shader";
            return {};
        }
        const GLuint shader = glCreateShader_(stage == ShaderStage::Vertex ? kGlVertexShader
                                                                           : kGlFragmentShader);
        glShaderSource_(shader, 1, &text, nullptr);
        glCompileShader_(shader);
        GLint compiled = 0;
        glGetShaderiv_(shader, kGlCompileStatus, &compiled);
        if (!compiled) {
            char log[1024]{};
            GLsizei logLength = 0;
            glGetShaderInfoLog_(shader, sizeof(log), &logLength, log);
            lastError_ = std::string("Shader compile failed: ") + std::string(log, logLength);
            glDeleteShader_(shader);
            return {};
        }
        return shaders_.Add(ShaderEntry{shader});
    }

    PipelineHandle CreatePipeline(const PipelineDesc& desc) override {
        if(desc.fillModeV1!=GraphicsFillModeV1::Solid)return FailHandle("CreatePipeline: fill mode unsupported");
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
        if (desc.renderTargetCount != 1) return FailHandle("CreatePipeline: v1 supports one render target");

        const GLuint program = glCreateProgram_();
        glAttachShader_(program, vertex->shader);
        glAttachShader_(program, pixel->shader);
        glLinkProgram_(program);
        GLint linked = 0;
        glGetProgramiv_(program, kGlLinkStatus, &linked);
        if (!linked) {
            char log[1024]{};
            GLsizei logLength = 0;
            glGetProgramInfoLog_(program, sizeof(log), &logLength, log);
            lastError_ = std::string("Program link failed: ") + std::string(log, logLength);
            glDeleteProgram_(program);
            return {}; // keep the driver link log in LastError()
        }
        // The 64-byte WVP block lives in UBO binding 0; each draw re-uploads.
        glUseProgram_(program);
        glUniformBlockBinding_(program, glGetUniformBlockIndex_(program, "Transform"), 0);
        glUseProgram_(0);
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
        if (buffers_.Take(handle, entry)) glDeleteBuffers_(1, &entry.buffer);
    }

    void Destroy(TextureHandle handle) override {
        TextureEntry entry;
        if (textures_.Take(handle, entry)) glDeleteRenderbuffers_(1, &entry.renderbuffer);
    }

    void Destroy(ShaderHandle handle) override {
        ShaderEntry entry;
        if (shaders_.Take(handle, entry)) glDeleteShader_(entry.shader);
    }

    void Destroy(PipelineHandle handle) override {
        PipelineEntry entry;
        if (pipelines_.Take(handle, entry)) glDeleteProgram_(entry.program);
    }

    // --- IDevice: command encoding ------------------------------------------
    CommandListHandle BeginCommandList() override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (encoderOpen_) return FailHandle("BeginCommandList: encoder already open");
        wglMakeCurrent_(dc_, context_);
        encoderOpen_ = true;
        return CommandListHandle(Handle{1, 1});
    }

    bool BeginRenderPass(CommandListHandle handle, SwapChainHandle target, TextureHandle depth,
                         const float clearColor[4]) override {
        if (!ValidCommandList(handle)) return FailText("BeginRenderPass: invalid command list");
        if (target != SwapChainHandle(Handle{1, 1}) || !depth)
            return FailText("BeginRenderPass: invalid targets");
        (void)depth; // window depth from the pixel format in v1
        glClearColor_(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
        glClear_(kGlColorBufferBit | kGlDepthBufferBit);
        return true;
    }

    void SetViewport(CommandListHandle handle, std::uint32_t width, std::uint32_t height) override {
        if (!ValidCommandList(handle)) return;
        glViewport_(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    }

    void SetPipeline(CommandListHandle handle, PipelineHandle pipelineHandle) override {
        if (!ValidCommandList(handle)) return;
        const PipelineEntry* entry = pipelines_.Get(pipelineHandle);
        if (!entry) { lastError_ = "SetPipeline: invalid pipeline handle"; return; }
        glUseProgram_(entry->program);
        boundProgram_ = entry->program;
        glBindVertexArray_(vao_);
    }

    void SetPushConstants(CommandListHandle handle, const void* data, std::uint32_t byteSize) override {
        if (!ValidCommandList(handle)) return;
        if (!data || byteSize != 64) { lastError_ = "SetPushConstants: expected 64 bytes (16 floats)"; return; }
        if (!boundProgram_) { lastError_ = "SetPushConstants: no pipeline bound"; return; }
        glBindBuffer_(kGlUniformBuffer, ubo_);
        glBufferSubData_(kGlUniformBuffer, 0, byteSize, data);
        glBindBufferBase_(kGlUniformBuffer, 0, ubo_);
    }

    void BindVertexBuffer(CommandListHandle handle, BufferHandle buffer, std::uint32_t stride) override {
        if (!ValidCommandList(handle)) return;
        if (stride != sizeof(float) * 6) {
            lastError_ = "BindVertexBuffer: v1 expects the fixed 24-byte vertex layout";
            return;
        }
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry) { lastError_ = "BindVertexBuffer: invalid buffer handle"; return; }
        glBindBuffer_(kGlArrayBuffer, entry->buffer);
        // Fixed v1 vertex layout (position + color), matching the pipeline.
        glVertexAttribPointer_(0, 3, kGlFloat, GL_FALSE, static_cast<GLsizei>(stride), nullptr);
        glEnableVertexAttribArray_(0);
        glVertexAttribPointer_(1, 3, kGlFloat, GL_FALSE, static_cast<GLsizei>(stride),
                               reinterpret_cast<const void*>(sizeof(float) * 3));
        glEnableVertexAttribArray_(1);
    }

    void BindIndexBuffer(CommandListHandle handle, BufferHandle buffer) override {
        if (!ValidCommandList(handle)) return;
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry) { lastError_ = "BindIndexBuffer: invalid buffer handle"; return; }
        glBindBuffer_(kGlElementArrayBuffer, entry->buffer);
    }

    void DrawIndexed(CommandListHandle handle, std::uint32_t indexCount) override {
        if (!ValidCommandList(handle)) return;
        glDrawElements_(kGlTriangles, static_cast<GLsizei>(indexCount), kGlUnsignedInt, nullptr);
    }

    void BindInstanceBuffer(CommandListHandle handle, BufferHandle buffer,
                            std::uint32_t stride) override {
        if (!ValidCommandList(handle)) return;
        if (!buffer) {
            if (glDisableVertexAttribArray_) {
                for (GLuint loc = 2; loc <= 5; ++loc) {
                    glDisableVertexAttribArray_(loc);
                    if (glVertexAttrib4f_) glVertexAttrib4f_(loc, 0.0f, 0.0f, 0.0f, 0.0f);
                }
            }
            return;
        }
        const BufferEntry* entry = buffers_.Get(buffer);
        if (!entry) { lastError_ = "BindInstanceBuffer: invalid buffer handle"; return; }
        glBindBuffer_(kGlArrayBuffer, entry->buffer);
        for (GLuint row = 0; row < 4; ++row) {
            const GLuint loc = 2 + row;
            glVertexAttribPointer_(loc, 4, kGlFloat, GL_FALSE, static_cast<GLsizei>(stride),
                                   reinterpret_cast<const void*>(static_cast<std::uintptr_t>(row * 16)));
            glEnableVertexAttribArray_(loc);
            if (glVertexAttribDivisor_) glVertexAttribDivisor_(loc, 1);
        }
    }

    void DrawIndexedInstanced(CommandListHandle handle, std::uint32_t indexCount,
                              std::uint32_t instanceCount,
                              std::uint32_t firstInstance = 0) override {
        if (!ValidCommandList(handle) || !instanceCount) return;
        (void)firstInstance;
        if (glDrawElementsInstanced_) {
            glDrawElementsInstanced_(kGlTriangles, static_cast<GLsizei>(indexCount),
                                     kGlUnsignedInt, nullptr, static_cast<GLsizei>(instanceCount));
        } else {
            glDrawElements_(kGlTriangles, static_cast<GLsizei>(indexCount), kGlUnsignedInt, nullptr);
        }
    }

    void EndRenderPass(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) return;
        // v1: nothing to close on the default framebuffer.
    }

    void EndCommandList(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) return;
        encoderOpen_ = false; // Submit queues and flushes the completion marker.
    }

    // --- IDevice: submission & synchronization -------------------------------
    std::uint64_t Submit(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) { lastError_ = "Submit: invalid command list"; return 0; }
        return Signal();
    }

    std::uint64_t Signal() override {
        if (!initialized_ || wglGetCurrentContext() != context_) {
            FailText("Signal: OpenGL context is not current");
            return 0;
        }
        const auto serial = completion_.Issue(
            [this] { return glFenceSync_(kGlSyncGpuCommandsComplete, 0); },
            [this](GLsyncT sync) { return PollSync(sync, 0); },
            [this](GLsyncT sync) { glDeleteSync_(sync); });
        glFlush_(); // submit the marker without blocking
        if (!serial) FailText("Signal: submission serial exhausted");
        return serial;
    }

    std::uint64_t CompletedValue() const override {
        if (!initialized_ || wglGetCurrentContext() != context_) return completion_.Known();
        return completion_.PollCompleted(
            [this](GLsyncT sync) { return PollSync(sync, 0); },
            [this](GLsyncT sync) { glDeleteSync_(sync); });
    }

    bool WaitForValue(std::uint64_t fenceValue) override {
        if (fenceValue > completion_.Submitted())
            return FailText("WaitForValue: requested fence has not been submitted");
        if (fenceValue <= CompletedValue()) return true;
        if (!initialized_ || wglGetCurrentContext() != context_)
            return FailText("WaitForValue: OpenGL context is not current");
        // A missing marker (e.g. transient allocation failure) is not
        // completion. Retry tracking the submitted tail before a bounded wait.
        completion_.TrackLatest(
            [this] { return glFenceSync_(kGlSyncGpuCommandsComplete, 0); },
            [this](GLsyncT sync) { glDeleteSync_(sync); });
        glFlush_();
        if (!completion_.WaitThrough(fenceValue,
            [this](GLsyncT sync) { return PollSync(sync, 10000000000ull); },
            [this](GLsyncT sync) { glDeleteSync_(sync); }))
            return FailText("WaitForValue: OpenGL fence timed out or failed");
        return true;
    }

    // Verification readback: the back buffer is valid between Submit and
    // Present (PFD_DOUBLEBUFFER swaps invalidate it), so tests must call this
    // in the same frame — glReadPixels drains the GL pipeline itself.
    bool ReadSwapChainPixels(SwapChainHandle handle, std::uint32_t x, std::uint32_t y,
                             std::uint32_t width, std::uint32_t height,
                             std::vector<std::uint8_t>& outRgba) override {
        if (!ValidSwap(handle)) return FailText("ReadSwapChainPixels: invalid swap chain");
        if (!width || !height) return FailText("ReadSwapChainPixels: empty region");
        outRgba.assign(static_cast<std::size_t>(width) * height * 4, 0);
        while (glGetError() != GL_NO_ERROR) {} // drain stale flags: the check below reports only readback errors
        glReadBuffer(GL_BACK);
        // GL origin is bottom-left; the swap-chain contract is top-left. The
        // flip converts visual rows to GL rows using the FRAMEBUFFER height —
        // using the region height silently disables the flip for subregion
        // reads (found by the potato-tier pixel verification, v1.4).
        std::vector<std::uint8_t> row(static_cast<std::size_t>(width) * 4);
        for (std::uint32_t row_ = 0; row_ < height; ++row_) {
            const GLint sourceY = static_cast<GLint>(height_ - 1 - (y + row_));
            glReadPixels(static_cast<GLint>(x), sourceY, static_cast<GLsizei>(width), 1,
                         GL_RGBA, GL_UNSIGNED_BYTE, row.data());
            std::memcpy(outRgba.data() + static_cast<std::size_t>(row_) * width * 4,
                        row.data(), static_cast<std::size_t>(width) * 4);
        }
        if (GLenum error = glGetError(); error != GL_NO_ERROR) {
            lastError_ = "ReadSwapChainPixels: glReadPixels failed (GL error " + std::to_string(error) + ")";
            return false;
        }
        return true;
    }

    // --- IDevice: presentation ----------------------------------------------
    bool Present(SwapChainHandle handle) override {
        if (!ValidSwap(handle)) return FailText("Present: invalid swap chain");
        if (!::SwapBuffers(dc_)) return FailText("SwapBuffers failed");
        return true;
    }

private:
    detail::GlFencePoll PollSync(GLsyncT sync, std::uint64_t timeout) const {
        const auto result = glClientWaitSync_(sync, 0, timeout);
        if (result == kGlAlreadySignaled || result == kGlConditionSatisfied)
            return detail::GlFencePoll::Complete;
        return result == kGlTimeoutExpired ? detail::GlFencePoll::Pending : detail::GlFencePoll::Failed;
    }

    struct BufferEntry {
        GLuint buffer = 0;
        GLenum target = 0;
        std::uint64_t sizeBytes = 0;
        bool dynamic = false;
    };
    struct TextureEntry {
        GLuint renderbuffer = 0;
    };
    struct ShaderEntry {
        GLuint shader = 0;
    };
    struct PipelineEntry {
        GLuint program = 0;
    };

    bool ValidCommandList(CommandListHandle handle) const {
        return initialized_ && handle == CommandListHandle(Handle{1, 1});
    }

    bool ValidSwap(SwapChainHandle handle) const {
        return initialized_ && handle == SwapChainHandle(Handle{1, 1});
    }

    bool FailText(const char* text) {
        lastError_ = text;
        return false;
    }

    InvalidSlotHandle FailHandle(const char* text) {
        lastError_ = text;
        return {};
    }

    template <typename T>
    bool LoadProc(T& target, const char* name) {
        // Modern GL entry points come from the driver via wglGetProcAddress;
        // GL 1.x-era exports live in opengl32.dll itself.
        const PROC address = wglGetProcAddress_(name);
        if (detail::IsUsableWglAddress(reinterpret_cast<std::uintptr_t>(address))) {
            target = reinterpret_cast<T>(address);
            return true;
        }
        const auto fallback = GetProcAddress(opengl32_, name);
        if (detail::IsUsableWglAddress(reinterpret_cast<std::uintptr_t>(fallback))) {
            target = reinterpret_cast<T>(fallback);
            return true;
        }
        target = nullptr;
        lastError_ = std::string("Required GL/WGL entry point unavailable: ") + name;
        return false;
    }

    bool CreateContext(detail::WglBootstrapProbe probe) {
        opengl32_ = LoadLibraryW(L"opengl32.dll");
        if (!opengl32_) return FailText("opengl32.dll not found");
        wglCreateContext_ = reinterpret_cast<PFN_wglCreateContext>(
            reinterpret_cast<void*>(GetProcAddress(opengl32_, "wglCreateContext")));
        wglDeleteContext_ = reinterpret_cast<PFN_wglDeleteContext>(
            reinterpret_cast<void*>(GetProcAddress(opengl32_, "wglDeleteContext")));
        wglMakeCurrent_ = reinterpret_cast<PFN_wglMakeCurrent>(
            reinterpret_cast<void*>(GetProcAddress(opengl32_, "wglMakeCurrent")));
        wglGetProcAddress_ = reinterpret_cast<PFN_wglGetProcAddress>(
            reinterpret_cast<void*>(GetProcAddress(opengl32_, "wglGetProcAddress")));
        if (!wglCreateContext_ || !wglDeleteContext_ || !wglMakeCurrent_ || !wglGetProcAddress_)
            return FailText("opengl32.dll missing WGL entry points");
        dc_ = GetDC(hwnd_);
        if (!dc_) return FailText("GetDC failed");

        PIXELFORMATDESCRIPTOR pfd{};
        pfd.nSize = sizeof(pfd);
        pfd.nVersion = 1;
        constexpr DWORD requiredFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        pfd.dwFlags = requiredFlags; // ordinary mono window, never request stereo
        pfd.iPixelType = PFD_TYPE_RGBA;
        pfd.cColorBits = 32;
        pfd.cDepthBits = 32;
        pfd.iLayerType = PFD_MAIN_PLANE;
        // A window's format can only be set once. Validate an existing
        // format on retries, otherwise inspect the actual chosen format.
        const int existing = GetPixelFormat(dc_);
        const int pixelFormat = existing ? existing : ChoosePixelFormat(dc_, &pfd);
        if (!pixelFormat) return FailText("ChoosePixelFormat failed");
        PIXELFORMATDESCRIPTOR actual{};
        if (!DescribePixelFormat(dc_, pixelFormat, sizeof(actual), &actual) ||
            (actual.dwFlags & requiredFlags) != requiredFlags ||
            actual.iPixelType != PFD_TYPE_RGBA || actual.cDepthBits == 0)
            return FailText("OpenGL pixel format lacks required window/color/depth/double-buffer support");
        if (!existing && !SetPixelFormat(dc_, pixelFormat, &actual)) return FailText("SetPixelFormat failed");

        context_ = wglCreateContext_(dc_);
        if (!context_) return FailText("wglCreateContext failed");
        if (!wglMakeCurrent_(dc_, context_)) return FailText("wglMakeCurrent (legacy) failed");
        PFN_wglCreateContextAttribsARB createContextAttribs = nullptr;
        if (probe == detail::WglBootstrapProbe::LegacyOnly ||
            !LoadProc(createContextAttribs, "wglCreateContextAttribsARB")) {
            // The implemented renderer uses modern shaders, buffers and
            // VAOs. A bootstrap 1.1 context is not a usable RHI device.
            return FailText("OpenGL requires a modern core context; WGL_ARB_create_context unavailable");
        }
        int attribs[] = {kWglContextMajorVersionArb, 4, kWglContextMinorVersionArb, 6,
                         kWglContextProfileMaskArb, kWglContextCoreProfileBitArb, 0};
        HGLRC modern = createContextAttribs(dc_, nullptr, attribs);
        if (modern) {
            contextMajor_ = 4;
            contextMinor_ = 6;
            capabilityTier_ = Tier::Advanced;
        } else {
            attribs[1] = 3;
            attribs[3] = 3;
            modern = createContextAttribs(dc_, nullptr, attribs);
            if (!modern) return FailText("OpenGL requires a 3.3 or newer core context");
            contextMajor_ = 3;
            contextMinor_ = 3;
            capabilityTier_ = Tier::Modern;
        }
        if (!wglMakeCurrent_(dc_, modern)) {
            wglDeleteContext_(modern);
            return FailText("wglMakeCurrent failed");
        }
        wglDeleteContext_(context_);
        context_ = modern;

        if (probe == detail::WglBootstrapProbe::MissingRequiredProc) {
            // Exercise the real resolver and partial-context cleanup with a
            // nonexistent symbol, without calling any invalid address.
            PFN_glGenBuffers unused = nullptr;
            if (!LoadProc(unused, "glBlackEngineMissingBootstrapRegression")) return false;
            return FailText("Bootstrap regression unexpectedly resolved a nonexistent function");
        }
        if (!LoadGlProcs()) return false;
        glGenVertexArrays_(1, &vao_);
        glBindVertexArray_(vao_);
        if (glVertexAttrib4f_) {
            for (GLuint loc = 2; loc <= 5; ++loc) glVertexAttrib4f_(loc, 0.0f, 0.0f, 0.0f, 0.0f);
        }
        // Push constants belong to the context, not to an individual
        // program. All pipeline switches reuse this one 64-byte buffer.
        glGenBuffers_(1, &ubo_);
        if (!ubo_) return FailText("OpenGL uniform buffer allocation failed");
        glBindBuffer_(kGlUniformBuffer, ubo_);
        glBufferData_(kGlUniformBuffer, 64, nullptr, kGlDynamicDraw);
        glBindBuffer_(kGlUniformBuffer, 0);
        if (glGetError() != GL_NO_ERROR)
            return FailText("OpenGL context uniform buffer initialization failed");
        glEnable_(kGlDepthTest);
        glDepthFunc_(kGlLess);
        return true;
    }

    bool LoadGlProcs() {
        const bool ok =
            LoadProc(glGenBuffers_, "glGenBuffers") && LoadProc(glBindBuffer_, "glBindBuffer") &&
            LoadProc(glBufferData_, "glBufferData") && LoadProc(glBufferSubData_, "glBufferSubData") &&
            LoadProc(glBindBufferBase_, "glBindBufferBase") && LoadProc(glDeleteBuffers_, "glDeleteBuffers") &&
            LoadProc(glGenVertexArrays_, "glGenVertexArrays") && LoadProc(glDeleteVertexArrays_, "glDeleteVertexArrays") &&
            LoadProc(glBindVertexArray_, "glBindVertexArray") &&
            LoadProc(glVertexAttribPointer_, "glVertexAttribPointer") &&
            LoadProc(glEnableVertexAttribArray_, "glEnableVertexAttribArray") &&
            LoadProc(glDisableVertexAttribArray_, "glDisableVertexAttribArray") &&
            LoadProc(glVertexAttrib4f_, "glVertexAttrib4f") &&
            LoadProc(glVertexAttribDivisor_, "glVertexAttribDivisor") &&
            LoadProc(glDrawElementsInstanced_, "glDrawElementsInstanced") &&
            LoadProc(glCreateShader_, "glCreateShader") && LoadProc(glShaderSource_, "glShaderSource") &&
            LoadProc(glCompileShader_, "glCompileShader") && LoadProc(glGetShaderiv_, "glGetShaderiv") &&
            LoadProc(glGetShaderInfoLog_, "glGetShaderInfoLog") && LoadProc(glDeleteShader_, "glDeleteShader") &&
            LoadProc(glCreateProgram_, "glCreateProgram") && LoadProc(glAttachShader_, "glAttachShader") &&
            LoadProc(glLinkProgram_, "glLinkProgram") && LoadProc(glGetProgramiv_, "glGetProgramiv") &&
            LoadProc(glGetProgramInfoLog_, "glGetProgramInfoLog") && LoadProc(glDeleteProgram_, "glDeleteProgram") &&
            LoadProc(glUseProgram_, "glUseProgram") && LoadProc(glGetUniformBlockIndex_, "glGetUniformBlockIndex") &&
            LoadProc(glUniformBlockBinding_, "glUniformBlockBinding") &&
            LoadProc(glGenRenderbuffers_, "glGenRenderbuffers") &&
            LoadProc(glDeleteRenderbuffers_, "glDeleteRenderbuffers") &&
            LoadProc(glBindRenderbuffer_, "glBindRenderbuffer") &&
            LoadProc(glRenderbufferStorage_, "glRenderbufferStorage") && LoadProc(glEnable_, "glEnable") &&
            LoadProc(glDepthFunc_, "glDepthFunc") && LoadProc(glViewport_, "glViewport") &&
            LoadProc(glClear_, "glClear") && LoadProc(glClearColor_, "glClearColor") &&
            LoadProc(glDrawElements_, "glDrawElements") && LoadProc(glFlush_, "glFlush") &&
            LoadProc(glFenceSync_, "glFenceSync") && LoadProc(glClientWaitSync_, "glClientWaitSync") &&
            LoadProc(glDeleteSync_, "glDeleteSync");
        return ok; // LoadProc retained the exact missing entry-point diagnostic.
    }

    HMODULE opengl32_ = nullptr;
    HDC dc_ = nullptr;
    HWND hwnd_ = nullptr;
    HGLRC context_ = nullptr;
    int contextMajor_ = 0;
    int contextMinor_ = 0;
    Tier capabilityTier_ = Tier::Advanced;
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    bool initialized_ = false;
    bool encoderOpen_ = false;
    mutable detail::GlCompletion<GLsyncT> completion_;
    GLuint vao_ = 0;
    GLuint ubo_ = 0;
    GLuint boundProgram_ = 0;
    std::string lastError_;
    std::string rendererString_; // GL_RENDERER at context creation (v1.4 diagnostics)

    // WGL (opengl32.dll exports)
    using PFN_wglCreateContext = HGLRC(WINAPI*)(HDC);
    using PFN_wglDeleteContext = BOOL(WINAPI*)(HGLRC);
    using PFN_wglMakeCurrent = BOOL(WINAPI*)(HDC, HGLRC);
    using PFN_wglGetProcAddress = PROC(WINAPI*)(LPCSTR);
    PFN_wglCreateContext wglCreateContext_ = nullptr;
    PFN_wglDeleteContext wglDeleteContext_ = nullptr;
    PFN_wglMakeCurrent wglMakeCurrent_ = nullptr;
    PFN_wglGetProcAddress wglGetProcAddress_ = nullptr;

    // GL entry points (first-party typedefs, driver-loaded)
    using PFN_glGenVertexArrays = void(BLACK_GL_APIENTRY*)(GLsizei, GLuint*);
    using PFN_glDeleteVertexArrays = void(BLACK_GL_APIENTRY*)(GLsizei, const GLuint*);
    using PFN_glGenBuffers = void(BLACK_GL_APIENTRY*)(GLsizei, GLuint*);
    using PFN_glDeleteBuffers = void(BLACK_GL_APIENTRY*)(GLsizei, const GLuint*);
    using PFN_glBindBuffer = void(BLACK_GL_APIENTRY*)(GLenum, GLuint);
    using PFN_glBufferData = void(BLACK_GL_APIENTRY*)(GLenum, GLsizeiptrT, const void*, GLenum);
    using PFN_glBufferSubData = void(BLACK_GL_APIENTRY*)(GLenum, GLintptrT, GLsizeiptrT, const void*);
    using PFN_glBindBufferBase = void(BLACK_GL_APIENTRY*)(GLenum, GLuint, GLuint);
    using PFN_glGenVertexArrays = void(BLACK_GL_APIENTRY*)(GLsizei, GLuint*);
    using PFN_glBindVertexArray = void(BLACK_GL_APIENTRY*)(GLuint);
    using PFN_glVertexAttribPointer = void(BLACK_GL_APIENTRY*)(GLuint, GLint, GLenum, GLboolean, GLsizei,
                                                               const void*);
    using PFN_glEnableVertexAttribArray = void(BLACK_GL_APIENTRY*)(GLuint);
    using PFN_glDisableVertexAttribArray = void(BLACK_GL_APIENTRY*)(GLuint);
    using PFN_glVertexAttrib4f = void(BLACK_GL_APIENTRY*)(GLuint, GLfloat, GLfloat, GLfloat, GLfloat);
    using PFN_glVertexAttribDivisor = void(BLACK_GL_APIENTRY*)(GLuint, GLuint);
    using PFN_glDrawElementsInstanced = void(BLACK_GL_APIENTRY*)(GLenum, GLsizei, GLenum, const void*, GLsizei);
    using PFN_glCreateShader = GLuint(BLACK_GL_APIENTRY*)(GLenum);
    using PFN_glShaderSource = void(BLACK_GL_APIENTRY*)(GLuint, GLsizei, const GLchar* const*, const GLint*);
    using PFN_glCompileShader = void(BLACK_GL_APIENTRY*)(GLuint);
    using PFN_glGetShaderiv = void(BLACK_GL_APIENTRY*)(GLuint, GLenum, GLint*);
    using PFN_glGetShaderInfoLog = void(BLACK_GL_APIENTRY*)(GLuint, GLsizei, GLsizei*, GLchar*);
    using PFN_glDeleteShader = void(BLACK_GL_APIENTRY*)(GLuint);
    using PFN_glCreateProgram = GLuint(BLACK_GL_APIENTRY*)(void);
    using PFN_glAttachShader = void(BLACK_GL_APIENTRY*)(GLuint, GLuint);
    using PFN_glLinkProgram = void(BLACK_GL_APIENTRY*)(GLuint);
    using PFN_glGetProgramiv = void(BLACK_GL_APIENTRY*)(GLuint, GLenum, GLint*);
    using PFN_glGetProgramInfoLog = void(BLACK_GL_APIENTRY*)(GLuint, GLsizei, GLsizei*, GLchar*);
    using PFN_glDeleteProgram = void(BLACK_GL_APIENTRY*)(GLuint);
    using PFN_glUseProgram = void(BLACK_GL_APIENTRY*)(GLuint);
    using PFN_glGetUniformBlockIndex = GLuint(BLACK_GL_APIENTRY*)(GLuint, const GLchar*);
    using PFN_glUniformBlockBinding = void(BLACK_GL_APIENTRY*)(GLuint, GLuint, GLuint);
    using PFN_glGenRenderbuffers = void(BLACK_GL_APIENTRY*)(GLsizei, GLuint*);
    using PFN_glDeleteRenderbuffers = void(BLACK_GL_APIENTRY*)(GLsizei, const GLuint*);
    using PFN_glBindRenderbuffer = void(BLACK_GL_APIENTRY*)(GLenum, GLuint);
    using PFN_glRenderbufferStorage = void(BLACK_GL_APIENTRY*)(GLenum, GLenum, GLsizei, GLsizei);
    using PFN_glEnable = void(BLACK_GL_APIENTRY*)(GLenum);
    using PFN_glDepthFunc = void(BLACK_GL_APIENTRY*)(GLenum);
    using PFN_glViewport = void(BLACK_GL_APIENTRY*)(GLint, GLint, GLsizei, GLsizei);
    using PFN_glClear = void(BLACK_GL_APIENTRY*)(GLbitfield);
    using PFN_glClearColor = void(BLACK_GL_APIENTRY*)(GLfloat, GLfloat, GLfloat, GLfloat);
    using PFN_glDrawElements = void(BLACK_GL_APIENTRY*)(GLenum, GLsizei, GLenum, const void*);
    using PFN_glFlush = void(BLACK_GL_APIENTRY*)(void);
    using PFN_glFenceSync = GLsyncT(BLACK_GL_APIENTRY*)(GLenum, GLbitfield);
    using PFN_glClientWaitSync = GLenum(BLACK_GL_APIENTRY*)(GLsyncT, GLbitfield, std::uint64_t);
    using PFN_glDeleteSync = void(BLACK_GL_APIENTRY*)(GLsyncT);

    PFN_glDeleteVertexArrays glDeleteVertexArrays_ = nullptr;
    PFN_glGenBuffers glGenBuffers_ = nullptr;
    PFN_glBindBuffer glBindBuffer_ = nullptr;
    PFN_glBufferData glBufferData_ = nullptr;
    PFN_glBufferSubData glBufferSubData_ = nullptr;
    PFN_glBindBufferBase glBindBufferBase_ = nullptr;
    PFN_glDeleteBuffers glDeleteBuffers_ = nullptr;
    PFN_glGenVertexArrays glGenVertexArrays_ = nullptr;
    PFN_glBindVertexArray glBindVertexArray_ = nullptr;
    PFN_glVertexAttribPointer glVertexAttribPointer_ = nullptr;
    PFN_glEnableVertexAttribArray glEnableVertexAttribArray_ = nullptr;
    PFN_glDisableVertexAttribArray glDisableVertexAttribArray_ = nullptr;
    PFN_glVertexAttrib4f glVertexAttrib4f_ = nullptr;
    PFN_glVertexAttribDivisor glVertexAttribDivisor_ = nullptr;
    PFN_glDrawElementsInstanced glDrawElementsInstanced_ = nullptr;
    PFN_glCreateShader glCreateShader_ = nullptr;
    PFN_glShaderSource glShaderSource_ = nullptr;
    PFN_glCompileShader glCompileShader_ = nullptr;
    PFN_glGetShaderiv glGetShaderiv_ = nullptr;
    PFN_glGetShaderInfoLog glGetShaderInfoLog_ = nullptr;
    PFN_glDeleteShader glDeleteShader_ = nullptr;
    PFN_glCreateProgram glCreateProgram_ = nullptr;
    PFN_glAttachShader glAttachShader_ = nullptr;
    PFN_glLinkProgram glLinkProgram_ = nullptr;
    PFN_glGetProgramiv glGetProgramiv_ = nullptr;
    PFN_glGetProgramInfoLog glGetProgramInfoLog_ = nullptr;
    PFN_glDeleteProgram glDeleteProgram_ = nullptr;
    PFN_glUseProgram glUseProgram_ = nullptr;
    PFN_glGetUniformBlockIndex glGetUniformBlockIndex_ = nullptr;
    PFN_glUniformBlockBinding glUniformBlockBinding_ = nullptr;
    PFN_glGenRenderbuffers glGenRenderbuffers_ = nullptr;
    PFN_glDeleteRenderbuffers glDeleteRenderbuffers_ = nullptr;
    PFN_glBindRenderbuffer glBindRenderbuffer_ = nullptr;
    PFN_glRenderbufferStorage glRenderbufferStorage_ = nullptr;
    PFN_glEnable glEnable_ = nullptr;
    PFN_glDepthFunc glDepthFunc_ = nullptr;
    PFN_glViewport glViewport_ = nullptr;
    PFN_glClear glClear_ = nullptr;
    PFN_glClearColor glClearColor_ = nullptr;
    PFN_glDrawElements glDrawElements_ = nullptr;
    PFN_glFlush glFlush_ = nullptr;
    PFN_glFenceSync glFenceSync_ = nullptr;
    PFN_glClientWaitSync glClientWaitSync_ = nullptr;
    PFN_glDeleteSync glDeleteSync_ = nullptr;

    SlotTable<BufferEntry, BufferHandle> buffers_;
    SlotTable<TextureEntry, TextureHandle> textures_;
    SlotTable<ShaderEntry, ShaderHandle> shaders_;
    SlotTable<PipelineEntry, PipelineHandle> pipelines_;
};

} // namespace

std::unique_ptr<IDevice> detail::CreateOpenGLDeviceForBootstrapTest(
    const DeviceDesc& desc, std::string& outError, detail::WglBootstrapProbe probe) {
    auto device = std::make_unique<OpenGLDevice>();
    if (!device->Initialize(desc, probe)) {
        outError = device->LastError();
        return nullptr;
    }
    outError.clear();
    return device;
}

std::unique_ptr<IDevice> CreateOpenGLDevice(const DeviceDesc& desc, std::string& outError) {
    auto device = std::make_unique<OpenGLDevice>();
    if (!device->Initialize(desc)) {
        outError = device->LastError();
        return nullptr;
    }
    return device;
}

} // namespace black::rhi

