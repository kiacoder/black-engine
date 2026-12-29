// Black Engine RHI — WebGL backend (backend #4, WASM-only target).
//
// Article Zero: the browser provides the WebGL context (platform). Emscripten
// translates GLES3 calls to WebGL2 (toolchain). No third-party runtime code:
// all declarations come from the toolchain's GLES3 sysroot header.
//
// v1 scope (honest): WebGL 2.0 only = GLES 3.0-class = Classic tier. No
// compute, no indirect draw, no sparse residency (registry is normative).
// WebGL 1.0 (Minimal tier) is a separate later increment. The default
// framebuffer (canvas) carries color + depth from the browser context;
// Present returns after glFlush (the browser composites at task end).

#include "rhi_device.h"
#include "rhi_slot_table.h"
#include "rhi_gl_completion.h"
#include "rhi_webgl_buffer_contract.h"

#include "rhi_capabilities.h"

#include <GLES3/gl3.h>
#include <emscripten.h>
#include <emscripten/html5_webgl.h>
#include "rhi_webgl_buffer_probe.h"

#include <cstring>
#include <string>

namespace black::rhi {
namespace {

// Canonical v1 WebGL2/ESSL 300 sources. MUST stay byte-identical to the
// "glsl-es" entries in Renderer::Impl::kShaderSources (engine/renderer.cpp).
constexpr char kCanonicalVertex[] = R"(#version 300 es
precision highp float;
layout(std140) uniform Transform { mat4 worldViewProjection; };
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 2) in vec4 instanceRow0;
layout(location = 3) in vec4 instanceRow1;
layout(location = 4) in vec4 instanceRow2;
layout(location = 5) in vec4 instanceRow3;
out vec3 fragColor;
void main() {
    mat4 instanceWvp = mat4(instanceRow0, instanceRow1, instanceRow2, instanceRow3);
    mat4 wvp = (instanceRow3.w != 0.0 || instanceRow0.x != 0.0 || instanceRow1.y != 0.0 || instanceRow2.z != 0.0)
        ? instanceWvp : worldViewProjection;
    gl_Position = wvp * vec4(position, 1.0);
    fragColor = color;
}
)";
constexpr char kCanonicalPixel[] = R"(#version 300 es
precision highp float;
in vec3 fragColor;
out vec4 outColor;
void main() {
    outColor = vec4(fragColor, 1.0);
}
)";

// Generation-checked slot storage (index 0 = null handle).
using detail::SlotTable;
using detail::InvalidSlotHandle;

// Only explicit WaitForValue fallback drains are counted. The hosted probe
// compares this diagnostic with observed GL finish calls when the renderer
// legitimately reuses an in-flight instance ring slot.
std::uint32_t explicitFinishCalls=0;

class WebGLDevice final : public IDevice {
public:
    ~WebGLDevice() override {
        if (!initialized_) return;
        if (ContextUsable()) completion_.Clear([](GLsync sync) { glDeleteSync(sync); });
        glDeleteVertexArrays(1, &vao_);
        glDeleteBuffers(1, &ubo_);
    }

    bool Initialize(const DeviceDesc& desc) {
        width_ = desc.surfaceWidth;
        height_ = desc.surfaceHeight;
        // The toolchain exposes the registered context's actual WebGL
        // version. Do not accept a generic GL_VERSION substring.
        const auto context = emscripten_webgl_get_current_context();
        EmscriptenWebGLContextAttributes attributes{};
        if (!context || emscripten_webgl_get_context_attributes(context, &attributes) !=
                            EMSCRIPTEN_RESULT_SUCCESS || attributes.majorVersion != 2) {
            lastError_ = "WebGL 2.0 context unavailable (v1 targets WebGL2 only)";
            return false;
        }
        context_ = context;
        glGenVertexArrays(1, &vao_);
        glBindVertexArray(vao_);
        // The renderer's canonical ESSL shader includes optional instance
        // attributes. This backend deliberately reports no instance stream,
        // so seed the generic attribute values to zero; WebGL's default
        // vec4 value is (0,0,0,1), which would falsely select the instance WVP.
        for (GLuint location = 2; location <= 5; ++location)
            glVertexAttrib4f(location, 0.0f, 0.0f, 0.0f, 0.0f);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glGenBuffers(1, &ubo_);
        glBindBuffer(GL_UNIFORM_BUFFER, ubo_);
        glBufferData(GL_UNIFORM_BUFFER, 64, nullptr, GL_DYNAMIC_DRAW);
        glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo_);
        glBindBuffer(GL_UNIFORM_BUFFER, 0);
        initialized_ = true;
        return true;
    }

    // --- IDevice: identity ---------------------------------------------------
    black::rhi::Api Api() const noexcept override { return Api::WebGL; }
    std::string_view BackendName() const noexcept override { return "WebGL 2.0"; }
    Tier CapabilityTier() const noexcept override { return Tier::Classic; }
    std::string AdapterName() const override {
        const char* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        return std::string("WebGL2 / ") + (renderer ? renderer : "unknown browser GPU");
    }
    std::string_view ShaderLanguage() const noexcept override { return "glsl-es"; }
    std::string LastError() const override { return lastError_; }
    bool SupportsBufferUpdates() const noexcept override { return true; }
    bool SupportsInstanceStream() const noexcept override { return true; }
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
        if (!ContextUsable()) return FailHandle("CreateBuffer: WebGL2 context unavailable or lost");
        if (!detail::WebGLBufferSizeValid(desc.sizeBytes) || !desc.usage)
            return FailHandle("CreateBuffer: invalid size or usage");
        if (desc.residency != MemoryResidency::DeviceLocal && desc.residency != MemoryResidency::HostVisible)
            return FailHandle("CreateBuffer: WebGL2 sparse/readback residency unsupported");
        constexpr auto vertex=static_cast<std::uint16_t>(BufferUsage::Vertex);
        constexpr auto index=static_cast<std::uint16_t>(BufferUsage::Index);
        constexpr auto uniform=static_cast<std::uint16_t>(BufferUsage::Uniform);
        if(desc.persistentMap && (desc.residency!=MemoryResidency::HostVisible ||
           (desc.usage!=vertex && desc.usage!=index && desc.usage!=uniform)))
            return FailHandle("CreateBuffer: updateable WebGL2 buffers require HostVisible vertex, index or uniform usage");
        const GLenum target = (desc.usage & index) ? GL_ELEMENT_ARRAY_BUFFER :
            (desc.usage==uniform ? GL_UNIFORM_BUFFER : GL_ARRAY_BUFFER);
        const GLenum binding = target==GL_ELEMENT_ARRAY_BUFFER ? GL_ELEMENT_ARRAY_BUFFER_BINDING :
            (target==GL_UNIFORM_BUFFER ? GL_UNIFORM_BUFFER_BINDING : GL_ARRAY_BUFFER_BINDING);
        if(glGetError()!=GL_NO_ERROR)return FailHandle("CreateBuffer: prior GL error");
        GLuint buffer=0; glGenBuffers(1,&buffer);
        if(!buffer||!WithBufferBinding(target,binding,buffer,[&]{
            glBufferData(target,static_cast<GLsizeiptr>(desc.sizeBytes),desc.initialData,
                         desc.persistentMap?GL_DYNAMIC_DRAW:GL_STATIC_DRAW);
        })) {
            if(buffer)glDeleteBuffers(1,&buffer);
            return FailHandle("CreateBuffer: WebGL2 allocation/upload failed");
        }
        try {
            return buffers_.Add(BufferEntry{buffer,target,binding,desc.sizeBytes,desc.persistentMap});
        } catch(const std::exception&) {
            glDeleteBuffers(1,&buffer);
            return FailHandle("CreateBuffer: unable to retain WebGL2 buffer handle");
        }
    }

    bool UpdateBuffer(BufferHandle handle, std::uint64_t offset, const void* data,
                      std::uint64_t bytes) override {
        if(!ContextUsable())return FailText("UpdateBuffer: WebGL2 context unavailable or lost");
        const auto* entry=buffers_.Get(handle);
        if(!entry||!entry->updateable||!detail::WebGLByteRangeValid(entry->logicalBytes,offset,bytes,data))
            return FailText("UpdateBuffer: invalid handle or byte range");
        if(!WithBufferBinding(entry->target,entry->binding,entry->buffer,[&]{
            glBufferSubData(entry->target,static_cast<GLintptr>(offset),
                            static_cast<GLsizeiptr>(bytes),data);
        }))return FailText("UpdateBuffer: WebGL2 upload failed");
        return true;
    }

    TextureHandle CreateTexture(const TextureDesc& desc) override {
        if (!initialized_) return FailHandle("Device not initialized");
        // H0.2B is native D3D12/Vulkan only; do not silently convert a
        // requested cube or mip chain into a single-layer legacy texture.
        if (desc.dimension != TextureDimensionV1::Texture2D || desc.mipLevels != 1)
            return FailHandle("CreateTexture: cube/mip resources unsupported on this backend");
        if (!(desc.usage & static_cast<std::uint16_t>(TextureUsage::DepthStencil)))
            return FailHandle("CreateTexture: only DepthStencil supported in v1");
        // v1 honesty: the canvas context owns the depth buffer; this
        // renderbuffer exists for contract compliance (attach-able later).
        GLuint renderbuffer = 0;
        glGenRenderbuffers(1, &renderbuffer);
        glBindRenderbuffer(GL_RENDERBUFFER, renderbuffer);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16,
                              static_cast<GLsizei>(desc.width), static_cast<GLsizei>(desc.height));
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        return textures_.Add(TextureEntry{renderbuffer});
    }

    ShaderHandle CreateShader(ShaderStage stage, const void* source, std::uint64_t sourceSize,
                              const char* entryPoint, const char* stageTarget) override {
        if (!initialized_) return FailHandle("Device not initialized");
        (void)entryPoint; (void)stageTarget;
        if (!source || !sourceSize) return FailHandle("CreateShader: missing source");
        const char* text = static_cast<const char*>(source);
        const std::uint64_t length = std::strlen(text);
        if (length != sourceSize && length + 1 != sourceSize)
            return FailHandle("CreateShader: source size mismatch");
        const char* canonical = stage == ShaderStage::Vertex ? kCanonicalVertex : kCanonicalPixel;
        if (length != std::strlen(canonical) || std::memcmp(text, canonical, length) != 0) {
            lastError_ = "CreateShader: source is not the canonical WebGL2 ESSL v1 shader";
            return {};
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
            return {};
        }
        const GLuint block = glGetUniformBlockIndex(program, "Transform");
        if (block != GL_INVALID_INDEX) glUniformBlockBinding(program, block, 0);
        return pipelines_.Add(PipelineEntry{program});
    }

    // GL retains objects referenced by already-issued work. Object deletion
    // does not require a separate synchronous completion drain.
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
            if(instanceBuffer_==handle) {
                // Invalidate immediately, but never mutate another device's
                // currently bound VAO. Our next pass/draw clears attributes.
                instanceBuffer_={};instanceStride_=0;
                instanceConfigured_=false;instanceStreamInvalid_=true;
            }
            if(indexBuffer_==handle)indexBuffer_={};
            glDeleteBuffers(1, &entry.buffer);
        }
    }
    void Destroy(TextureHandle handle) override {
        TextureEntry entry;
        if (textures_.Take(handle, entry)) glDeleteRenderbuffers(1, &entry.renderbuffer);
    }
    void Destroy(ShaderHandle handle) override {
        ShaderEntry entry;
        if (shaders_.Take(handle, entry)) glDeleteShader(entry.shader);
    }
    void Destroy(PipelineHandle handle) override {
        PipelineEntry entry;
        if (pipelines_.Take(handle, entry)) {
            if(boundProgram_==entry.program){glUseProgram(0);boundProgram_=0;}
            glDeleteProgram(entry.program);
        }
    }

    // --- IDevice: command encoding ------------------------------------------
    CommandListHandle BeginCommandList() override {
        if (!initialized_) return FailHandle("Device not initialized");
        if (encoderOpen_) return FailHandle("BeginCommandList: encoder already open");
        encoderOpen_ = true;
        return CommandListHandle(Handle{1, 1});
    }

    bool BeginRenderPass(CommandListHandle handle, SwapChainHandle target, TextureHandle depth,
                         const float clearColor[4]) override {
        if (!ValidCommandList(handle) || target != SwapChainHandle(Handle{1, 1}) || !depth)
            return FailText("BeginRenderPass: invalid command list or targets");
        glBindFramebuffer(GL_FRAMEBUFFER, 0); // default framebuffer = canvas
        glBindVertexArray(vao_);
        ResetInstanceStream(false);
        glClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
        glClearDepthf(1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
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
        boundProgram_ = entry->program;
    }

    void SetPushConstants(CommandListHandle handle, const void* data, std::uint32_t byteSize) override {
        if (!ValidCommandList(handle) || !boundProgram_) return;
        if (!data || byteSize != 64) { lastError_ = "SetPushConstants: expected 64 bytes"; return; }
        glBindBuffer(GL_UNIFORM_BUFFER, ubo_);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, byteSize, data);
        glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo_);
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
        if (!entry||entry->target!=GL_ELEMENT_ARRAY_BUFFER) {
            indexBuffer_={};
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
            lastError_ = "BindIndexBuffer: invalid handle or usage"; return;
        }
        indexBuffer_=buffer;
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, entry->buffer);
    }

    void DrawIndexed(CommandListHandle handle, std::uint32_t indexCount) override {
        if (!ValidCommandList(handle)) return;
        // An ordinary draw always consumes the uniform WVP, not a stale
        // instance matrix from the previous mesh run.
        if(instanceBuffer_||instanceAttributesEnabled_||instanceStreamInvalid_)
            ResetInstanceStream(false);
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(indexCount), GL_UNSIGNED_INT, nullptr);
    }

    void BindInstanceBuffer(CommandListHandle handle, BufferHandle buffer,
                            std::uint32_t stride) override {
        if (!ValidCommandList(handle)) return;
        if (!buffer) { ResetInstanceStream(false); return; }
        const BufferEntry* entry = buffers_.Get(buffer);
        std::uint32_t offset=0;
        if(!entry||entry->target!=GL_ARRAY_BUFFER||
           !detail::WebGL2InstanceOffset(entry->logicalBytes,stride,0,1,offset)) {
            ResetInstanceStream(true);
            lastError_="BindInstanceBuffer: invalid WebGL2 matrix stream or stride";
            return;
        }
        if(instanceBuffer_!=buffer||instanceStride_!=stride)instanceConfigured_=false;
        instanceBuffer_=buffer;instanceStride_=stride;instanceStreamInvalid_=false;
    }

    void DrawIndexedInstanced(CommandListHandle handle, std::uint32_t indexCount,
                              std::uint32_t instanceCount,
                              std::uint32_t firstInstance = 0) override {
        if (!ValidCommandList(handle) || !instanceCount || !indexCount) return;
        constexpr auto signedMax=static_cast<std::uint32_t>((std::numeric_limits<GLsizei>::max)());
        const auto* indices=buffers_.Get(indexBuffer_);
        if(indexCount>signedMax||instanceCount>signedMax||instanceStreamInvalid_||
           !indices||static_cast<std::uint64_t>(indexCount)*4>indices->logicalBytes) {
            lastError_="DrawIndexedInstanced: invalid WebGL2 draw count or stream";
            return;
        }
        if(instanceBuffer_) {
            const auto* entry=buffers_.Get(instanceBuffer_);
            std::uint32_t offset=0;
            if(!entry||!detail::WebGL2InstanceOffset(entry->logicalBytes,instanceStride_,
                                                    firstInstance,instanceCount,offset)) {
                lastError_="DrawIndexedInstanced: WebGL2 instance range exceeds buffer";
                return;
            }
            if(!instanceConfigured_||instanceBase_!=offset) {
                glBindBuffer(GL_ARRAY_BUFFER, entry->buffer);
                for(GLuint row=0;row<4;++row) {
                    const GLuint loc=2+row;
                    glVertexAttribPointer(loc,4,GL_FLOAT,GL_FALSE,static_cast<GLsizei>(instanceStride_),
                        reinterpret_cast<const void*>(static_cast<std::uintptr_t>(offset+row*16)));
                    glEnableVertexAttribArray(loc);
                    glVertexAttribDivisor(loc,1);
                }
                instanceBase_=offset;instanceConfigured_=true;instanceAttributesEnabled_=true;
            }
        } else if(firstInstance!=0) {
            lastError_="DrawIndexedInstanced: nonzero firstInstance requires a WebGL2 stream";
            return;
        }
        // No base-instance GL extension is required: vertex fetch starts at
        // the rebased matrix attributes. Canonical shader uses no InstanceID.
        glDrawElementsInstanced(GL_TRIANGLES,static_cast<GLsizei>(indexCount),
                                GL_UNSIGNED_INT,nullptr,static_cast<GLsizei>(instanceCount));
    }

    void EndRenderPass(CommandListHandle handle) override {
        if (!ValidCommandList(handle)) return;
        // Default framebuffer: nothing to close.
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
        if (!ContextUsable()) {
            FailText("Signal: WebGL2 context unavailable or lost");
            return 0;
        }
        const auto serial = completion_.Issue(
            [] { return glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0); },
            PollSync, [](GLsync sync) { glDeleteSync(sync); });
        glFlush();
        if (!serial) FailText("Signal: submission serial exhausted");
        return serial;
    }
    std::uint64_t CompletedValue() const override {
        if (!ContextUsable()) return completion_.Known();
        return completion_.PollCompleted(PollSync, [](GLsync sync) { glDeleteSync(sync); });
    }
    bool WaitForValue(std::uint64_t fenceValue) override {
        if (fenceValue > completion_.Submitted())
            return FailText("WaitForValue: requested fence has not been submitted");
        if (fenceValue <= CompletedValue()) return true;
        if (!ContextUsable()) return FailText("WaitForValue: WebGL2 context unavailable or lost");
        // Browser clientWaitSync uses a zero timeout on the main thread.
        // An explicitly requested synchronous proof may still need finish.
        ++explicitFinishCalls;
        glFinish();
        if (!ContextUsable() || glGetError() != GL_NO_ERROR)
            return FailText("WaitForValue: WebGL2 completion drain failed");
        completion_.ProveAll([](GLsync sync) { glDeleteSync(sync); });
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
        return FailText("ReadSwapChainPixels: WebGL verification runs through the browser harness");
    }

private:
    void ResetInstanceStream(bool invalid) {
        instanceBuffer_={};instanceStride_=0;instanceBase_=0;
        instanceConfigured_=false;instanceStreamInvalid_=invalid;
        if(instanceAttributesEnabled_) {
            for(GLuint loc=2;loc<=5;++loc) {
                glDisableVertexAttribArray(loc);
                glVertexAttribDivisor(loc,0);
                glVertexAttrib4f(loc,0.f,0.f,0.f,0.f);
            }
            instanceAttributesEnabled_=false;
        }
    }
    bool ContextUsable() const {
        return initialized_ && emscripten_webgl_get_current_context() == context_ &&
               !emscripten_is_webgl_context_lost(context_);
    }
    static detail::GlFencePoll PollSync(GLsync sync) {
        const auto result = glClientWaitSync(sync, 0, 0);
        if (result == GL_ALREADY_SIGNALED || result == GL_CONDITION_SATISFIED)
            return detail::GlFencePoll::Complete;
        return result == GL_TIMEOUT_EXPIRED ? detail::GlFencePoll::Pending : detail::GlFencePoll::Failed;
    }
    template<class Upload>
    static bool WithBufferBinding(GLenum target, GLenum binding, GLuint buffer, Upload upload) {
        GLint previous=0;
        glGetIntegerv(binding,&previous);
        if(glGetError()!=GL_NO_ERROR)return false;
        glBindBuffer(target,buffer);
        const auto bindError=glGetError();
        if(bindError==GL_NO_ERROR)upload();
        const auto uploadError=glGetError();
        glBindBuffer(target,static_cast<GLuint>(previous));
        const auto restoreError=glGetError();
        return bindError==GL_NO_ERROR&&uploadError==GL_NO_ERROR&&restoreError==GL_NO_ERROR;
    }
    struct BufferEntry {
        GLuint buffer=0;
        GLenum target=0,binding=0;
        std::uint64_t logicalBytes=0;
        bool updateable=false;
    };
    struct TextureEntry { GLuint renderbuffer = 0; };
    struct ShaderEntry { GLuint shader = 0; };
    struct PipelineEntry { GLuint program = 0; };

    bool ValidCommandList(CommandListHandle handle) const {
        return initialized_ && handle == CommandListHandle(Handle{1, 1});
    }
    bool FailText(const char* text) { lastError_ = text; return false; }
    InvalidSlotHandle FailHandle(const char* text) { lastError_ = text; return {}; }

    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    bool initialized_ = false;
    bool encoderOpen_ = false;
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE context_ = 0;
    mutable detail::GlCompletion<GLsync> completion_;
    GLuint vao_ = 0;
    GLuint ubo_ = 0;
    GLuint boundProgram_ = 0;
    BufferHandle instanceBuffer_{},indexBuffer_{};
    std::uint32_t instanceStride_=0,instanceBase_=0;
    bool instanceConfigured_=false,instanceStreamInvalid_=false,instanceAttributesEnabled_=false;
    std::string lastError_;

    SlotTable<BufferEntry, BufferHandle> buffers_;
    SlotTable<TextureEntry, TextureHandle> textures_;
    SlotTable<ShaderEntry, ShaderHandle> shaders_;
    SlotTable<PipelineEntry, PipelineHandle> pipelines_;
};

} // namespace

std::unique_ptr<IDevice> CreateWebGLDevice(const DeviceDesc& desc, std::string& outError) {
    auto device = std::make_unique<WebGLDevice>();
    if (!device->Initialize(desc)) {
        outError = device->LastError();
        return nullptr;
    }
    return device;
}

std::uint32_t WebGL2ExplicitFinishCount() noexcept { return explicitFinishCalls; }

int VerifyWebGL2BufferUpdates(const DeviceDesc& desc) {
    std::string error;auto device=CreateWebGLDevice(desc,error);
    if(!device)return -13;
    return detail::VerifyWebGLBufferUpdates(*device,desc,kCanonicalVertex,kCanonicalPixel,false);
}

} // namespace black::rhi
