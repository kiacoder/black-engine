#include <windows.h>
#include <objbase.h>
#include <oleacc.h>
#include <UIAutomation.h>
#include "black_math.h"
#include "camera.h"
#include "env.h"
#include "mesh.h"
#include "process_diagnostics.h"
#include "crash_diagnostics.h"
#include "renderer.h"
#include "scene.h"
#include "black_horizon_showcase.h"
#include "project_horizon_game.h"
#include "project_horizon_baked_sky.h"
#include "app_runtime_policy.h"
#include "app_input_policy.h"
#include "scene_editor_win.h"
#include <Xinput.h>
#include <windowsx.h>
#include <filesystem>
#include <fstream>

#include <windows.h>
#include <imm.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

std::filesystem::path HorizonRoot(bool& packaged) {
    packaged=false;
    std::array<wchar_t,32768> executable{};
    const DWORD n=GetModuleFileNameW(nullptr,executable.data(),static_cast<DWORD>(executable.size()));
    if(n && n<executable.size()) {
        const auto adjacent=std::filesystem::path(executable.data()).parent_path();
        std::error_code ec;
        if(std::filesystem::is_regular_file(adjacent/"HORIZON-PACKAGE.json",ec) && !ec) {
            packaged=true;
            return adjacent;
        }
    }
    const auto overrideRoot=black::EnvWide(L"BLACK_ENGINE_HORIZON_ROOT");
    if(!overrideRoot.empty()) {
        const std::filesystem::path chosen(overrideRoot);
        return chosen.is_absolute()?chosen:std::filesystem::path{};
    }
    return std::filesystem::path(BLACK_ENGINE_SOURCE_DIR);
}

black::Renderer* gRenderer = nullptr;
black::Scene gScene;
black::app::SceneEditorWindow* gEditor=nullptr;
black::EntityHandle gMovableCube;
black::EntityHandle gExtraCube;
bool gExtraCubePresent = false;
black::Camera gCamera;
black::ProjectHorizonGame gProjectHorizon;
bool gProjectHorizonDemo = false;
bool gMinimized = false;
bool gResizeFailed = false;
bool gD3D9Backend = false;
std::chrono::steady_clock::time_point gD3D9ResizeRetryAt{};
black::app::RenderRetry gRenderRetry;
bool gLooking = false;
bool gToggleLook = false;
bool gLegacyMouse = false;
bool gInvertLookY = false; // flight-sim style vertical look (I toggles it)
bool gRenderDirty = true;
POINT gLastMouse{};
std::uint32_t gFramesSinceSample = 0;
float gFramesPerSecond = 0.0f;

bool gNoDialogs=false;
std::ostream* gAppLog=nullptr;
std::filesystem::path gAppLogPath;
std::wstring ErrorWide(std::string_view value) {
    if(value.empty())return L"(no diagnostic)";
    const auto size=static_cast<int>(std::min<std::size_t>(value.size(),16384));
    const int count=MultiByteToWideChar(CP_UTF8,0,value.data(),size,nullptr,0);
    if(count<=0)return L"(diagnostic encoding unavailable)";
    std::wstring out(static_cast<size_t>(count),L'\0');
    MultiByteToWideChar(CP_UTF8,0,value.data(),size,out.data(),count);
    return out;
}
void AppError(HWND hwnd,std::wstring_view message,std::wstring_view title,bool startup=true) {
    const std::wstring text(message),heading(title);
    if(gAppLog) {
        const int count=WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),nullptr,0,nullptr,nullptr);
        if(count>0) {
            std::string utf8(static_cast<size_t>(count),'\0');
            WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),utf8.data(),count,nullptr,nullptr);
            *gAppLog<<"APP_ERROR "<<utf8<<"\n"<<std::flush;
        }
    }
    OutputDebugStringW(text.c_str());
    if(startup&&!gNoDialogs) {
        const std::wstring detail=text+L"\nLog: "+(gAppLogPath.empty()?std::wstring(L"unavailable"):gAppLogPath.wstring());
        MessageBoxW(hwnd,detail.c_str(),heading.c_str(),MB_OK|MB_ICONERROR);
    } else if(hwnd)SetWindowTextW(hwnd,text.c_str());
}


black::app::InputState gInput;
bool gGamepadConnected=false;
bool gReducedMotion=false;

// Movement is action-based and message-owned, never sampled from another
// focused process. Optional XInput is loaded only from the OS system folder.
bool KeyDown(int defaultKey) noexcept {
    const auto it=std::find(black::app::kDefaultKeys.begin(),black::app::kDefaultKeys.end(),defaultKey);
    return it!=black::app::kDefaultKeys.end()&&gInput.Down(
        static_cast<black::app::Action>(it-black::app::kDefaultKeys.begin()));
}

void PollGamepad(HWND hwnd) {
    if(GetForegroundWindow()!=hwnd||!gInput.AcceptsGameplay()){
        gInput.Pad({});gGamepadConnected=false;return;
    }
    using ReadState=DWORD(WINAPI*)(DWORD,XINPUT_STATE*);
    static const ReadState read=[]()->ReadState{
        HMODULE module=LoadLibraryExW(L"xinput1_4.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!module)module=LoadLibraryExW(L"xinput9_1_0.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        return module?reinterpret_cast<ReadState>(GetProcAddress(module,"XInputGetState")):nullptr;
    }();
    XINPUT_STATE state{};
    gGamepadConnected=read&&read(0,&state)==ERROR_SUCCESS;
    if(!gGamepadConnected){gInput.Pad({});return;}
    const auto& p=state.Gamepad;
    gInput.Pad({true,p.sThumbLX,p.sThumbLY,p.sThumbRX,p.sThumbRY,
        (p.wButtons&XINPUT_GAMEPAD_A)!=0,(p.wButtons&XINPUT_GAMEPAD_B)!=0,
        (p.wButtons&XINPUT_GAMEPAD_LEFT_SHOULDER)!=0});
}

bool Moving(HWND hwnd) {
    if (GetForegroundWindow() != hwnd || !gInput.AcceptsGameplay()) return false;
    if (gProjectHorizonDemo&&!gReducedMotion) return true; // fixed-step movement/idle animation; rendering remains on-demand
    if(gProjectHorizonDemo&&gProjectHorizon.IsMoving())return true;
    return gInput.Any();
}

void ResetInput(HWND hwnd) {
    gInput.Reset();
    const bool wasLooking = gLooking;
    gLooking = false;
    gToggleLook = false;
    if (GetCapture() == hwnd) ReleaseCapture();
    if (wasLooking && !gLegacyMouse) {
        RAWINPUTDEVICE device{0x01, 0x02, RIDEV_REMOVE, nullptr};
        RegisterRawInputDevices(&device, 1, sizeof(device));
    }
}

void UpdateProjection() {
    if (!gRenderer) return;
    const float verticalFov = black::EnvAnsi("BLACK_ENGINE_DEMO") == "horizon"
        ? 0.872664626f : 1.0471975512f; // showcase 50°, game/stress scene 60°
    const black::RendererDiagnostics diagnostics = gRenderer->Diagnostics();
    const float aspect = diagnostics.height
        ? static_cast<float>(diagnostics.width) / static_cast<float>(diagnostics.height) : 1.0f;
    const bool planetary=black::EnvFlag("BLACK_ENGINE_H36B_PLANETARY_DEMO");
    const float farPlane=gProjectHorizonDemo?5000.f:(planetary?100000.f:100.f);
    gRenderer->SetProjection(black::math::PerspectiveFovRH(verticalFov, aspect, 0.1f, farPlane));
}

void UpdateCameraView(HWND) {
    if (!gRenderer) return;
    gRenderer->SetView(gProjectHorizonDemo ? gProjectHorizon.View(gCamera.yaw,gCamera.pitch) : gCamera.View());
    gRenderDirty = true;
}

bool ToggleExtraCube() {
    if (gExtraCubePresent) {
        if (!gScene.Remove(gExtraCube)) return false;
        gExtraCube = {};
        gExtraCubePresent = false;
    } else {
        const auto entities = gScene.Enumerate();
        if (entities.empty()) return false;
        auto instance = entities.front().instance;
        instance.world.at(3, 0) = 0.0f;
        instance.world.at(3, 2) = -0.7f;
        gExtraCube = gScene.Add(std::move(instance));
        if (!gExtraCube) return false;
        gExtraCubePresent = true;
    }
    return true;
}

// Sample assets are inline demo data; asset import is a later roadmap task.
bool CreateSampleScene() {
    using Vertex = black::MeshVertex;
    using Point = std::array<float, 3>;
    auto cpuMesh = std::make_shared<black::MeshData>();
    const std::array<std::array<float, 3>, 6> palette{{
        {{1.00f,0.24f,0.16f}}, {{0.12f,0.68f,1.00f}}, {{0.20f,0.92f,0.52f}},
        {{0.88f,0.28f,0.96f}}, {{1.00f,0.72f,0.12f}}, {{0.18f,0.88f,0.90f}}
    }};
    auto appendShape = [&](int type, float cx, float cy, float cz,
                           float sx, float sy, float sz, std::size_t colorIndex) {
        std::vector<Point> points;
        std::vector<std::uint32_t> indices;
        switch (type % 5) {
        case 0: // cube
            points = {{-0.5f,-0.5f,-0.5f},{0.5f,-0.5f,-0.5f},{0.5f,0.5f,-0.5f},{-0.5f,0.5f,-0.5f},
                      {-0.5f,-0.5f,0.5f},{0.5f,-0.5f,0.5f},{0.5f,0.5f,0.5f},{-0.5f,0.5f,0.5f}};
            indices = {0,1,2,0,2,3, 4,6,5,4,7,6, 0,4,5,0,5,1,
                       3,2,6,3,6,7, 1,5,6,1,6,2, 0,3,7,0,7,4};
            break;
        case 1: // pyramid
            points = {{-0.5f,-0.45f,-0.5f},{0.5f,-0.45f,-0.5f},{0.5f,-0.45f,0.5f},
                      {-0.5f,-0.45f,0.5f},{0.0f,0.65f,0.0f}};
            indices = {0,2,1,0,3,2, 0,1,4,1,2,4,2,3,4,3,0,4};
            break;
        case 2: // octahedron
            points = {{0.0f,0.68f,0.0f},{0.0f,-0.68f,0.0f},{-0.52f,0.0f,0.0f},
                      {0.52f,0.0f,0.0f},{0.0f,0.0f,-0.52f},{0.0f,0.0f,0.52f}};
            indices = {0,2,4,0,4,3,0,3,5,0,5,2, 1,4,2,1,3,4,1,5,3,1,2,5};
            break;
        case 3: // tetrahedron
            points = {{0.0f,0.62f,0.0f},{-0.55f,-0.42f,-0.48f},
                      {0.55f,-0.42f,-0.48f},{0.0f,-0.42f,0.58f}};
            indices = {0,1,2,0,2,3,0,3,1,1,3,2};
            break;
        default: // triangular prism
            points = {{-0.5f,-0.45f,-0.42f},{0.5f,-0.45f,-0.42f},{0.0f,0.58f,-0.42f},
                      {-0.5f,-0.45f,0.42f},{0.5f,-0.45f,0.42f},{0.0f,0.58f,0.42f}};
            indices = {0,1,2,3,5,4, 0,3,4,0,4,1, 1,4,5,1,5,2, 2,5,3,2,3,0};
            break;
        }
        const auto color = palette[colorIndex % palette.size()];
        std::vector<Vertex> shapeVertices;
        shapeVertices.reserve(points.size());
        for (std::size_t i = 0; i < points.size(); ++i) {
            const float shade = 0.72f + 0.28f * static_cast<float>((i * 7 + colorIndex) % 5) / 4.0f;
            Vertex vertex{};
            vertex.position[0] = cx + points[i][0] * sx;
            vertex.position[1] = cy + points[i][1] * sy;
            vertex.position[2] = cz + points[i][2] * sz;
            vertex.color[0] = (std::min)(1.0f, color[0] * shade);
            vertex.color[1] = (std::min)(1.0f, color[1] * shade);
            vertex.color[2] = (std::min)(1.0f, color[2] * shade);
            shapeVertices.push_back(vertex);
        }
        if (black::EnvFlag("BLACK_ENGINE_BLACK_HORIZON")) {
            // Separate vertices per triangle so hard-edged demo geometry has
            // geometrically correct flat normals rather than rounded corners.
            for (std::size_t j = 0; j + 2 < indices.size(); j += 3) {
                const auto& a = shapeVertices[indices[j]];
                const auto& b = shapeVertices[indices[j+1]];
                const auto& c = shapeVertices[indices[j+2]];
                const float ux=b.position[0]-a.position[0], uy=b.position[1]-a.position[1], uz=b.position[2]-a.position[2];
                const float vx=c.position[0]-a.position[0], vy=c.position[1]-a.position[1], vz=c.position[2]-a.position[2];
                float nx=uy*vz-uz*vy, ny=uz*vx-ux*vz, nz=ux*vy-uy*vx;
                // The sample's source faces use mixed winding. Face the
                // normal away from the primitive's center, not based on winding.
                const float dx=(a.position[0]+b.position[0]+c.position[0])/3.0f-cx;
                const float dy=(a.position[1]+b.position[1]+c.position[1])/3.0f-cy;
                const float dz=(a.position[2]+b.position[2]+c.position[2])/3.0f-cz;
                if (nx*dx+ny*dy+nz*dz<0.0f) { nx=-nx;ny=-ny;nz=-nz; }
                const float len=std::sqrt(nx*nx+ny*ny+nz*nz);
                const black::MeshNormal normal = len>1.0e-6f
                    ? black::MeshNormal{nx/len,ny/len,nz/len}
                    : black::MeshNormal{0.0f,0.0f,1.0f};
                for (int corner=0;corner<3;++corner) {
                    const auto idx=indices[j+corner];
                    const auto next=static_cast<std::uint32_t>(cpuMesh->vertices.size());
                    cpuMesh->vertices.push_back(shapeVertices[idx]);
                    cpuMesh->normals.push_back(normal);
                    cpuMesh->indices.push_back(next);
                }
            }
        } else {
            const auto base=static_cast<std::uint32_t>(cpuMesh->vertices.size());
            cpuMesh->vertices.insert(cpuMesh->vertices.end(),shapeVertices.begin(),shapeVertices.end());
            for (std::uint32_t index : indices) cpuMesh->indices.push_back(base+index);
        }
    };

    // A deliberately mixed, spatially spread scene: 63 independently shaped
    // objects at multiple depths, with large foreground blockers and objects
    // beyond the camera frustum. Cluster culling has meaningful work to do.
    for (int row = 0; row < 7; ++row) {
        for (int column = 0; column < 9; ++column) {
            const float x = (static_cast<float>(column) - 4.0f) * 1.18f;
            const float y = (3.0f - static_cast<float>(row)) * 0.92f;
            const float z = -1.15f - static_cast<float>((column * 3 + row * 5) % 6) * 0.43f;
            const float scale = 0.58f + static_cast<float>((column + row) % 3) * 0.12f;
            const bool foreground = (row == 3 && (column == 2 || column == 6));
            appendShape((row * 3 + column) % 5, x, y, z,
                        foreground ? scale * 1.7f : scale,
                        foreground ? scale * 1.9f : scale,
                        foreground ? scale * 1.5f : scale,
                        static_cast<std::size_t>(row * 9 + column));
        }
    }
    // A low, broad platform and a pair of tall pylons add long bounds and
    // overlapping geometry to exercise cluster/occlusion edge cases.
    appendShape(0, 0.0f, -3.35f, -2.6f, 11.0f, 0.22f, 5.8f, 5);
    appendShape(0, -4.8f, 0.0f, -2.0f, 0.48f, 4.8f, 0.55f, 1);
    appendShape(0, 4.8f, 0.0f, -2.0f, 0.48f, 4.8f, 0.55f, 3);

    black::MeshInstance sceneMesh{cpuMesh};
    gMovableCube = gScene.Add(sceneMesh);
    return static_cast<bool>(gMovableCube);
}

void BeginLook(HWND hwnd) {
    gLooking = true;
    GetCursorPos(&gLastMouse);
    ScreenToClient(hwnd, &gLastMouse);
    if (gLegacyMouse) {
        SetCapture(hwnd);
        gLooking = GetCapture() == hwnd;
        return;
    }
    SetCapture(hwnd);
    if (GetCapture() != hwnd) { gLooking = false; return; }
    RAWINPUTDEVICE device{0x01, 0x02, 0, nullptr};
    if (!RegisterRawInputDevices(&device, 1, sizeof(device))) {
        gLooking = false;
        ReleaseCapture();
        AppError(hwnd,L"Raw mouse input could not be enabled. Press L to use compatibility mode.",L"Black Engine input",false);
    }
}

void EndLook(HWND hwnd) {
    const bool wasLooking = gLooking;
    gLooking = false;
    if (GetCapture() == hwnd) ReleaseCapture();
    if (wasLooking && !gLegacyMouse) {
        RAWINPUTDEVICE device{0x01, 0x02, RIDEV_REMOVE, nullptr};
        RegisterRawInputDevices(&device, 1, sizeof(device));
    }
}

void TryWindowResize(HWND hwnd, std::uint32_t width, std::uint32_t height) {
    if (!gRenderer || !width || !height) return;
    gResizeFailed = !gRenderer->Resize(width, height);
    gD3D9ResizeRetryAt = {};
    if (!gResizeFailed) {
        gRenderRetry.Reset();
        gRenderDirty = true;
        UpdateProjection();
        InvalidateRect(hwnd, nullptr, FALSE);
        if (gD3D9Backend) {
            // Reset can synchronously deliver WM_SIZE. Defer a genuinely
            // different latest client extent instead of recursing into RHI.
            RECT latest{};
            if (GetClientRect(hwnd,&latest) && latest.right>0 && latest.bottom>0 &&
                (static_cast<std::uint32_t>(latest.right)!=width ||
                 static_cast<std::uint32_t>(latest.bottom)!=height)) {
                gResizeFailed=true;
                gD3D9ResizeRetryAt=std::chrono::steady_clock::now();
            }
        }
    } else if (gRenderer->LastError().starts_with("D3D9 recovery pending:")) {
        // Lost-device Reset must run on the creating/UI thread and must not
        // spin or wait inside WM_SIZE. Retry only this transient D3D9 case.
        gD3D9ResizeRetryAt = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
    }
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_SIZE:
        gMinimized = (wp == SIZE_MINIMIZED);
        if (gMinimized) ResetInput(hwnd);
        if (gRenderer && !gMinimized && LOWORD(lp) && HIWORD(lp)) {
            if (gD3D9Backend) {
                // D3D9 Reset sends window messages; never invoke Reset from
                // inside a reentrant WM_SIZE callback.
                gResizeFailed=true;
                gD3D9ResizeRetryAt=std::chrono::steady_clock::now();
            } else TryWindowResize(hwnd, LOWORD(lp), HIWORD(lp));
        }
        return 0;
    case WM_KEYDOWN:
        if(wp<256&&gInput.Handle(static_cast<int>(wp),true))return 0;
        if(!gInput.AcceptsGameplay())break;
        if(wp==VK_F2&&(lp&(1LL<<30))==0&&gEditor) {
            ResetInput(hwnd);
            if(!gEditor->Open())AppError(hwnd,L"Could not open scene editor.",L"Black Engine editor",false);
            return 0;
        }
        if (wp == VK_ESCAPE) { ResetInput(hwnd); return 0; }
        if (gProjectHorizonDemo && wp == 'R' && (lp & (1LL << 30)) == 0) {
            gProjectHorizon.Reset(gScene); UpdateCameraView(hwnd); return 0;
        }
        if (wp == 'L' && (lp & (1LL << 30)) == 0) {
            ResetInput(hwnd);
            gLegacyMouse = !gLegacyMouse;
            SetWindowTextW(hwnd, gLegacyMouse ? L"Black Engine | Mouse: compatibility" : L"Black Engine | Mouse: raw");
            return 0;
        }
        if(wp=='V'&&(lp&(1LL<<30))==0) {
            gReducedMotion=!gReducedMotion;
            SetWindowTextW(hwnd,gReducedMotion?L"Black Engine | Reduced motion on":L"Black Engine | Reduced motion off");
            return 0;
        }
        if (wp == 'I' && (lp & (1LL << 30)) == 0) {
            gInvertLookY = !gInvertLookY;
            return 0;
        }
        if (wp == 'T' && (lp & (1LL << 30)) == 0) {
            if (gLooking) { EndLook(hwnd); gToggleLook = false; }
            else { BeginLook(hwnd); gToggleLook = gLooking; }
            return 0;
        }
        // Planetary showcase altitude presets preserve normal controls elsewhere.
        if ((lp & (1LL << 30)) == 0 && black::EnvFlag("BLACK_ENGINE_H36B_PLANETARY_DEMO") &&
            (wp=='1'||wp=='2'||wp=='3')){
            gCamera.position={0,wp=='1'?100.f:wp=='2'?3000.f:7000.f,12};
            gCamera.pitch=wp=='3'?-.25f:.16f;
            UpdateCameraView(hwnd);
            return 0;
        }
        // H3.6A live environment toggles. The Renderer re-packs only the
        // spare weather parameters in the next fence-safe atmosphere UBO,
        // without invalidating physical sky LUT caches or moving the camera.
        if ((lp & (1LL << 30)) == 0 &&
            (wp == 'F' || wp == 'C')) {
            const char* setting=wp=='F'
                ? "BLACK_ENGINE_HEIGHT_FOG"
                : "BLACK_ENGINE_VOLUMETRIC_CLOUDS";
            const bool previous=black::EnvFlag(setting);
            SetEnvironmentVariableA(setting,previous?"0":"1");
            gRenderDirty=true;
            InvalidateRect(hwnd,nullptr,FALSE);
            return 0;
        }
        if ((lp & (1LL << 30)) == 0 && wp == 'M') {
            black::math::Mat4 moved{};
            if (gScene.GetTransform(gMovableCube, moved)) {
                moved.at(3, 0) += 0.25f;
                if (gScene.UpdateTransform(gMovableCube, moved)) {
                    gRenderDirty = true;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        }
        if ((lp & (1LL << 30)) == 0 && wp == 'N') {
            if (ToggleExtraCube()) {
                gRenderDirty = true;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        break;
    case WM_KEYUP:
        if(wp<256&&gInput.Handle(static_cast<int>(wp),false))return 0;
        break;
    case WM_SETFOCUS:
        gInput.Focus(true);
        break;
    case WM_IME_STARTCOMPOSITION:
        ResetInput(hwnd);
        gInput.Compose(true);
        break;
    case WM_IME_ENDCOMPOSITION:
        gInput.Compose(false);
        break;
    case WM_RBUTTONDOWN:
        if (!gToggleLook && !gLooking) BeginLook(hwnd);
        return 0;
    case WM_RBUTTONUP:
        if (!gToggleLook) EndLook(hwnd);
        return 0;
    case WM_INPUT:
        if (gLooking && !gLegacyMouse) {
            RAWINPUT input{};
            UINT size = sizeof(input);
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &input, &size, sizeof(RAWINPUTHEADER)) == size &&
                input.header.dwType == RIM_TYPEMOUSE && !(input.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE) &&
                (input.data.mouse.lLastX || input.data.mouse.lLastY)) {
                gCamera.LookRaw(input.data.mouse.lLastX,
                                black::app::MouseY(static_cast<int>(input.data.mouse.lLastY),gInvertLookY));
                UpdateCameraView(hwnd);
            }
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    case WM_MOUSEMOVE:
        if (gLooking && gLegacyMouse) {
            const POINT current{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            constexpr float radiansPerPixel = 0.003f;
            const LONG rawY = current.y - gLastMouse.y;
            gCamera.LookRaw(current.x - gLastMouse.x, gInvertLookY ? -rawY : rawY, radiansPerPixel);
            gLastMouse = current;
            UpdateCameraView(hwnd);
        }
        return 0;
    case WM_KILLFOCUS:
        gInput.Focus(false);
        ResetInput(hwnd);
        return 0;
    case WM_CANCELMODE:
        ResetInput(hwnd);
        return 0;
    case WM_CAPTURECHANGED:
        if (gLooking) ResetInput(hwnd);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        BeginPaint(hwnd, &paint);
        EndPaint(hwnd, &paint);
        gRenderDirty = true;
        return 0;
    }
    case WM_DESTROY: ResetInput(hwnd); PostQuitMessage(0); return 0;
    default: break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
}

// Dedicated CPU-only native editor fixture. It creates real Win32 controls,
// uses the same handlers as a person, and never initializes a graphics device.
static bool MakeEditorFixture(black::Scene& scene,black::EntityHandle& first,black::EntityHandle& second) {
    auto mesh=std::make_shared<black::MeshData>();
    mesh->vertices={{{-.5f,-.5f,0},{1,0,0}},{{.5f,-.5f,0},{1,0,0}},{{0,.5f,0},{1,0,0}}};
    mesh->indices={0,1,2};
    mesh->material=std::make_shared<black::horizon::MaterialAssetV1>();
    first=scene.Add({mesh});
    auto world=black::math::Identity();world.at(3,0)=1.f;
    second=scene.Add({mesh,world});
    return first&&second;
}
static int VerifyEditorControls(HINSTANCE instance,std::ostream& log) {
    using namespace black;
    Scene scene;EntityHandle first,second;
    if(!MakeEditorFixture(scene,first,second))return 2;
    bool dirty=false;
    app::SceneEditorWindow editor(instance,nullptr,scene,dirty);
    if(!editor.Open(false))return 2;
    HWND panel=editor.Handle();
    editor.Select(0);
    SetDlgItemTextW(panel,IDC_EDITOR_X,L"0.75");
    SetDlgItemTextW(panel,IDC_EDITOR_RED,L"0.2");
    SetDlgItemTextW(panel,IDC_EDITOR_ROUGHNESS,L"0.8");
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_APPLY,BN_CLICKED),0);
    const auto edited=app::ReadEntity(scene,first),other=app::ReadEntity(scene,second);
    if(!dirty||!edited||!other||edited->world.at(3,0)!=.75f||
       edited->material.color[0]!=.2f||edited->material.roughness!=.8f||
       other->material.color[0]!=1.f||edited->mesh==other->mesh)return 3;
    const auto revision=scene.Revision();
    SetDlgItemTextW(panel,IDC_EDITOR_ROUGHNESS,L"nan");
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_APPLY,BN_CLICKED),0);
    if(scene.Revision()!=revision)return 4;
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_RELOAD,BN_CLICKED),0);
    CheckDlgButton(panel,IDC_EDITOR_ATMOSPHERE,BST_CHECKED);
    SetDlgItemTextW(panel,IDC_EDITOR_GROUND,L"2.5");
    SetDlgItemTextW(panel,IDC_EDITOR_MIE,L"0.6");
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_APPLY_SKY,BN_CLICKED),0);
    const auto sky=app::ReadSky(scene);
    if(!sky.atmosphereEnabled||sky.groundY!=2.5f||sky.miePhase!=.6f)return 5;
    SetDlgItemTextW(panel,IDC_EDITOR_BAKED_CONTRAST,L"1.5");
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_APPLY_BAKED,BN_CLICKED),0);
    if(scene.BakedSkyLayerV1().cloudContrast!=1.5f)return 10;
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_UNDO_BAKED,BN_CLICKED),0);
    if(scene.BakedSkyLayerV1().cloudContrast!=1.f)return 11;
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_REDO_BAKED,BN_CLICKED),0);
    if(scene.BakedSkyLayerV1().cloudContrast!=1.5f)return 12;
    const auto skyRevision=scene.Revision();
    CheckDlgButton(panel,IDC_EDITOR_BAKED_ENABLE,BST_CHECKED);
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_APPLY_BAKED,BN_CLICKED),0);
    if(scene.Revision()!=skyRevision||scene.BakedSkyLayerV1().enabled)return 13;
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_DUPLICATE,BN_CLICKED),0);
    if(scene.Size()!=3)return 6;
    // A real dialog template supplies native keyboard tab order.
    HWND start=GetNextDlgTabItem(panel,nullptr,FALSE),control=start;
    unsigned tabs=0;
    if(start)do{++tabs;control=GetNextDlgTabItem(panel,control,FALSE);}while(control&&control!=start&&tabs<64);
    if(tabs<14||control!=start)return 7;
    if(!editor.AuditAccessibility(log))return 8;
    log<<"EDITOR_PROBE PASS native controls transform/material/sky/baked undo-redo/duplicate invalid-value preservation; tab stops="<<tabs<<"\n"<<std::flush;
    return 0;
}
static int EditorAccessibilityAudit(HINSTANCE instance,std::ostream& log) {
    black::Scene scene;black::EntityHandle first,second;
    if(!MakeEditorFixture(scene,first,second))return 2;
    bool dirty=false;
    black::app::SceneEditorWindow editor(instance,nullptr,scene,dirty);
    if(!editor.Open(true))return 2;
    log<<"EDITOR_AUDIT ready native dialog (CPU only)\n"<<std::flush;
    if(!editor.AuditAccessibility(log)||!editor.AuditKeyboard(log))return 8;
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
    while(editor.Handle()&&std::chrono::steady_clock::now()<deadline) {
        MsgWaitForMultipleObjects(0,nullptr,FALSE,100,QS_ALLINPUT);
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
            if(msg.message==WM_QUIT)return 0;
            if(!editor.HandleMessage(msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
        }
    }
    return 0;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR command, int) {
    bool packagedHorizon=false;
    const auto horizonRoot=HorizonRoot(packagedHorizon);
    const bool horizonRemaster=!packagedHorizon && black::EnvFlag("BLACK_HORIZON_PLAYABLE_REMASTER");
    const auto args=black::app::ParseArguments(command?command:L"");
    if(args.valid&&args.verifyHorizon&&!args.verifyRenderRetry&&!args.verifyInput&&!args.verifyEditor&&!args.editorAudit&&!args.verifyEditorRender&&!args.editor) {
        return !horizonRoot.empty() && black::horizon_assets::Verify(horizonRoot,horizonRemaster)?0:2;
    }
    if(packagedHorizon && !SetCurrentDirectoryW(horizonRoot.c_str())) return 2;
    black::CrashDiagnosticsScope crashDiagnostics;
    const auto bootLogPath=black::app::BootLogPath(black::EnvWide(L"LOCALAPPDATA"),GetCurrentProcessId());
    std::error_code logError;
    if(!bootLogPath.empty())std::filesystem::create_directories(bootLogPath.parent_path(),logError);
    std::ofstream bootLog;
    if(!bootLogPath.empty()&&!logError)bootLog.open(bootLogPath,std::ios::trunc);
    const bool noDialogs=args.noDialogs||args.verifyRenderRetry||args.verifyInput||args.verifyEditor||args.editorAudit||args.verifyEditorRender||
        black::EnvFlag("BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS");
    if(noDialogs)SetEnvironmentVariableW(L"BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS",L"1");
    gNoDialogs=noDialogs;
    gAppLog=&bootLog;
    gAppLogPath=bootLog?bootLogPath:std::filesystem::path{};
    struct ResetAppLog { ~ResetAppLog(){gAppLog=nullptr;} } resetAppLog;

    const auto selection=black::app::SelectBackend(black::EnvWide(L"BLACK_ENGINE_BACKEND"),packagedHorizon);
    gProjectHorizonDemo=packagedHorizon||black::EnvAnsi("BLACK_ENGINE_DEMO")=="project_horizon";
    const auto demoMode=black::EnvAnsi("BLACK_ENGINE_DEMO");
    bootLog<<"START mode="<<(gProjectHorizonDemo?"project_horizon":demoMode=="horizon"?"horizon":"foundation")<<"\n"<<std::flush;
    // Validate public binary switches before any native device/window.
    for(const char* option:{"BLACK_ENGINE_BLACK_HORIZON","BLACK_ENGINE_ATMOSPHERE","BLACK_ENGINE_HEIGHT_FOG",
        "BLACK_ENGINE_VOLUMETRIC_CLOUDS","BLACK_ENGINE_FRAME_GRAPH","BLACK_ENGINE_HDR_SCENE",
        "BLACK_ENGINE_H36B_FOG","BLACK_ENGINE_H36B_LOCAL_DEMO","BLACK_ENGINE_H36B_HEIGHT_DEMO",
        "BLACK_ENGINE_H36B_CLOUD_DEMO","BLACK_ENGINE_H36B_CLOUD_CUMULUS","BLACK_ENGINE_H36B_CLOUD_DETAIL",
        "BLACK_ENGINE_H36B_CLOUD_CELLULAR","BLACK_ENGINE_H36B_PLANETARY_DEMO","BLACK_ENGINE_H36B_SKY_FOG",
        "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS","BLACK_ENGINE_D3D12_OFFLINE_SHADERS","BLACK_ENGINE_REDUCED_MOTION",
        "BLACK_HORIZON_PLAYABLE_REMASTER","BLACK_HORIZON_CLOUDS_OFF"}) {
        const auto value=black::EnvAnsi(option);
        if(!value.empty()&&!black::ParseEnvFlag(value)) {
            AppError(nullptr,L"Expected 0 or 1 for "+ErrorWide(option),L"Black Engine configuration");
            return 2;
        }
    }
    const auto exposure=black::EnvAnsi("BLACK_ENGINE_HDR_EXPOSURE");
    if(!exposure.empty()&&!black::ParseEnvFloat(exposure,.01f,32.f)) {
        AppError(nullptr,L"BLACK_ENGINE_HDR_EXPOSURE must be a finite number from 0.01 to 32.",L"Black Engine configuration");
        return 2;
    }
    gReducedMotion=black::EnvFlag("BLACK_ENGINE_REDUCED_MOTION");
    if(!demoMode.empty()&&demoMode!="foundation"&&demoMode!="horizon"&&demoMode!="project_horizon"){
        AppError(nullptr,L"Invalid BLACK_ENGINE_DEMO (foundation, horizon, project_horizon)",L"Black Engine configuration");return 2;
    }
    if(!gInput.Configure(black::EnvAnsi("BLACK_ENGINE_KEYS"))) {
        AppError(nullptr,L"Invalid BLACK_ENGINE_KEYS bindings: see PLATFORM_BUILD.md.",L"Black Engine configuration");
        return 2;
    }
    if(!args.valid||(unsigned(args.verifyHorizon)+unsigned(args.verifyRenderRetry)+unsigned(args.verifyInput)+
       unsigned(args.verifyEditor)+unsigned(args.editorAudit)+unsigned(args.verifyEditorRender)+unsigned(args.editor)>1)||
       ((args.verifyRenderRetry||args.verifyEditorRender)&&(gProjectHorizonDemo||!demoMode.empty()))) {
        bootLog<<"ARGUMENT invalid: accepted --no-dialog --verify-horizon-assets --verify-render-retry --verify-input --editor --verify-editor --editor-audit --verify-editor-render\n"<<std::flush;
        AppError(nullptr,L"Unknown command-line argument.",L"Black Engine configuration");
        return 2;
    }
    if(!selection.valid) {
        bootLog<<"BACKEND invalid: accepted d3d12, d3d11, d3d9, direct3d, vulkan, opengl\n"<<std::flush;
        OutputDebugStringW(black::app::kBackendHelp);
        AppError(nullptr,black::app::kBackendHelp,L"Black Engine configuration");
        return 2;
    }
    gD3D9Backend = selection.api == black::rhi::Api::Direct3D && selection.generation.major == 9;
    LARGE_INTEGER qpcFreq{}, qpcStart{}, qpcWindowShown{}, qpcFirstFrame{};
    QueryPerformanceFrequency(&qpcFreq);
    QueryPerformanceCounter(&qpcStart);
    const auto processStart = std::chrono::steady_clock::now();
    SetProcessDPIAware();
    gProjectHorizonDemo = packagedHorizon || black::EnvAnsi("BLACK_ENGINE_DEMO") == "project_horizon";
    const auto proofPath=gProjectHorizonDemo?black::EnvAnsi("BLACK_HORIZON_CLOUDS_CAPTURE"):std::string{};
    if(args.verifyEditor)return VerifyEditorControls(instance,bootLog);
    if(args.editorAudit)return EditorAccessibilityAudit(instance,bootLog);
    if(args.verifyInput) {
        const wchar_t* testClass=L"BlackEngineInputPolicyProbe";
        WNDCLASSW test{};test.lpfnWndProc=WindowProc;test.hInstance=instance;test.lpszClassName=testClass;
        if(!RegisterClassW(&test))return 2;
        HWND probe=CreateWindowExW(0,testClass,L"Input policy probe",WS_OVERLAPPEDWINDOW,0,0,64,64,nullptr,nullptr,instance,nullptr);
        if(!probe)return 2;
        gInput.Configure("");
        SendMessageW(probe,WM_SETFOCUS,0,0);
        SendMessageW(probe,WM_KEYDOWN,'W',0);
        bool ok=gInput.Down(black::app::Action::Forward);
        SendMessageW(probe,WM_KEYUP,'W',0);
        ok=ok&&!gInput.Any();
        SendMessageW(probe,WM_KEYDOWN,'W',0);
        SendMessageW(probe,WM_IME_STARTCOMPOSITION,0,0);
        SendMessageW(probe,WM_KEYDOWN,'W',0);
        ok=ok&&!gInput.Any();
        SendMessageW(probe,WM_IME_ENDCOMPOSITION,0,0);
        SendMessageW(probe,WM_KEYDOWN,'W',0);
        ok=ok&&gInput.Any();
        SendMessageW(probe,WM_KILLFOCUS,0,0);
        ok=ok&&!gInput.Any();
        DestroyWindow(probe);UnregisterClassW(testClass,instance);
        bootLog<<"INPUT_PROBE "<<(ok?"PASS":"FAIL")<<" message focus/IME/reset without GPU\n"<<std::flush;
        return ok?0:2;
    }
    const wchar_t* cls = L"BlackEngineFoundationWindow";
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = WindowProc; wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = cls;
    wc.hbrBackground = nullptr;
    // Application icon: embedded Black Cube logo (resource ID 1, app.rc).
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.hIconSm = wc.hIcon;
    if (!RegisterClassExW(&wc)) return 1;
    RECT rect{0, 0, 1280, 720};
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowExW(0, cls, L"Black Engine — Foundation", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top,
        nullptr, nullptr, instance, nullptr);
    if (!hwnd) { AppError(nullptr,L"CreateWindowExW failed, Win32 "+std::to_wstring(GetLastError()),L"Black Engine"); return 1; }
    // Show the native window immediately before delay-loaded RHI DLLs initialize (Task 4.10).
    if(proofPath.empty()&&!args.verifyRenderRetry&&!args.verifyEditorRender)ShowWindow(hwnd, gProjectHorizonDemo ? SW_MAXIMIZE : SW_SHOW);
    UpdateWindow(hwnd);
    QueryPerformanceCounter(&qpcWindowShown);
    // Preserve the OS IME. Gameplay actions are released when composition
    // begins and the user may remap keys that conflict with an IME.
    gInput.Focus(GetForegroundWindow()==hwnd);
    black::Renderer renderer;
    if(args.verifyEditorRender)renderer.SetVerificationReadbackEnabled(true);
    if(args.verifyRenderRetry) {
        renderer.SetVerificationReadbackEnabled(true);
        SetEnvironmentVariableA("BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE",nullptr);
    }
    gRenderer = &renderer;
    const auto backend=selection.api;
    const auto d3dGeneration=selection.generation;
    renderer.SetDirect3DGeneration(d3dGeneration);
    // GPU selection (v1.4): BLACK_ENGINE_GPU=igpu runs the potato tier on
    // purpose — the title bar's adapter name shows which GPU actually ran.
    const std::wstring gpu = black::EnvWide(L"BLACK_ENGINE_GPU");
    if (!gpu.empty()) {
        const int narrow = WideCharToMultiByte(CP_UTF8, 0, gpu.c_str(), -1, nullptr, 0, nullptr, nullptr);
        if (narrow > 0) {
            std::string gpuHint;
            gpuHint.resize(static_cast<size_t>(narrow - 1));
            WideCharToMultiByte(CP_UTF8, 0, gpu.c_str(), -1, gpuHint.data(), narrow, nullptr, nullptr);
            renderer.SetGpuHint(gpuHint.c_str());
        }
    }
    if (gProjectHorizonDemo) {
        SetWindowTextW(hwnd,L"Project Horizon | Loading world assets...");
        bootLog<<"LOAD begin\n"<<std::flush;
        std::string loadError;
        if (!gProjectHorizon.Load(gScene, horizonRoot, loadError, horizonRemaster, &bootLog)) {
            bootLog<<"LOAD failed: "<<loadError<<"\n"<<std::flush;
            AppError(hwnd,ErrorWide(loadError),L"Project Horizon load failed");
            return 2;
        }
        if(!black::EnvFlag("BLACK_HORIZON_CLOUDS_OFF") &&
           !black::LoadProjectHorizonBakedSky(gScene,horizonRoot/"assets/horizon",loadError)){
            bootLog<<"BAKED SKY: "<<loadError<<"; continuing with the clear atmosphere\n"<<std::flush;
        }
        bootLog<<"LOAD ok entities="<<gScene.Enumerate().size()<<" cluster_triangles="<<gProjectHorizon.ClusterTriangles()
               <<" elapsed_ms="<<std::chrono::duration<double,std::milli>(
                   std::chrono::steady_clock::now()-processStart).count()<<"\n"<<std::flush;
        SetWindowTextW(hwnd,L"Project Horizon | Initializing native renderer...");
    }
    RECT client{}; GetClientRect(hwnd, &client);
    // Horizon's native D3D12 startup compiles a large built-in shader set.
    // The existing offline DXBC path matches source bytes, entry and target
    // exactly, and still compiles unknown/edited shaders. Prefer it on the
    // Horizon entry points without overriding an explicit diagnostic opt-out.
    const bool horizonStartup = gProjectHorizonDemo ||
        black::EnvAnsi("BLACK_ENGINE_DEMO") == "horizon";
    const bool horizonD3D12 = horizonStartup && backend == black::rhi::Api::Direct3D &&
        d3dGeneration.major == 12;
    if (horizonD3D12 &&
        !black::EnvAnsiSet("BLACK_ENGINE_D3D12_OFFLINE_SHADERS")) {
        if (!SetEnvironmentVariableW(L"BLACK_ENGINE_D3D12_OFFLINE_SHADERS", L"1"))
            bootLog << "OFFLINE_SHADER default failed win32=" << GetLastError() << "\n" << std::flush;
    }
    const auto rendererInitStart = std::chrono::steady_clock::now();
    if (horizonStartup)
        bootLog << "RENDERER init begin offline="
                << black::EnvAnsi("BLACK_ENGINE_D3D12_OFFLINE_SHADERS") << "\n" << std::flush;
    const auto logShaderStartup = [&](const char* phase) {
        if (!horizonStartup) return;
        const auto d = renderer.Diagnostics();
        const auto& stats = d.shaderStartup;
        bootLog << "SHADER_STARTUP phase=" << phase
                << " offline_hits=" << stats.offlineShaderHits
                << " online_compiles=" << stats.onlineCompileCalls
                << " online_ms=" << stats.onlineCompileNs / 1000000.0
                << " lookup_ms=" << stats.offlineLookupNs / 1000000.0
                << " graphics_pso_ms=" << stats.graphicsPsoCreateNs / 1000000.0
                << " compute_pso_ms=" << stats.computePsoCreateNs / 1000000.0
                << " backend=" << d.backendName << "\n" << std::flush;
    };
    black::RecordCrashPhase(black::CrashPhase::RendererInitBegin);
    bool rendererReady=false;
    if (gProjectHorizonDemo) {
        const auto options=gProjectHorizon.RendererOptions();
        rendererReady=renderer.Initialize(hwnd, static_cast<UINT>(client.right), static_cast<UINT>(client.bottom), backend, options);
    } else {
        rendererReady=renderer.Initialize(hwnd, static_cast<UINT>(client.right), static_cast<UINT>(client.bottom), backend);
    }
    if (!rendererReady) {
        black::RecordCrashPhase(black::CrashPhase::RendererInitFailure);
        bootLog<<"RENDERER init failed: "<<renderer.LastError()<<"\n"<<std::flush;
        AppError(hwnd,L"The native renderer could not initialize: "+ErrorWide(renderer.LastError()),L"Black Engine renderer");
        return 2;
    }
    black::RecordCrashPhase(black::CrashPhase::RendererInitSuccess);
    bootLog<<"RENDERER init ok elapsed_ms="
           <<std::chrono::duration<double,std::milli>(
                 std::chrono::steady_clock::now()-rendererInitStart).count()
           <<"\n"<<std::flush;
    logShaderStartup("renderer_init");
    if(!proofPath.empty())renderer.SetVerificationReadbackEnabled(true);
    // Native Horizon owns its clustered local-light path. Do not switch to the
    // legacy LocalLightPolicy preview, which intentionally rejects Black-Mesh scenes.
    UpdateProjection();
    const bool lightingShowcase = black::EnvAnsi("BLACK_ENGINE_DEMO") == "horizon";
    const bool animatedCloud=lightingShowcase && black::EnvFlag("BLACK_ENGINE_H36B_CLOUD_DEMO");
    if (gProjectHorizonDemo) {
        bootLog<<"PLAYER create begin\n"<<std::flush;
        if (!gProjectHorizon.CreatePlayer(gScene)) {
            bootLog<<"PLAYER create failed\n"<<std::flush;
            AppError(hwnd,L"Could not create the Project Horizon player character.",L"Project Horizon");
            return 2;
        }
        bootLog<<"PLAYER create ok parts="<<gProjectHorizon.PlayerPartCount()<<"\n"<<std::flush;
        gCamera.yaw=3.14159265f; gCamera.pitch=-0.14f;
        UpdateCameraView(hwnd);
        SetWindowTextW(hwnd,L"Project Horizon | WASD move | Shift sprint | Space jump | Hold RMB to look | R reset");
        bootLog<<"READY player at world spawn\n"<<std::flush;
    } else if (lightingShowcase) {
        if (!black::EnvFlag("BLACK_ENGINE_BLACK_HORIZON")) {
            AppError(hwnd,L"The Horizon showcase requires BLACK_ENGINE_BLACK_HORIZON=1.",L"Black-Horizon preview");
            return 2;
        }
        gCamera.position={0.0f,1.36f,7.75f};
        gCamera.pitch=-0.17f;
        renderer.SetView(gCamera.View());
        const bool localFogGallery=black::EnvFlag("BLACK_ENGINE_H36B_LOCAL_DEMO");
        if(localFogGallery) {
            if(!black::EnvFlag("BLACK_ENGINE_H36B_FOG") ||
               !black::showcase::CreateLocalFogGallery(gScene,gMovableCube))return 2;
            gCamera.position={0.f,3.0f,12.f};
            gCamera.pitch=-.08f;
            renderer.SetView(gCamera.View());
        } else if (!black::showcase::Create(gScene,gMovableCube)) return 2;
        // Separate opt-in showcase profile: authored height-dependent fog.
        // The existing H3.6B launcher retains the homogeneous fallback.
        if (!animatedCloud && !localFogGallery && black::EnvFlag("BLACK_ENGINE_H36B_HEIGHT_DEMO")) {
            if (!black::EnvFlag("BLACK_ENGINE_H36B_FOG")) return 2;
            auto providers=black::horizon::MakeBuiltinWeatherRegistryV1();
            black::horizon::WeatherEnvironmentV1 weather{};
            black::horizon::FogLayerV1 layer{};
            layer.id="showcase_height_fog";
            layer.enabled=true;
            layer.modelId="fog.height.exp";
            layer.parameters={0.04f,0.30f,0.0f,0.0f,100.0f};
            weather.fogLayers.push_back(std::move(layer));
            if(!gScene.SetWeatherV1(weather,providers)) {
                AppError(hwnd,L"Could not author the height fog showcase.",L"Black-Horizon preview");
                return 2;
            }
        }
        // Interactive H3.5A evaluation is opt-in: preserve the original
        // sphere showcase unless its physical atmosphere is requested.
        // HDR/FrameGraph requirements are validated by the Renderer.
        if (!localFogGallery && black::EnvFlag("BLACK_ENGINE_ATMOSPHERE")) {
            auto atmosphere=gScene.AtmosphereV1();
            atmosphere.enabled=true;
            if (!gScene.SetAtmosphereV1(atmosphere) ||
                !gScene.SetSunAnglesV1(0.35f,0.67f)) {
                AppError(hwnd,L"Could not initialize interactive physical sky.",L"Black-Horizon preview");
                return 2;
            }
        }
        if(animatedCloud) {
            if(!black::EnvFlag("BLACK_ENGINE_H36B_FOG"))return 2;
            auto registry=black::horizon::MakeBuiltinWeatherRegistryV1();
            black::horizon::WeatherEnvironmentV1 weather{};
            black::horizon::CloudLayerV1 cloud{};
            cloud.id="moving_lobed_cloud";
            cloud.enabled=true;
            cloud.densityId=std::string(black::horizon::kCloudLobedV1);
            cloud.densityParameters={12,5,8,.9f,.22f,1.f};
            if(black::EnvFlag("BLACK_ENGINE_H36B_CLOUD_DETAIL")) {
                cloud.densityId=std::string(black::horizon::kCloudDetailedV1);
                cloud.densityParameters.push_back(1.f);
            }
            cloud.lightingId=std::string(black::horizon::kCloudSunLightV1);
            cloud.lightingParameters={.95f,.45f};
            if(black::EnvFlag("BLACK_ENGINE_H36B_CLOUD_CELLULAR")) {
                cloud.densityId=std::string(black::horizon::kCloudCellularV1);
                cloud.densityParameters={12,5,8,.9f,.22f,1.f,1.f,1.f};
                cloud.lightingId=std::string(black::horizon::kCloudBroadLightV1);
                cloud.lightingParameters.push_back(.4f);
            }
            cloud.placement.originMeters={-8,9,-28};
            if(black::EnvFlag("BLACK_ENGINE_H36B_CLOUD_CUMULUS")) {
                cloud.densityId=std::string(black::horizon::kCloudCumulusV1);
                cloud.densityParameters={12,8,8,.95f,.24f,1.f,.7f,1.f};
                cloud.lightingId=std::string(black::horizon::kCloudBroadLightV1);
                cloud.lightingParameters={.99f,.15f,.5f};
                cloud.placement.originMeters={-3,12,-28};
            }
            cloud.placement.windMetersPerSecond={.8f,0,0};
            const bool planetary=black::EnvFlag("BLACK_ENGINE_H36B_PLANETARY_DEMO");
            if(planetary){
                const auto atmosphere=gScene.AtmosphereV1();
                const float radius=atmosphere.settings.planetRadiusMeters;
                cloud.id="planetary_cloud_deck";
                cloud.densityId=std::string(black::horizon::kCloudPlanetaryV1);
                cloud.densityParameters={radius,1500,4500,.65f,12000,.85f,.0005f};
                cloud.lightingId=std::string(black::horizon::kCloudBroadLightV1);
                cloud.lightingParameters={.95f,.35f,.4f};
                cloud.placement.originMeters={0,atmosphere.worldGroundY-radius,0};
                cloud.placement.windMetersPerSecond={18,0,6};
            }
            weather.cloudLayers={cloud};
            if(black::EnvFlag("BLACK_ENGINE_H36B_SKY_FOG")) {
                black::horizon::FogLayerV1 fog{};
                fog.id="atmosphere_height_fog";
                fog.enabled=true;
                fog.modelId="fog.height.exp";
                // Distant lower hemisphere fills smoothly; nearby meshes
                // retain their real depth and the upper sky stays clear.
                fog.parameters=planetary?std::vector<float>{.00012f,.001f,0.f,0.f,100000.f}:
                    std::vector<float>{.012f,.10f,0.f,0.f,4000.f};
                weather.fogLayers.push_back(fog);
            }
            auto light=gScene.LightingV1();
            light.sun.directional.illuminanceLux=9.f;
            light.environment.ambientRadiance={.10f,.13f,.18f};
            if(black::EnvFlag("BLACK_ENGINE_H36B_CLOUD_CUMULUS"))
                light.environment.ambientRadiance={.22f,.25f,.30f};
            if(!gScene.SetWeatherV1(weather,registry)||!gScene.SetLightingV1(light))return 2;
            gCamera.position={0,planetary?100.f:3.f,12};
            gCamera.pitch=planetary?.16f:.08f;
            renderer.SetView(gCamera.View());
        }
    } else {
        renderer.SetView(black::math::LookAtRH({0.0f, 0.0f, 4.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
        if (!CreateSampleScene()) return 2;
    }
    black::app::SceneEditorWindow editor(instance,hwnd,gScene,gRenderDirty);
    gEditor=&editor;
    struct ResetEditorPointer { ~ResetEditorPointer(){gEditor=nullptr;} } resetEditorPointer;
    auto reportRenderFailure=[&](black::app::RenderRetry::Clock::time_point now) {
        const auto error=gRenderer->LastError();
        if (gD3D9Backend && error.starts_with("D3D9 recovery pending:")) {
            if (!gRenderRetry.AwaitD3D9Recovery(now)) {
                gRenderDirty=true;
                return;
            }
        } else gRenderRetry.Failure(now);
        bootLog<<"RENDER_FAILURE attempt="<<gRenderRetry.Failures()<<" error="<<error<<"\n"<<std::flush;
        std::wstring title=gRenderRetry.Exhausted()?L"Black Engine | Render stopped: ":L"Black Engine | Render retry: ";
        const int chars=MultiByteToWideChar(CP_UTF8,0,error.data(),static_cast<int>(error.size()),nullptr,0);
        if(chars>0&&chars<=4096){
            std::wstring detail(static_cast<size_t>(chars),L'\0');
            MultiByteToWideChar(CP_UTF8,0,error.data(),static_cast<int>(error.size()),detail.data(),chars);
            title+=detail.substr(0,240);
        }
        SetWindowTextW(hwnd,title.c_str());
        gRenderDirty=!gRenderRetry.Exhausted();
    };
    const bool firstRenderOk=gRenderer->Render(gScene);
    if(firstRenderOk) {
        ++gFramesSinceSample;
        gRenderDirty = false;
    } else reportRenderFailure(black::app::RenderRetry::Clock::now());
    if(gProjectHorizonDemo) {
        const auto shadowDiag=gRenderer->Diagnostics();
        bootLog<<"SHADOW_PIPELINE mode="<<shadowDiag.sunShadowMode
               <<" clipmap="<<(shadowDiag.sunClipmapEnabled?"on":"off")
               <<" pages="<<shadowDiag.sunClipmapPagesDrawn
               <<" draws="<<shadowDiag.sunShadowDraws
               <<" triangles="<<shadowDiag.sunShadowSubmittedTriangles
               <<" render="<<(firstRenderOk?"ok":"failed")<<"\n"<<std::flush;
    }
    if(args.verifyEditorRender){
        std::vector<std::uint8_t> before,after;
        if(!firstRenderOk||!renderer.LastVerificationFramePixels(before)||before.empty()||!editor.Open(false))return 9;
        editor.Select(0);
        const auto entities=gScene.Enumerate();
        if(entities.empty())return 9;
        const auto previous=entities.front().instance.world.at(3,0);
        wchar_t value[32]{};swprintf_s(value,L"%.9g",static_cast<double>(previous+.75f));
        SetDlgItemTextW(editor.Handle(),IDC_EDITOR_X,value);
        SendMessageW(editor.Handle(),WM_COMMAND,MAKEWPARAM(IDC_EDITOR_APPLY,BN_CLICKED),0);
        black::math::Mat4 updated;
        if(!gRenderDirty||!gScene.GetTransform(entities.front().handle,updated)||updated.at(3,0)!=previous+.75f||
           !renderer.Render(gScene)||!renderer.LastVerificationFramePixels(after)||after.size()!=before.size()||after==before)return 9;
        bootLog<<"EDITOR_RENDER_PROBE PASS UI transform edit changed native framebuffer\n"<<std::flush;
        return 0;
    }
    if(args.editor&&!editor.Open()) {
        AppError(hwnd,L"Could not open scene editor.",L"Black Engine editor",false);
        return 2;
    }
    QueryPerformanceCounter(&qpcFirstFrame);
    const double windowBootMs = static_cast<double>(qpcWindowShown.QuadPart - qpcStart.QuadPart) * 1000.0 /
                                static_cast<double>(qpcFreq.QuadPart);
    const double firstFrameBootMs = static_cast<double>(qpcFirstFrame.QuadPart - qpcStart.QuadPart) * 1000.0 /
                                    static_cast<double>(qpcFreq.QuadPart);
    {
        const black::RendererDiagnostics bootDiag = gRenderer->Diagnostics();
        wchar_t bootTitle[300]{};
        swprintf_s(bootTitle, L"Black Engine [%hs] | Boot %.1f ms (HWND %.1f ms) | %ls",
                   bootDiag.backendName.c_str(), firstFrameBootMs, windowBootMs,
                   bootDiag.adapterName.c_str());
        if(firstRenderOk)SetWindowTextW(hwnd, bootTitle);
    }
    std::vector<std::uint8_t> retryBaseline;
    bool retryProbeArmed=false;
    if(args.verifyRenderRetry) {
        if(!firstRenderOk||!renderer.LastVerificationFramePixels(retryBaseline)||retryBaseline.empty())return 9;
        if(!SetEnvironmentVariableA("BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE","1"))return 9;
        retryProbeArmed=true;gRenderDirty=true;
    }
    using clock = std::chrono::steady_clock;
    auto lastDiagnostics = clock::now();
    const auto retryProbeStart=lastDiagnostics;
    auto lastUpdate = clock::time_point{};
    const auto weatherStart=clock::now();
    auto lastCloudPaint=weatherStart;
    unsigned proofFrames=0;
    if(!proofPath.empty()){
        float proofTime=0.f;
        const auto text=black::EnvAnsi("BLACK_HORIZON_CAPTURE_SECONDS");
        if(!text.empty()){
            const auto parsed=black::ParseEnvFloat(text,0.f,(std::numeric_limits<float>::max)());
            if(!parsed){AppError(hwnd,L"Invalid BLACK_HORIZON_CAPTURE_SECONDS.",L"Black Engine configuration");return 3;}
            proofTime=*parsed;
        }
        if(!renderer.SetWeatherTimeSecondsV1(proofTime))return 3;
    }
    MSG msg{};
    bool running = true;
    while (running) {
        PollGamepad(hwnd);
        const DWORD waitMs = gMinimized ? INFINITE : gRenderRetry.WaitMs(clock::now(),
            Moving(hwnd) || gGamepadConnected ? 16u : animatedCloud&&!gReducedMotion ? 33u :
            gInput.AcceptsGameplay() ? 100u : 1000u);
        const DWORD result = MsgWaitForMultipleObjects(0, nullptr, FALSE, waitMs, QS_ALLINPUT);
        if (result == WAIT_FAILED) {
            AppError(hwnd,L"MsgWaitForMultipleObjects failed, Win32 "+std::to_wstring(GetLastError()),L"Black Engine",false);
            break;
        }
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { running = false; break; }
            if(!editor.HandleMessage(msg)){TranslateMessage(&msg); DispatchMessageW(&msg);}
        }
        if (!running) break;
        PollGamepad(hwnd);
        const auto now = clock::now();
        if (!gMinimized && gResizeFailed && gD3D9ResizeRetryAt != clock::time_point{} &&
            now >= gD3D9ResizeRetryAt) {
            RECT pendingClient{};
            if (GetClientRect(hwnd, &pendingClient) && pendingClient.right > 0 && pendingClient.bottom > 0)
                TryWindowResize(hwnd, static_cast<std::uint32_t>(pendingClient.right),
                                static_cast<std::uint32_t>(pendingClient.bottom));
            else gD3D9ResizeRetryAt = now + std::chrono::milliseconds(250);
        }
        if(args.verifyRenderRetry && now-retryProbeStart>std::chrono::seconds(5)) {
            SetEnvironmentVariableA("BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE",nullptr);
            bootLog<<"RETRY_PROBE timeout\n"<<std::flush;return 9;
        }
        const float elapsed = lastUpdate == clock::time_point{} ? 0.0f :
            std::chrono::duration<float>(now - lastUpdate).count();
        if (!Moving(hwnd)) lastUpdate = clock::time_point{};
        else lastUpdate = now;
        if (!gMinimized && !gResizeFailed && Moving(hwnd)) {
            const float yawInput=float(KeyDown(0x27))-float(KeyDown(0x25));
            const float pitchInput=float(KeyDown(0x26))-float(KeyDown(0x28));
            const float lookDt=(std::min)(elapsed,.05f);
            if(yawInput||pitchInput) {
                gCamera.Look(yawInput*1.6f*lookDt,pitchInput*1.6f*lookDt);
                UpdateCameraView(hwnd);
            }

            if (gProjectHorizonDemo) {
                if (gProjectHorizon.Update(gScene,(std::min)(elapsed,0.05f),
                    KeyDown('W'),KeyDown('S'),KeyDown('A'),KeyDown('D'),
                    KeyDown(VK_SHIFT),KeyDown(VK_SPACE),gCamera.yaw))
                    UpdateCameraView(hwnd);
            } else {
                const float strafe = static_cast<float>(KeyDown('D')) - static_cast<float>(KeyDown('A'));
                const float vertical = static_cast<float>(KeyDown(VK_SPACE)) - static_cast<float>(KeyDown(VK_CONTROL));
                const float forward = static_cast<float>(KeyDown('W')) - static_cast<float>(KeyDown('S'));
                const bool fastPlanet=black::EnvFlag("BLACK_ENGINE_H36B_PLANETARY_DEMO") && KeyDown(VK_SHIFT);
                gCamera.Move(strafe, vertical, forward, (std::min)(elapsed, 0.05f)*(fastPlanet?100.f:1.f));
                UpdateCameraView(hwnd);
            }
        }
        if(animatedCloud && !gReducedMotion && !gMinimized && !gResizeFailed) {
            if(!renderer.SetWeatherTimeSecondsV1(std::chrono::duration<float>(now-weatherStart).count()))
                gResizeFailed=true;
            else gRenderDirty=true;
        }
        if(proofPath.empty() && !gReducedMotion && gProjectHorizonDemo && gScene.BakedSkyLayerV1().enabled &&
           !gMinimized && !gResizeFailed && now-lastCloudPaint>=std::chrono::milliseconds(65)) {
            if(!renderer.SetWeatherTimeSecondsV1(std::chrono::duration<float>(now-weatherStart).count()))
                gResizeFailed=true;
            else {gRenderDirty=true;lastCloudPaint=now;}
        }
        if (!gMinimized && !gResizeFailed && gRenderRetry.Ready(now) && (gRenderDirty||!proofPath.empty())) {
            if(!proofPath.empty()){
                const float aspect=float(client.right)/float(client.bottom);
                renderer.SetProjection(black::math::PerspectiveFovRH(1.05f,aspect,.12f,5000.f));
                renderer.SetView(black::math::LookAtRH({-10,39,-24},{-.2f,40,4},{0,1,0}));
            }
            const bool rendered=gRenderer->Render(gScene);
            if(args.verifyRenderRetry&&retryProbeArmed) {
                SetEnvironmentVariableA("BLACK_ENGINE_INJECT_DEVICE_LOSS_ONCE",nullptr);
                retryProbeArmed=false;
                if(rendered||gRenderer->LastError().find("device loss after fence completion")==std::string::npos) {
                    bootLog<<"RETRY_PROBE expected completed-fence failure\n"<<std::flush;return 9;
                }
            } else if(args.verifyRenderRetry&&rendered) {
                std::vector<std::uint8_t> after;
                if(gResizeFailed||gRenderRetry.Failures()!=1||
                   !renderer.LastVerificationFramePixels(after)||after!=retryBaseline) {
                    bootLog<<"RETRY_PROBE recovery mismatch\n"<<std::flush;return 9;
                }
                bootLog<<"RETRY_PROBE PASS same renderer and identical pixels after one failure\n"<<std::flush;
                return 0;
            }
            static bool firstFrameRecorded=false;
            if (!firstFrameRecorded) {
                black::RecordCrashPhase(rendered ? black::CrashPhase::FirstFrameSuccess : black::CrashPhase::FirstFrameFailure);
                firstFrameRecorded=true;
            }
            if(!proofPath.empty() && (!rendered || ++proofFrames>=3)){
                if(!rendered){bootLog<<"CLOUD PROOF "<<renderer.LastError()<<"\n";return 4;}
                std::vector<std::uint8_t> pixels;
                if(!renderer.LastVerificationFramePixels(pixels) ||
                    pixels.size()!=std::size_t(client.right)*client.bottom*4)return 5;
                std::ofstream out(proofPath,std::ios::binary);
                out<<"P6\n"<<client.right<<" "<<client.bottom<<"\n255\n";
                for(std::size_t i=0;i<pixels.size();i+=4)
                    out.write(reinterpret_cast<const char*>(pixels.data()+i),3);
                out.close();
                bootLog<<"CLOUD PROOF complete elapsed_ms="
                       <<std::chrono::duration<double,std::milli>(
                           std::chrono::steady_clock::now()-processStart).count()
                       <<"\n"<<std::flush;
                logShaderStartup("capture");
                return out?0:6;
            }
            static bool horizonFirstRenderLogged=false;
            if(gProjectHorizonDemo && !horizonFirstRenderLogged) {
                bootLog<<"FIRST_RENDER "<<(rendered?"ok":"failed")<<"\n";
                if(!rendered) bootLog<<"RENDER_ERROR "<<gRenderer->LastError()<<"\n";
                bootLog<<std::flush;
                logShaderStartup("first_render");
                horizonFirstRenderLogged=true;
            }
            if(rendered) {
                ++gFramesSinceSample;
                gRenderRetry.Reset();
                gRenderDirty=false;
            } else reportRenderFailure(clock::now());
        }
        if (!gMinimized && !gResizeFailed && !gRenderRetry.Failures() && now - lastDiagnostics >= std::chrono::seconds(1)) {
            const float sampleSeconds = std::chrono::duration<float>(now - lastDiagnostics).count();
            const bool idleOnDemand = gFramesSinceSample == 0;
            gFramesPerSecond = sampleSeconds > 0.0f
                ? static_cast<float>(gFramesSinceSample) / sampleSeconds : 0.0f;
            gFramesSinceSample = 0;
            wchar_t renderRate[64]{};
            if (idleOnDemand) wcscpy_s(renderRate, L"idle (on-demand)");
            else swprintf_s(renderRate, L"%.0f fps (on-demand)", gFramesPerSecond);
            const black::ProcessDiagnostics process = black::QueryProcessDiagnostics();
            const black::RendererDiagnostics diagnostics = gRenderer->Diagnostics();
            wchar_t title[300]{};
            const wchar_t* appName=gProjectHorizonDemo?L"Project Horizon":L"Black Engine";
            if (process.gpuCountersAvailable) {
                swprintf_s(title, L"%ls [%hs] | %ux%u | %ls | GPU %.1f%% / %.0f MiB (BE) | RAM %.0f MiB (BE) | %ls%ls",
                    appName, diagnostics.backendName.c_str(),
                    diagnostics.width, diagnostics.height, renderRate,
                    process.gpuUtilizationPercent, process.gpuDedicatedBytes / 1048576.0,
                    process.ramPrivateBytes / 1048576.0, diagnostics.adapterName.c_str(),
                    gInvertLookY ? L" | look: inverted-Y" : L"");
            } else {
                swprintf_s(title, L"%ls [%hs] | %ux%u | %ls | GPU counters unavailable | RAM %.0f MiB (BE) | %ls%ls",
                    appName, diagnostics.backendName.c_str(),
                    diagnostics.width, diagnostics.height, renderRate,
                    process.ramPrivateBytes / 1048576.0, diagnostics.adapterName.c_str(),
                    gInvertLookY ? L" | look: inverted-Y" : L"");
            }
            SetWindowTextW(hwnd, title);
            lastDiagnostics = clock::now();
        }
    }
    gRenderer = nullptr;
    return 0;
}
