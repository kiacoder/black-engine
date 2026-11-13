// Black Engine — WASM host entry point (first-party, Article Zero).
//
// The Win32 wWinMain cannot compile to WASM, so this flat C ABI is the host
// contract between the browser harness and the engine. It owns the same
// Scene/Camera/Renderer stack as the native demo and renders through the
// WebGL backend of the RHI. No third-party runtime code.

#include "black_math.h"
#include "camera.h"
#include "mesh.h"
#include "renderer.h"
#include "scene.h"

#include <GLES3/gl3.h>
#include <emscripten.h>
#include <emscripten/html5_webgl.h>

#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <memory>

namespace {

black::Scene gScene;
black::Camera gCamera;
std::unique_ptr<black::Renderer> gRenderer;
black::EntityHandle gMovableCube;
EMSCRIPTEN_WEBGL_CONTEXT_HANDLE gContext = 0;
std::uint32_t gWidth = 0;
std::uint32_t gHeight = 0;
std::uint32_t gFrames = 0;
bool gKeys[256]{};
char gStatus[256]{};

void UpdateProjection() {
    if (!gRenderer || !gHeight) return;
    constexpr float verticalFov = 1.0471975512f; // 60 degrees
    const float aspect = static_cast<float>(gWidth) / static_cast<float>(gHeight);
    gRenderer->SetProjection(black::math::PerspectiveFovRH(verticalFov, aspect, 0.1f, 100.0f));
}

bool CreateSampleScene() {
    using Vertex = black::MeshVertex;
    constexpr Vertex cube[] = {
        {{-0.5f,-0.5f,-0.5f},{1.0f,0.15f,0.12f}}, {{0.5f,-0.5f,-0.5f},{1.0f,0.55f,0.12f}},
        {{0.5f,0.5f,-0.5f},{0.95f,0.9f,0.15f}}, {{-0.5f,0.5f,-0.5f},{0.2f,0.85f,0.25f}},
        {{-0.5f,-0.5f,0.5f},{0.1f,0.75f,0.95f}}, {{0.5f,-0.5f,0.5f},{0.25f,0.3f,1.0f}},
        {{0.5f,0.5f,0.5f},{0.75f,0.2f,0.95f}}, {{-0.5f,0.5f,0.5f},{1.0f,0.25f,0.65f}},
    };
    constexpr std::uint32_t indices[] = {0,1,2,0,2,3, 4,6,5,4,7,6, 0,4,5,0,5,1,
        3,2,6,3,6,7, 1,5,6,1,6,2, 0,3,7,0,7,4};
    auto mesh = std::make_shared<black::MeshData>();
    for (const auto& vertex : cube) mesh->vertices.push_back(vertex);
    for (const auto index : indices) mesh->indices.push_back(index);
    black::MeshInstance left{mesh};
    left.world.at(3, 0) = -0.8f;
    gMovableCube = gScene.Add(left);
    if (!gMovableCube) return false;
    black::MeshInstance right{mesh};
    right.world.at(3, 0) = 0.8f;
    right.world.at(3, 2) = -0.6f;
    return static_cast<bool>(gScene.Add(right));
}

} // namespace

extern "C" {

// Host contract (see tools/browser/harness.html):
//   BE_Init(w,h), BE_Frame(dt), BE_Resize(w,h), BE_Key(code,down),
//   BE_Look(dx,dy), BE_Status(), BE_ReadPixel(x,y), BE_BackendName().

EMSCRIPTEN_KEEPALIVE int BE_Init(int width, int height) {
    gWidth = static_cast<std::uint32_t>(width);
    gHeight = static_cast<std::uint32_t>(height);
    // Emscripten 7 no longer creates a GL context automatically. Create the
    // WebGL2 context first-party; preserveDrawingBuffer allows the harness's
    // pixel readback assertion to run in a later frame.
    EmscriptenWebGLContextAttributes attributes;
    emscripten_webgl_init_context_attributes(&attributes);
    attributes.majorVersion = 2;
    attributes.minorVersion = 0;
    attributes.depth = true;
    attributes.stencil = false;
    attributes.antialias = false;
    attributes.preserveDrawingBuffer = true;
    gContext = emscripten_webgl_create_context("#be-canvas", &attributes);
    if (!gContext) {
        std::snprintf(gStatus, sizeof(gStatus), "WebGL2 context creation failed");
        return 0;
    }
    if (emscripten_webgl_make_context_current(gContext) != EMSCRIPTEN_RESULT_SUCCESS) {
        std::snprintf(gStatus, sizeof(gStatus), "WebGL2 make-current failed");
        return 0;
    }
    gRenderer = std::make_unique<black::Renderer>();
    if (!gRenderer->Initialize(nullptr, gWidth, gHeight, black::rhi::Api::WebGL)) {
        std::snprintf(gStatus, sizeof(gStatus), "WebGL init failed");
        return 0;
    }
    UpdateProjection();
    gRenderer->SetView(gCamera.View());
    if (!CreateSampleScene()) {
        std::snprintf(gStatus, sizeof(gStatus), "sample scene rejected");
        return 0;
    }
    std::snprintf(gStatus, sizeof(gStatus), "Black Engine [WebGL 2.0] | %ux%u | initializing", gWidth, gHeight);
    return 1;
}

EMSCRIPTEN_KEEPALIVE void BE_Resize(int width, int height) {
    gWidth = static_cast<std::uint32_t>(width);
    gHeight = static_cast<std::uint32_t>(height);
    if (!gRenderer) return;
    if (!gRenderer->Resize(gWidth, gHeight)) {
        std::snprintf(gStatus, sizeof(gStatus), "resize failed");
        return;
    }
    UpdateProjection();
}

EMSCRIPTEN_KEEPALIVE void BE_Key(int code, int down) {
    if (code >= 0 && code < 256) gKeys[code] = down != 0;
}

EMSCRIPTEN_KEEPALIVE void BE_Look(int dx, int dy) {
    if (!gRenderer) return;
    gCamera.LookRaw(dx, dy);
    gRenderer->SetView(gCamera.View());
}

EMSCRIPTEN_KEEPALIVE void BE_Frame(double dtSeconds) {
    if (!gRenderer) return;
    const float dt = static_cast<float>((std::min)(dtSeconds, 0.05));
    const float strafe = static_cast<float>(gKeys['D']) - static_cast<float>(gKeys['A']);
    const float vertical = static_cast<float>(gKeys[' ']) - static_cast<float>(gKeys[17]);
    const float forward = static_cast<float>(gKeys['W']) - static_cast<float>(gKeys['S']);
    if (strafe || vertical || forward) {
        gCamera.Move(strafe, vertical, forward, dt);
        gRenderer->SetView(gCamera.View());
    }
    const bool rendered = gRenderer->Render(gScene);
    if (!rendered) {
        std::snprintf(gStatus, sizeof(gStatus), "render failed");
        return;
    }
    ++gFrames;
    const auto diagnostics = gRenderer->Diagnostics();
    std::snprintf(gStatus, sizeof(gStatus), "Black Engine [WebGL 2.0] | %ux%u | %u frames rendered",
                  diagnostics.width, diagnostics.height, gFrames);
}

EMSCRIPTEN_KEEPALIVE const char* BE_Status() { return gStatus; }

EMSCRIPTEN_KEEPALIVE const char* BE_BackendName() { return "WebGL 2.0"; }

// Verification hook: reads one pixel from the default framebuffer. Called by
// the harness in the SAME JS task as BE_Frame (before browser compositing).
// Returns 0xRRGGBBAA as an int32 (signedness irrelevant for the harness).
EMSCRIPTEN_KEEPALIVE int BE_GlError() { return static_cast<int>(glGetError()); }

EMSCRIPTEN_KEEPALIVE int BE_ReadPixel(int x, int y) {
    unsigned char pixel[4]{};
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    return (static_cast<int>(pixel[0]) << 24) | (static_cast<int>(pixel[1]) << 16) |
           (static_cast<int>(pixel[2]) << 8) | static_cast<int>(pixel[3]);
}

} // extern "C"
