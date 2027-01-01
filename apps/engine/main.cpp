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
#include "scene_editor_drawer_win.h"
#include "scene_editor_project_assets_win.h"
#include "scene_editor_project_manager_win.h"
#include "scene_editor_recovery_manager_win.h"
#include "scene_editor_navigation.h"
#include <Xinput.h>
#include <windowsx.h>
#include <filesystem>
#include <fstream>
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
    std::array<wchar_t,32768> executable{};
    const DWORD n=GetModuleFileNameW(nullptr,executable.data(),static_cast<DWORD>(executable.size()));
    const auto adjacent=n&&n<executable.size()?std::filesystem::path(executable.data()).parent_path():std::filesystem::path{};
    const auto result=black::app::ResolveRuntimeHorizonRoot(adjacent,black::EnvWide(L"BLACK_ENGINE_HORIZON_ROOT"));
    packaged=result.packaged;
    return result.root;
}

black::Renderer* gRenderer = nullptr;
black::Scene gScene;
black::app::SceneEditorWindow* gEditor=nullptr;
HWND gWorkspace=nullptr,gWorkspaceViewport=nullptr,gWorkspaceStatus=nullptr,gWorkspaceViewLabel=nullptr;
black::app::SceneEditorDrawer gWorkspaceDrawer;
bool gWorkspaceImmersive=false;
void LayoutWorkspace();
void ToggleWorkspaceImmersive();
void SetAppStatus(HWND hwnd,const wchar_t* text){if(gWorkspaceStatus)SetWindowTextW(gWorkspaceStatus,text);else SetWindowTextW(hwnd,text);}
black::EntityHandle gMovableCube;
black::EntityHandle gExtraCube;
bool gExtraCubePresent = false;
black::Camera gCamera;
black::Camera gGameplayCamera;
bool gEditingViewport=false;
std::array<bool,256> gEditorFlyKeys{};
bool gEditorImeComposing=false;
float gEditorCameraSpeed=3.f;
DWORD gEditorFlyTick=0;
bool gEditorFlyClock=false;
black::math::Mat4 gViewportView=black::math::Identity(),gViewportProjection=black::math::Identity();
namespace ev=black::editor::viewport;
namespace nav=ev::navigation;
std::optional<nav::Gesture> gEditorNavigation;
enum class EditorRelativeKind {None,Rotation,Orbit};
EditorRelativeKind gEditorRelativeKind=EditorRelativeKind::None;
bool gEditorRelativeRegistered=false,gEditorRelativeRaw=false,gEditorRelativeSawRaw=false;
ev::RelativeCursorSample gEditorCursorSample;
void EndEditorRelativePointer()noexcept;
void OpenEditorPreferences(HWND hwnd);
black::app::editor_presentation::DeferredPointer gDeferredViewportPointer;
UINT gNavigationButton=0;
double gNavigationDistance=8;
void EndEditorNavigation(HWND hwnd,bool cancel);
ev::GizmoFrame ViewportFrame(HWND hwnd) {
    RECT client{};GetClientRect(hwnd,&client);
    return {gViewportView,gViewportProjection,{0,0,double(client.right),double(client.bottom)}};
}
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
    const auto size=static_cast<int>(black::app::Utf8PrefixLength(value,16384));
    if(size==0)return L"(diagnostic encoding unavailable)";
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
    if(GetForegroundWindow()!=GetAncestor(hwnd,GA_ROOT)||!gInput.AcceptsGameplay()){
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

bool EditorArrowKey(WPARAM key)noexcept{
    return key==VK_LEFT||key==VK_RIGHT||key==VK_UP||key==VK_DOWN;
}
bool EditorFlyKey(WPARAM key)noexcept{
    return key=='W'||key=='A'||key=='S'||key=='D'||key=='Q'||key=='E'||key==VK_SHIFT||EditorArrowKey(key);
}
bool EditorNavigationHeld()noexcept{
    return gEditorFlyKeys[VK_LEFT]||gEditorFlyKeys[VK_RIGHT]||gEditorFlyKeys[VK_UP]||gEditorFlyKeys[VK_DOWN]||
        (gLooking&&(gEditorFlyKeys['W']||gEditorFlyKeys['A']||gEditorFlyKeys['S']||gEditorFlyKeys['D']||
                    gEditorFlyKeys['Q']||gEditorFlyKeys['E']));
}
bool Moving(HWND hwnd) {
    if (GetForegroundWindow() != GetAncestor(hwnd,GA_ROOT)) return false;
    // The editor has its own focused viewport navigation mode. A stale
    // gameplay focus bit on initial activation must not disable its keyboard.
    if(gEditingViewport)return !gEditorImeComposing&&GetFocus()==hwnd&&EditorNavigationHeld();
    if(!gInput.AcceptsGameplay())return false;
    if (gProjectHorizonDemo&&!gReducedMotion) return true; // fixed-step movement/idle animation; rendering remains on-demand
    if(gProjectHorizonDemo&&gProjectHorizon.IsMoving())return true;
    return gInput.Any();
}

void ResetInput(HWND hwnd) {
    EndEditorRelativePointer();
    gDeferredViewportPointer.Cancel();
    EndEditorNavigation(hwnd,true);
    if(gEditor&&gEditor->Dragging())gEditor->EndViewportDrag(true);
    gEditorFlyKeys.fill(false);gEditorFlyClock=false;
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
    if (black::math::TryPerspectiveFovRH(verticalFov, aspect, 0.1f, farPlane, gViewportProjection))
        gRenderer->SetProjection(gViewportProjection);
}

void UpdateCameraView(HWND) {
    if (!gRenderer) return;
    gRenderer->SetView(gViewportView=gProjectHorizonDemo&&!gEditingViewport ? gProjectHorizon.View(gCamera.yaw,gCamera.pitch) : gCamera.View());
    gRenderDirty = true;
}

// Integrate elapsed real input time independently of render cadence. Key-up
// events can arrive in the same message burst as key-down after a slow frame.
void AdvanceEditorFly(HWND hwnd,DWORD tick){
    const DWORD old=gEditorFlyTick;const bool valid=gEditorFlyClock;
    gEditorFlyTick=tick;gEditorFlyClock=true;
    if(!valid||gEditorImeComposing||!EditorNavigationHeld())return;
    const auto delta=static_cast<LONG>(tick-old);
    if(delta<=0){gEditorFlyTick=old;return;}
    const float dt=(std::min)(float(delta)*.001f,.25f);
    const float side=float(gEditorFlyKeys[VK_RIGHT]||(gLooking&&gEditorFlyKeys['D']))-
                     float(gEditorFlyKeys[VK_LEFT]||(gLooking&&gEditorFlyKeys['A']));
    const float vertical=gLooking?float(gEditorFlyKeys['E'])-float(gEditorFlyKeys['Q']):0.f;
    const float forward=float(gEditorFlyKeys[VK_UP]||(gLooking&&gEditorFlyKeys['W']))-
                        float(gEditorFlyKeys[VK_DOWN]||(gLooking&&gEditorFlyKeys['S']));
    if(!side&&!vertical&&!forward)return;
    const float speed=gEditorCameraSpeed*(gEditorFlyKeys[VK_SHIFT]?(gEditor?gEditor->Preferences().sprint:3.f):1.f);
    const auto f=gCamera.Forward();
    const float norm=(std::max)(1.f,std::sqrt(side*side+vertical*vertical+forward*forward));
    const float step=speed*dt/norm;
    gCamera.position.x+=(std::cos(gCamera.yaw)*side+f.x*forward)*step;
    gCamera.position.y+=(vertical+f.y*forward)*step;
    gCamera.position.z+=(std::sin(gCamera.yaw)*side+f.z*forward)*step;
    UpdateCameraView(hwnd);
}
void EndEditorRelativePointer()noexcept{
    if(gEditorRelativeRegistered){RAWINPUTDEVICE device{0x01,0x02,RIDEV_REMOVE,nullptr};RegisterRawInputDevices(&device,1,sizeof(device));}
    gEditorRelativeKind=EditorRelativeKind::None;gEditorRelativeRegistered=gEditorRelativeRaw=gEditorRelativeSawRaw=false;gEditorCursorSample.Reset();
}
bool BeginEditorRelativePointer(HWND hwnd,EditorRelativeKind kind){
    if(GetCapture()!=hwnd||kind==EditorRelativeKind::None)return false;
    EndEditorRelativePointer();gEditorRelativeKind=kind;
    POINT pos{};if(GetCursorPos(&pos))gEditorCursorSample.Rebase({double(pos.x),double(pos.y)});
    RAWINPUTDEVICE device{0x01,0x02,0,hwnd};
    gEditorRelativeRegistered=gEditorRelativeRaw=RegisterRawInputDevices(&device,1,sizeof(device))!=FALSE;
    return true; // wrapped absolute-sample fallback if raw input is unavailable
}
// Physical mouse position wraps inside the visible real viewport, not across
// the inspector or another application. No persistent ClipCursor is used.
void WrapEditorCursor(HWND hwnd){
    if(!gEditingViewport||GetCapture()!=hwnd||GetForegroundWindow()!=GetAncestor(hwnd,GA_ROOT)||(gEditor&&!gEditor->Preferences().wrapCursor))return;
    RECT client{};POINT pos{},lo{},hi{};
    if(!GetClientRect(hwnd,&client)||!GetCursorPos(&pos))return;
    hi={client.right,client.bottom};
    if(!ClientToScreen(hwnd,&lo)||!ClientToScreen(hwnd,&hi))return;
    RECT screen{lo.x,lo.y,hi.x,hi.y},visible{};
    MONITORINFO monitor{sizeof(monitor)};
    HMONITOR display=MonitorFromPoint(pos,MONITOR_DEFAULTTONEAREST);
    if(!GetMonitorInfoW(display,&monitor)||!IntersectRect(&visible,&screen,&monitor.rcMonitor)){
        display=MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST);
        if(!GetMonitorInfoW(display,&monitor)||!IntersectRect(&visible,&screen,&monitor.rcMonitor))return;
    }
    const auto target=ev::CursorWrapTarget({double(visible.left),double(visible.top),double(visible.right-visible.left),double(visible.bottom-visible.top)},
                                           {double(pos.x),double(pos.y)},8);
    if(!target)return;
    const POINT next{LONG(std::lround(target->x)),LONG(std::lround(target->y))};
    if(SetCursorPos(next.x,next.y)){
        // Synthetic cursor displacement is not physical motion.
        if(gEditorRelativeKind!=EditorRelativeKind::None)gEditorCursorSample.Rebase({double(next.x),double(next.y)});
        if(gLooking&&gLegacyMouse){gLastMouse=next;ScreenToClient(hwnd,&gLastMouse);}
    }
}
void ApplyEditorRelativeDelta(HWND hwnd,ev::Pixel delta){
    if(!ev::detail::Finite(delta)||(!delta.x&&!delta.y))return;
    if(gEditorRelativeKind==EditorRelativeKind::Rotation&&gEditor){
        gEditor->ViewportRelativeMotion(delta);
        if(!gEditor->Dragging()){
            EndEditorRelativePointer();if(GetCapture()==hwnd)ReleaseCapture();
        }
    }else if(gEditorRelativeKind==EditorRelativeKind::Orbit&&gEditorNavigation){
        // Rebase each incremental orbit to the latest camera, while retaining
        // the original gesture for Escape/capture-loss rollback.
        auto step=*gEditorNavigation;step.original=gCamera;step.start={};
        const double gain=gEditor?gEditor->Preferences().navigationGain:1;
        if(auto camera=nav::Preview(step,{delta.x*gain,delta.y*gain})){gCamera=*camera;UpdateCameraView(hwnd);}
    }
}
void SampleEditorRelativeCursor(HWND hwnd,bool wrap=true){
    if(gEditorRelativeKind==EditorRelativeKind::None)return;
    if(!gEditorRelativeRaw||!gEditorRelativeSawRaw){
        POINT pos{};
        if(GetCursorPos(&pos)){
            const auto delta=gEditorCursorSample.Sample({double(pos.x),double(pos.y)});
            // Some pointing devices or drivers produce WM_MOUSEMOVE but no
            // relative WM_INPUT despite successful registration. Whichever
            // stream supplies the first motion owns this gesture; never count
            // both the raw packet and its corresponding pointer movement.
            if(delta.x||delta.y){gEditorRelativeRaw=false;ApplyEditorRelativeDelta(hwnd,delta);}
        }
    }
    if(wrap&&gEditorRelativeKind!=EditorRelativeKind::None)WrapEditorCursor(hwnd);
}
bool BeginEditorNavigation(HWND hwnd,nav::Mode mode,UINT button,ev::Pixel start){
    if(!gEditingViewport||!gEditor||gEditor->Dragging()||gDeferredViewportPointer.Active()||gLooking||gEditorNavigation||gResizeFailed)return false;
    auto gesture=nav::Begin(mode,gCamera,gEditor->SelectionCenter(),ViewportFrame(hwnd),start,gNavigationDistance);
    if(!gesture)return false;
    gEditorNavigation=*gesture;gNavigationButton=button;
    SetCapture(hwnd);
    if(GetCapture()!=hwnd){gEditorNavigation.reset();gNavigationButton=0;return false;}
    if(mode==nav::Mode::Orbit)BeginEditorRelativePointer(hwnd,EditorRelativeKind::Orbit);
    return true;
}
void MoveEditorNavigation(HWND hwnd,ev::Pixel pointer){
    if(!gEditorNavigation)return;
    const double gain=gEditor?gEditor->Preferences().navigationGain:1;
    const auto start=gEditorNavigation->start;
    pointer={start.x+(pointer.x-start.x)*gain,start.y+(pointer.y-start.y)*gain};
    if(auto camera=nav::Preview(*gEditorNavigation,pointer)){
        gCamera=*camera;UpdateCameraView(hwnd);
    }
}
void EndEditorNavigation(HWND hwnd,bool cancel){
    if(!gEditorNavigation)return;
    const auto gesture=*gEditorNavigation;gEditorNavigation.reset();gNavigationButton=0;
    if(gEditorRelativeKind==EditorRelativeKind::Orbit)EndEditorRelativePointer();
    if(cancel){gCamera=gesture.original;UpdateCameraView(hwnd);}
    else gNavigationDistance=(std::clamp)(ev::detail::Length(ev::detail::Sub(nav::Eye(gCamera),gesture.anchor)),.2,10000.);
    if(GetCapture()==hwnd)ReleaseCapture();
}
bool EditorAlt()noexcept{return (GetKeyState(VK_MENU)&0x8000)!=0;}
ev::Pixel EditorPointer(LPARAM lp)noexcept{return {double(GET_X_LPARAM(lp))+.5,double(GET_Y_LPARAM(lp))+.5};}
void FocusEditorSelection(HWND hwnd){
    if(!gEditor)return;
    if(const auto bounds=gEditor->SelectionBounds()){
        if(auto focus=gEditor->FocusCamera(gCamera,*bounds,gViewportProjection)){
            gCamera=focus->camera;
            gNavigationDistance=(std::clamp)(ev::detail::Length(ev::detail::Sub(nav::Eye(gCamera),ev::detail::Mul(ev::detail::Add(bounds->lo,bounds->hi),.5))),.2,10000.);
            UpdateCameraView(hwnd);return;
        }
    }
    if(auto pivot=gEditor->SelectionPivot()){
        const auto f=gCamera.Forward();
        if(auto camera=nav::WithEye(gCamera,{pivot->x-f.x*8,pivot->y-f.y*8,pivot->z-f.z*8})){
            gCamera=*camera;gNavigationDistance=8;UpdateCameraView(hwnd);
        }
    }
}
void EnterEditorViewport(HWND hwnd) {
    if(!gEditingViewport){
        gGameplayCamera=gCamera;
        // Recover the exact rendered camera eye and orientation from its
        // canonical view; the editor camera never moves the game player.
        auto inv=ev::detail::Inverse(ev::detail::MultiplyDouble(gViewportView,black::math::Identity()));
        if(inv)if(auto eye=ev::detail::Unproject({0,0,0},*inv))
            gCamera.position={float(eye->x),float(eye->y),float(eye->z)};
        const auto forward=ev::detail::Unit({-gViewportView.at(0,2),-gViewportView.at(1,2),-gViewportView.at(2,2)});
        if(forward){gCamera.yaw=float(std::atan2(forward->x,-forward->z));gCamera.pitch=float(std::asin((std::clamp)(forward->y,-1.,1.)));}
        gEditingViewport=true;
        if(gEditor){gEditor->EnablePresentationSync(true);gEditorCameraSpeed=gEditor->Preferences().flySpeed;}
        if(gRenderer)gRenderer->SetEditorFrameCompletionV1(true);
        UpdateCameraView(hwnd);
    }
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
    case WM_DPICHANGED:
        if(GetAncestor(hwnd,GA_ROOT)==hwnd&&lp){
            ResetInput(hwnd);
            if(gEditor)gEditor->InvalidatePresentedFrame();
            const auto& r=*reinterpret_cast<const RECT*>(lp);
            SetWindowPos(hwnd,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);
            return 0;
        }
        break;
    case WM_SIZE:
        // Win32 can deliver a same-extent WM_SIZE during chrome layout. It
        // does not invalidate the completed image or cancel an active gesture.
        if(gRenderer&&!gResizeFailed&&!gMinimized&&wp!=SIZE_MINIMIZED){
            const auto extent=gRenderer->Diagnostics();
            if(extent.width==LOWORD(lp)&&extent.height==HIWORD(lp)&&extent.width&&extent.height)return 0;
        }
        if(gDeferredViewportPointer.Active()){
            gDeferredViewportPointer.Cancel();
            if(GetCapture()==hwnd)ReleaseCapture();
        }
        EndEditorRelativePointer();
        if(gEditorNavigation)EndEditorNavigation(hwnd,true);
        if(gEditor){
            if(gEditor->Dragging()){gEditor->EndViewportDrag(true);if(GetCapture()==hwnd)ReleaseCapture();}
            gEditor->InvalidatePresentedFrame();
        }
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
    case WM_SYSKEYDOWN:case WM_SYSKEYUP:
        if(gEditingViewport&&wp==VK_MENU)return 0;
        break;
    case WM_KEYDOWN:
        if(gEditingViewport&&gEditor){
            if(gEditorImeComposing)break;
            const bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
            const bool first=(lp&(1LL<<30))==0;
            if(wp==VK_ESCAPE){gEditor->EndViewportDrag(true);ResetInput(hwnd);return 0;}
            if(gEditorNavigation)return 0;
            if(first&&!gLooking&&wp==VK_F11&&gWorkspace){ToggleWorkspaceImmersive();return 0;}
            if(first&&ctrl&&wp==VK_OEM_COMMA){OpenEditorPreferences(hwnd);return 0;}
            // Ctrl+Z/Y (also Ctrl+Shift+Z) are editor commands even after
            // a camera look. No gameplay keyboard-state gate is involved.
            if(first&&ctrl&&(wp=='Z'||wp=='Y')){
                if(gLooking){gEditorFlyKeys.fill(false);gEditorFlyClock=false;EndLook(hwnd);}
                const auto key=wp=='Z'&&(GetKeyState(VK_SHIFT)&0x8000)?WPARAM('Y'):wp;
                gEditor->ViewportKey(key,true);return 0;
            }
            if(!ctrl&&EditorFlyKey(wp)&&(gLooking||EditorArrowKey(wp)||wp==VK_SHIFT)){
                if(!EditorNavigationHeld())gEditorFlyClock=false;
                AdvanceEditorFly(hwnd,static_cast<DWORD>(GetMessageTime()));gEditorFlyKeys[wp]=true;return 0;
            }
            if(first&&!gLooking&&gEditor->ViewportKey(wp,ctrl))return 0;
            if(first&&!gLooking&&wp=='F'){FocusEditorSelection(hwnd);return 0;}
            if(wp!=VK_F2)return 0; // editor shortcuts never leak to game/reset
        }
        if(wp<256&&gInput.Handle(static_cast<int>(wp),true))return 0;
        if(!gInput.AcceptsGameplay())break;
        if(wp==VK_F2&&(lp&(1LL<<30))==0&&gEditor) {
            ResetInput(hwnd);
            if(!gEditor->Open())AppError(hwnd,L"Could not open scene editor.",L"Black Engine editor",false);
            else {EnterEditorViewport(hwnd);if(gWorkspace){LayoutWorkspace();SetFocus(hwnd);}}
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
        if(gEditingViewport&&wp<256){if(EditorNavigationHeld())AdvanceEditorFly(hwnd,static_cast<DWORD>(GetMessageTime()));gEditorFlyKeys[wp]=false;return 0;}
        if(wp<256&&gInput.Handle(static_cast<int>(wp),false))return 0;
        break;
    case WM_SETFOCUS:
        gEditorImeComposing=false;gInput.Focus(true);
        if(gEditingViewport&&gEditor)gEditor->UpdateViewportOverlay(ViewportFrame(hwnd));
        break;
    case WM_IME_STARTCOMPOSITION:
        gEditorImeComposing=true;ResetInput(hwnd);
        gInput.Compose(true);
        break;
    case WM_IME_ENDCOMPOSITION:
        gEditorImeComposing=false;gInput.Compose(false);
        break;
    case WM_LBUTTONDOWN:
        if(gWorkspace)SetFocus(hwnd);
        if(gEditingViewport&&EditorAlt()){BeginEditorNavigation(hwnd,nav::Mode::Orbit,WM_LBUTTONUP,EditorPointer(lp));return 0;}
        if(gEditorNavigation)return 0;
        if(gEditingViewport&&gEditor&&!gLooking&&!gResizeFailed){
            const ev::Pixel p{double(GET_X_LPARAM(lp))+.5,double(GET_Y_LPARAM(lp))+.5};
            const auto frame=ViewportFrame(hwnd);
            const bool additive=(wp&(MK_CONTROL|MK_SHIFT))!=0;
            const bool precision=(wp&MK_SHIFT)!=0&&(wp&MK_CONTROL)==0;
            if(gDeferredViewportPointer.Active())return 0;
            if(!gEditor->ViewportFrameReady(frame)){
                if(gDeferredViewportPointer.Begin(gEditor->CapturePresentation(frame),p,additive,precision,gEditor->InteractionRevision())){
                    SetCapture(hwnd);
                    if(GetCapture()!=hwnd)gDeferredViewportPointer.Cancel();
                    else gRenderDirty=true;
                }
            }else if(gEditor->ViewportPress(frame,p,additive,precision)){
                SetCapture(hwnd);
                if(GetCapture()!=hwnd)gEditor->EndViewportDrag(true);
                else if(gEditor->RotationDragging()&&gEditor->EnableRelativeRotation())
                    BeginEditorRelativePointer(hwnd,EditorRelativeKind::Rotation);
            }
            gEditor->UpdateViewportOverlay(frame,p);return 0;
        }break;
    case WM_LBUTTONUP:
        if(gDeferredViewportPointer.Held()){
            gDeferredViewportPointer.Release(EditorPointer(lp));
            if(GetCapture()==hwnd)ReleaseCapture();
            return 0;
        }
        if(gEditorNavigation){if(gNavigationButton==WM_LBUTTONUP){
            if(gEditorRelativeKind==EditorRelativeKind::Orbit)SampleEditorRelativeCursor(hwnd,false);
            else MoveEditorNavigation(hwnd,EditorPointer(lp));
            EndEditorNavigation(hwnd,false);}return 0;}
        if(gEditingViewport&&gEditor&&gEditor->Dragging()){
            if(gEditor->RelativeRotationDragging())SampleEditorRelativeCursor(hwnd,false);
            else gEditor->ViewportMotion({double(GET_X_LPARAM(lp))+.5,double(GET_Y_LPARAM(lp))+.5});
            EndEditorRelativePointer();gEditor->EndViewportDrag(false);if(GetCapture()==hwnd)ReleaseCapture();
            return 0;
        }
        // A stale transaction may have ended during WM_MOUSEMOVE. Release
        // only our viewport's capture, never leave the pointer trapped.
        if(gEditingViewport&&!gLooking&&GetCapture()==hwnd){ReleaseCapture();return 0;}
        break;
    case WM_MBUTTONDOWN:
        if(gEditingViewport){if(gWorkspace)SetFocus(hwnd);BeginEditorNavigation(hwnd,nav::Mode::Pan,WM_MBUTTONUP,EditorPointer(lp));return 0;}break;
    case WM_MBUTTONUP:
        if(gEditorNavigation){if(gNavigationButton==WM_MBUTTONUP){MoveEditorNavigation(hwnd,EditorPointer(lp));EndEditorNavigation(hwnd,false);}return 0;}break;
    case WM_MOUSEWHEEL:
        if(gEditorNavigation)return 0;
        if(gEditingViewport&&gEditor&&!gEditor->Dragging()&&!gDeferredViewportPointer.Active()){
            const float increment=float(GET_WHEEL_DELTA_WPARAM(wp))/WHEEL_DELTA*gEditor->Preferences().wheelGain;
            if(gLooking)gEditorCameraSpeed=(std::clamp)(gEditorCameraSpeed*std::pow(1.25f,increment),.01f,200.f);
            else {
                const auto selected=gEditor->SelectionCenter();
                const auto anchor=nav::Anchor(gCamera,selected,gNavigationDistance);
                if(auto camera=nav::Wheel(gCamera,selected,increment,gNavigationDistance)){
                    gCamera=*camera;
                    if(anchor)gNavigationDistance=(std::clamp)(ev::detail::Length(ev::detail::Sub(nav::Eye(gCamera),*anchor)),.2,10000.);
                    UpdateCameraView(hwnd);
                }
            }
            return 0;
        }break;
    case WM_RBUTTONDOWN:
        if(gWorkspace)SetFocus(hwnd);
        if(gEditingViewport&&GetFocus()==hwnd&&!gEditorImeComposing&&!gInput.AcceptsGameplay())gInput.Focus(true);
        if(gEditingViewport&&EditorAlt()){BeginEditorNavigation(hwnd,nav::Mode::Dolly,WM_RBUTTONUP,EditorPointer(lp));return 0;}
        if(gEditorNavigation)return 0;
        if(gEditingViewport&&gEditor&&(gEditor->Dragging()||gDeferredViewportPointer.Active()))return 0;
        if (!gToggleLook && !gLooking){gEditorFlyClock=false;BeginLook(hwnd);}
        return 0;
    case WM_RBUTTONUP:
        if(gEditorNavigation){if(gNavigationButton==WM_RBUTTONUP){MoveEditorNavigation(hwnd,EditorPointer(lp));EndEditorNavigation(hwnd,false);}return 0;}
        if(gEditingViewport&&EditorNavigationHeld())AdvanceEditorFly(hwnd,static_cast<DWORD>(GetMessageTime()));
        gEditorFlyKeys.fill(false);gEditorFlyClock=false;
        if (!gToggleLook) EndLook(hwnd);
        return 0;
    case WM_INPUT:
        if ((gLooking && !gLegacyMouse)||gEditorRelativeRaw) {
            RAWINPUT input{};
            UINT size = sizeof(input);
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &input, &size, sizeof(RAWINPUTHEADER)) == size &&
                input.header.dwType == RIM_TYPEMOUSE) {
                if(gEditorRelativeRaw){
                    if(input.data.mouse.usFlags&MOUSE_MOVE_ABSOLUTE){
                        // Absolute pointing devices use wrapped cursor samples.
                        gEditorRelativeRaw=false;POINT pos{};
                        if(GetCursorPos(&pos))gEditorCursorSample.Rebase({double(pos.x),double(pos.y)});
                    }else if(input.data.mouse.lLastX||input.data.mouse.lLastY){
                        gEditorRelativeSawRaw=true;
                        ApplyEditorRelativeDelta(hwnd,{double(input.data.mouse.lLastX),double(input.data.mouse.lLastY)});
                        WrapEditorCursor(hwnd);
                    }
                }else if(!(input.data.mouse.usFlags&MOUSE_MOVE_ABSOLUTE)&&(input.data.mouse.lLastX||input.data.mouse.lLastY)){
                    gCamera.LookRaw(input.data.mouse.lLastX,
                                    black::app::MouseY(static_cast<int>(input.data.mouse.lLastY),gEditingViewport&&gEditor?gEditor->Preferences().invertLookY:gInvertLookY),
                                    .003f*(gEditingViewport&&gEditor?gEditor->Preferences().lookGain:1.f));
                    UpdateCameraView(hwnd);WrapEditorCursor(hwnd);
                }
            }
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    case WM_MOUSEMOVE:
        if(gEditorRelativeKind!=EditorRelativeKind::None){SampleEditorRelativeCursor(hwnd);return 0;}
        if(gEditorNavigation){MoveEditorNavigation(hwnd,EditorPointer(lp));return 0;}
        if(gEditingViewport&&gEditor&&!gLooking){
            const ev::Pixel p{double(GET_X_LPARAM(lp))+.5,double(GET_Y_LPARAM(lp))+.5};
            if(gDeferredViewportPointer.Held())gDeferredViewportPointer.Motion(p);
            else if(gEditor->Dragging()){
                gEditor->ViewportMotion(p);
                if(!gEditor->Dragging()&&GetCapture()==hwnd)ReleaseCapture();
            }
            gEditor->UpdateViewportOverlay(ViewportFrame(hwnd),p);return 0;
        }
        if (gLooking && gLegacyMouse) {
            const POINT current{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            const float radiansPerPixel=.003f*(gEditingViewport&&gEditor?gEditor->Preferences().lookGain:1.f);
            const LONG rawY = current.y - gLastMouse.y;
            gCamera.LookRaw(current.x - gLastMouse.x, (gEditingViewport&&gEditor?gEditor->Preferences().invertLookY:gInvertLookY)?-rawY:rawY,radiansPerPixel);
            gLastMouse = current;
            UpdateCameraView(hwnd);
        }
        if(gLooking)WrapEditorCursor(hwnd);
        return 0;
    case WM_KILLFOCUS:
        if(gEditor&&(!gWorkspace||!wp||GetAncestor(reinterpret_cast<HWND>(wp),GA_ROOT)!=gWorkspace))gEditor->HideViewportOverlay();
        gEditorImeComposing=false;gInput.Focus(false);
        ResetInput(hwnd);
        return 0;
    case WM_CANCELMODE:
        ResetInput(hwnd);
        return 0;
    case WM_CAPTURECHANGED:
        EndEditorRelativePointer();
        if(gDeferredViewportPointer.Held())gDeferredViewportPointer.Cancel();
        if(gEditorNavigation)EndEditorNavigation(hwnd,true);
        if(gEditor&&gEditor->Dragging())gEditor->EndViewportDrag(true);
        if (gLooking) ResetInput(hwnd);
        return 0;
    case WM_MOVE:
        if(gEditor&&gEditingViewport)gEditor->UpdateViewportOverlay(ViewportFrame(hwnd));
        break;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        BeginPaint(hwnd, &paint);
        EndPaint(hwnd, &paint);
        gRenderDirty = true;
        return 0;
    }
    case WM_CLOSE:
        if(gEditingViewport&&gEditor&&!gEditor->ConfirmApplicationClose(hwnd))return 0;
        DestroyWindow(hwnd);return 0;
    case WM_DESTROY: ResetInput(hwnd); PostQuitMessage(0); return 0;
    default: break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
// The workspace owns chrome and a genuine child swapchain viewport. Neither
// inspector nor toolbar overlaps the render surface or changes its input origin.
// Compact native workspace chrome: menu/title, active scene tab, tools.
constexpr int kWorkspaceChromeHeight=62,kWorkspaceToolbarHeight=89,kWorkspaceStatusHeight=22,kWorkspaceViewHeaderHeight=26;
constexpr int kWorkspacePivot=40010,kWorkspaceGame=40011,kWorkspaceGrid=40012,kWorkspaceFocus=40013,kWorkspaceExpand=40014,kWorkspaceViewMenu=40015;
constexpr int kMenuFile=40020,kMenuEdit=40021,kMenuWindow=40022,kMenuTools=40023,kMenuHelp=40024;
constexpr int kChromeMin=40025,kChromeMax=40026,kChromeClose=40027,kSceneTab=40028;
constexpr int kPreferences=40200,kCloseWorkspace=40201,kMenuXray=40202,kMenuHelpControls=40203,kIconCredits=40204,kProjectAssetBrowser=40205,kProjectManager=40206,kCurrentProjectAssets=40207,kRecoveryNow=40208,kRecoveryManager=40209,kSaveSemanticProject=40210;
#ifdef BLACK_ENGINE_INTELLIGENCE_EDITOR
constexpr int kReviewIntelligenceTransform=40211,kGrantExternalIntelligence=40212,kReviewExternalIntelligence=40213,kCancelExternalIntelligence=40214;
bool gIntelligenceStdio=false;
#endif
struct ChromeTool{int id;const wchar_t* caption;int width;};
constexpr ChromeTool kMenus[]={{kMenuFile,L"&File",43},{kMenuEdit,L"&Edit",43},{kMenuWindow,L"&Window",66},
    {kMenuTools,L"&Tools",53},{kMenuHelp,L"&Help",49}};
constexpr ChromeTool kChromeControls[]={{kChromeMin,L"Minimize",46},{kChromeMax,L"Maximize or restore",46},{kChromeClose,L"Close",46}};
int gChromeHot=0,gChromePressed=0;

using WorkspaceIcon=black::app::editor_icons::Icon;
struct WorkspaceTool {int id;const wchar_t* caption;int width;WorkspaceIcon icon;};
constexpr WorkspaceTool kWorkspaceTools[]={
    {IDC_EDITOR_MODE_SELECT,L"Select (Q)",25,WorkspaceIcon::Select},
    {IDC_EDITOR_MODE_TRANSLATE,L"Move (W)",25,WorkspaceIcon::Move},
    {IDC_EDITOR_MODE_ROTATE,L"Rotate (E)",25,WorkspaceIcon::Rotate},
    {IDC_EDITOR_MODE_SCALE,L"Scale (R)",25,WorkspaceIcon::Scale},
    {IDC_EDITOR_MODE_SPACE,L"World / local / parent (X)",25,WorkspaceIcon::World},
    {kWorkspacePivot,L"Center / origin pivot (P)",25,WorkspaceIcon::Pivot},
    {kWorkspaceGrid,L"Construction grid (B)",25,WorkspaceIcon::Grid},
    {kWorkspaceGame,L"Game view (G)",25,WorkspaceIcon::Eye}};
HWND gWorkspaceTip=nullptr;
HFONT gWorkspaceFont=nullptr;
black::EditorViewportModeV1 gWorkspaceViewMode=black::EditorViewportModeV1::Rendered;
int WorkspacePx(int logical){const UINT dpi=gWorkspace?GetDpiForWindow(gWorkspace):96;return MulDiv(logical,dpi?dpi:96,96);}
HMENU BuildWorkspaceMenu(int menu){
    HMENU result=CreatePopupMenu();if(!result)return nullptr;
    auto item=[&](UINT id,const wchar_t* name,bool enabled=true){
        AppendMenuW(result,MF_STRING|(enabled?MF_ENABLED:MF_GRAYED),id,name);
    };
    auto separator=[&](){AppendMenuW(result,MF_SEPARATOR,0,nullptr);};
    if(menu==kMenuFile){
        item(IDC_EDITOR_SAVE,L"Save\tCtrl+S");item(IDC_EDITOR_SAVE_AS,L"Save As...\tCtrl+Shift+S");item(IDC_EDITOR_SAVE_PORTABLE,L"Save Portable Project As...");item(IDC_EDITOR_OPEN_DOCUMENT,L"Open scene...\tCtrl+O");
        item(kSaveSemanticProject,L"Save Semantic Project As (V8)...",gEditor&&gEditor->ProjectManifest());
        item(kRecoveryNow,L"Save Recovery Snapshot Now");item(kRecoveryManager,L"Recovery Snapshots...");
        separator();
        item(IDC_EDITOR_UNDO_ENTITY,L"Undo\tCtrl+Z",gEditor&&gEditor->HistoryAvailable(true));
        item(IDC_EDITOR_REDO_ENTITY,L"Redo\tCtrl+Y",gEditor&&gEditor->HistoryAvailable(false));
        separator();item(kCloseWorkspace,L"Close workspace");
    }else if(menu==kMenuEdit){
        item(IDC_EDITOR_UNDO_ENTITY,L"Undo\tCtrl+Z",gEditor&&gEditor->HistoryAvailable(true));
        item(IDC_EDITOR_REDO_ENTITY,L"Redo\tCtrl+Y",gEditor&&gEditor->HistoryAvailable(false));
        separator();item(kPreferences,L"Editor Preferences...\tCtrl+,");
    }else if(menu==kMenuWindow){
        item(black::app::SceneEditorDrawer::ContentButton,L"Content Drawer");
        item(black::app::SceneEditorDrawer::OutputButton,L"Output Log");
        separator();item(kWorkspaceExpand,L"Toggle immersive view\tF11");
    }else if(menu==kMenuTools){
        item(IDC_EDITOR_MODE_SELECT,L"Select\tQ");item(IDC_EDITOR_MODE_TRANSLATE,L"Move\tW");
        item(IDC_EDITOR_MODE_ROTATE,L"Rotate\tE");item(IDC_EDITOR_MODE_SCALE,L"Scale\tR");
        separator();item(kWorkspaceFocus,L"Focus selection\tF");
        item(kWorkspaceGrid,L"Construction grid\tB");item(kMenuXray,L"Toggle X-ray outline\tJ");
        separator();item(kProjectManager,L"Manage Project Scenes...");item(kCurrentProjectAssets,L"Browse Current Project Assets...");item(kProjectAssetBrowser,L"Browse Portable Project Assets...");
#ifdef BLACK_ENGINE_INTELLIGENCE_EDITOR
        separator();item(kReviewIntelligenceTransform,L"Black Intelligence: Review local +0.1 m X proposal...",gEditor&&gEditor->IntelligenceReviewAvailable());
        if(gIntelligenceStdio){
            item(kGrantExternalIntelligence,L"Black Intelligence: Share selected transform with local client...",gEditor&&gEditor->ExternalIntelligenceAvailable());
            item(kReviewExternalIntelligence,L"Black Intelligence: Review external proposal...",gEditor&&gEditor->ExternalIntelligenceActive());
            item(kCancelExternalIntelligence,L"Black Intelligence: Cancel local client grant",gEditor&&gEditor->ExternalIntelligenceActive());
        }
#endif
    }else if(menu==kMenuHelp){item(kMenuHelpControls,L"Editor controls");item(kIconCredits,L"Icon license notices");}
    return result;
}
void ShowWorkspaceMenu(HWND hwnd,int id){
    const auto menu=BuildWorkspaceMenu(id);if(!menu)return;
    RECT rect{};GetWindowRect(GetDlgItem(hwnd,id),&rect);
    const auto command=TrackPopupMenuEx(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_LEFTALIGN|TPM_RIGHTBUTTON,
        rect.left,rect.bottom,hwnd,nullptr);
    DestroyMenu(menu);
    if(command)SendMessageW(hwnd,WM_COMMAND,MAKEWPARAM(command,BN_CLICKED),0);
}
int CaptionId(WPARAM hit)noexcept{
    if(hit==HTMINBUTTON)return kChromeMin;
    if(hit==HTMAXBUTTON)return kChromeMax;
    if(hit==HTCLOSE)return kChromeClose;
    return 0;
}
LRESULT CaptionHit(HWND hwnd,POINT screen)noexcept{
    if(gWorkspaceImmersive)return HTCLIENT;
    for(const auto& item:kChromeControls){
        const auto button=GetDlgItem(hwnd,item.id);RECT r{};
        if(button&&GetWindowRect(button,&r)&&PtInRect(&r,screen))
            return item.id==kChromeMin?HTMINBUTTON:item.id==kChromeMax?HTMAXBUTTON:HTCLOSE;
    }
    return HTCLIENT;
}
void SetChromePointer(HWND hwnd,int hot,int pressed){
    if(hot==gChromeHot&&pressed==gChromePressed)return;
    const auto oldHot=gChromeHot,oldPressed=gChromePressed;
    gChromeHot=hot;gChromePressed=pressed;
    for(int id:{oldHot,oldPressed,hot,pressed})if(id)if(auto button=GetDlgItem(hwnd,id))InvalidateRect(button,nullptr,FALSE);
}
void DrawCaptionGlyph(HDC dc,RECT r,int id,COLORREF color){
    const int size=WorkspacePx(10),half=size/2,xc=(r.left+r.right)/2,yc=(r.top+r.bottom)/2;
    const auto pen=CreatePen(PS_SOLID,(std::max)(1,WorkspacePx(1)),color);
    const auto old=SelectObject(dc,pen);const auto brush=SelectObject(dc,GetStockObject(NULL_BRUSH));
    auto line=[&](int x,int y,int x2,int y2){MoveToEx(dc,x,y,nullptr);LineTo(dc,x2,y2);};
    if(id==kChromeMin)line(xc-half,yc,xc-half+size,yc);
    else if(id==kChromeClose){line(xc-half,yc-half,xc-half+size,yc-half+size);line(xc-half,yc-half+size,xc-half+size,yc-half);}
    else if(IsZoomed(gWorkspace)){
        const int offset=WorkspacePx(3),n=(std::max)(2,size-offset);
        const int x=xc-half,y=yc-half+offset;
        Rectangle(dc,x,y,x+n+1,y+n+1);
        line(x+offset,y-1,x+offset,y-offset);
        line(x+offset,y-offset,x+offset+n,y-offset);
        line(x+offset+n,y-offset,x+offset+n,y-offset+n);
        line(x+offset+n,y-offset+n,x+n+1,y-offset+n);
    }else Rectangle(dc,xc-half,yc-half,xc-half+size+1,yc-half+size+1);
    SelectObject(dc,brush);SelectObject(dc,old);DeleteObject(pen);
}
void DrawWorkspaceLogo(HDC dc){
    // Exact polygons from design/logos/black-engine-logo.svg, with the
    // white background removed and the cube ink inverted for dark chrome.
    constexpr POINT faces[3][4]={{{519,537},{808,370},{808,680},{519,846}},
        {{510,177},{780,329},{513,482},{243,330}},{{215,370},{486,525},{221,677},{215,680}}};
    const int size=WorkspacePx(38),left=WorkspacePx(10)+(WorkspacePx(38)-MulDiv(593,size,669))/2,top=WorkspacePx(10);
    const auto color=black::app::editor_theme::Dark()?RGB(232,234,240):GetSysColor(COLOR_BTNTEXT);
    HBRUSH ink=CreateSolidBrush(color);const auto brush=SelectObject(dc,ink);const auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
    for(const auto& face:faces){
        POINT polygon[4]{};
        for(unsigned i=0;i<4;++i)polygon[i]={left+MulDiv(face[i].x-215,size,669),top+MulDiv(face[i].y-177,size,669)};
        Polygon(dc,polygon,4);
    }
    SelectObject(dc,pen);SelectObject(dc,brush);DeleteObject(ink);
}
bool DrawWorkspaceChrome(const DRAWITEMSTRUCT& d){
    if(d.CtlType!=ODT_BUTTON)return false;
    const auto id=d.CtlID;
    if(id<kMenuFile||id>kSceneTab)return false;
    const bool dark=black::app::editor_theme::Dark();
    const bool caption=id>=kChromeMin&&id<=kChromeClose;
    const bool active=id==kSceneTab,pressed=(d.itemState&ODS_SELECTED)!=0||gChromePressed==int(id);
    const bool hot=gChromeHot==int(id)||(d.itemState&ODS_HOTLIGHT)!=0;
    if(caption){
        const COLORREF background=dark?(id==kChromeClose&&(hot||pressed)?(pressed?RGB(169,30,29):RGB(196,43,28)):
            pressed?RGB(62,65,70):hot?RGB(48,50,54):RGB(23,24,27)):
            GetSysColor(hot||pressed?COLOR_HIGHLIGHT:COLOR_BTNFACE);
        HBRUSH b=CreateSolidBrush(background);FillRect(d.hDC,&d.rcItem,b);DeleteObject(b);
        DrawCaptionGlyph(d.hDC,d.rcItem,int(id),dark?RGB(232,234,240):GetSysColor(hot||pressed?COLOR_HIGHLIGHTTEXT:COLOR_BTNTEXT));
        if(d.itemState&ODS_FOCUS){auto bounds=d.rcItem;InflateRect(&bounds,-2,-2);DrawFocusRect(d.hDC,&bounds);}
        return true;
    }
    COLORREF background=dark?(active?RGB(41,43,47):pressed?(id==kChromeClose?RGB(172,42,42):RGB(52,55,60)):RGB(23,24,27)):GetSysColor(COLOR_BTNFACE);
    HBRUSH b=CreateSolidBrush(background);FillRect(d.hDC,&d.rcItem,b);DeleteObject(b);
    if(active){RECT line=d.rcItem;line.top=line.bottom-WorkspacePx(2);HBRUSH accent=CreateSolidBrush(dark?RGB(38,118,184):GetSysColor(COLOR_HIGHLIGHT));FillRect(d.hDC,&line,accent);DeleteObject(accent);}
    wchar_t text[128]{};GetWindowTextW(d.hwndItem,text,128);
    SetBkMode(d.hDC,TRANSPARENT);SetTextColor(d.hDC,dark?RGB(223,225,230):GetSysColor(COLOR_BTNTEXT));
    auto bounds=d.rcItem;if(active)bounds.left+=WorkspacePx(12);
    const auto font=reinterpret_cast<HFONT>(SendMessageW(d.hwndItem,WM_GETFONT,0,0));
    const auto previous=font?SelectObject(d.hDC,font):nullptr;
    DrawTextW(d.hDC,text,-1,&bounds,DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|(active?DT_LEFT:DT_CENTER));
    if(previous)SelectObject(d.hDC,previous);
    if(d.itemState&ODS_FOCUS){InflateRect(&bounds,-2,-2);DrawFocusRect(d.hDC,&bounds);}
    return true;
}
bool DrawWorkspaceTools(const DRAWITEMSTRUCT& d){
    if(d.CtlType!=ODT_BUTTON)return false;
    using namespace black::app::editor_icons;
    if(d.CtlID==kWorkspaceFocus)return DrawButton(d,Icon::Focus);
    if(d.CtlID==kWorkspaceExpand)return DrawButton(d,Icon::Expand,gWorkspaceImmersive);
    for(const auto& item:kWorkspaceTools)if(d.CtlID==unsigned(item.id)){
        auto icon=item.icon;
        if(gEditor&&item.id==IDC_EDITOR_MODE_SPACE){
            const auto space=gEditor->CoordinateSpace();
            if(space==ev::GizmoSpace::Local)icon=Icon::Local;
            if(space==ev::GizmoSpace::Parent)icon=Icon::ParentSpace;
        }
        if(gEditor&&item.id==kWorkspacePivot&&!gEditor->CenterPivot())icon=Icon::Origin;
        const bool active=gEditor&&(gEditor->ToolActive(item.id)||(item.id==kWorkspaceGrid&&gEditor->GridEnabled())||
            (item.id==kWorkspaceGame&&gEditor->GameView()));
        return DrawButton(d,icon,active,nullptr,false,14);
    }
    return false;
}
std::wstring WorkspaceStatusText(){
    wchar_t text[1024]{};if(gWorkspaceStatus)GetWindowTextW(gWorkspaceStatus,text,1024);return text;
}
void OpenEditorPreferences(HWND hwnd);
const wchar_t* ViewModeLabel(black::EditorViewportModeV1 mode){
    using M=black::EditorViewportModeV1;
    return mode==M::VertexColor?L"Unlit colors":mode==M::Wireframe?L"Wireframe":L"Rendered";
}
void ShowViewportMenu(HWND hwnd){
    if(!gEditor||!gRenderer||gEditor->Dragging())return;
    using M=black::EditorViewportModeV1;
    HMENU menu=CreatePopupMenu();if(!menu)return;
    const auto add=[&](UINT id,const wchar_t* label,bool checked=false,bool enabled=true){
        AppendMenuW(menu,MF_STRING|(checked?MF_CHECKED:MF_UNCHECKED)|(enabled?MF_ENABLED:MF_GRAYED),id,label);
    };
    add(1,L"Rendered (materials and lighting)",gWorkspaceViewMode==M::Rendered);
    add(2,L"Unlit (raw vertex colors)",gWorkspaceViewMode==M::VertexColor);
    add(3,L"Wireframe (native polygon lines)",gWorkspaceViewMode==M::Wireframe,gRenderer->SupportsEditorWireframeV1());
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    add(4,L"Construction grid",gEditor->GridEnabled());
    add(5,L"Selection outline (H)",gEditor->OutlineEnabled());
    add(6,L"X-ray outline (J)",gEditor->OutlineXray());
    add(7,L"Game view / hide editor overlays (G)",gEditor->GameView());
    std::optional<std::vector<std::wstring>> tags;
    if(gEditor->ObjectTagsEnabled()){
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        add(8,L"Show all tagged objects",false,gEditor->AnyHiddenTags());
        tags=gEditor->TagNames();
        HMENU groups=CreatePopupMenu();
        if(groups){
            if(tags&&!tags->empty()){
                const auto escape=[](std::wstring text){for(std::size_t j=0;(j=text.find(L'&',j))!=std::wstring::npos;j+=2)text.insert(j,1,L'&');return text;};
                // Small scenes get a flat list. Larger tag catalogs get
                // alphabetic ranges, so no valid tag is silently unreachable.
                auto appendTags=[&](HMENU target,std::size_t begin,std::size_t end){
                    for(std::size_t i=begin;i<end;++i){const auto label=escape((*tags)[i]);
                        AppendMenuW(target,MF_STRING|(gEditor->TagHidden((*tags)[i])?MF_UNCHECKED:MF_CHECKED),100+UINT(i),label.c_str());}
                };
                if(tags->size()<=40)appendTags(groups,0,tags->size());
                else for(std::size_t start=0;start<tags->size();start+=40){
                    const auto end=(std::min)(start+40,tags->size());HMENU range=CreatePopupMenu();if(!range)break;
                    const auto label=escape((*tags)[start]+L" ... "+(*tags)[end-1]);
                    appendTags(range,start,end);if(!AppendMenuW(groups,MF_POPUP,reinterpret_cast<UINT_PTR>(range),label.c_str()))DestroyMenu(range);
                }
            }else AppendMenuW(groups,MF_GRAYED|MF_STRING,0,L"No authored tags");
            AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(groups),L"Tagged object visibility");
        }
    }else{
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        add(9,L"Enable object tags in Preferences...",false);
    }
    RECT anchor{};GetWindowRect(GetDlgItem(hwnd,kWorkspaceViewMenu),&anchor);
    const auto id=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTALIGN,anchor.right,anchor.bottom,0,hwnd,nullptr);DestroyMenu(menu);
    if(id>=1&&id<=3){
        const auto mode=id==1?M::Rendered:id==2?M::VertexColor:M::Wireframe;
        if(gEditor->SetViewportRenderMode(*gRenderer,mode)){
            gWorkspaceViewMode=mode;gRenderDirty=true;
            const auto title=std::wstring(ViewModeLabel(mode))+L"  \u25be";SetWindowTextW(GetDlgItem(hwnd,kWorkspaceViewMenu),title.c_str());
            InvalidateRect(GetDlgItem(hwnd,kWorkspaceViewMenu),nullptr,TRUE);
        }else MessageBoxW(hwnd,L"This viewport rendering mode is not available on the current rendering profile. The previous mode is unchanged.",L"Black Engine viewport",MB_OK|MB_ICONINFORMATION);
    }else if(id>=4&&id<=7)gEditor->ViewportKey(id==4?'B':id==5?'H':id==6?'J':'G',false);
    else if(id==8)(void)gEditor->ToggleTagGroup(*gRenderer,std::nullopt);
    else if(id==9){OpenEditorPreferences(gWorkspaceViewport);return;}
    else if(id>=100&&tags&&id-100<tags->size())(void)gEditor->ToggleTagGroup(*gRenderer,std::wstring_view((*tags)[id-100]));
    if(gWorkspaceViewport)SetFocus(gWorkspaceViewport);
}
void RefreshWorkspaceDrawer(bool force=false){
    if(gEditor&&gWorkspace)gWorkspaceDrawer.Refresh(*gEditor,gScene,gAppLogPath,WorkspaceStatusText(),force);
}
void ToggleWorkspaceImmersive(){
    if(!gWorkspace)return;gWorkspaceImmersive=!gWorkspaceImmersive;LayoutWorkspace();
    if(gWorkspaceViewport)SetFocus(gWorkspaceViewport);
}
void OpenEditorPreferences(HWND hwnd){
    if(!gEditor||gEditor->Dragging())return;
    if(hwnd)ResetInput(hwnd);
    if(gEditor->ShowPreferences(gEditorCameraSpeed)){gEditorCameraSpeed=gEditor->Preferences().flySpeed;if(gWorkspace)InvalidateRect(gWorkspace,nullptr,FALSE);}
    if(hwnd)SetFocus(hwnd);
}
bool EditorWorkspaceShortcut(const MSG& msg){
    if(!gEditingViewport||!gEditor||!gWorkspace||!msg.hwnd||msg.message!=WM_KEYDOWN||
       (msg.lParam&(1LL<<30))||GetAncestor(msg.hwnd,GA_ROOT)!=gWorkspace)return false;
    if(!(GetKeyState(VK_CONTROL)&0x8000)||(msg.wParam!='Z'&&msg.wParam!='Y'&&msg.wParam!='S'&&msg.wParam!='O'&&msg.wParam!=VK_OEM_COMMA))return false;
    const HWND focus=msg.hwnd;wchar_t type[48]{};
    if(focus&&GetClassNameW(focus,type,48)>0&&
       (lstrcmpiW(type,L"Edit")==0||_wcsnicmp(type,L"RichEdit",8)==0))return false;
    if(gEditorImeComposing)return false;
    if(msg.wParam==VK_OEM_COMMA){OpenEditorPreferences(gWorkspaceViewport);return true;}
    if(gLooking&&gWorkspaceViewport){gEditorFlyKeys.fill(false);gEditorFlyClock=false;EndLook(gWorkspaceViewport);}
    const auto key=msg.wParam=='Z'&&(GetKeyState(VK_SHIFT)&0x8000)?WPARAM('Y'):msg.wParam;
    gEditor->ViewportKey(key,true);return true;
}
void SyncWorkspaceToolbar(){
    if(!gWorkspace||!gEditor||!gEditor->Handle())return;
    for(const auto& item:kWorkspaceTools){
        HWND button=GetDlgItem(gWorkspace,item.id),internal=GetDlgItem(gEditor->Handle(),item.id);
        const bool enabled=item.id==kWorkspacePivot||item.id==kWorkspaceGame||item.id==kWorkspaceGrid||IsWindowEnabled(internal);
        EnableWindow(button,enabled);
        if(item.id==kWorkspacePivot)SetWindowTextW(button,gEditor->CenterPivot()?L"P Center":L"P Origin");
        if(item.id==IDC_EDITOR_MODE_SPACE){wchar_t label[32]{};GetWindowTextW(internal,label,32);SetWindowTextW(button,label);}
        InvalidateRect(button,nullptr,FALSE);
    }
    RefreshWorkspaceDrawer();
}
void RefreshWorkspaceFonts(HWND hwnd,UINT dpi){
    if(!dpi)dpi=96;
    const auto fresh=CreateFontW(-MulDiv(12,dpi,96),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_SWISS,L"Segoe UI");
    if(!fresh)return;
    const auto assign=[&](HWND h){if(h)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(fresh),TRUE);};
    for(const auto& item:kWorkspaceTools)assign(GetDlgItem(hwnd,item.id));
    for(const auto& item:kMenus)assign(GetDlgItem(hwnd,item.id));
    for(const auto& item:kChromeControls)assign(GetDlgItem(hwnd,item.id));
    for(int id:{kSceneTab,kWorkspaceFocus,kWorkspaceExpand,kWorkspaceViewMenu})assign(GetDlgItem(hwnd,id));
    assign(gWorkspaceStatus);assign(gWorkspaceViewLabel);
    gWorkspaceDrawer.SetDpiFont(fresh,dpi);
    if(gWorkspaceFont)DeleteObject(gWorkspaceFont);gWorkspaceFont=fresh;
}
void LayoutWorkspace(){
    if(!gWorkspace||IsIconic(gWorkspace))return;
    RECT rc{};GetClientRect(gWorkspace,&rc);
    const int width=rc.right,height=rc.bottom,top=WorkspacePx(kWorkspaceToolbarHeight),bottom=WorkspacePx(kWorkspaceStatusHeight),head=WorkspacePx(kWorkspaceViewHeaderHeight);
    const int gap=WorkspacePx(3),pad=WorkspacePx(8);
    const int preferred=gEditor&&gEditor->Docked()&&gEditor->DockWidth()>18?gEditor->DockWidth():WorkspacePx(430);
    const int right=(std::min)(preferred,(std::max)(WorkspacePx(200),width-WorkspacePx(280)));
    const int viewportWidth=(std::max)(1,width-right-3*gap),panelHeight=(std::max)(1,height-top-bottom-2*gap);
    const int drawerHeight=gWorkspaceDrawer.Height((std::max)(1,panelHeight-head));
    const int viewportHeight=(std::max)(1,panelHeight-head-drawerHeight);
    auto show=[&](HWND h,bool yes){if(h&&bool(GetWindowLongPtrW(h,GWL_STYLE)&WS_VISIBLE)!=yes)ShowWindow(h,yes?SW_SHOWNA:SW_HIDE);};
    for(const auto& item:kWorkspaceTools)show(GetDlgItem(gWorkspace,item.id),!gWorkspaceImmersive);
    for(const auto& item:kMenus)show(GetDlgItem(gWorkspace,item.id),!gWorkspaceImmersive);
    for(const auto& item:kChromeControls)show(GetDlgItem(gWorkspace,item.id),!gWorkspaceImmersive);
    show(GetDlgItem(gWorkspace,kSceneTab),!gWorkspaceImmersive);
    for(HWND h:{gWorkspaceStatus,gWorkspaceViewLabel,GetDlgItem(gWorkspace,kWorkspaceFocus),GetDlgItem(gWorkspace,kWorkspaceExpand),GetDlgItem(gWorkspace,kWorkspaceViewMenu)})show(h,!gWorkspaceImmersive);
    if(gEditor&&gEditor->Docked()&&IsWindowVisible(gWorkspace))show(gEditor->Handle(),!gWorkspaceImmersive);
    if(gWorkspaceImmersive){
        gWorkspaceDrawer.Layout(gap,0,viewportWidth,0,height,bottom,true);
        if(gWorkspaceViewport)MoveWindow(gWorkspaceViewport,0,0,width,height,TRUE);
        InvalidateRect(gWorkspace,nullptr,FALSE);return;
    }
    int menuX=WorkspacePx(58);
    for(const auto& item:kMenus){
        const int w=WorkspacePx(item.width);
        MoveWindow(GetDlgItem(gWorkspace,item.id),menuX,0,w,WorkspacePx(28),TRUE);menuX+=w;
    }
    int controlsX=width-WorkspacePx(138);
    for(const auto& item:kChromeControls){
        const int w=WorkspacePx(item.width);
        MoveWindow(GetDlgItem(gWorkspace,item.id),controlsX,0,w,WorkspacePx(32),TRUE);controlsX+=w;
    }
    SetWindowTextW(GetDlgItem(gWorkspace,kChromeMax),IsZoomed(gWorkspace)?L"Restore":L"Maximize");
    MoveWindow(GetDlgItem(gWorkspace,kSceneTab),WorkspacePx(58),WorkspacePx(31),WorkspacePx(204),WorkspacePx(31),TRUE);
    int left=pad;
    for(const auto& item:kWorkspaceTools){
        const int w=WorkspacePx(item.width);
        SetWindowPos(GetDlgItem(gWorkspace,item.id),nullptr,left,WorkspacePx(kWorkspaceChromeHeight+2),w,WorkspacePx(22),SWP_NOZORDER|SWP_NOACTIVATE);
        left+=w+WorkspacePx(2);
        if(item.id==IDC_EDITOR_MODE_SCALE||item.id==kWorkspacePivot)left+=WorkspacePx(5);
    }
    if(gWorkspaceViewLabel)MoveWindow(gWorkspaceViewLabel,pad,top+WorkspacePx(5),WorkspacePx(220),head-WorkspacePx(5),TRUE);
    const int focusX=(std::max)(pad,viewportWidth-WorkspacePx(60));
    MoveWindow(GetDlgItem(gWorkspace,kWorkspaceViewMenu),(std::max)(pad,focusX-WorkspacePx(120)),top+WorkspacePx(2),WorkspacePx(116),head-WorkspacePx(4),TRUE);
    MoveWindow(GetDlgItem(gWorkspace,kWorkspaceFocus),focusX,top+WorkspacePx(2),WorkspacePx(26),head-WorkspacePx(4),TRUE);
    MoveWindow(GetDlgItem(gWorkspace,kWorkspaceExpand),focusX+WorkspacePx(28),top+WorkspacePx(2),WorkspacePx(26),head-WorkspacePx(4),TRUE);
    if(gWorkspaceViewport)MoveWindow(gWorkspaceViewport,gap,top+gap+head,viewportWidth,viewportHeight,TRUE);
    if(gEditor&&gEditor->Docked())gEditor->LayoutDock(viewportWidth+2*gap,top+gap,right,panelHeight);
    gWorkspaceDrawer.Layout(gap,top+gap+head+viewportHeight,viewportWidth,drawerHeight,height,bottom,false);
    const int statusX=gWorkspaceDrawer.StatusX();
    if(gWorkspaceStatus)MoveWindow(gWorkspaceStatus,statusX,height-bottom+WorkspacePx(3),(std::max)(1,width-statusX-pad),bottom-WorkspacePx(3),TRUE);
    InvalidateRect(gWorkspace,nullptr,FALSE);
}
LRESULT CALLBACK WorkspaceProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    using namespace black::app;
    switch(msg){
    case WM_CREATE:{
        gWorkspace=hwnd;gWorkspaceTip=editor_icons::CreateTip(hwnd);
        const auto font=static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
        for(const auto& tool:kWorkspaceTools){
            const auto child=CreateWindowExW(0,L"BUTTON",tool.caption,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,
                0,0,1,1,hwnd,reinterpret_cast<HMENU>(static_cast<INT_PTR>(tool.id)),GetModuleHandleW(nullptr),nullptr);
            if(!child)return -1;
            SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);
            EnableWindow(child,FALSE);
            editor_icons::AddTip(gWorkspaceTip,hwnd,child,tool.caption);
            AnnotateEditorAutomation(child,tool.caption,ROLE_SYSTEM_PUSHBUTTON);
        }
        auto viewButton=[&](int id,const wchar_t* caption){
            const auto h=CreateWindowExW(0,L"BUTTON",caption,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,0,0,1,1,hwnd,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
            if(h)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);return h;
        };
        for(const auto& item:kMenus)if(!viewButton(item.id,item.caption))return -1;
        for(const auto& item:kChromeControls)if(!viewButton(item.id,item.caption))return -1;
        const auto tab=viewButton(kSceneTab,gProjectHorizonDemo?L"Project Horizon  /  Mountain Base":L"Scene Editor");
        if(!tab)return -1;
        AnnotateEditorAutomation(GetDlgItem(hwnd,kChromeMin),L"Minimize workspace",ROLE_SYSTEM_PUSHBUTTON);
        AnnotateEditorAutomation(GetDlgItem(hwnd,kChromeMax),L"Maximize or restore workspace",ROLE_SYSTEM_PUSHBUTTON);
        AnnotateEditorAutomation(GetDlgItem(hwnd,kChromeClose),L"Close workspace",ROLE_SYSTEM_PUSHBUTTON);
        if(!viewButton(kWorkspaceFocus,L"Focus selection (F)")||!viewButton(kWorkspaceExpand,L"Immersive view (F11)")||!viewButton(kWorkspaceViewMenu,L"Rendered  \u25be")||!gWorkspaceDrawer.Create(hwnd))return -1;
        editor_icons::AddTip(gWorkspaceTip,hwnd,GetDlgItem(hwnd,kWorkspaceViewMenu),L"Viewport rendering and object group visibility");
        AnnotateEditorAutomation(GetDlgItem(hwnd,kWorkspaceViewMenu),L"Viewport rendering and object group visibility",ROLE_SYSTEM_PUSHBUTTON);
        editor_icons::AddTip(gWorkspaceTip,hwnd,GetDlgItem(hwnd,kWorkspaceFocus),L"Focus selection (F)");
        editor_icons::AddTip(gWorkspaceTip,hwnd,GetDlgItem(hwnd,kWorkspaceExpand),L"Immersive view (F11)");
        gWorkspaceViewLabel=CreateWindowExW(0,L"STATIC",L"Perspective",WS_CHILD|WS_VISIBLE|SS_LEFTNOWORDWRAP,
            0,0,1,1,hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(gWorkspaceViewLabel)SendMessageW(gWorkspaceViewLabel,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);
        gWorkspaceStatus=CreateWindowExW(0,L"STATIC",L"Black Engine  |  Loading workspace...",WS_CHILD|WS_VISIBLE|SS_LEFTNOWORDWRAP|SS_ENDELLIPSIS,
            0,0,1,1,hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
        SendMessageW(gWorkspaceStatus,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);
        RefreshWorkspaceFonts(hwnd,GetDpiForWindow(hwnd));
        editor_theme::DarkCaption(hwnd);
        return 0;}
    case WM_NCCALCSIZE:
        if(wp){
            auto* p=reinterpret_cast<NCCALCSIZE_PARAMS*>(lp);
            if(IsZoomed(hwnd)){
                MONITORINFO m{sizeof(m)};
                if(GetMonitorInfoW(MonitorFromRect(&p->rgrc[0],MONITOR_DEFAULTTONEAREST),&m))p->rgrc[0]=m.rcWork;
            }
        }
        return 0;
    case WM_NCHITTEST:{
        const POINT screen{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        RECT window{};GetWindowRect(hwnd,&window);
        if(!IsZoomed(hwnd)){
            const int border=WorkspacePx(6);
            const bool l=screen.x<window.left+border,r=screen.x>=window.right-border,
                       t=screen.y<window.top+border,b=screen.y>=window.bottom-border;
            if(t&&l)return HTTOPLEFT;if(t&&r)return HTTOPRIGHT;
            if(b&&l)return HTBOTTOMLEFT;if(b&&r)return HTBOTTOMRIGHT;
            if(l)return HTLEFT;if(r)return HTRIGHT;if(t)return HTTOP;if(b)return HTBOTTOM;
        }
        // Real non-client button hit codes keep Windows caption behavior
        // (including the Win11 maximize snap-layout hit target).
        const auto caption=CaptionHit(hwnd,screen);if(caption!=HTCLIENT)return caption;
        POINT client=screen;ScreenToClient(hwnd,&client);
        if(!gWorkspaceImmersive&&client.y>=0&&client.y<WorkspacePx(kWorkspaceChromeHeight)){
            const auto child=ChildWindowFromPointEx(hwnd,client,CWP_SKIPINVISIBLE|CWP_SKIPDISABLED);
            if(!child||child==hwnd)return HTCAPTION;
        }
        return HTCLIENT;}
    case WM_NCMOUSEMOVE:
        SetChromePointer(hwnd,CaptionId(wp),gChromePressed);
        if(CaptionId(wp)){TRACKMOUSEEVENT track{sizeof(track),TME_NONCLIENT|TME_LEAVE,hwnd,0};TrackMouseEvent(&track);}
        break; // DefWindowProc receives standard non-client hover notifications
    case WM_NCMOUSELEAVE:SetChromePointer(hwnd,0,0);break;
    case WM_NCLBUTTONDOWN:
        if(const auto id=CaptionId(wp)){
            SetChromePointer(hwnd,id,id);
            const auto result=DefWindowProcW(hwnd,msg,wp,lp);
            if(IsWindow(hwnd))SetChromePointer(hwnd,gChromeHot,0);
            return result;
        }
        break;
    case WM_NCLBUTTONUP:SetChromePointer(hwnd,CaptionId(wp),0);break;
    case WM_DPICHANGED:{
        if(!lp)return 0;
        const UINT dpi=HIWORD(wp)?HIWORD(wp):GetDpiForWindow(hwnd);
        if(gWorkspaceViewport)ResetInput(gWorkspaceViewport);
        if(gEditor){gEditor->InvalidatePresentedFrame();gEditor->SetDockDpi(dpi);}
        RefreshWorkspaceFonts(hwnd,dpi);
        const auto& r=*reinterpret_cast<const RECT*>(lp);
        // Suggested bounds are physical pixels; WM_SIZE resizes the native
        // viewport/swapchain via the existing resize path.
        SetWindowPos(hwnd,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);
        LayoutWorkspace();gRenderDirty=true;return 0;}
    case WM_SIZE:
        if(wp==SIZE_MINIMIZED){gMinimized=true;if(gWorkspaceViewport)ResetInput(gWorkspaceViewport);if(gEditor)gEditor->HideViewportOverlay();}
        else{gMinimized=false;LayoutWorkspace();}
        return 0;
    case WM_MOVE:
        if(gEditor&&gWorkspaceViewport&&gEditingViewport)gEditor->UpdateViewportOverlay(ViewportFrame(gWorkspaceViewport));
        return 0;
    case WM_GETMINMAXINFO:{
        auto* info=reinterpret_cast<MINMAXINFO*>(lp);
        const UINT dpi=GetDpiForWindow(hwnd);info->ptMinTrackSize={MulDiv(960,dpi?dpi:96,96),MulDiv(640,dpi?dpi:96,96)};
        return 0;}
    case WM_ACTIVATE:
        if(LOWORD(wp)==WA_INACTIVE)SetChromePointer(hwnd,0,0);
        if(LOWORD(wp)==WA_INACTIVE&&gWorkspaceViewport){ResetInput(gWorkspaceViewport);if(gEditor)gEditor->HideViewportOverlay();}
        else if(gWorkspaceViewport&&gEditingViewport){
            if(GetFocus()==gWorkspaceViewport&&!gEditorImeComposing)gInput.Focus(true);
            gRenderDirty=true;InvalidateRect(gWorkspaceViewport,nullptr,FALSE);
        }
        break;
    case WM_SETFOCUS:if(gWorkspaceViewport)SetFocus(gWorkspaceViewport);return 0;
    case WM_APP+100:SyncWorkspaceToolbar();return 0;
    case WM_TIMER:if(wp==401){RefreshWorkspaceDrawer();return 0;}break;
    case WM_MEASUREITEM:
        if(lp&&wp==SceneEditorDrawer::AssetList){auto* m=reinterpret_cast<MEASUREITEMSTRUCT*>(lp);m->itemHeight=WorkspacePx(94);m->itemWidth=WorkspacePx(144);return TRUE;}break;
    case WM_COMMAND:
        if(gEditor&&LOWORD(wp)>=SceneEditorDrawer::ContentButton&&LOWORD(wp)<=SceneEditorDrawer::OutputText){
            const auto action=gWorkspaceDrawer.Command(LOWORD(wp),HIWORD(wp),*gEditor,gScene,gAppLogPath,WorkspaceStatusText());
            if(action==SceneEditorDrawer::Action::Relayout){
                LayoutWorkspace();
                if(gWorkspaceDrawer.Current()==SceneEditorDrawer::Page::Closed)SetFocus(gWorkspaceViewport);
                else SetFocus(gWorkspaceDrawer.SearchControl());
            }else if(action==SceneEditorDrawer::Action::Focus){FocusEditorSelection(gWorkspaceViewport);SetFocus(gWorkspaceViewport);}
            return 0;
        }
        if(HIWORD(wp)==BN_CLICKED){
            const auto command=LOWORD(wp);
            if(command>=kMenuFile&&command<=kMenuHelp){ShowWorkspaceMenu(hwnd,command);return 0;}
            if(command==kChromeMin){SendMessageW(hwnd,WM_SYSCOMMAND,SC_MINIMIZE,0);return 0;}
            if(command==kChromeMax){SendMessageW(hwnd,WM_SYSCOMMAND,IsZoomed(hwnd)?SC_RESTORE:SC_MAXIMIZE,0);return 0;}
            if(command==kChromeClose||command==kCloseWorkspace){SendMessageW(hwnd,WM_CLOSE,0,0);return 0;}
            if(command==kSceneTab){if(gWorkspaceViewport)SetFocus(gWorkspaceViewport);return 0;}
            if(command==kPreferences){OpenEditorPreferences(gWorkspaceViewport);return 0;}
            if(command==kSaveSemanticProject){if(gEditor&&!gEditor->Dragging())gEditor->SaveSemanticProjectAs();return 0;}
#ifdef BLACK_ENGINE_INTELLIGENCE_EDITOR
            if(command==kReviewIntelligenceTransform){if(gEditor)gEditor->ReviewLocalIntelligenceTransform();return 0;}
            if(command==kGrantExternalIntelligence){if(gEditor&&gIntelligenceStdio)gEditor->BeginExternalIntelligence(GetStdHandle(STD_INPUT_HANDLE),GetStdHandle(STD_OUTPUT_HANDLE));return 0;}
            if(command==kReviewExternalIntelligence){if(gEditor&&gIntelligenceStdio)gEditor->ReviewExternalIntelligence();return 0;}
            if(command==kCancelExternalIntelligence){if(gEditor&&gIntelligenceStdio)gEditor->CancelExternalIntelligence();return 0;}
#endif
            if(command==kRecoveryNow){if(gEditor&&!gEditor->Dragging())gEditor->QueueRecoverySnapshot();return 0;}
            if(command==kRecoveryManager){if(gEditor&&!gEditor->Dragging())black::app::OpenRecoveryManager(hwnd,*gEditor);return 0;}
            if(command==kProjectManager){if(gEditor&&!gEditor->Dragging())black::app::OpenProjectManager(hwnd,*gEditor);return 0;}
            if(command==kProjectAssetBrowser||command==kCurrentProjectAssets){
                if(!gEditor||gEditor->Dragging())return 0;
                auto makeAction=[]()->black::app::ProjectAssetBrowser::ImportAction{
                    auto observed=gEditor->ObserveCommand();
                    return [observed](const auto& mesh,std::wstring_view label) mutable {
                    if(!gEditor||!gEditor->AcceptCommand(observed)||!mesh||mesh->vertices.empty())return false;
                    // Place the actual geometry's center in front of the camera,
                    // including meshes authored with a far-away local origin.
                    std::array<double,3> lo{},hi{};for(int a=0;a<3;++a)lo[a]=hi[a]=mesh->vertices.front().position[a];
                    for(const auto& v:mesh->vertices)for(int a=0;a<3;++a){lo[a]=(std::min)(lo[a],double(v.position[a]));hi[a]=(std::max)(hi[a],double(v.position[a]));}
                    const double extent=(std::max)({hi[0]-lo[0],hi[1]-lo[1],hi[2]-lo[2]});
                    const double distance=(std::max)(4.0,extent*2.0);
                    const auto f=gCamera.Forward();auto world=black::math::Identity();
                    const std::array<double,3> eye{gCamera.position.x,gCamera.position.y,gCamera.position.z},forward{f.x,f.y,f.z};
                    for(int a=0;a<3;++a)world.at(3,a)=static_cast<float>(eye[a]+distance*forward[a]-(lo[a]+hi[a])*.5);
                    return gEditor->ImportObservedPortableAsset(observed,mesh,label,world);
                    };
                };
                if(command==kCurrentProjectAssets){
                    auto snapshot=gEditor->AssetProjectSnapshot();
                    if(snapshot)black::app::OpenCurrentProjectAssetBrowser(hwnd,std::move(*snapshot),gEditor->ActiveSceneId(),makeAction());
                    else MessageBoxW(hwnd,L"Current snapshot unavailable; check project size and unsupported content.",L"Black Engine",MB_OK|MB_ICONWARNING);
                }else black::app::OpenProjectAssetBrowser(hwnd,makeAction());
                return 0;
            }
            if(command==kWorkspaceViewMenu){ShowViewportMenu(hwnd);return 0;}
            if(command==kMenuXray&&gEditor){gEditor->ViewportKey('J',false);return 0;}
            if(command==kIconCredits){
                const auto module=GetModuleHandleW(nullptr);const auto resource=FindResourceW(module,MAKEINTRESOURCEW(4),RT_RCDATA);
                if(resource){const auto data=LoadResource(module,resource);const auto size=SizeofResource(module,resource);
                    const auto* bytes=static_cast<const char*>(LockResource(data));
                    if(bytes&&size&&size<20000){const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes,int(size),nullptr,0);
                        if(count>0){std::wstring notice(std::size_t(count),L'\0');MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes,int(size),notice.data(),count);
                            MessageBoxW(hwnd,notice.c_str(),L"Lucide and Feather icon license notices",MB_OK|MB_ICONINFORMATION);}}
                }
                return 0;
            }
            if(command==kMenuHelpControls){
                MessageBoxW(hwnd,L"Q/W/E/R: Select, Move, Rotate, Scale. Shift + gizmo: fine adjustments. S: snapping. RMB + WASD/QE: fly. Arrow keys: move. Ctrl+,: Preferences. H/J: selection outline / X-ray. F11: immersive view.",
                    L"Black Engine editor controls",MB_OK|MB_ICONINFORMATION);return 0;
            }
        }
        if(gEditor&&gEditor->Handle()&&HIWORD(wp)==BN_CLICKED){
            if(LOWORD(wp)==kWorkspaceFocus){FocusEditorSelection(gWorkspaceViewport);SetFocus(gWorkspaceViewport);return 0;}
            if(LOWORD(wp)==kWorkspaceExpand){ToggleWorkspaceImmersive();return 0;}
            if(LOWORD(wp)==IDC_EDITOR_UNDO_ENTITY||LOWORD(wp)==IDC_EDITOR_REDO_ENTITY){
                gEditor->ViewportKey(LOWORD(wp)==IDC_EDITOR_UNDO_ENTITY?'Z':'Y',true);
                SyncWorkspaceToolbar();if(gWorkspaceViewport)SetFocus(gWorkspaceViewport);return 0;
            }
            if(LOWORD(wp)==IDC_EDITOR_SAVE||LOWORD(wp)==IDC_EDITOR_SAVE_AS||LOWORD(wp)==IDC_EDITOR_SAVE_PORTABLE||LOWORD(wp)==IDC_EDITOR_OPEN_DOCUMENT){
                SendMessageW(gEditor->Handle(),WM_COMMAND,MAKEWPARAM(LOWORD(wp),BN_CLICKED),0);
                SyncWorkspaceToolbar();if(gWorkspaceViewport)SetFocus(gWorkspaceViewport);return 0;
            }
            for(const auto& tool:kWorkspaceTools)if(tool.id==LOWORD(wp)){
                if(tool.id==kWorkspacePivot||tool.id==kWorkspaceGame||tool.id==kWorkspaceGrid)gEditor->ViewportKey(tool.id==kWorkspacePivot?'P':tool.id==kWorkspaceGrid?'B':'G',false);
                else if(tool.id==IDC_EDITOR_UNDO_ENTITY||tool.id==IDC_EDITOR_REDO_ENTITY)
                    gEditor->ViewportKey(tool.id==IDC_EDITOR_UNDO_ENTITY?'Z':'Y',true);
                else SendMessageW(gEditor->Handle(),WM_COMMAND,MAKEWPARAM(tool.id,BN_CLICKED),0);
                SyncWorkspaceToolbar();if(gWorkspaceViewport)SetFocus(gWorkspaceViewport);return 0;
            }
        }
        break;
    case WM_DRAWITEM:
        if(lp&&DrawWorkspaceChrome(*reinterpret_cast<DRAWITEMSTRUCT*>(lp)))return TRUE;
        if(lp&&DrawWorkspaceTools(*reinterpret_cast<DRAWITEMSTRUCT*>(lp)))return TRUE;
        if(lp&&gWorkspaceDrawer.Draw(*reinterpret_cast<DRAWITEMSTRUCT*>(lp),gEditor))return TRUE;
        if(lp&&editor_theme::Draw(*reinterpret_cast<DRAWITEMSTRUCT*>(lp),gEditor&&(gEditor->ToolActive(static_cast<int>(wp))||(wp==kWorkspaceGame&&gEditor->GameView())||(wp==kWorkspaceGrid&&gEditor->GridEnabled()))))return TRUE;
        break;
    case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:
        if(auto brush=editor_theme::Color(msg,reinterpret_cast<HDC>(wp),reinterpret_cast<HWND>(lp)))return brush;
        break;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT paint{};HDC dc=BeginPaint(hwnd,&paint);RECT rc{};GetClientRect(hwnd,&rc);
        FillRect(dc,&rc,editor_theme::Background());
        if(!gWorkspaceImmersive){
            RECT chrome{0,0,rc.right,WorkspacePx(kWorkspaceChromeHeight)};
            RECT toolbar{0,chrome.bottom,rc.right,WorkspacePx(kWorkspaceToolbarHeight)};
            if(editor_theme::Dark()){
                HBRUSH bg=CreateSolidBrush(RGB(23,24,27));FillRect(dc,&chrome,bg);DeleteObject(bg);
                // Optional art is restricted to unused titlebar space; menus, tab, logo and captions stay untouched.
                if(gEditor&&gEditor->Preferences().chromeArt){RECT art{WorkspacePx(340),0,rc.right-WorkspacePx(142),chrome.bottom};editor_art::Paint(dc,art,gEditor->Preferences().chromeArt);}
                HBRUSH tools=CreateSolidBrush(RGB(37,39,43));FillRect(dc,&toolbar,tools);DeleteObject(tools);
            }
            DrawWorkspaceLogo(dc);
            if(editor_theme::Dark()){
                RECT footer{0,rc.bottom-WorkspacePx(kWorkspaceStatusHeight),rc.right,rc.bottom};
                HBRUSH bg=CreateSolidBrush(RGB(27,29,33));FillRect(dc,&footer,bg);DeleteObject(bg);
                footer.bottom=footer.top+1;FillRect(dc,&footer,editor_theme::Resources().lineBrush);
            }
        }
        EndPaint(hwnd,&paint);return 0;}
    case WM_CLOSE:
        if(gEditor&&!gEditor->ConfirmApplicationClose(hwnd))return 0;
        DestroyWindow(hwnd);return 0;
    case WM_DESTROY:KillTimer(hwnd,401);if(IsWindow(gWorkspaceTip))DestroyWindow(gWorkspaceTip);gWorkspaceTip=nullptr;gWorkspace=nullptr;gWorkspaceViewport=nullptr;gWorkspaceStatus=nullptr;gWorkspaceViewLabel=nullptr;PostQuitMessage(0);return 0;
    case WM_NCDESTROY:if(gWorkspaceFont){DeleteObject(gWorkspaceFont);gWorkspaceFont=nullptr;}break;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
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
// Native probes own and remove only the temporary document they created.
struct EditorProbeDocument {
    std::filesystem::path path;
    bool owned=false;
    EditorProbeDocument(){
        GUID id{};wchar_t text[40]{};std::error_code ec;
        auto temp=std::filesystem::temp_directory_path(ec);
        if(!ec&&SUCCEEDED(CoCreateGuid(&id))&&StringFromGUID2(id,text,40))path=temp/(std::wstring(L"BlackEngine-test-")+text+L".bescene");
    }
    ~EditorProbeDocument(){if(owned)DeleteFileW(path.c_str());}
};
static int VerifyEditorControls(HINSTANCE instance,std::ostream& log) {
    using namespace black;
    if(!AreDpiAwarenessContextsEqual(GetThreadDpiAwarenessContext(),DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)){
        log<<"EDITOR_DPI_PROBE fail: process is not PerMonitorV2\n"<<std::flush;return 171;
    }
#ifdef BLACK_ENGINE_INTELLIGENCE_EDITOR
    {
        using namespace intelligence;
        Scene actual;EntityHandle a,b;
        if(!MakeEditorFixture(actual,a,b))return 180;
        bool dirty=false;app::SceneEditorWindow native(instance,nullptr,actual,dirty);
        if(!native.Open(false))return 180;
        native.Select(0);const auto panel=native.Handle();dirty=false; // Selection alone requests a redraw.
        auto target=math::Identity();target.at(3,0)=.1f;
        auto create=[&](SessionV1& session,std::uint64_t& id,ProposalTicketV1& ticket){
            return session.Open(actual,{true,true},id)==ErrorV1::ok&&
                session.ProposeTransform({kProtocolV1,id,1},actual,{actual.IdentityV1(),actual.Revision(),a,target},ticket)==ErrorV1::ok;
        };
        std::uint64_t id=0;ProposalTicketV1 ticket;
        SessionV1 decline;const auto revision=actual.Revision();
        bool presented=false;
        const bool created=create(decline,id,ticket);
        const bool declinedApplied=created&&native.ReviewIntelligenceTransformWith(decline,ticket,[&](const std::wstring& text){
                presented=text.find(L"Exact world matrix")!=std::wstring::npos&&text.find(L"Undo history")!=std::wstring::npos;
                return IDNO;
            });
        if(!created||declinedApplied||!presented||actual.Revision()!=revision||native.HasUnsavedEdits()||native.HistoryAvailable(true)){
            log<<"EDITOR_INTELLIGENCE_UI_PROBE decline failure created="<<created<<" applied="<<declinedApplied
               <<" presented="<<presented<<" revision="<<actual.Revision()<<"/"<<revision
               <<" dirty="<<dirty<<" unsaved="<<native.HasUnsavedEdits()<<" undo="<<native.HistoryAvailable(true)<<"\n"<<std::flush;
            return 181;
        }
        SessionV1 stale;
        if(!create(stale,id,ticket)||native.ReviewIntelligenceTransformWith(stale,ticket,[&](const std::wstring&){
                native.Select(1);return IDYES;
            })||actual.Revision()!=revision||native.HistoryAvailable(true))return 182;
        native.Select(0);dirty=false;
        SessionV1 approved;bool closeBlocked=false;
        if(!create(approved,id,ticket)||!native.ReviewIntelligenceTransformWith(approved,ticket,[&](const std::wstring&){
                closeBlocked=!native.ConfirmApplicationCloseWith([]{return IDNO;});
                return IDYES;
            })||!closeBlocked||!dirty||!native.HasUnsavedEdits()||!native.HistoryAvailable(true))return 183;
        math::Mat4 applied,neighbor;
        if(!actual.GetTransform(a,applied)||applied.values!=target.values||
           !actual.GetTransform(b,neighbor)||neighbor.at(3,0)!=1.f)return 184;
        SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_UNDO_ENTITY,BN_CLICKED),0);
        if(!actual.GetTransform(a,applied)||applied.at(3,0)!=0.f||!native.HistoryAvailable(false))return 185;
        SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_REDO_ENTITY,BN_CLICKED),0);
        if(!actual.GetTransform(a,applied)||applied.values!=target.values)return 186;
        log<<"EDITOR_INTELLIGENCE_UI_PROBE PASS native review text, decline, stale selection, close guard, host approval, dirty state, actual Ctrl-Z/Y history handlers\n"<<std::flush;
    }
    // Actual native-window grant revocation: stale selection, user decline
    // and explicit cancellation, with private pipe pairs and no project data.
    for(int scenario=0;scenario<3;++scenario){
        struct Pipes{
            HANDLE input=nullptr,writer=nullptr,reader=nullptr,output=nullptr;
            ~Pipes(){for(auto h:{input,writer,reader,output})if(h)CloseHandle(h);}
        } pipes;
        if(!CreatePipe(&pipes.input,&pipes.writer,nullptr,4096)||!CreatePipe(&pipes.reader,&pipes.output,nullptr,4096))return 190;
        Scene actual;EntityHandle a,b;
        if(!MakeEditorFixture(actual,a,b))return 190;
        bool dirty=false;app::SceneEditorWindow native(instance,nullptr,actual,dirty);
        if(!native.Open(false))return 190;
        native.Select(0);dirty=false;const auto revision=actual.Revision();
        if(!native.BeginExternalIntelligence(pipes.input,pipes.output)||native.ExternalIntelligenceAvailable())return 190;
        constexpr std::string_view proposal="BE2 PROPOSE +X\n";DWORD sent=0;
        if(!WriteFile(pipes.writer,proposal.data(),static_cast<DWORD>(proposal.size()),&sent,nullptr)||sent!=proposal.size())return 190;
        bool presented=false;
        if(scenario==0)native.Select(1);
        if(scenario==2)native.CancelExternalIntelligence();
        if(native.ReviewExternalIntelligenceWith([&](const std::wstring&){presented=true;return IDNO;})||
           native.ExternalIntelligenceActive()||presented!=(scenario==1)||actual.Revision()!=revision||
           native.HasUnsavedEdits()||native.HistoryAvailable(true))return 190;
        DWORD bytes=0;
        if(!PeekNamedPipe(pipes.reader,nullptr,0,nullptr,&bytes,nullptr)||bytes==0||bytes>1024)return 190;
        std::array<char,1024> receipt{};
        if(!ReadFile(pipes.reader,receipt.data(),bytes,&sent,nullptr)||sent!=bytes||
           std::string_view(receipt.data(),sent).find("\"status\":\"refused\"")==std::string_view::npos)return 190;
    }
    log<<"EDITOR_INTELLIGENCE_EXTERNAL_REVOCATION PASS stale selection, host decline, explicit cancellation\n"<<std::flush;
    if(gIntelligenceStdio){
        // External process qualification on a disposable actual native window.
        // The confirmation seam only exists in --verify-editor, never --editor.
        Scene actual;EntityHandle a,b;
        if(!MakeEditorFixture(actual,a,b))return 180;
        bool dirty=false;app::SceneEditorWindow native(instance,nullptr,actual,dirty);
        if(!native.Open(false))return 180;
        native.Select(0);dirty=false;
        const auto revision=actual.Revision();
        if(!native.BeginExternalIntelligence(GetStdHandle(STD_INPUT_HANDLE),GetStdHandle(STD_OUTPUT_HANDLE)))return 187;
        bool applied=false;const auto deadline=GetTickCount64()+5000;
        while(native.ExternalIntelligenceActive()&&GetTickCount64()<deadline){
            const auto result=native.ReviewExternalIntelligenceWith([](const std::wstring&){return IDYES;});
            applied=applied||result;
            if(native.ExternalIntelligenceActive())Sleep(20);
        }
        if(native.ExternalIntelligenceActive())return 188;
        math::Mat4 world,neighbor;
        if(!actual.GetTransform(a,world)||!actual.GetTransform(b,neighbor)||neighbor.at(3,0)!=1.f)return 189;
        if(applied){
            if((world.at(3,0)!=.1f&&world.at(3,0)!=-.1f)||!native.HasUnsavedEdits()||!native.HistoryAvailable(true))return 189;
            SendMessageW(native.Handle(),WM_COMMAND,MAKEWPARAM(IDC_EDITOR_UNDO_ENTITY,BN_CLICKED),0);
            if(!actual.GetTransform(a,world)||world.at(3,0)!=0.f||!native.HistoryAvailable(false))return 189;
        }else if(actual.Revision()!=revision||world.at(3,0)!=0.f||native.HistoryAvailable(true))return 189;
        log<<"EDITOR_INTELLIGENCE_EXTERNAL_PROBE PASS "<<(applied?"approved and undone":"refused, scene unchanged")<<"\n"<<std::flush;
    }

#endif
    {
        Scene numbers;EntityHandle a,b;
        if(!MakeEditorFixture(numbers,a,b))return 129;
        auto state=app::ReadEntity(numbers,a);if(!state)return 129;
        auto mesh=std::make_shared<MeshData>(*state->mesh);
        auto material=std::make_shared<horizon::MaterialAssetV1>(*mesh->material);
        material->baseColorFactor={.46f,.48f,.49f,1.f};material->metallicFactor=.05f;material->roughnessFactor=1.f;
        mesh->material=material;mesh->pbrMetallic=.05f;mesh->pbrRoughness=1.f;
        auto world=state->world;world.at(3,0)=-0.f;world.at(3,1)=32;
        if(!numbers.Update(a,{mesh,world}))return 129;
        bool dirty=false;app::SceneEditorWindow inspector(instance,nullptr,numbers,dirty);
        if(!inspector.Open(false))return 129;
        inspector.Select(0);const auto panel=inspector.Handle();
        const auto equal=[&](int id,std::wstring_view expected){
            wchar_t text[48]{};GetDlgItemTextW(panel,id,text,48);return std::wstring_view(text)==expected;
        };
        if(!equal(IDC_EDITOR_X,L"0")||!equal(IDC_EDITOR_Y,L"32")||!equal(IDC_EDITOR_ROT_Y,L"0")||
           !equal(IDC_EDITOR_RED,L"0.46")||!equal(IDC_EDITOR_GREEN,L"0.48")||!equal(IDC_EDITOR_BLUE,L"0.49")||
           !equal(IDC_EDITOR_METALLIC,L"0.05")||!equal(IDC_EDITOR_ROUGHNESS,L"1"))return 130;
        const auto priorRevision=numbers.Revision();
        SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_APPLY,BN_CLICKED),0);
        if(numbers.Revision()!=priorRevision||!app::SameOwner(numbers.GetMesh(a),mesh))return 131;
        SetDlgItemTextW(panel,IDC_EDITOR_Y,L"33");
        SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_APPLY,BN_CLICKED),0);
        math::Mat4 result{};
        if(!numbers.GetTransform(a,result)||result.at(3,1)!=33||!std::signbit(result.at(3,0))||
           !app::SameOwner(numbers.GetMesh(a),mesh))return 132;
        SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_UNDO_ENTITY,BN_CLICKED),0);
        if(!numbers.GetTransform(a,result)||result.values!=world.values||!std::signbit(result.at(3,0)))return 133;
        log<<"EDITOR_NUMBER_FORMAT_PROBE PASS screenshot values clean, unchanged Apply exact, edited location preserves original signed zero and material owner\n"<<std::flush;
    }

    {
        Scene rows;EntityHandle a,b;
        if(!MakeEditorFixture(rows,a,b))return 160;
        for(unsigned i=0;i<78;++i){auto transform=math::Identity();transform.at(3,0)=float(i+2);if(!rows.Add(MeshInstance{rows.GetMesh(a),transform}))return 160;}
        const HWND dock=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,700,780,nullptr,nullptr,instance,nullptr);
        if(!dock)return 160;
        struct DockOwnerGuard{HWND h;~DockOwnerGuard(){DestroyWindow(h);}} dockGuard{dock};
        bool dockDirty=false;app::SceneEditorWindow ui(instance,dock,rows,dockDirty,dock);
        if(!ui.Open(false))return 160;
        ui.LayoutDock(0,0,450,700);
        const auto dialog=ui.Handle(),list=GetDlgItem(dialog,IDC_EDITOR_ENTITIES),scroll=GetDlgItem(dialog,IDC_EDITOR_OUTLINER_SCROLL);
        if(!list||!scroll||SendMessageW(list,LB_GETCOUNT,0,0)!=80||
           (GetWindowLongPtrW(GetDlgItem(dialog,IDC_EDITOR_TAGS),GWL_STYLE)&WS_VISIBLE))return 160;
        const auto edgeAligned=[&](){
            RECT client{},listRect{},rail{};if(!GetClientRect(dialog,&client)||!GetWindowRect(list,&listRect)||!GetWindowRect(scroll,&rail))return false;
            POINT right{client.right,0};ClientToScreen(dialog,&right);return listRect.right==rail.left&&rail.right==right.x;
        };
        ui.LayoutDock(0,0,450,2000);if(!edgeAligned())return 165;
        ui.LayoutDock(0,0,450,350);if(!edgeAligned())return 165;
        ui.LayoutDock(0,0,450,700);if(!edgeAligned())return 165;
        const UINT baseDpi=GetDpiForWindow(dialog);
        const HWND location=GetDlgItem(dialog,IDC_EDITOR_X);
        RECT baseField{};GetWindowRect(location,&baseField);
        LOGFONTW baseFont{};const auto initialFont=reinterpret_cast<HFONT>(SendMessageW(location,WM_GETFONT,0,0));
        if(!baseDpi||!initialFont||!GetObjectW(initialFont,sizeof(baseFont),&baseFont))return 171;
        const auto baseItem=SendMessageW(list,LB_GETITEMHEIGHT,0,0);
        for(UINT dpi:{96u,120u,144u,192u,baseDpi}){
            ui.SetDockDpi(dpi);
            RECT field{};GetWindowRect(location,&field);
            LOGFONTW font{};const auto activeFont=reinterpret_cast<HFONT>(SendMessageW(location,WM_GETFONT,0,0));
            if(!edgeAligned()||!activeFont||!GetObjectW(activeFont,sizeof(font),&font)||
                SendMessageW(list,LB_GETITEMHEIGHT,0,0)!=MulDiv(20,dpi,96)||
                std::abs((field.right-field.left)-MulDiv(baseField.right-baseField.left,dpi,baseDpi))>1||
                font.lfHeight!=MulDiv(baseFont.lfHeight,dpi,baseDpi))return 171;
        }
        if(SendMessageW(list,LB_GETITEMHEIGHT,0,0)!=baseItem)return 171;
        log<<"EDITOR_DPI_PROBE PASS PerMonitorV2, native dock geometry and font 100/125/150/200%, exact original scale restoration; display DPI="<<baseDpi<<"\n"<<std::flush;
        SendMessageW(dialog,WM_VSCROLL,MAKEWPARAM(SB_BOTTOM,0),reinterpret_cast<LPARAM>(scroll));
        const auto bottom=SendMessageW(list,LB_GETTOPINDEX,0,0);
        SCROLLINFO si{sizeof(si),SIF_POS};if(bottom<=0||!GetScrollInfo(scroll,SB_CTL,&si)||si.nPos!=bottom)return 161;
        SendMessageW(dialog,WM_VSCROLL,MAKEWPARAM(SB_TOP,0),reinterpret_cast<LPARAM>(scroll));
        if(SendMessageW(list,LB_GETTOPINDEX,0,0)!=0)return 161;
        UINT wheelLines=3;SystemParametersInfoW(SPI_GETWHEELSCROLLLINES,0,&wheelLines,0);
        SendMessageW(list,WM_MOUSEWHEEL,MAKEWPARAM(0,static_cast<WORD>(-WHEEL_DELTA)),0);
        if(wheelLines&&SendMessageW(list,LB_GETTOPINDEX,0,0)<=0)return 161;
        const auto revision=rows.Revision();auto prefs=app::editor_preferences::Settings{};prefs.objectTags=true;
        if(!ui.ApplyPreferences(prefs)||rows.Revision()!=revision||
           !(GetWindowLongPtrW(GetDlgItem(dialog,IDC_EDITOR_TAGS),GWL_STYLE)&WS_VISIBLE))return 162;
        app::object_tags::TagDraft draft{{app::object_tags::CustomIcon::Tree,{L"example"}},app::editor_icons::Icon::Cube};
        const HWND tagDialog=CreateDialogParamW(instance,MAKEINTRESOURCEW(IDD_EDITOR_OBJECT_TAGS),dock,app::object_tags::TagDialog,reinterpret_cast<LPARAM>(&draft));
        if(!tagDialog)return 162;
        wchar_t text[64]{};GetDlgItemTextW(tagDialog,IDC_TAG_EDIT,text,64);
        const bool valid=std::wstring_view(text)==L"example"&&SendDlgItemMessageW(tagDialog,IDC_TAG_ICON,CB_GETCOUNT,0,0)==10&&
            SendDlgItemMessageW(tagDialog,IDC_TAG_ICON,CB_GETCURSEL,0,0)==static_cast<LRESULT>(app::object_tags::CustomIcon::Tree);
        DestroyWindow(tagDialog);
        if(!valid)return 162;
        log<<"EDITOR_ORGANIZATION_UI_PROBE PASS native 80-row scrollbar, wheel, exact right-edge alignment across outer scrollbar resize, default-off tags and existing icon picker\n"<<std::flush;
    }
    Scene scene;EntityHandle first,second;
    if(!MakeEditorFixture(scene,first,second))return 2;
    bool dirty=false;
    app::SceneEditorWindow editor(instance,nullptr,scene,dirty);
    if(!editor.Open(false)||editor.HasUnsavedEdits()||!editor.ConfirmApplicationClose(nullptr))return 2;
    HWND panel=editor.Handle();
    editor.Select(0);
    SetDlgItemTextW(panel,IDC_EDITOR_X,L"0.75");
    SetDlgItemTextW(panel,IDC_EDITOR_RED,L"0.2");
    SetDlgItemTextW(panel,IDC_EDITOR_ROUGHNESS,L"0.8");
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_APPLY,BN_CLICKED),0);
    const auto edited=app::ReadEntity(scene,first),other=app::ReadEntity(scene,second);
    if(!dirty||!editor.HasUnsavedEdits()||!edited||!other||edited->world.at(3,0)!=.75f||
       edited->material.color[0]!=.2f||edited->material.roughness!=.8f||
       other->material.color[0]!=1.f||edited->mesh==other->mesh)return 3;
    const auto editedMesh=edited->mesh;
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_UNDO_ENTITY,BN_CLICKED),0);
    const auto undone=app::ReadEntity(scene,first);
    if(!undone||undone->world.at(3,0)!=0.f||undone->mesh==editedMesh)return 14;
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_REDO_ENTITY,BN_CLICKED),0);
    const auto redone=app::ReadEntity(scene,first);
    if(!redone||redone->world.at(3,0)!=.75f||redone->mesh!=editedMesh)return 15;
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
    const auto initialDuplicate=scene.Enumerate().back().handle;
    if(!app::SameOwner(scene.GetMesh(initialDuplicate),editedMesh))return 31;
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_UNDO_ENTITY,BN_CLICKED),0);
    if(scene.Size()!=2||scene.IsAlive(initialDuplicate))return 31;
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_REDO_ENTITY,BN_CLICKED),0);
    if(scene.Size()!=3)return 32;
    const auto recreated=scene.Enumerate().back().handle;
    wchar_t duplicateName[97]{};GetDlgItemTextW(panel,IDC_EDITOR_NAME,duplicateName,97);
    if(recreated==initialDuplicate||!app::SameOwner(scene.GetMesh(recreated),editedMesh)||
       std::wstring_view(duplicateName)!=L"Entity 0 Copy")return 32;
    SetDlgItemTextW(panel,IDC_EDITOR_NAME,L"Copy retained");
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_RENAME,BN_CLICKED),0);
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_DELETE,BN_CLICKED),0);
    if(scene.Size()!=2||scene.IsAlive(recreated))return 33;
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_UNDO_ENTITY,BN_CLICKED),0);
    GetDlgItemTextW(panel,IDC_EDITOR_NAME,duplicateName,97);
    if(scene.Size()!=3||scene.IsAlive(recreated)||std::wstring_view(duplicateName)!=L"Copy retained")return 34;
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_REDO_ENTITY,BN_CLICKED),0);
    if(scene.Size()!=2)return 35;
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_UNDO_ENTITY,BN_CLICKED),0);
    if(scene.Size()!=3)return 35;
    log<<"EDITOR_LIFECYCLE_PROBE PASS native duplicate, delete, name restoration and generation-safe undo/redo\n"<<std::flush;
    // A real dialog template supplies native keyboard tab order.
    HWND start=GetNextDlgTabItem(panel,nullptr,FALSE),control=start;
    unsigned tabs=0;
    if(start)do{++tabs;control=GetNextDlgTabItem(panel,control,FALSE);}while(control&&control!=start&&tabs<64);
    if(tabs<14||control!=start)return 7;
    if(!editor.AuditAccessibility(log))return 8;
    {
        Scene viewportScene;EntityHandle a,b;
        if(!MakeEditorFixture(viewportScene,a,b))return 16;
        const HWND owner=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,800,600,nullptr,nullptr,instance,nullptr);
        if(!owner)return 16;
        struct OwnerGuard{HWND hwnd;~OwnerGuard(){DestroyWindow(hwnd);}} ownerGuard{owner};
        bool viewportDirty=false;
        app::SceneEditorWindow viewportEditor(instance,owner,viewportScene,viewportDirty);
        if(!viewportEditor.Open(false))return 16;
        Camera camera{};
        const ev::GizmoFrame frame{camera.View(),math::PerspectiveFovRH(1.05f,800.f/600.f,.1f,100.f),{0,0,800,600}};
        auto screen=[&](ev::Point3 p){return ev::ProjectWorld(frame.view,frame.projection,frame.viewport,p);};
        auto target=screen({1,0,0});
        if(!target||!viewportEditor.ViewportKey('Q',false))return 17;
        viewportEditor.ViewportPress(frame,target->pixel);
        auto pivot=viewportEditor.SelectionPivot();
        if(!pivot||std::abs(pivot->x-1)>1e-5||!viewportEditor.ViewportKey('W',false))return 17;
        math::Mat4 original{};if(!viewportScene.GetTransform(b,original))return 17;
        auto layout=ev::BuildGizmoLayout(ev::GizmoMode::Translate,ev::GizmoSpace::World,original,frame,viewportEditor.GizmoRadius());
        if(!layout)return 18;
        std::optional<ev::Pixel> pointer;
        for(const auto& shape:layout->shapes)if(shape.handle==ev::GizmoHandle::X&&!shape.filled&&shape.points.size()==2)
            pointer=ev::Pixel{(shape.points[0].x+shape.points[1].x)*.5,(shape.points[0].y+shape.points[1].y)*.5};
        if(!pointer||!viewportEditor.ViewportPress(frame,*pointer)||!viewportEditor.Dragging())return 18;
        const ev::Pixel moved{pointer->x+50,pointer->y};
        viewportEditor.ViewportMotion(moved);
        math::Mat4 preview{};if(!viewportScene.GetTransform(b,preview)||preview.values==original.values)return 19;
        viewportEditor.EndViewportDrag(false);
        math::Mat4 state{};
        if(!viewportEditor.ViewportKey('Z',true)||!viewportScene.GetTransform(b,state)||state.values!=original.values)return 20;
        if(!viewportEditor.ViewportKey('Y',true)||!viewportScene.GetTransform(b,state)||state.values!=preview.values)return 21;
        if(!viewportEditor.ViewportKey('Z',true)||!viewportEditor.ViewportPress(frame,*pointer))return 22;
        viewportEditor.ViewportMotion(moved);viewportEditor.EndViewportDrag(true);
        if(!viewportScene.GetTransform(b,state)||state.values!=original.values||!viewportDirty)return 22;
        namespace pref=app::editor_preferences;
        auto settings=pref::Settings::Legacy();settings.moveGain=.5f;settings.fineGain=.1f;
        settings.moveSnap=.007f;settings.angleSnap=.2f;settings.scaleSnap=.003f;
        settings.gizmoSize=72;settings.flySpeed=.5f;settings.lookGain=.3f;settings.chromeArt=3;settings.objectTags=true;settings.autosave=false;
        const auto prefsRevision=viewportScene.Revision();
        auto draft=settings;
        const HWND prefsDialog=CreateDialogParamW(instance,MAKEINTRESOURCEW(IDD_EDITOR_PREFERENCES),owner,pref::DialogProc,reinterpret_cast<LPARAM>(&draft));
        if(!prefsDialog)return 141;
        struct PrefGuard{HWND h;~PrefGuard(){DestroyWindow(h);}} prefGuard{prefsDialog};
        if(pref::ReadControls(prefsDialog)!=settings||SendDlgItemMessageW(prefsDialog,IDC_PREF_CHROME_ART,CB_GETCOUNT,0,0)!=6)return 141;
        SetDlgItemTextW(prefsDialog,IDC_PREF_MOVE_GAIN,L"NaN");
        if(pref::ReadControls(prefsDialog))return 141;
        SendMessageW(prefsDialog,WM_COMMAND,MAKEWPARAM(IDC_PREF_RESET,BN_CLICKED),0);
        if(pref::ReadControls(prefsDialog)!=pref::Settings{})return 141;
        pref::WriteControls(prefsDialog,settings);
        EditorProbeDocument prefsFile;if(prefsFile.path.empty())return 142;
        prefsFile.path.replace_extension(L".prefs");
        if(!pref::Save(prefsFile.path,settings))return 142;
        prefsFile.owned=true;
        if(pref::Load(prefsFile.path)!=settings||!pref::Save(prefsFile.path,pref::Settings{})||pref::Load(prefsFile.path)!=pref::Settings{})return 142;
        if(!viewportEditor.ApplyPreferences(settings)||viewportScene.Revision()!=prefsRevision)return 143;
        if(!viewportEditor.ViewportPress(frame,*pointer,true,true))return 143;
        viewportEditor.ViewportMotion(moved);viewportEditor.EndViewportDrag(false);
        if(!viewportScene.GetTransform(b,state)||std::abs((state.at(3,0)-original.at(3,0))-
            (preview.at(3,0)-original.at(3,0))*.05f)>1e-4f)return 143;
        if(!viewportEditor.ViewportKey('Z',true)||!viewportScene.GetTransform(b,state)||state.values!=original.values)return 143;
        if(!viewportEditor.ViewportKey('S',false))return 144;
        wchar_t snapText[48]{};GetDlgItemTextW(viewportEditor.Handle(),IDC_EDITOR_SNAP_MOVE,snapText,48);
        if(app::editor_number::Parse(snapText)!=settings.moveSnap||!viewportEditor.ViewportKey('S',false))return 144;
        GetDlgItemTextW(viewportEditor.Handle(),IDC_EDITOR_SNAP_MOVE,snapText,48);
        if(app::editor_number::Parse(snapText)!=0.f||!viewportEditor.ViewportKey('S',false))return 144;
        GetDlgItemTextW(viewportEditor.Handle(),IDC_EDITOR_SNAP_MOVE,snapText,48);
        if(app::editor_number::Parse(snapText)!=settings.moveSnap||!viewportEditor.ApplyPreferences(pref::Settings::Legacy()))return 144;
        log<<"EDITOR_PREFERENCES_PROBE PASS 24 native controls, invalid/default/reset, atomic persistence replacement, 20x precision drag, exact undo and custom snap toggle\n"<<std::flush;
        if(!viewportEditor.SelectionBounds())return 79;
        const auto gridRevision=viewportScene.Revision();
        if(!viewportEditor.ViewportKey('B',false)||!viewportEditor.GridEnabled()||
           !viewportEditor.ViewportKey('B',false)||viewportEditor.GridEnabled()||viewportScene.Revision()!=gridRevision)return 79;
        log<<"EDITOR_VIEWPORT_PROBE PASS native editor selection, actual scene preview, one-step undo/redo and cancel (CPU)\n"<<std::flush;
        log<<"EDITOR_GRID_PROBE PASS native construction grid toggle leaves scene revision unchanged\n"<<std::flush;
        // Native list supports extended selection; Ctrl-click in the actual
        // viewport uses the same generation-safe selection and group drag.
        if(!viewportEditor.ViewportKey('Q',false))return 23;
        auto leftTarget=screen({0,0,0});
        if(!leftTarget)return 23;
        viewportEditor.ViewportPress(frame,leftTarget->pixel,true);
        const auto count=SendDlgItemMessageW(viewportEditor.Handle(),IDC_EDITOR_ENTITIES,LB_GETSELCOUNT,0,0);
        if(count!=2||!viewportEditor.ViewportKey('W',false))return 23;
        auto primaryPivot=viewportEditor.SelectionPivot();
        if(!primaryPivot)return 23;
        math::Mat4 leftBefore{},rightBefore{};
        if(!viewportScene.GetTransform(a,leftBefore)||!viewportScene.GetTransform(b,rightBefore))return 23;
        const auto primaryWorld=std::abs(primaryPivot->x)<.1?leftBefore:rightBefore;
        auto groupLayout=ev::BuildGizmoLayout(ev::GizmoMode::Translate,ev::GizmoSpace::World,primaryWorld,frame,viewportEditor.GizmoRadius());
        std::optional<ev::Pixel> groupPointer;
        if(groupLayout)for(const auto& shape:groupLayout->shapes)if(shape.handle==ev::GizmoHandle::X&&!shape.filled&&shape.points.size()==2)
            groupPointer=ev::Pixel{(shape.points[0].x+shape.points[1].x)*.5,(shape.points[0].y+shape.points[1].y)*.5};
        if(!groupPointer||!viewportEditor.ViewportPress(frame,*groupPointer))return 24;
        viewportEditor.ViewportMotion({groupPointer->x+40,groupPointer->y});
        viewportEditor.EndViewportDrag(false);
        math::Mat4 leftAfter{},rightAfter{};
        if(!viewportScene.GetTransform(a,leftAfter)||!viewportScene.GetTransform(b,rightAfter)||leftAfter.values==leftBefore.values||rightAfter.values==rightBefore.values||
           std::abs((leftAfter.at(3,0)-leftBefore.at(3,0))-(rightAfter.at(3,0)-rightBefore.at(3,0)))>1e-5)return 24;
        if(!viewportEditor.ViewportKey('Z',true)||!viewportScene.GetTransform(a,state)||state.values!=leftBefore.values||
           !viewportScene.GetTransform(b,state)||state.values!=rightBefore.values)return 25;
        if(!viewportEditor.ViewportKey('Y',true)||!viewportScene.GetTransform(a,state)||state.values!=leftAfter.values||
           !viewportScene.GetTransform(b,state)||state.values!=rightAfter.values)return 26;
        log<<"EDITOR_GROUP_PROBE PASS native Ctrl-click selection, two live transforms, grouped undo and redo\n"<<std::flush;
        HWND vpPanel=viewportEditor.Handle();
        auto command=[&](int id,int code=BN_CLICKED){SendMessageW(vpPanel,WM_COMMAND,MAKEWPARAM(id,code),0);};
        // Parent the non-primary selected entity, then collapse that branch.
        command(IDC_EDITOR_PARENT);
        viewportEditor.Select(0);
        SetDlgItemTextW(vpPanel,IDC_EDITOR_NAME,L"Mountain Base parent");
        command(IDC_EDITOR_RENAME);
        SetDlgItemTextW(vpPanel,IDC_EDITOR_SEARCH,L"mountain");
        command(IDC_EDITOR_SEARCH,EN_CHANGE);
        if(SendDlgItemMessageW(vpPanel,IDC_EDITOR_ENTITIES,LB_GETCOUNT,0,0)!=1)return 27;
        SetDlgItemTextW(vpPanel,IDC_EDITOR_SEARCH,L"");
        command(IDC_EDITOR_SEARCH,EN_CHANGE);
        if(SendDlgItemMessageW(vpPanel,IDC_EDITOR_ENTITIES,LB_GETCOUNT,0,0)!=2)return 27;
        viewportEditor.Select(0);command(IDC_EDITOR_EXPAND);
        if(SendDlgItemMessageW(vpPanel,IDC_EDITOR_ENTITIES,LB_GETCOUNT,0,0)!=1)return 28;
        command(IDC_EDITOR_DELETE);
        if(viewportScene.Size()!=2||!viewportScene.IsAlive(a)||!viewportScene.IsAlive(b))return 44;
        // A numeric move of the visible parent updates the hidden descendant
        // in Scene, and one existing history entry reverses both transforms.
        math::Mat4 hierarchyA{},hierarchyB{};
        if(!viewportScene.GetTransform(a,hierarchyA)||!viewportScene.GetTransform(b,hierarchyB))return 28;
        auto parentPivot=viewportEditor.SelectionPivot();if(!parentPivot)return 28;
        wchar_t position[48]{};swprintf_s(position,L"%.9g",parentPivot->x+.25);
        SetDlgItemTextW(vpPanel,IDC_EDITOR_X,position);command(IDC_EDITOR_APPLY);
        math::Mat4 movedA{},movedB{};
        if(!viewportScene.GetTransform(a,movedA)||!viewportScene.GetTransform(b,movedB)||
           std::abs(movedA.at(3,0)-hierarchyA.at(3,0)-.25f)>1e-5||
           std::abs(movedB.at(3,0)-hierarchyB.at(3,0)-.25f)>1e-5)return 29;
        command(IDC_EDITOR_UNDO_ENTITY);
        if(!viewportScene.GetTransform(a,state)||state.values!=hierarchyA.values||
           !viewportScene.GetTransform(b,state)||state.values!=hierarchyB.values)return 29;
        // Numeric rotation and scale affect the hidden child and share one undo.
        SetDlgItemTextW(vpPanel,IDC_EDITOR_ROT_Z,L"90");
        SetDlgItemTextW(vpPanel,IDC_EDITOR_SCALE_X,L"2");
        command(IDC_EDITOR_APPLY);
        math::Mat4 trsA{},trsB{};
        if(!viewportScene.GetTransform(a,trsA)||!viewportScene.GetTransform(b,trsB)||
           std::abs(trsA.at(0,1)-2)>1e-5||std::abs(trsA.at(1,0)+1)>1e-5||trsB.values==hierarchyB.values)return 51;
        const auto expectedChild=app::transform_details::Descendant(hierarchyA,trsA,hierarchyB);
        if(!expectedChild||expectedChild->values!=trsB.values)return 51;
        command(IDC_EDITOR_UNDO_ENTITY);
        if(!viewportScene.GetTransform(a,state)||state.values!=hierarchyA.values||
           !viewportScene.GetTransform(b,state)||state.values!=hierarchyB.values)return 52;
        command(IDC_EDITOR_REDO_ENTITY);
        if(!viewportScene.GetTransform(a,state)||state.values!=trsA.values||
           !viewportScene.GetTransform(b,state)||state.values!=trsB.values)return 52;
        command(IDC_EDITOR_UNDO_ENTITY);
        const auto trsRevision=viewportScene.Revision();
        SetDlgItemTextW(vpPanel,IDC_EDITOR_SCALE_X,L"0");command(IDC_EDITOR_APPLY);
        if(viewportScene.Revision()!=trsRevision)return 53;
        command(IDC_EDITOR_RELOAD);
        log<<"EDITOR_NUMERIC_TRS PASS native degree rotation, nonuniform scaling, hidden child, undo/redo and zero-scale rejection\n"<<std::flush;
        command(IDC_EDITOR_EXPAND);
        if(SendDlgItemMessageW(vpPanel,IDC_EDITOR_ENTITIES,LB_GETCOUNT,0,0)!=2)return 30;
        viewportEditor.Select(1);viewportEditor.ViewportKey('X',false);viewportEditor.ViewportKey('X',false);
        wchar_t space[32]{};GetDlgItemTextW(vpPanel,IDC_EDITOR_MODE_SPACE,space,32);
        if(std::wstring_view(space)!=L"X Parent")return 30;
        command(IDC_EDITOR_DELETE);
        if(viewportScene.Size()!=1||!viewportScene.IsAlive(a))return 45;
        command(IDC_EDITOR_UNDO_ENTITY);
        if(viewportScene.Size()!=2)return 45;
        viewportEditor.ViewportKey('X',false);viewportEditor.ViewportKey('X',false);
        GetDlgItemTextW(vpPanel,IDC_EDITOR_MODE_SPACE,space,32);
        if(std::wstring_view(space)!=L"X Parent")return 46;
        log<<"EDITOR_HIERARCHY_LIFECYCLE PASS protected parent with hidden child; restored leaf parent relationship\n"<<std::flush;
        command(IDC_EDITOR_UNPARENT);
        GetDlgItemTextW(vpPanel,IDC_EDITOR_MODE_SPACE,space,32);
        if(std::wstring_view(space)!=L"X World")return 30;
        log<<"EDITOR_OUTLINER_PROBE PASS native rename, search, hierarchy, collapse, descendant movement, undo, parent coordinates and unparent\n"<<std::flush;
        // The real list selection and native command path operate on both
        // selected entities, preserving a copied parent/child relationship.
        SendDlgItemMessageW(vpPanel,IDC_EDITOR_ENTITIES,LB_SETSEL,TRUE,-1);
        SendDlgItemMessageW(vpPanel,IDC_EDITOR_ENTITIES,LB_SETCARETINDEX,0,0);
        command(IDC_EDITOR_ENTITIES,LBN_SELCHANGE);command(IDC_EDITOR_PARENT);
        if(SendDlgItemMessageW(vpPanel,IDC_EDITOR_ENTITIES,LB_GETSELCOUNT,0,0)!=2)return 47;
        command(IDC_EDITOR_DUPLICATE);
        if(viewportScene.Size()!=4||SendDlgItemMessageW(vpPanel,IDC_EDITOR_ENTITIES,LB_GETSELCOUNT,0,0)!=2)return 48;
        command(IDC_EDITOR_DELETE);
        if(viewportScene.Size()!=2)return 49;
        command(IDC_EDITOR_UNDO_ENTITY);
        if(viewportScene.Size()!=4||SendDlgItemMessageW(vpPanel,IDC_EDITOR_ENTITIES,LB_GETSELCOUNT,0,0)!=2)return 50;
        command(IDC_EDITOR_UNDO_ENTITY);
        if(viewportScene.Size()!=2)return 51;
        command(IDC_EDITOR_REDO_ENTITY);
        if(viewportScene.Size()!=4)return 52;
        command(IDC_EDITOR_REDO_ENTITY);
        if(viewportScene.Size()!=2)return 53;
        log<<"EDITOR_GROUP_LIFECYCLE PASS native two-object duplicate/delete and one-step grouped undo/redo\n"<<std::flush;


    }
    EditorProbeDocument file;
    if(file.path.empty()||!editor.SaveDocument(file.path))return 60;
    file.owned=true;
    const auto savedBytes=app::document::ReadFileBytes(file.path);
    if(!savedBytes||editor.SaveDocument(file.path)||app::document::ReadFileBytes(file.path)!=savedBytes)return 61;
    Scene fresh;EntityHandle freshA,freshB;
    if(!MakeEditorFixture(fresh,freshA,freshB))return 62;
    bool freshDirty=false;app::SceneEditorWindow restarted(instance,nullptr,fresh,freshDirty);
    if(!restarted.Open(false)||!restarted.LoadDocument(file.path)||!restarted.DocumentLoaded()||!freshDirty||
       fresh.Size()!=scene.Size()||fresh.IsAlive(freshA)||fresh.IsAlive(freshB))return 62;
    std::size_t matched=0;std::shared_ptr<const MeshData> materialOwner;
    for(const auto& item:fresh.Enumerate()){
        const auto read=app::ReadEntity(fresh,item.handle);
        if(read&&read->material.color[0]==.2f&&read->material.roughness==.8f){
            if(materialOwner&&!app::SameOwner(materialOwner,read->mesh))return 63;
            materialOwner=read->mesh;++matched;
        }
    }
    if(matched!=2||app::ReadSky(fresh)!=app::ReadSky(scene)||
       black::editor::ReadBakedSkyControlsV1(fresh)!=black::editor::ReadBakedSkyControlsV1(scene))return 63;
    EditorProbeDocument invalid;
    if(invalid.path.empty()||!app::document::SaveNewFile(invalid.path,"invalid document"))return 64;
    invalid.owned=true;const auto revisionBeforeBadLoad=fresh.Revision();
    if(restarted.LoadDocument(invalid.path)||fresh.Revision()!=revisionBeforeBadLoad)return 64;
    if(editor.HasUnsavedEdits()||restarted.HasUnsavedEdits()||!restarted.ConfirmApplicationClose(nullptr))return 107;
    restarted.Select(0);
    SetDlgItemTextW(restarted.Handle(),IDC_EDITOR_NAME,L"New name only");
    SendMessageW(restarted.Handle(),WM_COMMAND,MAKEWPARAM(IDC_EDITOR_RENAME,BN_CLICKED),0);
    if(!restarted.HasUnsavedEdits())return 108;
    {
        app::document::FileHandle lock(CreateFileW(file.path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));
        if(!lock||restarted.SaveCurrentDocument()||!restarted.HasUnsavedEdits()||
           app::document::ReadFileBytes(file.path)!=savedBytes){log<<"SAVE_CURRENT fail locked-target preservation\n"<<std::flush;return 173;}
    }
    if(!restarted.SaveCurrentDocument()||restarted.HasUnsavedEdits()){log<<"SAVE_CURRENT fail replacement\n"<<std::flush;return 173;}
    const auto editedBytes=app::document::ReadFileBytes(file.path);
    if(!editedBytes||editedBytes==savedBytes){log<<"SAVE_CURRENT fail replacement data\n"<<std::flush;return 173;}
    Scene reopen;EntityHandle reopenA,reopenB;
    if(!MakeEditorFixture(reopen,reopenA,reopenB))return 173;
    bool reopenDirty=false;app::SceneEditorWindow afterSave(instance,nullptr,reopen,reopenDirty);
    if(!afterSave.Open(false)||!afterSave.LoadDocument(file.path)||reopen.Size()!=fresh.Size())return 173;
    bool found=false;const HWND names=GetDlgItem(afterSave.Handle(),IDC_EDITOR_ENTITIES);
    for(int i=0;i<SendMessageW(names,LB_GETCOUNT,0,0);++i){
        wchar_t name[256]{};SendMessageW(names,LB_GETTEXT,i,reinterpret_cast<LPARAM>(name));
        if(std::wstring_view(name).find(L"New name only")!=std::wstring_view::npos)found=true;
    }
    if(!found){log<<"SAVE_CURRENT fail reopened name\n"<<std::flush;return 173;}
    restarted.Select(0);SetDlgItemTextW(restarted.Handle(),IDC_EDITOR_NAME,L"Unsaved conflict");
    SendMessageW(restarted.Handle(),WM_COMMAND,MAKEWPARAM(IDC_EDITOR_RENAME,BN_CLICKED),0);
    // A second document writer publishes a different valid snapshot.
    if(!app::document::SaveExistingFile(file.path,*editedBytes,*savedBytes)||
       restarted.SaveCurrentDocument()||!restarted.HasUnsavedEdits()||
       app::document::ReadFileBytes(file.path)!=savedBytes){log<<"SAVE_CURRENT fail stale writer\n"<<std::flush;return 173;}
    log<<"EDITOR_SAVE_CURRENT_PROBE PASS blocked target preserves prior bytes, atomic metadata save/reopen, stale writer refused\n"<<std::flush;
    {
        EditorProbeDocument portableFile;if(portableFile.path.empty())return 174;portableFile.path.replace_extension(L".beproject");
        const auto sources=reopen.Enumerate();if(sources.empty())return 174;
        const std::array<std::pair<EntityHandle,std::string>,1> display{{{sources.front().handle,"D:\\private\\assets\\test_asset.glb#Marker"}}};
        if(!afterSave.SeedAssetNames(display)||!afterSave.SaveDocument(portableFile.path))return 174;
        portableFile.owned=true;
        const auto portableBytes=app::document::ReadFileBytes(portableFile.path);
        if(!portableBytes||!portableBytes->starts_with(app::document::portable::kMagicV5))return 174;
        {
            app::document::ProjectChunkDiskReader disk(portableFile.path);
            const auto expected=app::document::portable::UnpackChunks(*portableBytes);
            if(!disk.Index()||!expected||disk.ReadRange(0,expected->size())!=expected)return 174;
            const auto* directory=disk.SemanticDirectory();
            if(!directory||directory->index.meshes.empty()||directory->index.materials.empty())return 174;
            const auto mesh=disk.ReadMeshSource(1);const auto material=disk.ReadMaterial(1);const auto texture=disk.ReadTexture(1,0);
            if(!mesh||!material||!texture||mesh->vertices.size()!=3||mesh->indices!=std::vector<std::uint32_t>{0,1,2}||
               texture->rgba!=material->baseColor.rgba||disk.ReadMeshSource(0)||disk.ReadTexture(1,4))return 174;
            log<<"EDITOR_PROJECT_V5_INDEX PASS direct disk mesh/material/texture IDs and invalid ID refusal\n"<<std::flush;
        }
        {
            // Real native dialog starts metadata-only; selecting one source
            // acquires its dependent material and caches it without a scene load.
            app::ProjectAssetBrowser browser(portableFile.path,false);
            const HWND dialog=CreateDialogParamW(instance,MAKEINTRESOURCEW(IDD_PROJECT_ASSET_BROWSER),nullptr,&app::ProjectAssetBrowser::Proc,reinterpret_cast<LPARAM>(&browser));
            if(!dialog)return 174;
            const auto count=SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_LIST,LB_GETCOUNT,0,0);
            if(count<=0||browser.Cache().MeshCount()!=0){DestroyWindow(dialog);return 174;}
            SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_LIST,LB_SETCURSEL,0,0);
            SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(IDC_PROJECT_ASSET_LOAD,BN_CLICKED),0);
            if(!browser.Selected()||browser.Cache().MeshCount()!=1||browser.Cache().MaterialCount()!=1){DestroyWindow(dialog);return 174;}
            const auto read=browser.Cache().BytesRead();
            SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(IDC_PROJECT_ASSET_LOAD,BN_CLICKED),0);
            if(!browser.Selected()||browser.Cache().BytesRead()!=read||!browser.Cache().Hits()){DestroyWindow(dialog);return 174;}
            wchar_t detail[256]{};GetDlgItemTextW(dialog,IDC_PROJECT_ASSET_DETAILS,detail,256);
            DestroyWindow(dialog);
            if(std::wstring_view(detail).find(L"Vertices: 3")==std::wstring_view::npos)return 174;
            log<<"EDITOR_PROJECT_ASSET_BROWSER PASS metadata-only startup, actual native source selection, material resolved, warm zero disk read\n"<<std::flush;
        }
        {
            // Long names force the V5 directory across a chunk boundary.
            namespace pp=app::document::portable;
            Scene test;app::EditorOutlinerV1 tree;app::document::SourceCatalog catalog;
            std::vector<std::wstring> labels;
            for(int i=0;i<1900;++i){
                auto mesh=std::make_shared<MeshData>();mesh->vertices={{{float(i),0,0},{1,1,1}},{{float(i)+1,0,0},{1,1,1}},{{float(i),1,0},{1,1,1}}};
                mesh->indices={0,1,2};
                if(!test.Add({mesh}))return 174;
                auto label=L"Asset "+std::to_wstring(i)+L" ";label.resize(96,L'x');labels.push_back(std::move(label));
            }
            if(!catalog.Capture(test)||!tree.Sync(test))return 174;
            const auto project=pp::EncodeProject(test,tree,catalog,labels);if(!project)return 174;
            EditorProbeDocument namedFile;if(namedFile.path.empty())return 174;namedFile.path.replace_extension(L".beproject");
            if(!app::document::SaveNewFile(namedFile.path,*project))return 174;namedFile.owned=true;
            app::document::ProjectChunkDiskReader disk(namedFile.path);
            const auto* d=disk.SemanticDirectory();
            if(!d||d->prefixBytes<=pp::kChunkBytes||d->index.labels!=labels)return 174;
            const auto read=disk.BytesRead();if(disk.SemanticDirectory()!=d||disk.BytesRead()!=read)return 174;
            const auto last=disk.ReadMeshSource(1900);if(!last||last->vertices[0].position[0]!=1899.f)return 174;
            log<<"EDITOR_PROJECT_V5_MULTICHUNK PASS directory "<<d->prefixBytes<<" bytes, 1900 names, exact final source\n"<<std::flush;
        }
        {
            // Three distinct sources share a real textured material. A
            // two-mesh budget proves pinning, eviction and cold re-acquisition.
            namespace pp=app::document::portable;
            Scene test;app::EditorOutlinerV1 tree;app::document::SourceCatalog catalog;
            auto mat=std::make_shared<horizon::MaterialAssetV1>();
            mat->baseColor={2,2,horizon::ColorEncodingV1::SRGB,{255,0,0,255,0,255,0,255,0,0,255,255,255,255,0,255}};
            for(int i=0;i<3;++i){
                auto mesh=std::make_shared<MeshData>();mesh->vertices={{{float(i),0,0},{1,1,1}},{{float(i)+1,0,0},{1,1,1}},{{float(i),1,0},{1,1,1}}};
                mesh->indices={0,1,2};mesh->texcoords0={{{0,0}},{{1,0}},{{0,1}}};mesh->material=mat;
                if(!test.Add({mesh}))return 174;
            }
            if(!catalog.Capture(test)||!tree.Sync(test))return 174;
            const std::array<std::wstring,3> labels{L"Red crate",L"Blue toolbox",L"Green generator"};
            const auto project=pp::EncodeProject(test,tree,catalog,labels);if(!project)return 174;
            EditorProbeDocument cacheFile;if(cacheFile.path.empty())return 174;cacheFile.path.replace_extension(L".beproject");
            if(!app::document::SaveNewFile(cacheFile.path,*project))return 174;cacheFile.owned=true;
            const auto raw=pp::UnpackChunks(*project);if(!raw)return 174;
            const auto d=pp::InspectSemanticDirectory(*raw,raw->size());if(!d||d->index.meshes.size()!=3||d->index.materials.size()!=1)return 174;
            {
                app::ProjectAssetBrowser search(cacheFile.path,false);
                const HWND dialog=CreateDialogParamW(instance,MAKEINTRESOURCEW(IDD_PROJECT_ASSET_BROWSER),nullptr,&app::ProjectAssetBrowser::Proc,reinterpret_cast<LPARAM>(&search));
                if(!dialog)return 174;
                const auto baseRead=search.Cache().BytesRead();
                SetDlgItemTextW(dialog,IDC_PROJECT_ASSET_SEARCH,L"GREEN GENERATOR");
                const auto hits=SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_LIST,LB_GETCOUNT,0,0);
                if(hits!=1||search.Cache().BytesRead()!=baseRead||search.Cache().MeshCount()){DestroyWindow(dialog);return 174;}
                SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_LIST,LB_SETCURSEL,0,0);
                SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(IDC_PROJECT_ASSET_LOAD,BN_CLICKED),0);
                if(!search.Selected()||search.Selected()->vertices[0].position[0]!=2.f){DestroyWindow(dialog);return 174;}
                const auto loaded=search.Cache().BytesRead();
                SetDlgItemTextW(dialog,IDC_PROJECT_ASSET_SEARCH,L"no such thing");
                if(SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_LIST,LB_GETCOUNT,0,0)!=0||search.Selected()||search.Cache().BytesRead()!=loaded){DestroyWindow(dialog);return 174;}
                SetDlgItemTextW(dialog,IDC_PROJECT_ASSET_SEARCH,L"Mesh #2");
                if(SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_LIST,LB_GETCOUNT,0,0)!=1||search.Cache().BytesRead()!=loaded){DestroyWindow(dialog);return 174;}
                DestroyWindow(dialog);
                log<<"EDITOR_PROJECT_V5_SEARCH PASS names, filtered source ID, no matches, numeric ID, zero filter disk reads\n"<<std::flush;
            }
            {
                Scene target;bool targetDirty=false;app::SceneEditorWindow destination(instance,nullptr,target,targetDirty);
                if(!destination.Open(false))return 174;
                auto world=math::Identity();world.at(3,0)=5;
                auto observed=destination.ObserveCommand();
                app::ProjectAssetBrowser importer(cacheFile.path,false,[&](const auto& mesh,std::wstring_view label){return destination.ImportObservedPortableAsset(observed,mesh,label,world);});
                const HWND dialog=CreateDialogParamW(instance,MAKEINTRESOURCEW(IDD_PROJECT_ASSET_BROWSER),nullptr,&app::ProjectAssetBrowser::Proc,reinterpret_cast<LPARAM>(&importer));
                if(!dialog)return 174;
                SetDlgItemTextW(dialog,IDC_PROJECT_ASSET_SEARCH,L"BLUE TOOLBOX");
                SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_LIST,LB_SETCURSEL,0,0);
                SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(IDC_PROJECT_ASSET_LOAD,BN_CLICKED),0);
                if(!IsWindowEnabled(GetDlgItem(dialog,IDC_PROJECT_ASSET_IMPORT))){DestroyWindow(dialog);return 174;}
                SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(IDC_PROJECT_ASSET_IMPORT,BN_CLICKED),0);
                if(target.Size()!=1||!targetDirty||!destination.HasUnsavedEdits()||target.Enumerate()[0].instance.mesh->vertices[0].position[0]!=1.f||
                   !destination.AcceptCommand(observed)){DestroyWindow(dialog);return 174;}
                const auto initial=target.Enumerate()[0].handle;
                auto perturbed=world;perturbed.at(3,0)+=1;
                if(!target.UpdateTransform(initial,perturbed)||!target.UpdateTransform(initial,world)){
                    DestroyWindow(dialog);return 174;
                }
                const auto beforeStale=target.Revision();
                SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(IDC_PROJECT_ASSET_IMPORT,BN_CLICKED),0);
                if(target.Size()!=1||target.Revision()!=beforeStale||destination.AcceptCommand(observed)||!destination.HistoryAvailable(true)){
                    DestroyWindow(dialog);return 174;
                }
                DestroyWindow(dialog);
                SendMessageW(destination.Handle(),WM_COMMAND,MAKEWPARAM(IDC_EDITOR_UNDO_ENTITY,BN_CLICKED),0);
                if(target.Size()!=0)return 174;
                SendMessageW(destination.Handle(),WM_COMMAND,MAKEWPARAM(IDC_EDITOR_REDO_ENTITY,BN_CLICKED),0);
                if(target.Size()!=1||target.IsAlive(initial))return 174;
                EditorProbeDocument ref;if(ref.path.empty()||destination.SaveDocument(ref.path))return 174;
                EditorProbeDocument importedFile;if(importedFile.path.empty())return 174;importedFile.path.replace_extension(L".beproject");
                if(!destination.SaveDocument(importedFile.path))return 174;importedFile.owned=true;
                Scene restored;bool restoredDirty=false;app::SceneEditorWindow cold(instance,nullptr,restored,restoredDirty);
                if(!cold.Open(false)||!cold.LoadDocument(importedFile.path)||restored.Size()!=1||restored.Enumerate()[0].instance.world.values!=world.values||
                    restored.Enumerate()[0].instance.mesh->material->baseColor.rgba!=mat->baseColor.rgba||
                    cold.SceneAssets().rows[0].path!=L"Blue toolbox")return 174;
                log<<"EDITOR_PROJECT_IMPORT PASS native filtered import, undo/redo, reference refusal and cold embedded textured asset\n"<<std::flush;
            }
            const auto meshCharge=d->index.meshes[0].data.length,matCharge=d->index.materials[0].data.length;
            app::document::ProjectAssetCache cache(cacheFile.path,matCharge+2u*meshCharge);
            if(!cache.Directory()||cache.MeshCount()||cache.MaterialCount()||cache.ResidentBytes())return 174;
            auto a=cache.AcquireMesh(1),b=cache.AcquireMesh(2);
            if(!a||!b||a->material!=b->material||a->material->baseColor.rgba!=mat->baseColor.rgba||
               cache.MeshCount()!=2||cache.MaterialCount()!=1||cache.ResidentBytes()!=cache.Budget()||cache.Loads()!=3)return 174;
            const auto pinnedRead=cache.BytesRead();
            if(cache.AcquireMesh(3)||cache.BytesRead()!=pinnedRead||cache.Evictions()!=0)return 174;
            a.reset();auto third=cache.AcquireMesh(3);
            if(!third||third->material!=b->material||third->vertices[0].position[0]!=2.f||cache.Evictions()!=1||
               cache.MeshCount()!=2||cache.ResidentBytes()!=cache.Budget())return 174;
            const auto warmRead=cache.BytesRead();
            if(cache.AcquireMesh(2)!=b||cache.BytesRead()!=warmRead)return 174;
            third.reset();auto again=cache.AcquireMesh(1);
            if(!again||again->vertices[0].position[0]!=0.f||again->material!=b->material||cache.Evictions()!=2||
               cache.ResidentBytes()!=cache.Budget()||cache.Loads()!=5)return 174;
            app::document::ProjectAssetCache tiny(cacheFile.path,meshCharge-1);
            if(!tiny.Directory())return 174;
            const auto tinyRead=tiny.BytesRead();
            if(tiny.AcquireMesh(1)||tiny.AcquireMesh(0)||tiny.BytesRead()!=tinyRead||tiny.ResidentBytes())return 174;
            log<<"EDITOR_PROJECT_ASSET_CACHE PASS shared textured material, pinned budget refusal, two LRU evictions, exact reload, warm zero disk read, budget="<<cache.Budget()<<" bytes\n"<<std::flush;
        }
        // Actual multi-chunk disk I/O, including a distant partial read. The
        // synthetic envelope tests the storage layer, not a scene payload.
        {
            namespace pp=app::document::portable;
            EditorProbeDocument diskFile;if(diskFile.path.empty())return 174;diskFile.path.replace_extension(L".beproject");
            std::string raw(pp::kChunkBytes*2u+137u,'A');std::uint32_t rng=0x65b3b148u;
            for(std::size_t i=pp::kChunkBytes;i<2u*pp::kChunkBytes;++i){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;raw[i]=static_cast<char>(rng&255u);}
            const auto packed=pp::PackChunks(raw);
            if(!packed||!app::document::SaveNewFile(diskFile.path,*packed))return 174;diskFile.owned=true;
            app::document::ProjectChunkDiskReader disk(diskFile.path);
            if(!disk.Index()||disk.Index()->entries.size()!=3)return 174;
            const auto initial=disk.BytesRead();
            if(disk.ReadRange(raw.size()-12,12)!=std::optional{raw.substr(raw.size()-12)}||
               disk.BytesRead()-initial!=disk.Index()->entries.back().storedBytes||disk.BytesRead()>=disk.FileBytes())return 174;
            log<<"EDITOR_PROJECT_DISK_RANGE PASS index+last range bytes="<<disk.BytesRead()<<"/"<<disk.FileBytes()<<"\n"<<std::flush;
            if(disk.ReadRange(pp::kChunkBytes-7,19)!=std::optional{raw.substr(pp::kChunkBytes-7,19)}||
               disk.ReadRange(raw.size(),1)||disk.ReadChunk(3))return 174;
        }
        Scene independent;bool independentDirty=false;
        app::SceneEditorWindow cold(instance,nullptr,independent,independentDirty);
        if(!cold.Open(false)||!cold.LoadDocument(portableFile.path)||independent.Size()!=reopen.Size()||cold.HasUnsavedEdits())return 174;
        const auto assets=cold.SceneAssets();
        if(std::none_of(assets.rows.begin(),assets.rows.end(),[](const auto& row){return row.path==L"test_asset.glb#Marker"&&row.name==L"Marker";}))return 174;
        EditorProbeDocument relocated;if(relocated.path.empty())return 174;relocated.path.replace_extension(L".beproject");
        if(relocated.path.empty()||!MoveFileExW(portableFile.path.c_str(),relocated.path.c_str(),MOVEFILE_WRITE_THROUGH))return 174;
        portableFile.owned=false;relocated.owned=true;
        Scene movedScene;bool movedDirty=false;app::SceneEditorWindow relocatedEditor(instance,nullptr,movedScene,movedDirty);
        if(!relocatedEditor.Open(false)||!relocatedEditor.LoadDocument(relocated.path)||movedScene.Size()!=independent.Size())return 174;
        const auto movedRev=movedScene.Revision();
        if(relocatedEditor.LoadDocument(portableFile.path)||movedScene.Revision()!=movedRev)return 174;
        if(!relocatedEditor.SaveCurrentDocument())return 174;
        log<<"EDITOR_PORTABLE_PROJECT_V5 PASS new compressed file, safe asset label, cold empty catalog, relocated file, missing source refusal and Save current bytes="<<portableBytes->size()<<"\n"<<std::flush;
    }
    {
        auto manifestFail=[&](int line){log<<"EDITOR_PROJECT_V7 fail line="<<line<<"\n"<<std::flush;return 176;};
        Scene managed;EntityHandle a,b;if(!MakeEditorFixture(managed,a,b))return manifestFail(__LINE__);
        bool dirty=false;app::SceneEditorWindow editor(instance,nullptr,managed,dirty);
        if(!editor.Open(false))return manifestFail(__LINE__);
        {
            app::SceneEditorWindow foreign(instance,nullptr,managed,dirty);
            const auto prior=managed.Revision();
            auto foreignObservation=foreign.ObserveCommand();app::EditorCommandObservationV1 missingObservation;
            if(editor.ImportObservedPortableAsset(foreignObservation,managed.GetMesh(a),L"Foreign import",math::Identity())||
               editor.ImportObservedPortableAsset(missingObservation,managed.GetMesh(a),L"Missing observation",math::Identity())||
               managed.Revision()!=prior||editor.HistoryAvailable(true))return manifestFail(__LINE__);
        }
        app::ProjectManagerDialog manager(editor,false);
        auto openManager=[&](){return CreateDialogParamW(instance,MAKEINTRESOURCEW(IDD_PROJECT_MANAGER),nullptr,&app::ProjectManagerDialog::Proc,reinterpret_cast<LPARAM>(&manager));};
        HWND panel=openManager();
        if(!panel)return manifestFail(__LINE__);
        auto waitLoad=[&](app::SceneEditorWindow& target)->std::optional<bool>{
            const auto deadline=GetTickCount64()+30000;
            while(GetTickCount64()<deadline){
                if(auto result=target.PollLoadJob())return result;
                Sleep(10);
            }
            return {};
        };
        auto button=[&](int id){SendMessageW(panel,WM_COMMAND,MAKEWPARAM(id,BN_CLICKED),0);};
        auto select=[&](int row){SendDlgItemMessageW(panel,IDC_PROJECT_SCENE_LIST,LB_SETCURSEL,row,0);
            SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_PROJECT_SCENE_LIST,LBN_SELCHANGE),0);};
        button(IDC_PROJECT_ENABLE);
        if(!editor.ProjectManifest()||!editor.HasUnsavedEdits()||editor.ActiveSceneId()!=1){DestroyWindow(panel);return manifestFail(__LINE__);}
        SetDlgItemTextW(panel,IDC_PROJECT_NAME,L"Native scene project");button(IDC_PROJECT_RENAME);
        SetDlgItemTextW(panel,IDC_PROJECT_SCENE_NAME,L"Mountain Level");button(IDC_PROJECT_RENAME_SCENE);
        SetDlgItemTextW(panel,IDC_PROJECT_SCENE_NAME,L"Test Room");button(IDC_PROJECT_ADD_SCENE);
        const auto baseMesh=managed.GetMesh(a);
        if(editor.ProjectManifest()->scenes.size()!=2||managed.Size()!=2){DestroyWindow(panel);return manifestFail(__LINE__);}
        select(1);button(IDC_PROJECT_OPEN_SCENE);
        if(IsWindow(panel)||!editor.LoadPending()||managed.Size()!=2||editor.ActiveSceneId()!=1||
           waitLoad(editor)!=std::optional{true}||managed.Size()!=0||editor.ActiveSceneId()!=2||editor.HistoryAvailable(true))
            return manifestFail(__LINE__);
        panel=openManager();if(!panel)return manifestFail(__LINE__);
        auto world=math::Identity();world.at(3,0)=4;
        auto opened=editor.ObserveCommand();
        if(!editor.ImportPortableAsset(baseMesh,L"Second scene prop",world)){DestroyWindow(panel);return manifestFail(__LINE__);}
        const auto prior=managed.Revision();
        if(editor.ImportObservedPortableAsset(opened,baseMesh,L"Stale repeated import",world)||managed.Size()!=1||
           managed.Revision()!=prior||!editor.HistoryAvailable(true)){DestroyWindow(panel);return manifestFail(__LINE__);}
        // Exercise the same native close-confirmation path with a reentrant
        // change whose visible content is restored, but revision has advanced.
        bool nested=false;
        if(editor.ConfirmApplicationCloseWith([&]{
            nested=editor.SetProjectName(L"Temporary reentrant name")&&editor.SetProjectName(L"Native scene project");
            return IDNO;
        })||!nested||managed.Revision()!=prior||!editor.HistoryAvailable(true)){
            DestroyWindow(panel);return manifestFail(__LINE__);
        }
        if(!editor.ConfirmApplicationCloseWith([]{return IDNO;})){DestroyWindow(panel);return manifestFail(__LINE__);}
        // The modeless project's row observation predates the import/prompt.
        // First click refreshes; a fresh second click applies the operation.
        button(IDC_PROJECT_SET_STARTUP);
        if(editor.ProjectManifest()->startup!=1||managed.Revision()!=prior){DestroyWindow(panel);return manifestFail(__LINE__);}
        button(IDC_PROJECT_SET_STARTUP);
        if(editor.ProjectManifest()->startup!=2){DestroyWindow(panel);return manifestFail(__LINE__);}
        log<<"EDITOR_COMMAND_PROVENANCE PASS foreign, missing, stale import and reentrant close/manager commands\n"<<std::flush;
        select(0);button(IDC_PROJECT_OPEN_SCENE);
        if(IsWindow(panel)||!editor.LoadPending()||managed.Size()!=1||editor.ActiveSceneId()!=2||
           waitLoad(editor)!=std::optional{true}||managed.Size()!=2||editor.ActiveSceneId()!=1||
           editor.ProjectManifest()->startup!=2||!editor.HasUnsavedEdits())return manifestFail(__LINE__);
        EditorProbeDocument file;if(file.path.empty())return manifestFail(__LINE__);file.path.replace_extension(L".beproject");
        if(!editor.SaveDocument(file.path)||editor.HasUnsavedEdits())return manifestFail(__LINE__);file.owned=true;
        const auto bytes=app::document::ReadFileBytes(file.path);
        if(!bytes||!bytes->starts_with(app::document::project::kMagic))return manifestFail(__LINE__);
        {
            namespace pm=app::document::project;
            auto manifest=pm::Decode(*bytes);if(!manifest)return manifestFail(__LINE__);
            const auto v6=pm::EncodeV6(*manifest);EditorProbeDocument legacy;
            if(!v6||legacy.path.empty())return manifestFail(__LINE__);legacy.path.replace_extension(L".beproject");
            if(!app::document::SaveNewFile(legacy.path,*v6))return manifestFail(__LINE__);legacy.owned=true;
            {
                app::document::ProjectChunkDiskReader oldReader(legacy.path);
                if(!oldReader.ReadMeshSource(1))return manifestFail(__LINE__);
            }
            Scene migrated;bool dirty=false;app::SceneEditorWindow oldEditor(instance,nullptr,migrated,dirty);
            if(!oldEditor.Open(false)||!oldEditor.LoadDocument(legacy.path)||migrated.Size()!=1||!oldEditor.SaveCurrentDocument())return manifestFail(__LINE__);
            auto upgraded=app::document::ReadFileBytes(legacy.path);if(!upgraded||!upgraded->starts_with(pm::kMagic))return manifestFail(__LINE__);
            if(!pm::Add(*manifest,L"Exact duplicate",manifest->Find(2)->bytes))return manifestFail(__LINE__);
            pm::StorageStats stats;const auto packed=pm::Encode(*manifest,&stats);EditorProbeDocument shared;
            if(!packed||stats.uniqueChunks>=stats.chunkRefs||shared.path.empty())return manifestFail(__LINE__);shared.path.replace_extension(L".beproject");
            if(!app::document::SaveNewFile(shared.path,*packed))return manifestFail(__LINE__);shared.owned=true;
            app::document::ProjectChunkDiskReader source(shared.path,2),copy(shared.path,3);
            const auto* d=source.ProjectDirectory();if(!d||!d->packed||d->Find(2)->refs!=d->Find(3)->refs)return manifestFail(__LINE__);
            const auto a=source.ReadMeshSource(1),b=copy.ReadMeshSource(1);
            const auto one=source.ReadChunk(0),two=copy.ReadChunk(0);
            if(!a||!b||std::memcmp(a->vertices[0].position,b->vertices[0].position,sizeof(a->vertices[0].position))!=0||one!=two){
                log<<"V7 disk diagnostic a="<<bool(a)<<" b="<<bool(b)<<" idx="<<bool(source.Index())<<"/"<<bool(copy.Index())
                   <<" chunks="<<bool(one)<<"/"<<bool(two)<<" bytes="<<source.BytesRead()<<"/"<<copy.BytesRead()
                   <<" semantic="<<bool(source.SemanticDirectory())<<"/"<<bool(copy.SemanticDirectory())<<"\n"<<std::flush;
                return manifestFail(__LINE__);
            }
            const auto directory=pm::Inspect(*packed,packed->size());
            if(!directory||directory->Find(1)->refs.front()==directory->Find(2)->refs.front())return manifestFail(__LINE__);
            auto damaged=*packed;damaged[directory->blobs[directory->Find(2)->refs.front()-1].offset]^=1;
            EditorProbeDocument corrupt;if(corrupt.path.empty())return manifestFail(__LINE__);corrupt.path.replace_extension(L".beproject");
            if(!app::document::SaveNewFile(corrupt.path,damaged))return manifestFail(__LINE__);corrupt.owned=true;
            app::document::ProjectChunkDiskReader unaffected(corrupt.path,1),bad(corrupt.path,2),badCopy(corrupt.path,3);
            if(!unaffected.ReadChunk(0)||bad.ReadChunk(0)||badCopy.ReadChunk(0)||pm::Decode(damaged))return manifestFail(__LINE__);
            log<<"EDITOR_PROJECT_V7_POOL PASS shared physical chunks, direct disk reads, unaffected range after corruption and V6 Save Current migration\n"<<std::flush;
            EditorProbeDocument semantic;if(semantic.path.empty())return manifestFail(__LINE__);semantic.path.replace_extension(L".beproject");
            if(!editor.SaveSemanticProject(semantic.path))return manifestFail(__LINE__);semantic.owned=true;
            const auto v8=app::document::ReadFileBytes(semantic.path);if(!v8||!v8->starts_with(pm::kMagicV8))return manifestFail(__LINE__);
            {
                app::document::ProjectChunkDiskReader sr(semantic.path,2);
                const auto* sd=sr.ProjectDirectory();if(!sd||!sd->semanticStorage||!sr.ReadMeshSource(1)||!sr.ReadMaterial(1)||!sr.ReadTexture(1,0))return manifestFail(__LINE__);
                const auto inner=app::document::portable::UnpackChunks(*manifest->Find(2)->bytes);
                if(!inner||sr.ReadChunk(0)!=std::optional{inner->substr(0,app::document::portable::kChunkBytes)})return manifestFail(__LINE__);
                const auto* indexed=sr.SemanticDirectory();if(!indexed)return manifestFail(__LINE__);
                const auto start=indexed->prefixBytes+indexed->index.meshes[0].data.offset+4;
                const auto* scene=sd->Find(2);const auto ordinal=std::upper_bound(scene->ends.begin(),scene->ends.end(),start)-scene->ends.begin();
                const auto ref=scene->refs[ordinal];auto damaged=*v8;damaged[sd->semanticBlobs[ref-1].offset]^=1;
                EditorProbeDocument corrupt;if(corrupt.path.empty())return manifestFail(__LINE__);corrupt.path.replace_extension(L".beproject");
                if(!app::document::SaveNewFile(corrupt.path,damaged))return manifestFail(__LINE__);corrupt.owned=true;
                app::document::ProjectChunkDiskReader badGeometry(corrupt.path,2);
                if(!badGeometry.SemanticDirectory()||badGeometry.ReadMeshSource(1)||!badGeometry.ReadMaterial(1)||pm::Decode(damaged))return manifestFail(__LINE__);
            }
            Scene semanticScene;bool semanticDirty=false;app::SceneEditorWindow optimized(instance,nullptr,semanticScene,semanticDirty);
            if(!optimized.Open(false)||!optimized.LoadDocument(semantic.path)||semanticScene.Size()!=1||
               !optimized.ProjectManifest()->backing||optimized.ProjectManifest()->Find(1)->bytes||optimized.ProjectManifest()->Find(2)->bytes||
               !optimized.SwitchProjectScene(1)||semanticScene.Size()!=2||optimized.HasUnsavedEdits()||
               optimized.ProjectManifest()->Find(1)->bytes||optimized.ProjectManifest()->Find(2)->bytes)return manifestFail(__LINE__);
            const auto mesh=semanticScene.Enumerate()[0].instance.mesh;
            auto place=math::Identity();place.at(3,0)=3;
            if(!optimized.ImportPortableAsset(mesh,L"Lazy edited scene",place)||!optimized.SwitchProjectScene(2)||semanticScene.Size()!=1||
               !optimized.ProjectManifest()->Find(1)->bytes||optimized.ProjectManifest()->Find(2)->bytes||!optimized.HasUnsavedEdits()||
               !optimized.SaveCurrentDocument()||!optimized.ProjectManifest()->backing||optimized.ProjectManifest()->Find(1)->bytes||
               optimized.ProjectManifest()->Find(2)->bytes||optimized.HasUnsavedEdits()||!optimized.SwitchProjectScene(1)||semanticScene.Size()!=3)return manifestFail(__LINE__);
            log<<"EDITOR_PROJECT_LAZY PASS V8 startup and clean switch defer archives, edited scene snapshots alone, saved manifest rebinds and edits reopen\n"<<std::flush;
            if(!optimized.LastSemanticEncodeStats()||optimized.LastSemanticEncodeStats()->deferredScenes!=1||
                optimized.LastSemanticEncodeStats()->materializedScenes!=1)return manifestFail(__LINE__);
            if(!optimized.ImportPortableAsset(mesh,L"Incremental active edit",place)||!optimized.SaveCurrentDocument())return manifestFail(__LINE__);
            const auto& incremental=optimized.LastSemanticEncodeStats();
            if(!incremental||incremental->logicalOverrides!=1||incremental->deferredScenes!=1||incremental->materializedScenes!=0||
               !incremental->reusedFragments||!optimized.SaveCurrentDocument())return manifestFail(__LINE__);
            const auto& unchanged=optimized.LastSemanticEncodeStats();
            if(!unchanged||unchanged->deferredScenes!=2||unchanged->newFragments!=0)return manifestFail(__LINE__);
            log<<"EDITOR_PROJECT_INCREMENTAL PASS deferred recipes, changed active logical bytes, unchanged all-fragment reuse and Save Current\n"<<std::flush;
            const auto resave=app::document::ReadFileBytes(semantic.path);if(!resave||!resave->starts_with(pm::kMagicV8))return manifestFail(__LINE__);
            log<<"EDITOR_PROJECT_V8 PASS native semantic Save As, direct mesh/material/texture range reads, cold startup and preserved V8 Save Current\n"<<std::flush;
            // Background open and switches must keep the original scene visible
            // until the UI commits the validated result. A new edit invalidates it.
            Scene backgroundScene;bool backgroundDirty=false;app::SceneEditorWindow loader(instance,nullptr,backgroundScene,backgroundDirty);
            if(!loader.Open(false)||!loader.QueueDocumentLoad(semantic.path)||!loader.LoadPending()||
                backgroundScene.Size()!=0||loader.QueueDocumentLoad(semantic.path)||loader.QueueRecoverySnapshot()||
                loader.ConfirmApplicationClose(nullptr)||waitLoad(loader)!=std::optional{true}||
                loader.ActiveSceneId()!=2||backgroundScene.Size()!=1||loader.HasUnsavedEdits())return manifestFail(__LINE__);
            const auto initialIdentity=backgroundScene.IdentityV1();
            if(!loader.QueueSceneSwitch(1)||!loader.LoadPending()||loader.ActiveSceneId()!=2||
                backgroundScene.IdentityV1()!=initialIdentity||!loader.ImportPortableAsset(mesh,L"Edit during level load",place)||
                waitLoad(loader)!=std::optional{false}||loader.ActiveSceneId()!=2||backgroundScene.Size()!=2||
                !loader.HasUnsavedEdits())return manifestFail(__LINE__);
            if(!loader.QueueSceneSwitch(1)||waitLoad(loader)!=std::optional{true}||loader.ActiveSceneId()!=1||
                !loader.HasUnsavedEdits()||!loader.QueueSceneSwitch(2)||waitLoad(loader)!=std::optional{true}||
                loader.ActiveSceneId()!=2||backgroundScene.Size()!=2)return manifestFail(__LINE__);
            if(!loader.QueueDocumentLoad(semantic.path)||!loader.ImportPortableAsset(mesh,L"Edit during project open",place)||
                waitLoad(loader)!=std::optional{false}||backgroundScene.Size()!=3||!loader.HasUnsavedEdits())return manifestFail(__LINE__);
            EditorProbeDocument broken;if(broken.path.empty())return manifestFail(__LINE__);
            broken.path.replace_extension(L".beproject");
            if(!app::document::SaveNewFile(broken.path,"invalid project"))return manifestFail(__LINE__);broken.owned=true;
            const auto beforeBroken=backgroundScene.IdentityV1();
            if(!loader.QueueDocumentLoad(broken.path)||waitLoad(loader)!=std::optional{false}||
                backgroundScene.IdentityV1()!=beforeBroken||backgroundScene.Size()!=3||
                !loader.HasUnsavedEdits())return manifestFail(__LINE__);
            log<<"EDITOR_PROJECT_BACKGROUND_LOAD PASS current scene stays visible, stale switch/open rejected, dirty departing scene retained, invalid open transactional\n"<<std::flush;
            // Poll only after editing, even if the worker has already finished:
            // completion must never mark newer live revisions clean.
            EditorProbeDocument background;if(background.path.empty())return manifestFail(__LINE__);
            background.path.replace_extension(L".beproject");
            auto waitSave=[&]()->bool{
                const auto deadline=GetTickCount64()+30000;
                while(GetTickCount64()<deadline){
                    if(auto result=optimized.PollSaveJob())return *result;
                    Sleep(10);
                }
                return false;
            };
            const auto capturedCount=semanticScene.Size();
            if(!optimized.QueueDocumentSave(background.path,false)||!optimized.SavePending()||
                optimized.QueueDocumentSave(background.path,false)||optimized.SwitchProjectScene(2)||
                optimized.LoadDocument(semantic.path)||optimized.ConfirmApplicationClose(nullptr)||
                !optimized.ImportPortableAsset(mesh,L"Edit during background save",place)||
                !waitSave()||!optimized.HasUnsavedEdits())return manifestFail(__LINE__);
            background.owned=true;
            Scene savedCopy;bool saveDirty=false;app::SceneEditorWindow savedEditor(instance,nullptr,savedCopy,saveDirty);
            if(!savedEditor.Open(false)||!savedEditor.LoadDocument(background.path)||
                !savedEditor.SwitchProjectScene(1)||savedCopy.Size()!=capturedCount||
                semanticScene.Size()!=capturedCount+1)return manifestFail(__LINE__);
            const auto firstAsync=app::document::ReadFileBytes(background.path);
            if(!firstAsync||!firstAsync->starts_with(pm::kMagicV8)||
                !optimized.QueueDocumentSave(background.path,true)||!waitSave()||optimized.HasUnsavedEdits()||
                !savedEditor.LoadDocument(background.path)||!savedEditor.SwitchProjectScene(1)||
                savedCopy.Size()!=capturedCount+1)return manifestFail(__LINE__);
            const auto secondAsync=app::document::ReadFileBytes(background.path);
            if(!secondAsync||!app::document::SaveExistingFile(background.path,*secondAsync,*firstAsync)||
                !optimized.ImportPortableAsset(mesh,L"External conflict edit",place)||
                !optimized.QueueDocumentSave(background.path,true)||waitSave()||!optimized.HasUnsavedEdits()||
                app::document::ReadFileBytes(background.path)!=firstAsync)return manifestFail(__LINE__);
            log<<"EDITOR_PROJECT_BACKGROUND PASS snapshot Save As and Save Current, live edits remain dirty, switch/close/duplicate-save blocked, external writer preserved\n"<<std::flush;
        }
        {
            app::document::ProjectChunkDiskReader startup(file.path),mainScene(file.path,1);
            if(startup.ArchiveName()!=L"Test Room"||mainScene.ArchiveName()!=L"Mountain Level"||
                !startup.ReadMeshSource(1)||!mainScene.ReadMeshSource(1))return manifestFail(__LINE__);
        }
        Scene reopened;bool reopenedDirty=false;app::SceneEditorWindow cold(instance,nullptr,reopened,reopenedDirty);
        if(!cold.Open(false)||!cold.LoadDocument(file.path)||cold.HasUnsavedEdits()||cold.ActiveSceneId()!=2||reopened.Size()!=1||
            reopened.Enumerate()[0].instance.world.values!=world.values||cold.ProjectManifest()->name!=L"Native scene project")return manifestFail(__LINE__);
        if(!cold.SwitchProjectScene(1)||reopened.Size()!=2||cold.HasUnsavedEdits()||!cold.SetStartupScene(1)||!cold.SaveCurrentDocument())return manifestFail(__LINE__);
        Scene later;bool laterDirty=false;app::SceneEditorWindow again(instance,nullptr,later,laterDirty);
        if(!again.Open(false)||!again.LoadDocument(file.path)||again.ActiveSceneId()!=1||later.Size()!=2||!again.SwitchProjectScene(2)||later.Size()!=1)return manifestFail(__LINE__);
        log<<"EDITOR_PROJECT_MANIFEST PASS native scene manager create, rename, switch, unsaved edits retained, startup selection, direct disk asset reads and Save Current\n"<<std::flush;
        {
            app::ProjectAssetBrowser external(file.path,false);
            const HWND dialog=CreateDialogParamW(instance,MAKEINTRESOURCEW(IDD_PROJECT_ASSET_BROWSER),nullptr,&app::ProjectAssetBrowser::Proc,reinterpret_cast<LPARAM>(&external));
            if(!dialog)return manifestFail(__LINE__);
            if(SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_SCENE,CB_GETCOUNT,0,0)!=2){DestroyWindow(dialog);return manifestFail(__LINE__);}
            SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_SCENE,CB_SETCURSEL,1,0);
            SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(IDC_PROJECT_ASSET_SCENE,CBN_SELCHANGE),0);
            SetDlgItemTextW(dialog,IDC_PROJECT_ASSET_SEARCH,L"Second scene prop");
            if(SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_LIST,LB_GETCOUNT,0,0)!=1||external.Cache().MeshCount()){DestroyWindow(dialog);return manifestFail(__LINE__);}
            SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_LIST,LB_SETCURSEL,0,0);
            SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(IDC_PROJECT_ASSET_LOAD,BN_CLICKED),0);
            if(!external.Selected()||external.Cache().ArchiveName()!=L"Test Room"){DestroyWindow(dialog);return manifestFail(__LINE__);}
            SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_SCENE,CB_SETCURSEL,0,0);
            SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(IDC_PROJECT_ASSET_SCENE,CBN_SELCHANGE),0);
            if(external.Selected()||external.Cache().MeshCount()||external.Cache().ArchiveName()!=L"Mountain Level"){DestroyWindow(dialog);return manifestFail(__LINE__);}
            DestroyWindow(dialog);
        }
        {
            // Import an unsaved asset into the active scene, then inspect this
            // in-memory snapshot and reuse the exact same content on selection.
            const auto prior=later.Enumerate()[0].instance.mesh;
            auto distinct=std::make_shared<MeshData>(*prior);distinct->vertices[0].position[0]-=.125f;
            if(!again.ImportPortableAsset(distinct,L"Unsaved test asset",world))return manifestFail(__LINE__);
            const auto sources=again.SceneAssets().rows.size();
            auto snapshot=again.AssetProjectSnapshot();if(!snapshot)return manifestFail(__LINE__);
            app::ProjectAssetBrowser browser(std::move(*snapshot),again.ActiveSceneId(),false,[&](const auto& mesh,std::wstring_view label){
                return again.ImportPortableAsset(mesh,label,world);
            });
            const HWND dialog=CreateDialogParamW(instance,MAKEINTRESOURCEW(IDD_PROJECT_ASSET_BROWSER),nullptr,&app::ProjectAssetBrowser::Proc,reinterpret_cast<LPARAM>(&browser));
            if(!dialog)return manifestFail(__LINE__);
            // Navigate to the other scene, then back, without changing the
            // live destination or relying on a written project file.
            SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_SCENE,CB_SETCURSEL,0,0);
            SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(IDC_PROJECT_ASSET_SCENE,CBN_SELCHANGE),0);
            SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_LIST,LB_SETCURSEL,0,0);
            SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(IDC_PROJECT_ASSET_LOAD,BN_CLICKED),0);
            SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(IDC_PROJECT_ASSET_IMPORT,BN_CLICKED),0);
            if(later.Size()!=3||again.ActiveSceneId()!=2||again.SceneAssets().rows.size()!=sources){DestroyWindow(dialog);return manifestFail(__LINE__);}
            SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_SCENE,CB_SETCURSEL,1,0);
            SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(IDC_PROJECT_ASSET_SCENE,CBN_SELCHANGE),0);
            const auto before=browser.Cache().BytesRead();
            SetDlgItemTextW(dialog,IDC_PROJECT_ASSET_SEARCH,L"Unsaved test asset");
            if(SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_LIST,LB_GETCOUNT,0,0)!=1||browser.Cache().BytesRead()!=before||again.ActiveSceneId()!=2){DestroyWindow(dialog);return manifestFail(__LINE__);}
            SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_LIST,LB_SETCURSEL,0,0);
            SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(IDC_PROJECT_ASSET_LOAD,BN_CLICKED),0);
            SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(IDC_PROJECT_ASSET_IMPORT,BN_CLICKED),0);
            if(later.Size()!=4||again.SceneAssets().rows.size()!=sources||!again.HasUnsavedEdits()){DestroyWindow(dialog);return manifestFail(__LINE__);}
            DestroyWindow(dialog);
            log<<"EDITOR_PROJECT_WIDE_ASSETS PASS disk scene selector, unsaved memory snapshot, zero-read filter, exact duplicate reused in active catalog\n"<<std::flush;
        }
    }
    {
        namespace recovery=app::document::recovery;
        EditorProbeDocument probe;if(probe.path.empty())return 177;
        auto folder=probe.path;folder.replace_extension(L".recovery-probe");
        if(!CreateDirectoryW(folder.c_str(),nullptr))return 177;
        struct RecoveryGuard{
            std::filesystem::path folder;
            ~RecoveryGuard(){if(auto files=recovery::List(folder))for(const auto& row:*files)(void)recovery::DeleteExpected(folder,row.path);RemoveDirectoryW(folder.c_str());}
        } guard{folder};
        Scene original;EntityHandle a,b;if(!MakeEditorFixture(original,a,b))return 177;
        bool dirty=false;app::SceneEditorWindow editor(instance,nullptr,original,dirty);editor.ConfigureRecoveryDirectory(folder);
        if(!editor.Open(false))return 177;
        EditorProbeDocument official;if(official.path.empty())return 177;official.path.replace_extension(L".beproject");
        if(!editor.SaveDocument(official.path))return 177;official.owned=true;
        const auto saved=app::document::ReadFileBytes(official.path);if(!saved)return 177;
        const auto mesh=original.GetMesh(a);auto world=math::Identity();world.at(3,0)=4;
        if(!editor.ImportPortableAsset(mesh,L"Recovery fixture",world))return 177;
        const auto now=GetTickCount64()+recovery::Cadence::intervalMs+100;
        auto waitRecovery=[&]()->std::optional<bool>{
            const auto deadline=GetTickCount64()+30000;
            while(GetTickCount64()<deadline){
                if(auto result=editor.PollSaveJob())return result;
                Sleep(10);
            }
            return {};
        };
        editor.MaybeAutosave(now,60000,true);
        if(editor.SavePending()||!editor.RecoveryPath().empty())return 177;
        editor.MaybeAutosave(now,60000,false);
        if(!editor.SavePending()||editor.QueueRecoverySnapshot()||editor.QueueDocumentSave(official.path,true)||
            editor.LoadDocument(official.path)||editor.ConfirmApplicationClose(nullptr)||
            !editor.ImportPortableAsset(mesh,L"Second recovery fixture",world)||
            waitRecovery()!=std::optional{true}||!editor.HasUnsavedEdits())return 177;
        const auto recoveryPath=editor.RecoveryPath();
        auto first=recovery::ReadManaged(folder,recoveryPath);
        if(!first||!editor.HasUnsavedEdits()||app::document::ReadFileBytes(official.path)!=saved)return 177;
        auto count=recovery::List(folder);if(!count||count->size()!=1)return 177;
        // The first rolling snapshot contains the capture-time state, not the
        // fourth object added while the background job was pending.
        {
            Scene captured;app::EditorOutlinerV1 tree;app::document::SourceCatalog catalog;
            if(!app::document::portable::DecodeProject(*first,captured,tree,catalog)||captured.Size()!=3||original.Size()!=4)return 177;
        }
        // A newer edit must trigger the next cadence even though the earlier
        // job finished after the edit. The worker must not advance the exact
        // captured stamp to the live revision.
        const auto next=now+recovery::Cadence::intervalMs+100;
        editor.MaybeAutosave(next,60000,false);
        if(!editor.SavePending()||waitRecovery()!=std::optional{true}||editor.RecoveryPath()!=recoveryPath||
           recovery::ReadManaged(folder,recoveryPath)==first||app::document::ReadFileBytes(official.path)!=saved)return 177;
        editor.MaybeAutosave(next+recovery::Cadence::intervalMs+100,60000,false);
        if(editor.SavePending())return 177;
        log<<"EDITOR_RECOVERY_BACKGROUND PASS captured revision, post-capture edit schedules next snapshot, unchanged cadence suppresses duplicate, original unchanged\n"<<std::flush;
        // A fresh editor recovers the rolling copy as unsaved, never associates
        // its filename as an ordinary Save Current target.
        Scene recovered;bool recoveredDirty=false;app::SceneEditorWindow cold(instance,nullptr,recovered,recoveredDirty);cold.ConfigureRecoveryDirectory(folder);
        if(!cold.Open(false))return 177;
        app::RecoveryManager manager(cold,false);
        const HWND panel=CreateDialogParamW(instance,MAKEINTRESOURCEW(IDD_RECOVERY_MANAGER),nullptr,&app::RecoveryManager::Proc,reinterpret_cast<LPARAM>(&manager));
        if(!panel)return 177;
        if(SendDlgItemMessageW(panel,IDC_RECOVERY_LIST,LB_GETCOUNT,0,0)!=1){DestroyWindow(panel);return 177;}
        SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_RECOVERY_OPEN,BN_CLICKED),0);
        if(IsWindow(panel)){DestroyWindow(panel);return 177;}
        const auto recoverDeadline=GetTickCount64()+30000;
        std::optional<bool> opened;
        while(GetTickCount64()<recoverDeadline&&!(opened=cold.PollLoadJob()))Sleep(10);
        if(opened!=std::optional{true}||recovered.Size()!=4||!cold.HasUnsavedEdits()||cold.SaveCurrentDocument())return 177;
        const auto bad=folder/L"BE-Recovery-invalid.beproject";const auto revision=recovered.Revision();
        if(!app::document::SaveNewFile(bad,"invalid portable snapshot")||cold.RecoverDocument(bad)||recovered.Revision()!=revision||
            !recovery::DeleteExpected(folder,bad,"invalid portable snapshot"))return 177;
        if(!editor.EnableProjectManifest()||!editor.AddProjectScene(L"Recovery Level")||!editor.SwitchProjectScene(2)||
           !editor.ImportPortableAsset(mesh,L"Unsaved level prop",world)||!editor.SetStartupScene(2)||!editor.QueueRecoverySnapshot()||waitRecovery()!=std::optional{true})return 177;
        const auto current=recovery::ReadManaged(folder,recoveryPath);
        if(!current||!current->starts_with(app::document::project::kMagic))return 177;
        if(!cold.RecoverDocument(recoveryPath)||cold.ActiveSceneId()!=2||recovered.Size()!=1||!cold.HasUnsavedEdits()||
           !cold.SwitchProjectScene(1)||recovered.Size()!=4)return 177;
        // Foreign writer conflict: never overwrite an unexpected recovery copy.
        if(!app::document::SaveExistingFile(recoveryPath,*current,*first)||!editor.QueueRecoverySnapshot()||waitRecovery()!=std::optional{false}||
           recovery::ReadManaged(folder,recoveryPath)!=first||app::document::ReadFileBytes(official.path)!=saved)return 177;
        if(!editor.SaveCurrentDocument()||!recovery::ReadManaged(folder,recoveryPath))return 177;
        log<<"EDITOR_RECOVERY PASS idle gate, rolling snapshots, original unchanged, native recover as unsaved, managed project edits and stale writer refusal\n"<<std::flush;
        // Clean-up of an exact superseded owned copy (not a foreign conflict).
        if(!editor.ImportPortableAsset(mesh,L"Final edit",world)||!editor.QueueRecoverySnapshot()||waitRecovery()!=std::optional{true})return 177;
        const auto own=editor.RecoveryPath();if(own.empty()||!editor.SaveCurrentDocument()||GetFileAttributesW(own.c_str())!=INVALID_FILE_ATTRIBUTES)return 177;
        log<<"EDITOR_RECOVERY_CLEANUP PASS explicit successful save removes only its exact recovery copy\n"<<std::flush;
        // Existing recovery copies are not silently pruned to make quota room.
        for(std::size_t n=1;n<recovery::kMaxSnapshots;++n)
            if(!app::document::SaveNewFile(folder/(L"BE-Recovery-quota-"+std::to_wstring(n)+L".beproject"),*first))return 177;
        if(!editor.QueueRecoverySnapshot()||waitRecovery()!=std::optional{false}||!editor.RecoveryPath().empty()||recovery::List(folder)->size()!=recovery::kMaxSnapshots)return 177;
        log<<"EDITOR_RECOVERY_QUOTA PASS refuses ninth copy without deleting earlier snapshots\n"<<std::flush;

    }
    log<<"EDITOR_DIRTY_PROBE PASS clean startup/save/open and metadata-only edit detection\n"<<std::flush;
    log<<"EDITOR_DOCUMENT_PROBE PASS native file save/no-overwrite/fresh-load/material sharing/invalid-load preservation bytes="<<savedBytes->size()<<"\n"<<std::flush;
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
#ifdef BLACK_ENGINE_INTELLIGENCE_EDITOR
    gIntelligenceStdio=args.intelligenceStdio;
    if(args.intelligenceStdio&&(!args.valid||(!args.editor&&!args.verifyEditor)))return 2;
#else
    if(args.intelligenceStdio)return 2;
#endif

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

    // A real editor starts in Mountain Base unless a developer explicitly selects a different demo.
    if(args.editor&&!packagedHorizon&&black::EnvAnsi("BLACK_ENGINE_DEMO").empty()){
        if(!SetEnvironmentVariableW(L"BLACK_ENGINE_DEMO",L"project_horizon"))return 2;
    }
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
    INITCOMMONCONTROLSEX common{sizeof(common),ICC_WIN95_CLASSES|ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&common); // DPI awareness is declared by the embedded manifest.
    gProjectHorizonDemo = packagedHorizon || black::EnvAnsi("BLACK_ENGINE_DEMO") == "project_horizon";
    if(gProjectHorizonDemo&&horizonRoot.empty()){
        AppError(nullptr,L"Project Horizon assets could not be located beside the executable or in its source checkout. Set BLACK_ENGINE_HORIZON_ROOT to an absolute asset root.",L"Black Engine");
        return 2;
    }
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
        SendMessageW(probe,WM_SETFOCUS,0,0);
        gLooking=true;gEditorFlyClock=false;gCamera.position={0,0,0};gCamera.yaw=0;gCamera.pitch=0;
        AdvanceEditorFly(probe,1000);gEditorFlyKeys['W']=true;
        AdvanceEditorFly(probe,1100);gEditorFlyKeys['W']=false;
        const bool tap=std::abs(gCamera.position.z+.3f)<1e-5;
        gEditorFlyKeys['W']=true;AdvanceEditorFly(probe,1500);gEditorFlyKeys['W']=false;
        const bool slow=std::abs(gCamera.position.z+1.05f)<1e-5;
        ResetInput(probe);ok=ok&&tap&&slow;
        bootLog<<"EDITOR_FLY_INPUT_PROBE "<<(tap&&slow?"PASS":"FAIL")<<" key tap and bounded slow-frame interval\n"<<std::flush;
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
    AdjustWindowRectExForDpi(&rect,WS_OVERLAPPEDWINDOW,FALSE,0,GetDpiForSystem());
    const bool dockedWorkspace=args.editor||args.verifyEditorRender;
    HWND hwnd=nullptr;
    if(dockedWorkspace){
        WNDCLASSEXW workspace{sizeof(workspace)};
        workspace.lpfnWndProc=WorkspaceProc;workspace.hInstance=instance;
        workspace.hCursor=LoadCursorW(nullptr,IDC_ARROW);workspace.lpszClassName=L"BlackEngineEditorWorkspace";
        workspace.hIcon=wc.hIcon;workspace.hIconSm=wc.hIconSm;
        if(!RegisterClassExW(&workspace))return 1;
        const UINT systemDpi=GetDpiForSystem();
        const int restoredWidth=args.editor?MulDiv(rect.right-rect.left,systemDpi?systemDpi:96,96):rect.right-rect.left;
        const int restoredHeight=args.editor?MulDiv(rect.bottom-rect.top,systemDpi?systemDpi:96,96):rect.bottom-rect.top;
        const HWND frame=CreateWindowExW(0,workspace.lpszClassName,gProjectHorizonDemo?L"Black Engine  |  Project Horizon — Scene Editor":L"Black Engine  |  Scene Editor",
            WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,
            restoredWidth,restoredHeight,nullptr,nullptr,instance,nullptr);
        if(!frame)return 1;
        hwnd=CreateWindowExW(0,cls,L"Scene Viewport",WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS,
            0,0,1,1,frame,nullptr,instance,nullptr);
        gWorkspaceViewport=hwnd;LayoutWorkspace();
    }else hwnd=CreateWindowExW(0, cls, L"Black Engine — Foundation", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top,
        nullptr, nullptr, instance, nullptr);
    if (!hwnd) { AppError(nullptr,L"CreateWindowExW failed, Win32 "+std::to_wstring(GetLastError()),L"Black Engine"); return 1; }
    // Show the native window immediately before delay-loaded RHI DLLs initialize (Task 4.10).
    if(proofPath.empty()&&!args.verifyRenderRetry&&!args.verifyEditorRender)ShowWindow(gWorkspace?gWorkspace:hwnd, (args.editor||gProjectHorizonDemo) ? SW_MAXIMIZE : SW_SHOW);
    UpdateWindow(gWorkspace?gWorkspace:hwnd);if(gWorkspace)SetFocus(hwnd);
    QueryPerformanceCounter(&qpcWindowShown);
    // Preserve the OS IME. Gameplay actions are released when composition
    // begins and the user may remap keys that conflict with an IME.
    gInput.Focus(GetForegroundWindow()==GetAncestor(hwnd,GA_ROOT));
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
        SetAppStatus(hwnd,L"Project Horizon | Loading world assets...");
        bootLog<<"LOAD begin\n"<<std::flush;
        std::string loadError;
        // Legacy mode keeps older reference-only editor documents readable.
        const bool separateEditorProps=args.editor&&!black::EnvFlag("BLACK_ENGINE_EDITOR_LEGACY_BATCHES");
        const bool fullEditorProps=separateEditorProps&&!black::EnvFlag("BLACK_ENGINE_EDITOR_PROP_BATCH_V1");
        if (!gProjectHorizon.Load(gScene, horizonRoot, loadError, horizonRemaster, &bootLog,separateEditorProps,fullEditorProps)) {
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
        SetAppStatus(hwnd,L"Project Horizon | Initializing native renderer...");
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
        renderer.SetView(gViewportView=gCamera.View());
        const bool localFogGallery=black::EnvFlag("BLACK_ENGINE_H36B_LOCAL_DEMO");
        if(localFogGallery) {
            if(!black::EnvFlag("BLACK_ENGINE_H36B_FOG") ||
               !black::showcase::CreateLocalFogGallery(gScene,gMovableCube))return 2;
            gCamera.position={0.f,3.0f,12.f};
            gCamera.pitch=-.08f;
            renderer.SetView(gViewportView=gCamera.View());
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
            renderer.SetView(gViewportView=gCamera.View());
        }
    } else {
        renderer.SetView(gViewportView=black::math::LookAtRH({0.0f, 0.0f, 4.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}));
        if (!CreateSampleScene()) return 2;
    }
    black::app::SceneEditorWindow editor(instance,hwnd,gScene,gRenderDirty,gWorkspace);
    if(gProjectHorizonDemo&&!editor.SeedAssetNames(gProjectHorizon.EditorAssetNames())){
        bootLog<<"EDITOR metadata initialization failed\n"<<std::flush;return 2;
    }
    gEditor=&editor;
    if(!noDialogs&&!bootLogPath.empty())editor.InitializePreferences(bootLogPath.parent_path().parent_path()/L"editor-preferences-v1.txt");
    if(gWorkspace){
        if(!editor.Open(false))return 2;
        LayoutWorkspace();SyncWorkspaceToolbar();
        if(args.verifyEditorRender){
            RECT viewport{},panel{},frameRect{};
            GetWindowRect(hwnd,&viewport);GetWindowRect(editor.Handle(),&panel);GetWindowRect(gWorkspace,&frameRect);
            if(GetParent(hwnd)!=gWorkspace||GetParent(editor.Handle())!=gWorkspace||viewport.right>panel.left||
               viewport.bottom!=panel.bottom||viewport.right-viewport.left<300||panel.right-panel.left<200)return 72;
            auto visibleStyle=[&](int id){return (GetWindowLongPtrW(GetDlgItem(editor.Handle(),id),GWL_STYLE)&WS_VISIBLE)!=0;};
            SendMessageW(editor.Handle(),WM_COMMAND,MAKEWPARAM(IDC_EDITOR_ENV_TAB,BN_CLICKED),0);
            if(!visibleStyle(IDC_EDITOR_ATMOSPHERE)||visibleStyle(IDC_EDITOR_X))return 73;
            SendMessageW(editor.Handle(),WM_COMMAND,MAKEWPARAM(IDC_EDITOR_DETAIL_TAB,BN_CLICKED),0);
            if(visibleStyle(IDC_EDITOR_ATMOSPHERE)||!visibleStyle(IDC_EDITOR_X))return 73;
            const int oldWidth=viewport.right-viewport.left;
            SetWindowPos(gWorkspace,nullptr,0,0,frameRect.right-frameRect.left+96,frameRect.bottom-frameRect.top+64,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
            GetWindowRect(hwnd,&viewport);GetWindowRect(editor.Handle(),&panel);
            if(viewport.right>panel.left||viewport.right-viewport.left<=oldWidth||viewport.bottom!=panel.bottom||gResizeFailed)return 74;
            // Exercise the same WM_DPICHANGED path with a real WARP swapchain
            // and OS-provided physical DPI. No display settings are modified.
            RECT dpiOriginal{};GetWindowRect(gWorkspace,&dpiOriginal);
            RECT suggested=dpiOriginal;suggested.right+=32;suggested.bottom+=24;
            const UINT dpi=GetDpiForWindow(gWorkspace);
            SendMessageW(gWorkspace,WM_DPICHANGED,MAKEWPARAM(dpi,dpi),reinterpret_cast<LPARAM>(&suggested));
            RECT dpiClient{},dpiWindow{};GetClientRect(hwnd,&dpiClient);GetWindowRect(gWorkspace,&dpiWindow);
            auto dpiExtent=renderer.Diagnostics();
            if(gResizeFailed||!EqualRect(&dpiWindow,&suggested)||dpiExtent.width!=unsigned(dpiClient.right)||
               dpiExtent.height!=unsigned(dpiClient.bottom))return 172;
            SendMessageW(gWorkspace,WM_DPICHANGED,MAKEWPARAM(dpi,dpi),reinterpret_cast<LPARAM>(&dpiOriginal));
            GetClientRect(hwnd,&dpiClient);GetWindowRect(gWorkspace,&dpiWindow);
            dpiExtent=renderer.Diagnostics();
            if(gResizeFailed||!EqualRect(&dpiWindow,&dpiOriginal)||dpiExtent.width!=unsigned(dpiClient.right)||
               dpiExtent.height!=unsigned(dpiClient.bottom))return 172;
            GetWindowRect(hwnd,&viewport);GetWindowRect(editor.Handle(),&panel);
            if(viewport.right>panel.left||viewport.bottom!=panel.bottom)return 172;
            bootLog<<"EDITOR_DPI_RESIZE_PROBE PASS suggested physical rect, actual swapchain resize/restoration at "<<dpi<<" DPI\n"<<std::flush;
            const auto fileMenu=BuildWorkspaceMenu(kMenuFile);
            if(!fileMenu)return 147;
            for(UINT id:{UINT(IDC_EDITOR_SAVE),UINT(IDC_EDITOR_SAVE_AS),UINT(IDC_EDITOR_OPEN_DOCUMENT),UINT(IDC_EDITOR_UNDO_ENTITY),UINT(IDC_EDITOR_REDO_ENTITY)})
                if(GetMenuState(fileMenu,id,MF_BYCOMMAND)==UINT(-1)){DestroyMenu(fileMenu);return 147;}
            DestroyMenu(fileMenu);
            for(const auto& item:kWorkspaceTools){
                const auto button=GetDlgItem(gWorkspace,item.id);RECT r{};
                if(!button||!GetWindowRect(button,&r)||r.right-r.left>WorkspacePx(34)||
                    (GetWindowLongPtrW(button,GWL_STYLE)&BS_TYPEMASK)!=BS_OWNERDRAW)return 147;
            }
            const auto outliner=GetDlgItem(editor.Handle(),IDC_EDITOR_ENTITIES);
            wchar_t row[256]{};
            if(!outliner||!(GetWindowLongPtrW(outliner,GWL_STYLE)&LBS_OWNERDRAWFIXED)||
               SendMessageW(outliner,LB_GETCOUNT,0,0)<1||SendMessageW(outliner,LB_GETTEXTLEN,0,0)>=256||
               SendMessageW(outliner,LB_GETTEXT,0,reinterpret_cast<LPARAM>(row))==LB_ERR||
               !std::wstring_view(row).ends_with(L"(Mesh)"))return 148;
            if(!GetDlgItem(editor.Handle(),332)||!(GetWindowLongPtrW(GetDlgItem(editor.Handle(),IDC_EDITOR_X),GWL_STYLE)&ES_RIGHT))return 148;
            // Rectangles at actual native DPI: no padding outside the narrow,
            // separate scrollbar and no collisions among snap/property rows.
            RECT listRect{},scrollRect{},snapRect{},statusRect{},fieldRect{};
            if(!GetWindowRect(outliner,&listRect)||!GetWindowRect(GetDlgItem(editor.Handle(),IDC_EDITOR_OUTLINER_SCROLL),&scrollRect)||
               listRect.right!=scrollRect.left||scrollRect.right>panel.right||
               scrollRect.right-scrollRect.left>WorkspacePx(24)||visibleStyle(IDC_EDITOR_TAGS)||
               !GetWindowRect(GetDlgItem(editor.Handle(),IDC_EDITOR_SNAP_MOVE),&snapRect)||
               !GetWindowRect(GetDlgItem(editor.Handle(),IDC_EDITOR_STATUS),&statusRect)||snapRect.bottom>statusRect.top||
               !GetWindowRect(GetDlgItem(editor.Handle(),IDC_EDITOR_X),&fieldRect)||fieldRect.bottom-fieldRect.top>WorkspacePx(23)){
                bootLog<<"EDITOR_DENSITY_PROBE fail list.right="<<listRect.right<<" scroll.left="<<scrollRect.left
                    <<" scroll.right="<<scrollRect.right<<" panel.right="<<panel.right<<" scrollbar.max="<<WorkspacePx(24)
                    <<" tagsVisible="<<visibleStyle(IDC_EDITOR_TAGS)<<" snap.bottom="<<snapRect.bottom<<" status.top="<<statusRect.top
                    <<" field.height="<<fieldRect.bottom-fieldRect.top<<" max="<<WorkspacePx(23)<<"\n"<<std::flush;return 156;}
            if(!GetDlgItem(gWorkspace,kWorkspaceViewMenu)){bootLog<<"EDITOR_DENSITY_PROBE missing viewport menu\n";return 156;}
            {
            const auto resource=FindResourceW(instance,MAKEINTRESOURCEW(4),RT_RCDATA);
            if(!resource||SizeofResource(instance,resource)<1000)return 149;
            // Direct native GDI compositing against a controlled dark backing.
            HDC dc=CreateCompatibleDC(nullptr);if(!dc)return 149;
            BITMAPINFO dib{};dib.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);dib.bmiHeader.biWidth=32;
            dib.bmiHeader.biHeight=-32;dib.bmiHeader.biPlanes=1;dib.bmiHeader.biBitCount=32;dib.bmiHeader.biCompression=BI_RGB;
            void* raw=nullptr;const auto bitmap=CreateDIBSection(dc,&dib,DIB_RGB_COLORS,&raw,nullptr,0);
            if(!bitmap||!raw){if(bitmap)DeleteObject(bitmap);DeleteDC(dc);return 149;}
            const auto old=SelectObject(dc,bitmap);auto* pixels=static_cast<std::uint32_t*>(raw);
            unsigned painted=0;for(unsigned i=0;i<31;++i){
                std::fill_n(pixels,1024,0x0017191bu);
                black::app::editor_icons::Draw(dc,{0,0,32,32},static_cast<black::app::editor_icons::Icon>(i),RGB(220,230,240));GdiFlush();
                unsigned ink=0,clear=0;for(unsigned j=0;j<1024;++j){if((pixels[j]&0xffffffu)==0x17191bu)++clear;else ++ink;}
                if(ink>20&&clear>20)++painted;
            }
            std::array<std::uint64_t,6> artHashes{};
            for(unsigned style=0;style<6;++style){
                black::app::editor_art::Paint(dc,{0,0,32,32},style);GdiFlush();
                std::uint64_t hash=1469598103934665603ull;for(unsigned j=0;j<1024;++j)hash=(hash^(pixels[j]&0xffffffu))*1099511628211ull;
                artHashes[style]=hash;
            }
            SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
            if(painted!=31)return 149;
            if(black::app::editor_theme::Dark()){auto unique=artHashes;std::sort(unique.begin(),unique.end());if(std::adjacent_find(unique.begin(),unique.end())!=unique.end())return 157;}
            bootLog<<"EDITOR_WORKSPACE_ART_PROBE PASS six native appearance preview choices\n"<<std::flush;
            bootLog<<"EDITOR_LUCIDE_PROBE PASS "<<painted<<" official Lucide icons with native alpha compositing and embedded licenses\\n"<<std::flush;
            }
            bootLog<<"EDITOR_POLISH_PROBE PASS icon-only owner-drawn tools, file/history menu, typed native outliner, compact property controls\\n"<<std::flush;
            const auto menu=BuildWorkspaceMenu(kMenuEdit);
            if(!menu)return 145;
            const auto preferencesState=GetMenuState(menu,kPreferences,MF_BYCOMMAND);DestroyMenu(menu);
            if(preferencesState==UINT(-1)||(preferencesState&MF_GRAYED))return 145;
            RECT menuRect{},tabRect{},toolRect{};
            if(!GetWindowRect(GetDlgItem(gWorkspace,kMenuEdit),&menuRect)||!GetWindowRect(GetDlgItem(gWorkspace,kSceneTab),&tabRect)||
               !GetWindowRect(GetDlgItem(gWorkspace,IDC_EDITOR_MODE_TRANSLATE),&toolRect)||
               menuRect.bottom>tabRect.top||tabRect.bottom>toolRect.top||toolRect.bottom>viewport.top)return 145;
            POINT caption{WorkspacePx(340),WorkspacePx(16)};ClientToScreen(gWorkspace,&caption);
            if(SendMessageW(gWorkspace,WM_NCHITTEST,0,MAKELPARAM(caption.x,caption.y))!=HTCAPTION)return 145;
            for(const auto& item:kChromeControls){
                RECT button{};if(!GetWindowRect(GetDlgItem(gWorkspace,item.id),&button))return 146;
                const auto expected=item.id==kChromeMin?HTMINBUTTON:item.id==kChromeMax?HTMAXBUTTON:HTCLOSE;
                const auto result=SendMessageW(gWorkspace,WM_NCHITTEST,0,MAKELPARAM((button.left+button.right)/2,(button.top+button.bottom)/2));
                if(result!=expected)return 146;
            }
            bootLog<<"EDITOR_CHROME_PROBE PASS menu actions, scene tab, compact tool row, caption drag and native minimize/maximize/close hit targets\n"<<std::flush;
            bootLog<<"EDITOR_DOCK_PROBE PASS separate native child viewport, nonoverlapping right panel, live tabs, resize "<<viewport.right-viewport.left<<"x"<<viewport.bottom-viewport.top<<"\n"<<std::flush;
            using Drawer=black::app::SceneEditorDrawer;
            const auto closedViewport=viewport;
            SendMessageW(gWorkspace,WM_COMMAND,MAKEWPARAM(Drawer::ContentButton,BN_CLICKED),0);
            GetWindowRect(hwnd,&viewport);GetWindowRect(editor.Handle(),&panel);
            if(gWorkspaceDrawer.Current()!=Drawer::Page::Content||viewport.bottom>=closedViewport.bottom||panel.bottom!=closedViewport.bottom||
               !gWorkspaceDrawer.TotalAssets()||SendMessageW(gWorkspaceDrawer.AssetControl(),LB_GETCOUNT,0,0)<1)return 83;
            SetWindowTextW(gWorkspaceDrawer.SearchControl(),L"no-match-asset-xyz");
            if(gWorkspaceDrawer.VisibleAssets()!=0||SendMessageW(gWorkspaceDrawer.AssetControl(),LB_GETCOUNT,0,0)!=0)return 84;
            SetWindowTextW(gWorkspaceDrawer.SearchControl(),L"");
            if(gWorkspaceDrawer.VisibleAssets()!=gWorkspaceDrawer.TotalAssets())return 84;
            // Paint an actual owner-drawn source card into a bounded DIB.
            const int cw=WorkspacePx(144),ch=WorkspacePx(94);
            BITMAPINFO dib{};dib.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);dib.bmiHeader.biWidth=cw;
            dib.bmiHeader.biHeight=-ch;dib.bmiHeader.biPlanes=1;dib.bmiHeader.biBitCount=32;dib.bmiHeader.biCompression=BI_RGB;
            HDC dc=CreateCompatibleDC(nullptr);void* raw=nullptr;
            HBITMAP bitmap=dc?CreateDIBSection(dc,&dib,DIB_RGB_COLORS,&raw,nullptr,0):nullptr;
            if(!bitmap||!raw){if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);return 85;}
            auto old=SelectObject(dc,bitmap);
            DRAWITEMSTRUCT draw{};draw.CtlType=ODT_LISTBOX;draw.CtlID=Drawer::AssetList;draw.itemID=0;
            draw.itemAction=ODA_DRAWENTIRE;draw.itemState=ODS_SELECTED;draw.hwndItem=gWorkspaceDrawer.AssetControl();
            draw.hDC=dc;draw.rcItem={0,0,cw,ch};
            const bool painted=gWorkspaceDrawer.Draw(draw,&editor);
            const auto* pixels=static_cast<const std::uint32_t*>(raw);
            std::size_t colored=0;for(int i=0;i<cw*ch;++i)if((pixels[i]&0xffffff)==0x78899c||(pixels[i]&0xffffff)==0xaed1f6)++colored;
            // In system high contrast the geometry palette follows system colors.
            SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
            if(!painted||(black::app::editor_theme::Dark()&&colored==0))return 85;
            SendMessageW(gWorkspaceDrawer.AssetControl(),LB_SETCURSEL,0,0);
            if(gWorkspaceDrawer.Command(Drawer::AssetList,LBN_DBLCLK,editor,gScene,gAppLogPath,WorkspaceStatusText())!=Drawer::Action::Focus)return 86;
            SendMessageW(gWorkspace,WM_COMMAND,MAKEWPARAM(Drawer::OutputButton,BN_CLICKED),0);
            if(gWorkspaceDrawer.Current()!=Drawer::Page::Output||GetWindowTextLengthW(gWorkspaceDrawer.OutputControl())<10)return 87;
            SendMessageW(gWorkspace,WM_COMMAND,MAKEWPARAM(Drawer::OutputButton,BN_CLICKED),0);
            GetWindowRect(hwnd,&viewport);
            if(gWorkspaceDrawer.Current()!=Drawer::Page::Closed||viewport.bottom!=closedViewport.bottom||viewport.top!=closedViewport.top)return 88;
            ToggleWorkspaceImmersive();GetWindowRect(hwnd,&viewport);
            if(!gWorkspaceImmersive||viewport.right-viewport.left<=closedViewport.right-closedViewport.left)return 89;
            ToggleWorkspaceImmersive();GetWindowRect(hwnd,&viewport);
            if(gWorkspaceImmersive||viewport.right-viewport.left!=closedViewport.right-closedViewport.left||viewport.bottom!=closedViewport.bottom)return 89;
            bootLog<<"EDITOR_DRAWER_PROBE PASS real asset cards, search, source focus, output and nonoverlapping resize; geometry pixels="<<colored<<"\n"<<std::flush;
        }
    }
    struct ResetEditorPointer { ~ResetEditorPointer(){gEditor=nullptr;} } resetEditorPointer;
    std::optional<black::app::editor_presentation::FrameStamp> failedEditorFrame;
    auto reportRenderFailure=[&](black::app::RenderRetry::Clock::time_point now,std::string_view reason={}) {
        if(gEditingViewport){
            gDeferredViewportPointer.Cancel();
            if(GetCapture()==hwnd&&!editor.Dragging()&&!gLooking&&!gEditorNavigation)ReleaseCapture();
            editor.InvalidatePresentedFrame();
            failedEditorFrame=editor.CapturePresentation(ViewportFrame(hwnd));
        }
        const auto error=reason.empty()?gRenderer->LastError():std::string(reason);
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
        SetAppStatus(hwnd,title.c_str());
        gRenderDirty=!gRenderRetry.Exhausted();
    };
    if(args.editor){
        EnterEditorViewport(hwnd);
        if(gProjectHorizonDemo){
            // Global editor preferences choose the pivot and fly speed.
            // Use the authored Mountain Base gallery camera, not the player spawn.
            gCamera.position={-10,39,-24};
            const auto viewDirection=ev::detail::Unit({9.8,1,28});
            if(viewDirection){gCamera.yaw=float(std::atan2(viewDirection->x,-viewDirection->z));gCamera.pitch=float(std::asin(viewDirection->y));}
            UpdateCameraView(hwnd);
            // Start with a visible rock near the center, not the world-sized
            // valley mesh, so the first editor view demonstrates real handles.
            const auto frame=ViewportFrame(hwnd);
            black::EntityHandle best{};double score=1e30;
            for(const auto& [handle,path]:gProjectHorizon.EditorAssetNames()){
                if(path.find("rock.glb")==std::string::npos)continue;
                const auto pivot=editor.EntityPivot(handle);if(!pivot)continue;
                const auto projected=ev::ProjectWorld(frame.view,frame.projection,frame.viewport,*pivot);
                if(!projected||!ev::detail::Contains(frame.viewport,projected->pixel))continue;
                const double distance=std::hypot(projected->pixel.x-frame.viewport.width*.5,
                    projected->pixel.y-frame.viewport.height*.65);
                if(distance<score){score=distance;best=handle;}
            }
            if(best)editor.SelectAssetEntity(best);
        }
    }
    const auto firstStamp=editor.CapturePresentation(ViewportFrame(hwnd));
    if(gEditingViewport)gRenderer->SetEditorDepthCaptureV1(editor.WantsDepthCapture());
    const bool firstRenderOk=gRenderer->Render(gScene);
    if(firstRenderOk) {
        ++gFramesSinceSample;
        gRenderDirty = false;
        if(gEditingViewport)editor.PublishPresentedFrame(firstStamp,gRenderer->Diagnostics().frameSerial,ViewportFrame(hwnd),gRenderer->LastEditorDepthFrameV1());
    } else reportRenderFailure(black::app::RenderRetry::Clock::now());
    if(gProjectHorizonDemo) {
        const auto shadowDiag=gRenderer->Diagnostics();
        bootLog<<"SHADOW_PIPELINE mode="<<shadowDiag.sunShadowMode
               <<" clipmap="<<(shadowDiag.sunClipmapEnabled?"on":"off")
               <<" pages="<<shadowDiag.sunClipmapPagesDrawn
               <<" draws="<<shadowDiag.sunShadowDraws
               <<" triangles="<<shadowDiag.sunShadowSubmittedTriangles
               <<" shadow_matrix_writes="<<shadowDiag.editorShadowMatrixWritesV1
               <<" shadow_matrix_reuses="<<shadowDiag.editorShadowMatrixReusesV1
               <<" shadow_buffer_reuses="<<shadowDiag.editorShadowBufferReusesV1
               <<" editor_depth="<<(gRenderer->LastEditorDepthFrameV1().pixels?"captured":"unavailable")
               <<" render="<<(firstRenderOk?"ok":"failed")<<"\n"<<std::flush;
    }
    if(args.verifyEditorRender){
        std::vector<std::uint8_t> before,after;
        if(!firstRenderOk||!renderer.LastVerificationFramePixels(before)||before.empty()||!editor.Open(false))return 9;
        editor.Select(0);
        const auto entities=gScene.Enumerate();
        if(entities.empty())return 9;
        // The native probe invokes the exact same projected gizmo, live
        // transaction and history handlers used by the interactive viewport.
        auto original=entities.front().instance.world;
        const auto frame=ViewportFrame(hwnd);
        auto layout=ev::BuildGizmoLayout(ev::GizmoMode::Translate,ev::GizmoSpace::World,original,frame,editor.GizmoRadius());
        std::optional<ev::Pixel> pointer;
        if(layout)for(const auto& shape:layout->shapes)if(shape.handle==ev::GizmoHandle::X&&!shape.filled&&shape.points.size()==2)
            pointer=ev::Pixel{(shape.points[0].x+shape.points[1].x)*.5,(shape.points[0].y+shape.points[1].y)*.5};
        if(!pointer||!editor.ViewportPress(frame,*pointer))return 9;
        editor.ViewportMotion({pointer->x+50,pointer->y});
        editor.EndViewportDrag(false);
        black::math::Mat4 updated;
        if(!gRenderDirty||!gScene.GetTransform(entities.front().handle,updated)||updated.values==original.values||
           !renderer.Render(gScene)||!renderer.LastVerificationFramePixels(after)||after.size()!=before.size()||after==before)return 9;
        std::vector<std::uint8_t> undone;
        if(!editor.ViewportKey('Z',true)||!gScene.GetTransform(entities.front().handle,updated)||updated.values!=original.values||
           !renderer.Render(gScene)||!renderer.LastVerificationFramePixels(undone)||undone!=before)return 9;
        bootLog<<"EDITOR_RENDER_PROBE PASS actual gizmo drag changed framebuffer; undo restored identical pixels\n"<<std::flush;
        // Exercise the real Details controls and render both history directions.
        const HWND detailPanel=editor.Handle();
        SetDlgItemTextW(detailPanel,IDC_EDITOR_ROT_Z,L"45");
        SetDlgItemTextW(detailPanel,IDC_EDITOR_SCALE_X,L"1.5");
        SendMessageW(detailPanel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_APPLY,BN_CLICKED),0);
        std::vector<std::uint8_t> numericFrame,numericRedo;
        if(!gScene.GetTransform(entities.front().handle,updated)||updated.values==original.values||
           !renderer.Render(gScene)||!renderer.LastVerificationFramePixels(numericFrame)||numericFrame==before)return 68;
        if(!editor.ViewportKey('Z',true)||!renderer.Render(gScene)||
           !renderer.LastVerificationFramePixels(undone)||undone!=before)return 69;
        if(!editor.ViewportKey('Y',true)||!renderer.Render(gScene)||
           !renderer.LastVerificationFramePixels(numericRedo)||numericRedo!=numericFrame)return 70;
        if(!editor.ViewportKey('Z',true)||!renderer.Render(gScene)||
           !renderer.LastVerificationFramePixels(undone)||undone!=before)return 71;
        bootLog<<"EDITOR_NUMERIC_TRS_RENDER_PROBE PASS native rotation/scale changed pixels; undo/redo exact bytes="<<before.size()<<"\n"<<std::flush;
        // Actual native gizmo scale and rotation through the shared screen
        // geometry, with byte-exact renderer restoration after each undo.
        editor.ViewportKey('R',false);
        auto scaleLayout=ev::BuildGizmoLayout(ev::GizmoMode::Scale,ev::GizmoSpace::World,original,frame,editor.GizmoRadius());
        std::optional<ev::Pixel> scaleStart,scaleEnd;
        if(scaleLayout)for(const auto& shape:scaleLayout->shapes)if(shape.handle==ev::GizmoHandle::Y&&!shape.filled&&shape.points.size()==2){
            const auto a=shape.points[0],b=shape.points[1];const double dx=b.x-a.x,dy=b.y-a.y,n=std::hypot(dx,dy);
            scaleStart=ev::Pixel{(a.x+b.x)*.5,(a.y+b.y)*.5};
            scaleEnd=ev::Pixel{scaleStart->x+dx/n*50,scaleStart->y+dy/n*50};
        }
        if(!scaleStart||!scaleEnd||!editor.ViewportPress(frame,*scaleStart))return 75;
        editor.ViewportMotion(*scaleEnd);editor.EndViewportDrag(false);
        if(!renderer.Render(gScene)||!renderer.LastVerificationFramePixels(after)||after==before||
           !editor.ViewportKey('Z',true)||!renderer.Render(gScene)||!renderer.LastVerificationFramePixels(undone)||undone!=before)return 76;
        editor.ViewportKey('E',false);
        auto ringLayout=ev::BuildGizmoLayout(ev::GizmoMode::Rotate,ev::GizmoSpace::World,original,frame,editor.GizmoRadius());
        std::optional<ev::Pixel> ringStart,ringEnd;
        if(ringLayout)for(const auto& shape:ringLayout->shapes)if(shape.handle==ev::GizmoHandle::Z&&shape.points.size()==96){
            // Select a visible, non-overlapping point on the actual Z torus.
            for(unsigned i=0;i<96;++i)if(ev::HitGizmoLayout(*ringLayout,ev::GizmoMode::Rotate,shape.points[i])==ev::GizmoHandle::Z){
                ringStart=shape.points[i];ringEnd=shape.points[(i+24)%96];break;
            }
        }
        if(!ringStart||!ringEnd||!editor.ViewportPress(frame,*ringStart))return 77;
        editor.ViewportMotion(*ringEnd);editor.EndViewportDrag(false);
        if(!renderer.Render(gScene)||!renderer.LastVerificationFramePixels(after)||after==before||
           !editor.ViewportKey('Z',true)||!renderer.Render(gScene)||!renderer.LastVerificationFramePixels(undone)||undone!=before)return 78;
        // Relative rotation uses the same scene transaction as the native
        // raw-mouse/edge-wrap path; multiple full revolutions must not stall.
        if(!editor.ViewportPress(frame,*ringStart)||!editor.EnableRelativeRotation())return 123;
        const auto rotation=ev::BeginGizmo(ev::GizmoMode::Rotate,ev::GizmoHandle::Z,ev::GizmoSpace::World,
            original,frame,*ringStart,{},nullptr,editor.GizmoRadius());
        const auto rel=rotation?ev::BeginRelativeRotation(*rotation):std::nullopt;
        if(!rel)return 123;
        const ev::Pixel quarter{rel->tangent.x*rel->pixelsPerRadian*std::numbers::pi/2,
                               rel->tangent.y*rel->pixelsPerRadian*std::numbers::pi/2};
        gEditorRelativeKind=EditorRelativeKind::Rotation;
        for(int i=0;i<9;++i)ApplyEditorRelativeDelta(hwnd,quarter);
        EndEditorRelativePointer();editor.EndViewportDrag(false);
        if(!renderer.Render(gScene)||!renderer.LastVerificationFramePixels(after)||after==before||
           !editor.ViewportKey('Z',true)||!renderer.Render(gScene)||!renderer.LastVerificationFramePixels(undone)||undone!=before)return 124;
        bootLog<<"EDITOR_RELATIVE_ROTATION_PROBE PASS two full turns plus quarter-turn through relative input, actual framebuffer and exact single undo\n"<<std::flush;
        editor.ViewportKey('W',false);
        bootLog<<"EDITOR_GIZMO_VISUAL_PROBE PASS native projected scale and rotate changed pixels; undo byte-exact="<<before.size()<<"\n"<<std::flush;
        black::Camera navCamera{};navCamera.position={0,0,4};
        const auto cameraAnchor=ev::GizmoPivot(original);
        const ev::Pixel cameraStart{frame.viewport.width*.5,frame.viewport.height*.5};
        for(auto mode:{nav::Mode::Orbit,nav::Mode::Pan,nav::Mode::Dolly}){
            const auto gesture=nav::Begin(mode,navCamera,cameraAnchor,frame,cameraStart);
            const auto moved=gesture?nav::Preview(*gesture,{cameraStart.x+90,cameraStart.y+25}):std::nullopt;
            if(!moved)return 80;
            renderer.SetView(moved->View());
            if(!renderer.Render(gScene)||!renderer.LastVerificationFramePixels(after)||after==before)return 81;
            renderer.SetView(frame.view);
            if(!renderer.Render(gScene)||!renderer.LastVerificationFramePixels(undone)||undone!=before)return 82;
        }
        bootLog<<"EDITOR_CAMERA_RENDER_PROBE PASS orbit, pan and dolly render changed pixels; original view restored exact bytes="<<before.size()<<"\n"<<std::flush;
        const auto savedOrbitCamera=gCamera;const auto savedOrbitView=gViewportView;
        gCamera=navCamera;
        const auto orbit=nav::Begin(nav::Mode::Orbit,gCamera,cameraAnchor,frame,cameraStart);
        if(!orbit)return 125;
        gEditorNavigation=*orbit;gEditorRelativeKind=EditorRelativeKind::Orbit;
        const double step=orbit->height*std::numbers::pi/8.;
        const auto orbitStart=nav::Eye(gCamera);
        for(int i=0;i<17;++i)ApplyEditorRelativeDelta(hwnd,{step,0});
        // 17 quarter-turns: four revolutions and another quarter. The
        // cumulative displacement is well beyond the old four-height limit.
        const auto finalOffset=ev::detail::Sub(nav::Eye(gCamera),orbit->anchor);
        const auto initialOffset=ev::detail::Sub(orbitStart,orbit->anchor);
        if(ev::detail::Length(ev::detail::Sub(nav::Eye(gCamera),orbitStart))<.1||
           std::abs(ev::detail::Length(finalOffset)-ev::detail::Length(initialOffset))>1e-3)return 126;
        if(!renderer.Render(gScene)||!renderer.LastVerificationFramePixels(after)||after==before)return 127;
        EndEditorNavigation(hwnd,true);gCamera=savedOrbitCamera;renderer.SetView(gViewportView=savedOrbitView);
        if(!renderer.Render(gScene)||!renderer.LastVerificationFramePixels(undone)||undone!=before)return 128;
        bootLog<<"EDITOR_RELATIVE_ORBIT_PROBE PASS four full turns plus quarter-turn, anchor distance preserved, exact restored pixels\n"<<std::flush;

        std::vector<std::uint8_t> duplicated,removed,restored;
        const auto count=gScene.Size();
        if(!editor.ViewportKey('D',true)||gScene.Size()!=count+1||
           !renderer.Render(gScene)||!renderer.LastVerificationFramePixels(duplicated)||
           duplicated.size()!=before.size()||duplicated==before)return 36;
        if(!editor.ViewportKey(VK_DELETE,false)||gScene.Size()!=count||
           !renderer.Render(gScene)||!renderer.LastVerificationFramePixels(removed)||removed!=before)return 37;
        if(!editor.ViewportKey('Z',true)||gScene.Size()!=count+1||
           !renderer.Render(gScene)||!renderer.LastVerificationFramePixels(restored)||restored!=duplicated)return 38;
        if(!editor.ViewportKey('Z',true)||gScene.Size()!=count||
           !renderer.Render(gScene)||!renderer.LastVerificationFramePixels(removed)||removed!=before)return 39;
        bootLog<<"EDITOR_LIFECYCLE_RENDER_PROBE PASS duplicate changed pixels; delete and both undo steps matched exact framebuffer bytes="<<before.size()<<"\n"<<std::flush;
        editor.Select(0);
        std::vector<std::uint8_t> groupBaseline,groupCopies;
        if(!editor.ViewportKey('D',true)||gScene.Size()!=count+1||
           !renderer.Render(gScene)||!renderer.LastVerificationFramePixels(groupBaseline))return 54;
        const HWND panel=editor.Handle();
        SendDlgItemMessageW(panel,IDC_EDITOR_ENTITIES,LB_SETSEL,TRUE,-1);
        SendDlgItemMessageW(panel,IDC_EDITOR_ENTITIES,LB_SETCARETINDEX,0,0);
        SendMessageW(panel,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_ENTITIES,LBN_SELCHANGE),0);
        const auto groupSize=gScene.Size();
        if(groupSize<2||!editor.ViewportKey('D',true)||gScene.Size()!=groupSize*2||
           !renderer.Render(gScene)||!renderer.LastVerificationFramePixels(groupCopies)||groupCopies==groupBaseline)return 55;
        if(!editor.ViewportKey(VK_DELETE,false)||gScene.Size()!=groupSize||
           !renderer.Render(gScene)||!renderer.LastVerificationFramePixels(removed)||removed!=groupBaseline)return 56;
        if(!editor.ViewportKey('Z',true)||gScene.Size()!=groupSize*2||
           !renderer.Render(gScene)||!renderer.LastVerificationFramePixels(restored)||restored!=groupCopies)return 57;
        if(!editor.ViewportKey('Z',true)||gScene.Size()!=groupSize||
           !renderer.Render(gScene)||!renderer.LastVerificationFramePixels(removed)||removed!=groupBaseline)return 58;
        if(!editor.ViewportKey('Z',true)||gScene.Size()!=count||
           !renderer.Render(gScene)||!renderer.LastVerificationFramePixels(removed)||removed!=before)return 59;
        bootLog<<"EDITOR_GROUP_LIFECYCLE_RENDER_PROBE PASS group="<<groupSize<<" copies changed pixels, deletion and undo framebuffers byte-exact="<<before.size()<<"\n"<<std::flush;
        EditorProbeDocument file;editor.Select(0);
        if(!editor.ViewportKey('D',true)||!renderer.Render(gScene)||!renderer.LastVerificationFramePixels(duplicated)||
           file.path.empty()||!editor.SaveDocument(file.path))return 65;
        file.owned=true;
        if(!editor.ViewportKey(VK_DELETE,false)||!renderer.Render(gScene)||!renderer.LastVerificationFramePixels(removed)||removed==duplicated)return 66;
        auto waitBackgroundLoad=[&](){
            const auto deadline=GetTickCount64()+30000;
            while(editor.LoadPending()&&GetTickCount64()<deadline){
                MSG message{};
                while(PeekMessageW(&message,editor.Handle(),WM_TIMER,WM_TIMER,PM_REMOVE))DispatchMessageW(&message);
                Sleep(10);
            }
            return !editor.LoadPending();
        };
        if(!editor.QueueDocumentLoad(file.path)||!waitBackgroundLoad()||!editor.DocumentLoaded()||
           !renderer.Render(gScene)||!renderer.LastVerificationFramePixels(restored)||restored!=duplicated)return 67;
        bootLog<<"EDITOR_DOCUMENT_RENDER_PROBE PASS saved scene reloaded with fresh identities and exact framebuffer bytes="<<restored.size()<<"\n"<<std::flush;
        {
            EditorProbeDocument portableFile;portableFile.path.replace_extension(L".beproject");
            if(portableFile.path.empty()||!editor.SaveDocument(portableFile.path)){bootLog<<"PORTABLE_RENDER fail Save; weather layers="<<gScene.WeatherV1().fogLayers.size()<<"/"<<gScene.WeatherV1().cloudLayers.size()<<"\n"<<std::flush;return 175;}
            portableFile.owned=true;
            const auto present=gScene.Enumerate();if(present.empty()||!gScene.Remove(present.front().handle)){bootLog<<"PORTABLE_RENDER fail remove\n"<<std::flush;return 175;}
            if(!editor.QueueDocumentLoad(portableFile.path)||!waitBackgroundLoad()||gScene.Size()!=present.size()){
                bootLog<<"PORTABLE_RENDER fail background Load\n"<<std::flush;return 175;}
            if(!renderer.Render(gScene)||!renderer.LastVerificationFramePixels(removed)){bootLog<<"PORTABLE_RENDER fail render "<<renderer.LastError()<<"\n"<<std::flush;return 175;}
            if(removed!=restored){
                std::size_t changed=0;for(std::size_t i=0;i<removed.size()&&i<restored.size();++i)changed+=removed[i]!=restored[i];
                bootLog<<"PORTABLE_RENDER first framebuffer mismatch bytes="<<removed.size()<<"/"<<restored.size()<<" changed="<<changed<<"\n"<<std::flush;
                std::vector<std::uint8_t> second;
                if(renderer.Render(gScene)&&renderer.LastVerificationFramePixels(second)&&second==restored)removed=std::move(second);
                else{
                    const auto packed=black::app::document::ReadFileBytes(portableFile.path);
                    black::Scene cold;black::app::EditorOutlinerV1 coldTree;black::app::document::SourceCatalog coldCatalog;
                    if(!packed||!black::app::document::portable::DecodeProject(*packed,cold,coldTree,coldCatalog)||
                       !renderer.Render(cold)||!renderer.LastVerificationFramePixels(second)||second!=restored){
                        bootLog<<"PORTABLE_RENDER cold framebuffer also differs\n"<<std::flush;return 175;
                    }
                    bootLog<<"PORTABLE_RENDER cold framebuffer exact; live replacement differs\n"<<std::flush;return 175;
                }
            }
            bootLog<<"EDITOR_PORTABLE_RENDER_PROBE PASS embedded project exact restored framebuffer bytes="<<restored.size()<<"\n"<<std::flush;
            // Use a real indexed disk source, place it separately, exercise
            // actual rendered import/undo/redo, and restore the prior scene.
            black::app::document::ProjectAssetCache archive(portableFile.path);
            const auto importedMesh=archive.AcquireMesh(1);const auto originalEntities=gScene.Enumerate();
            if(!importedMesh||originalEntities.empty())return 175;
            auto placement=originalEntities.front().instance.world;placement.at(3,0)-=.75f;
            std::vector<std::uint8_t> importedPixels,revertedPixels,redoPixels;
            if(!editor.ImportPortableAsset(importedMesh,L"Imported render mesh",placement)||
               !renderer.Render(gScene)||!renderer.LastVerificationFramePixels(importedPixels)||importedPixels==restored||
               !editor.ViewportKey('Z',true)||!renderer.Render(gScene)||!renderer.LastVerificationFramePixels(revertedPixels)||revertedPixels!=restored||
               !editor.ViewportKey('Y',true)||!renderer.Render(gScene)||!renderer.LastVerificationFramePixels(redoPixels)||redoPixels!=importedPixels||
               !editor.ViewportKey('Z',true)||!renderer.Render(gScene)||!renderer.LastVerificationFramePixels(revertedPixels)||revertedPixels!=restored||
               gScene.Size()!=originalEntities.size())return 175;
            editor.Select(0);
            bootLog<<"EDITOR_PROJECT_IMPORT_RENDER PASS changed pixels, exact undo and redo "<<restored.size()<<" bytes\n"<<std::flush;
            // Two independent embedded scenes must actually render after a
            // live switch, not just deserialize their scene metadata.
            std::vector<std::uint8_t> emptyFrame,mainFrame;
            if(!editor.EnableProjectManifest()||!editor.AddProjectScene(L"Empty level")||
               !editor.QueueSceneSwitch(2)||!waitBackgroundLoad()||editor.ActiveSceneId()!=2||gScene.Size()!=0||!renderer.Render(gScene)||
               !renderer.LastVerificationFramePixels(emptyFrame)||emptyFrame==restored){
                bootLog<<"EDITOR_PROJECT_MANIFEST_RENDER fail empty switch "<<renderer.LastError()<<"\n"<<std::flush;return 176;
            }
            if(!editor.QueueSceneSwitch(1)||!waitBackgroundLoad()||editor.ActiveSceneId()!=1||gScene.Size()!=originalEntities.size()||
               !renderer.Render(gScene)||!renderer.LastVerificationFramePixels(mainFrame)||mainFrame!=restored){
                bootLog<<"EDITOR_PROJECT_MANIFEST_RENDER fail restored switch "<<renderer.LastError()<<"\n"<<std::flush;return 176;
            }
            editor.Select(0);
            bootLog<<"EDITOR_PROJECT_MANIFEST_RENDER PASS real scene switch and exact restored framebuffer bytes="<<mainFrame.size()<<"\n"<<std::flush;
            {
                EditorProbeDocument semantic;if(semantic.path.empty())return 177;semantic.path.replace_extension(L".beproject");
                if(!editor.SaveSemanticProject(semantic.path))return 177;semantic.owned=true;
                if(!editor.QueueSceneSwitch(2)||!waitBackgroundLoad()||editor.ActiveSceneId()!=2||
                   !editor.QueueDocumentLoad(semantic.path)||!waitBackgroundLoad()||editor.ActiveSceneId()!=1||!renderer.Render(gScene)||
                    !renderer.LastVerificationFramePixels(mainFrame)||mainFrame!=restored)return 177;
                bootLog<<"EDITOR_PROJECT_V8_RENDER PASS semantic project cold reopen exact framebuffer bytes="<<mainFrame.size()<<"\n"<<std::flush;
            }
            {
                namespace recovery=black::app::document::recovery;
                EditorProbeDocument probe;if(probe.path.empty())return 177;
                auto folder=probe.path;folder.replace_extension(L".recovery-render-probe");
                if(!CreateDirectoryW(folder.c_str(),nullptr))return 177;
                struct Guard{std::filesystem::path folder;~Guard(){if(auto files=recovery::List(folder))for(const auto& row:*files)(void)recovery::DeleteExpected(folder,row.path);RemoveDirectoryW(folder.c_str());}} guard{folder};
                editor.ConfigureRecoveryDirectory(folder);
                if(!editor.QueueRecoverySnapshot())return 177;
                // Exercise the same WM_TIMER completion path as the real editor.
                const auto deadline=GetTickCount64()+30000;
                while(editor.SavePending()&&GetTickCount64()<deadline){
                    MSG message{};
                    while(PeekMessageW(&message,editor.Handle(),WM_TIMER,WM_TIMER,PM_REMOVE))DispatchMessageW(&message);
                    Sleep(10);
                }
                if(editor.SavePending()||editor.RecoveryPath().empty())return 177;
                const auto snapshot=editor.RecoveryPath();
                if(!editor.QueueSceneSwitch(2)||!waitBackgroundLoad()||editor.ActiveSceneId()!=2||
                   !editor.QueueDocumentLoad(snapshot,true)||!waitBackgroundLoad()||editor.ActiveSceneId()!=1||!editor.HasUnsavedEdits()||
                   editor.SaveCurrentDocument()||!renderer.Render(gScene)||!renderer.LastVerificationFramePixels(mainFrame)||mainFrame!=restored)return 177;
                editor.Select(0);
                bootLog<<"EDITOR_RECOVERY_RENDER PASS restored managed snapshot as unsaved, exact framebuffer bytes="<<mainFrame.size()<<"\n"<<std::flush;
            }



        }

        // Real renderer presentation gate: an unapplied CPU transform cannot
        // advance a picker or overlay until the matching GPU frame completes.
        renderer.SetEditorFrameCompletionV1(true);editor.EnablePresentationSync(true);
        const auto frameNow=ViewportFrame(hwnd);
        auto present=[&](){
            const auto stamp=editor.CapturePresentation(ViewportFrame(hwnd));
            return renderer.Render(gScene)&&editor.PublishPresentedFrame(stamp,renderer.Diagnostics().frameSerial,ViewportFrame(hwnd),renderer.LastEditorDepthFrameV1());
        };
        if(!present()||!editor.ViewportFrameReady(frameNow))return 91;
        std::vector<std::uint8_t> coherentBefore,coherentAfter,coherentRestore;
        if(!renderer.LastVerificationFramePixels(coherentBefore))return 91;
        const auto entity=gScene.Enumerate().front();
        auto newWorld=entity.instance.world;newWorld.at(3,0)+=.45f;
        if(!gScene.UpdateTransform(entity.handle,newWorld)||editor.ViewportFrameReady(frameNow))return 92;
        const auto pendingRevision=gScene.Revision();
        if(editor.ViewportPress(frameNow,{20,20})||gScene.Revision()!=pendingRevision)return 92;
        if(!present()||!editor.ViewportFrameReady(frameNow)||
           !renderer.LastVerificationFramePixels(coherentAfter)||coherentAfter==coherentBefore)return 93;
        if(!gScene.UpdateTransform(entity.handle,entity.instance.world)||editor.ViewportFrameReady(frameNow)||
           !present()||!renderer.LastVerificationFramePixels(coherentRestore)||coherentRestore!=coherentBefore)return 94;
        // A sky-only revision must be classified even on a renderer with
        // the baked sky disabled; it must not freeze the old backbuffer.
        if(!gScene.SetBakedSkyLayerV1(gScene.BakedSkyLayerV1())||editor.ViewportFrameReady(frameNow)||
           !present()||!renderer.LastVerificationFramePixels(coherentRestore)||coherentRestore!=coherentBefore)return 95;
        auto staleFrame=frameNow;staleFrame.viewport.width+=1;
        if(editor.ViewportFrameReady(staleFrame))return 96;
        editor.InvalidatePresentedFrame();
        if(editor.ViewportFrameReady(frameNow)||!present()||!editor.ViewportFrameReady(frameNow))return 97;
        editor.Select(0);
        if(!editor.ViewportKey('W',false)||!present())return 100;
        const auto dragEntity=gScene.Enumerate().front();
        const auto pivot=editor.SelectionPivot();
        if(!pivot)return 100;
        const auto dragLayout=ev::BuildGizmoLayout(ev::GizmoMode::Translate,ev::GizmoSpace::World,
            dragEntity.instance.world,frameNow,editor.GizmoRadius(),nullptr,pivot);
        std::optional<ev::Pixel> dragStart;
        if(dragLayout)for(const auto& shape:dragLayout->shapes)
            if(shape.handle==ev::GizmoHandle::X&&!shape.filled&&shape.points.size()==2)
                dragStart=ev::Pixel{(shape.points[0].x+shape.points[1].x)*.5,(shape.points[0].y+shape.points[1].y)*.5};
        if(!dragStart||!renderer.LastVerificationFramePixels(coherentBefore))return 101;
        // A sky revision with identical pixels forces the pending-frame path.
        if(!gScene.SetBakedSkyLayerV1(gScene.BakedSkyLayerV1())||editor.ViewportFrameReady(frameNow))return 102;
        black::app::editor_presentation::DeferredPointer deferred;
        const auto queuedStamp=editor.CapturePresentation(frameNow);
        if(!deferred.Begin(queuedStamp,*dragStart,false,false,editor.InteractionRevision()))return 102;
        deferred.Motion({dragStart->x+15,dragStart->y});
        deferred.Release({dragStart->x+50,dragStart->y});
        if(!present())return 103;
        auto pending=deferred.Take(queuedStamp,editor.InteractionRevision());
        if(!pending||!pending->released||!editor.ReplayDeferredPress(*pending)||editor.Dragging())return 104;
        black::math::Mat4 moved{};
        if(!gScene.GetTransform(dragEntity.handle,moved)||moved.values==dragEntity.instance.world.values||
           !present()||!renderer.LastVerificationFramePixels(coherentAfter)||coherentAfter==coherentBefore)return 105;
        // Recreate the real startup regression: the gameplay focus bit is
        // false even though the editor receives its own Win32 messages.
        gEditingViewport=true;gInput.Focus(false);gEditorImeComposing=false;
        SyncWorkspaceToolbar();
        const HWND focusTool=GetDlgItem(gWorkspace,IDC_EDITOR_MODE_TRANSLATE);
        auto fileHasEnabled=[&](UINT id){const HMENU menu=BuildWorkspaceMenu(kMenuFile);
            if(!menu)return false;const auto state=GetMenuState(menu,id,MF_BYCOMMAND);DestroyMenu(menu);return state!=UINT(-1)&&!(state&MF_GRAYED);};
        if(!focusTool||!fileHasEnabled(IDC_EDITOR_UNDO_ENTITY)||GetDlgItem(gWorkspace,IDC_EDITOR_UNDO_ENTITY)||GetDlgItem(gWorkspace,IDC_EDITOR_SAVE_AS))return 110;
        SendMessageW(gWorkspace,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_UNDO_ENTITY,BN_CLICKED),0);
        if(!present()||!renderer.LastVerificationFramePixels(coherentRestore)||coherentRestore!=coherentBefore||
           !fileHasEnabled(IDC_EDITOR_REDO_ENTITY))return 111;
        SendMessageW(gWorkspace,WM_COMMAND,MAKEWPARAM(IDC_EDITOR_REDO_ENTITY,BN_CLICKED),0);
        std::vector<std::uint8_t> toolbarRedo;
        if(!present()||!renderer.LastVerificationFramePixels(toolbarRedo)||toolbarRedo!=coherentAfter)return 112;
        BYTE oldKeys[256]{},keys[256]{};
        if(!GetKeyboardState(oldKeys))return 113;
        struct RestoreKeyboard{BYTE* keys;~RestoreKeyboard(){SetKeyboardState(keys);}} restoreKeyboard{oldKeys};
        keys[VK_CONTROL]=keys[VK_LCONTROL]=0x80;
        if(!SetKeyboardState(keys))return 113;
        SendMessageW(hwnd,WM_KEYDOWN,'Z',0);
        if(!present()||!renderer.LastVerificationFramePixels(coherentRestore)||coherentRestore!=coherentBefore)return 114;
        keys[VK_SHIFT]=keys[VK_LSHIFT]=0x80;SetKeyboardState(keys);
        SendMessageW(hwnd,WM_KEYDOWN,'Z',0);
        if(!present()||!renderer.LastVerificationFramePixels(toolbarRedo)||toolbarRedo!=coherentAfter)return 115;
        keys[VK_SHIFT]=keys[VK_LSHIFT]=0;SetKeyboardState(keys);
        MSG shortcut{};shortcut.hwnd=focusTool;shortcut.message=WM_KEYDOWN;shortcut.wParam='Z';
        if(!EditorWorkspaceShortcut(shortcut)||!present()||
           !renderer.LastVerificationFramePixels(coherentRestore)||coherentRestore!=coherentBefore)return 116;
        SetKeyboardState(oldKeys);
        bootLog<<"EDITOR_KEYBOARD_HISTORY_PROBE PASS actual workspace Undo/Redo, Ctrl+Z, Ctrl+Shift+Z and toolbar-focused shortcut with stale gameplay focus\n"<<std::flush;
        // Actual WM_KEYDOWN/UP handler, not direct writes to the fly-key
        // array. Simulate a 100 ms interval and render the translated camera.
        const auto savedCamera=gCamera;const auto savedView=gViewportView;
        gCamera.position={0,0,4};gCamera.yaw=0;gCamera.pitch=0;
        UpdateCameraView(hwnd);if(!present())return 117;
        std::vector<std::uint8_t> navigationBefore,navigationAfter;
        if(!renderer.LastVerificationFramePixels(navigationBefore))return 117;
        gEditorFlyKeys.fill(false);gEditorFlyClock=false;gLooking=true;
        const auto startCamera=gCamera.position;
        SendMessageW(hwnd,WM_KEYDOWN,'W',0);
        if(!gEditorFlyKeys['W'])return 118;
        AdvanceEditorFly(hwnd,gEditorFlyTick+100);
        SendMessageW(hwnd,WM_KEYUP,'W',0);gLooking=false;gEditorFlyClock=false;
        if(gEditorFlyKeys['W']||std::abs(gCamera.position.z-startCamera.z+.3f)>1e-4)return 119;
        const auto arrowStart=gCamera.position;
        SendMessageW(hwnd,WM_KEYDOWN,VK_RIGHT,0);
        if(!gEditorFlyKeys[VK_RIGHT])return 120;
        AdvanceEditorFly(hwnd,gEditorFlyTick+100);
        SendMessageW(hwnd,WM_KEYUP,VK_RIGHT,0);
        if(gEditorFlyKeys[VK_RIGHT]||std::abs(gCamera.position.x-arrowStart.x-.3f)>1e-4||
           !present()||!renderer.LastVerificationFramePixels(navigationAfter)||navigationAfter==navigationBefore)return 121;
        gCamera=savedCamera;renderer.SetView(gViewportView=savedView);gEditorFlyKeys.fill(false);gEditorFlyClock=false;
        if(!present()||!renderer.LastVerificationFramePixels(coherentRestore)||coherentRestore!=coherentBefore)return 122;
        bootLog<<"EDITOR_NATIVE_NAVIGATION_PROBE PASS actual W/arrow key messages, camera translation, rendered pixel change and exact restoration; stale gameplay focus ignored\n"<<std::flush;
        gEditingViewport=false;
        bootLog<<"EDITOR_DEFERRED_DRAG_PROBE PASS queued press/motion/release, actual scene transform and exact pixel undo\n"<<std::flush;
        gRenderDirty=false;
        SendMessageW(hwnd,WM_SIZE,SIZE_RESTORED,MAKELPARAM(static_cast<unsigned>(frameNow.viewport.width),static_cast<unsigned>(frameNow.viewport.height)));
        if(!editor.ViewportFrameReady(frameNow)||gRenderDirty)return 109;
        black::app::editor_presentation::DeferredPointer oldToolPress;
        const auto sameImage=editor.CapturePresentation(frameNow);
        if(!oldToolPress.Begin(sameImage,{30,40},false,false,editor.InteractionRevision()))return 166;
        if(!editor.ViewportKey('E',false)||!editor.ViewportFrameReady(frameNow)||gRenderDirty||
           oldToolPress.Take(editor.CapturePresentation(frameNow),editor.InteractionRevision()))return 166;
        if(!editor.ViewportKey('E',false)||gRenderDirty||
           !editor.ViewportKey('H',false)||gRenderDirty||
           !editor.ViewportKey('W',false)||gRenderDirty)return 109;
        bootLog<<"EDITOR_UI_ONLY_PROBE PASS tool and overlay changes reuse the completed frame\n"<<std::flush;

        bootLog<<"EDITOR_PRESENTATION_PROBE PASS pending transforms and sky changes withheld; completed frame, resize and failure gates; exact restored bytes="<<coherentRestore.size()<<"\n"<<std::flush;
        // Real renderer depth proof: a rear quad and an asymmetric foreground
        // quadrant. The depth sample must come from the scene pass, not the
        // later tone-map depth clear; row orientation is independently checked.
        namespace eo=ev::selection_outline;
        const auto depthFrame=ViewportFrame(hwnd);
        const auto invDepth=ev::detail::Inverse(ev::detail::MultiplyDouble(depthFrame.view,depthFrame.projection));
        if(!invDepth)return 135;
        const auto makeQuad=[&](double l,double r,double bottom,double top,double z){
            auto mesh=std::make_shared<black::MeshData>();
            for(const auto p:std::array<ev::Point3,4>{{{l,bottom,z},{r,bottom,z},{r,top,z},{l,top,z}}}){
                const auto world=ev::detail::Unproject(p,*invDepth);
                if(!world)return std::shared_ptr<black::MeshData>{};
                mesh->vertices.push_back({{float(world->x),float(world->y),float(world->z)},{1,1,1}});
            }
            mesh->indices={0,1,2,0,2,3};return mesh;
        };
        auto rear=makeQuad(-.6,.6,-.6,.6,.9),front=makeQuad(-.6,0,0,.6,.8);
        black::Scene depthScene;
        if(!rear||!front)return 135;
        const auto rearHandle=depthScene.Add(black::MeshInstance{rear}),frontHandle=depthScene.Add(black::MeshInstance{front});
        if(!rearHandle||!frontHandle)return 135;
        if(!renderer.Render(depthScene)){bootLog<<"EDITOR_DEPTH_PROBE render error "<<renderer.LastError()<<"\n";return 136;}
        const auto d=renderer.LastEditorDepthFrameV1();
        if(!d.pixels||d.serial!=renderer.Diagnostics().frameSerial||d.width!=unsigned(depthFrame.viewport.width)||
           d.height!=unsigned(depthFrame.viewport.height)||d.rowFloats<d.width)return 137;
        const auto sample=[&](const black::EditorDepthFrameV1& a,double x,double y){
            return (*a.pixels)[std::size_t(unsigned((1-y)*.5*a.height))*a.rowFloats+unsigned((x+1)*.5*a.width)];
        };
        const auto tl=sample(d,-.3,.3),tr=sample(d,.3,.3),bl=sample(d,-.3,-.3),bg=sample(d,.8,.8);
        bootLog<<"EDITOR_DEPTH_PROBE samples "<<tl<<" "<<tr<<" "<<bl<<" "<<bg<<"\n"<<std::flush;
        if(std::abs(tl-.8f)>2e-5f||std::abs(tr-.9f)>2e-5f||std::abs(bl-.9f)>2e-5f||std::abs(bg-1.f)>2e-5f)return 138;
        const eo::Source selectedRear{rear,black::math::Identity(),std::nullopt};
        const auto xrayDepth=eo::Build(std::span{&selectedRear,1},depthFrame);
        const auto visibleDepth=eo::Build(std::span{&selectedRear,1},depthFrame,{},eo::DepthImage{*d.pixels,d.width,d.height,d.rowFloats});
        if(!visibleDepth.depthTested||!visibleDepth.occludedSamples||visibleDepth.filledPixels*100<xrayDepth.filledPixels*72||
           visibleDepth.filledPixels*100>xrayDepth.filledPixels*78)return 139;
        std::vector<std::uint8_t> depthOn,depthOff;
        if(!renderer.LastVerificationFramePixels(depthOn))return 140;
        // #10: sloping irregular source and a real foreground patch fully
        // inside its silhouette. Preserve the actual framebuffer/opaque
        // depth proof, and require the overlay mask to never invent interior
        // contours on the selected geometry.
        const auto verifyIrregularOutline=[&]()->int{
            auto rock=std::make_shared<black::MeshData>();
            for(const auto point:std::array<ev::Point3,6>{{{-.7,-.5,.9},{.4,-.65,.91},
                {.7,.1,.92},{.3,.65,.90},{-.6,.4,.91},{0,0,.86}}}){
                const auto world=ev::detail::Unproject(point,*invDepth);
                if(!world)return 168;
                rock->vertices.push_back({{float(world->x),float(world->y),float(world->z)},{.7f,.6f,.5f}});
            }
            rock->indices={0,1,5,1,2,5,2,3,5,3,4,5,4,0,5};
            auto pocket=makeQuad(-.10,.10,-.10,.10,.80);
            if(!pocket)return 168;
            black::Scene rockScene;
            const auto rockHandle=rockScene.Add(black::MeshInstance{rock});
            if(!rockHandle||!renderer.Render(rockScene))return 168;
            std::vector<std::uint8_t> bare,obstructed,rockRestored;
            if(!renderer.LastVerificationFramePixels(bare)||bare.empty())return 168;
            eo::Source selectedRock{rock,black::math::Identity(),std::nullopt};
            const auto silhouette=eo::Build(std::span{&selectedRock,1},depthFrame);
            const auto bareDepth=renderer.LastEditorDepthFrameV1();
            if(!bareDepth.pixels||silhouette.edgePixels==0)return 168;
            const auto bareMask=eo::Build(std::span{&selectedRock,1},depthFrame,{},
                eo::DepthImage{*bareDepth.pixels,bareDepth.width,bareDepth.height,bareDepth.rowFloats});
            if(!bareMask.depthTested||bareMask.edgePixels==0)return 168;
            const auto patch=rockScene.Add(black::MeshInstance{pocket});
            if(!patch||!renderer.Render(rockScene)||!renderer.LastVerificationFramePixels(obstructed)||
               obstructed==bare)return 168;
            const auto patchDepth=renderer.LastEditorDepthFrameV1();
            if(!patchDepth.pixels||std::abs(sample(patchDepth,0,0)-.8f)>2e-5f)return 168;
            const auto mask=eo::Build(std::span{&selectedRock,1},depthFrame,{},
                eo::DepthImage{*patchDepth.pixels,patchDepth.width,patchDepth.height,patchDepth.rowFloats});
            std::size_t fragments=0;
            for(std::size_t i=0;i<mask.edge.size();++i)fragments+=bool(mask.edge[i]&&!silhouette.edge[i]);
            if(!mask.depthTested||mask.occludedSamples==0||mask.filledPixels>=bareMask.filledPixels||
               fragments!=0||mask.edgePixels==0||mask.edge!=bareMask.edge)return 168;
            if(!rockScene.Remove(patch)||!renderer.Render(rockScene)||
               !renderer.LastVerificationFramePixels(rockRestored)||rockRestored!=bare)return 168;
            bootLog<<"EDITOR_IRREGULAR_OUTLINE_PROBE PASS real framebuffer changed and restored "
                   <<bare.size()<<" bytes; silhouette="<<silhouette.edgePixels
                   <<" occludedSamples="<<mask.occludedSamples<<" internalFragments="<<fragments<<"\n"<<std::flush;
            if(!renderer.Render(depthScene)||!renderer.LastVerificationFramePixels(rockRestored)||rockRestored!=depthOn)return 168;
            return 0;
        };
        // Real rendering-mode proof: actual opaque depth, hidden-object
        // removal/restoration, and native line rasterization (no screen overlay).
        using Mode=black::EditorViewportModeV1;
        bool visibilityDirty=false;
        black::app::SceneEditorWindow visibilityEditor(instance,hwnd,depthScene,visibilityDirty);
        const auto visibilityFail=[&](const char* reason){bootLog<<"EDITOR_DISPLAY_POLICY_PROBE fail: "<<reason<<" "<<renderer.LastError()<<"\n"<<std::flush;return 150;};
        if(!visibilityEditor.Open(false))return visibilityFail("open");
        auto visibilityPrefs=black::app::editor_preferences::Settings::Legacy();
        visibilityPrefs.objectTags=true;visibilityPrefs.xray=true;
        if(!visibilityEditor.ApplyPreferences(visibilityPrefs)||
           !visibilityEditor.SetObjectTags(frontHandle,{black::app::object_tags::CustomIcon::Rock,{L"foreground"}}))return visibilityFail("preferences/tags");
        visibilityEditor.EnablePresentationSync(true);
        const auto revision=depthScene.Revision();
        const auto renderedStamp=visibilityEditor.CapturePresentation(depthFrame);
        if(visibilityEditor.SetViewportRenderMode(renderer,static_cast<Mode>(99)))return visibilityFail("invalid mode accepted");
        if(!visibilityEditor.SetViewportRenderMode(renderer,Mode::VertexColor))return visibilityFail("vertex color mode");
        if(visibilityEditor.CurrentPickCoverage()!=ev::PickCoverage::Geometry||
           black::app::editor_presentation::SameStamp(renderedStamp,visibilityEditor.CapturePresentation(depthFrame)))return visibilityFail("mode/presentation stamp");
        if(!renderer.Render(depthScene))return visibilityFail("vertex color render");
        if(!visibilityEditor.PublishPresentedFrame(visibilityEditor.CapturePresentation(depthFrame),renderer.Diagnostics().frameSerial,depthFrame,renderer.LastEditorDepthFrameV1()))return visibilityFail("publish frame");
        auto rawDepth=renderer.LastEditorDepthFrameV1();std::vector<std::uint8_t> raw,hidden,wire;
        if(!rawDepth.pixels||std::abs(sample(rawDepth,-.45,.42)-.8f)>2e-5f||
            !renderer.LastVerificationFramePixels(raw)||raw.empty())return 151;
        const black::EntityHandle stale{frontHandle.index,frontHandle.generation+1};
        const auto beforeHide=visibilityEditor.CapturePresentation(depthFrame);
        black::app::editor_presentation::DeferredPointer oldClick;
        if(!oldClick.Begin(beforeHide,{50,50},false)||renderer.SetEditorHiddenEntitiesV1(depthScene,std::span{&stale,1})||
           !visibilityEditor.ToggleTagGroup(renderer,std::wstring_view(L"foreground"))||
           visibilityEditor.VisibleInViewport(frontHandle)||!visibilityEditor.VisibleInViewport(rearHandle)||
           depthScene.Revision()!=revision||visibilityEditor.ViewportFrameReady(depthFrame)||
           oldClick.Take(visibilityEditor.CapturePresentation(depthFrame))||
           !renderer.Render(depthScene)||
           !visibilityEditor.PublishPresentedFrame(visibilityEditor.CapturePresentation(depthFrame),renderer.Diagnostics().frameSerial,depthFrame,renderer.LastEditorDepthFrameV1()))return 152;
        // The same pixel on the real rendered hidden scene must pick the rear.
        const ev::Pixel visiblePoint{depthFrame.viewport.x+depthFrame.viewport.width*.275,depthFrame.viewport.y+depthFrame.viewport.height*.29};
        if(!visibilityEditor.ViewportKey('Q',false))return 163;
        (void)visibilityEditor.ViewportPress(depthFrame,visiblePoint);
        if(visibilityEditor.PrimarySelectionHandle()!=rearHandle)return 163;
        auto hiddenDepth=renderer.LastEditorDepthFrameV1();
        if(!hiddenDepth.pixels||std::abs(sample(hiddenDepth,-.45,.42)-.9f)>2e-5f||
           !renderer.LastVerificationFramePixels(hidden)||hidden.empty())return 152;
        auto hiddenTransform=black::math::Identity();hiddenTransform.at(3,0)=1000;
        if(!depthScene.UpdateTransform(frontHandle,hiddenTransform)||!visibilityEditor.SyncViewportVisibility(renderer)||!renderer.Render(depthScene)||
           !depthScene.UpdateTransform(frontHandle,black::math::Identity())||!visibilityEditor.ToggleTagGroup(renderer,std::nullopt)||
           !renderer.Render(depthScene)||!renderer.LastVerificationFramePixels(hidden)||hidden!=raw||
           !visibilityEditor.PublishPresentedFrame(visibilityEditor.CapturePresentation(depthFrame),renderer.Diagnostics().frameSerial,depthFrame,renderer.LastEditorDepthFrameV1()))return 153;
        (void)visibilityEditor.ViewportPress(depthFrame,visiblePoint);
        if(visibilityEditor.PrimarySelectionHandle()!=frontHandle)return 163;
        // Turning the feature off restores the actual renderer visibility,
        // not only the rows or overlay. The same authored metadata remains.
        if(!visibilityEditor.ToggleTagGroup(renderer,std::wstring_view(L"foreground"))||
           !renderer.Render(depthScene))return 164;
        // Exit clears renderer overrides. Re-enter without a Scene edit and
        // prove editor metadata is re-synchronized, rather than trusting the
        // old revision cursor from the previous session.
        if(!visibilityEditor.SetViewportRenderMode(renderer,Mode::Rendered))return 167;
        visibilityEditor.EnablePresentationSync(false);renderer.SetEditorFrameCompletionV1(false);
        renderer.SetEditorFrameCompletionV1(true);visibilityEditor.EnablePresentationSync(true);
        if(!visibilityEditor.SetViewportRenderMode(renderer,Mode::VertexColor)||!visibilityEditor.SyncViewportVisibility(renderer)||
           !renderer.Render(depthScene)||!renderer.LastEditorDepthFrameV1().pixels||
           std::abs(sample(renderer.LastEditorDepthFrameV1(),-.45,.42)-.9f)>2e-5f)return 167;
        visibilityPrefs.objectTags=false;
        if(!visibilityEditor.ApplyPreferences(visibilityPrefs)||!visibilityEditor.SyncViewportVisibility(renderer)||
           !visibilityEditor.VisibleInViewport(frontHandle)||!renderer.Render(depthScene)||
           !renderer.LastVerificationFramePixels(hidden)||hidden!=raw)return 164;
        if(renderer.SupportsEditorWireframeV1()){
            if(!visibilityEditor.SetViewportRenderMode(renderer,Mode::Wireframe)||visibilityEditor.CurrentPickCoverage()!=ev::PickCoverage::Geometry||!renderer.Render(depthScene))return 154;
            const auto lineDepth=renderer.LastEditorDepthFrameV1();
            if(!lineDepth.pixels||std::abs(sample(lineDepth,-.45,.42)-1.f)>2e-5f||
              !renderer.LastVerificationFramePixels(wire)||wire==raw)return 154;
            bootLog<<"EDITOR_VIEWPORT_MODE_PROBE native wireframe actual sparse depth\n"<<std::flush;
        }else bootLog<<"EDITOR_VIEWPORT_MODE_PROBE wireframe unavailable on current adapter\n"<<std::flush;
        if(!visibilityEditor.SetViewportRenderMode(renderer,Mode::Rendered)||visibilityEditor.CurrentPickCoverage()!=ev::PickCoverage::AuthoredCutout||!renderer.Render(depthScene)||
          !renderer.LastVerificationFramePixels(depthOff)||depthOff!=depthOn)return 155;
        bootLog<<"EDITOR_DISPLAY_POLICY_PROBE PASS actual tagged hide/show and re-entry, stale deferred click denied, mode-specific picking and exact rear/front selection\n"<<std::flush;
        bootLog<<"EDITOR_VIEWPORT_MODE_PROBE PASS real unlit mesh depth, exact hidden-handle filtering, hidden transform and framebuffer restore\n"<<std::flush;
        if(const int outlineResult=verifyIrregularOutline();outlineResult!=0)return outlineResult;
        renderer.SetEditorFrameCompletionV1(false);
        if(!renderer.Render(depthScene)||renderer.LastEditorDepthFrameV1().pixels||
           !renderer.LastVerificationFramePixels(depthOff)||depthOff!=depthOn||sample(d,-.3,.3)!=tl)return 140;
        bootLog<<"EDITOR_DEPTH_PROBE PASS actual opaque depth quadrant occlusion; projected samples "<<xrayDepth.filledPixels<<" -> "<<visibleDepth.filledPixels
               <<"; unchanged framebuffer bytes="<<depthOff.size()<<"; retained snapshot immutable\n"<<std::flush;
        return 0;
    }
    if(args.editor&&!editor.Open()) {
        AppError(hwnd,L"Could not open scene editor.",L"Black Engine editor",false);
        return 2;
    }
    if(args.editor&&gWorkspace){LayoutWorkspace();SyncWorkspaceToolbar();SetFocus(hwnd);}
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
        if(firstRenderOk)SetAppStatus(hwnd, bootTitle);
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
        const auto waitNow=clock::now();
        const bool editorFrameDue=gEditingViewport&&!gResizeFailed&&gRenderDirty&&gRenderRetry.Ready(waitNow);
        const DWORD waitMs = gMinimized ? INFINITE : editorFrameDue ? 0u : gRenderRetry.WaitMs(waitNow,
            Moving(hwnd) || gGamepadConnected ? 16u : animatedCloud&&!gEditingViewport&&!gReducedMotion ? 33u :
            gInput.AcceptsGameplay() ? 100u : 1000u);
        const DWORD result = MsgWaitForMultipleObjectsEx(0,nullptr,waitMs,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        if (result == WAIT_FAILED) {
            AppError(hwnd,L"MsgWaitForMultipleObjects failed, Win32 "+std::to_wstring(GetLastError()),L"Black Engine",false);
            break;
        }
        const auto inputStart=clock::now();unsigned inputMessages=0;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { running = false; break; }
            if(!EditorWorkspaceShortcut(msg)&&!editor.HandleMessage(msg)){TranslateMessage(&msg); DispatchMessageW(&msg);}
            // Continuous pointer input must not starve the renderer. Coalesce
            // a short burst, then publish the same revision to every visual.
            if(gEditingViewport&&gRenderDirty&&
               (++inputMessages>=32||clock::now()-inputStart>=std::chrono::milliseconds(8)))break;
        }
        if (!running) break;
        if(gEditingViewport&&!editor.ViewportActive()&&!editor.DocumentLoaded()&&!editor.Docked()){
            ResetInput(hwnd);gCamera=gGameplayCamera;gEditingViewport=false;
            (void)renderer.SetEditorHiddenEntitiesV1(gScene,{});(void)editor.SetViewportRenderMode(renderer,black::EditorViewportModeV1::Rendered);gWorkspaceViewMode=black::EditorViewportModeV1::Rendered;
            editor.EnablePresentationSync(false);renderer.SetEditorFrameCompletionV1(false);UpdateCameraView(hwnd);
        }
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
            if(!gEditingViewport&&(yawInput||pitchInput)) {
                gCamera.Look(yawInput*1.6f*lookDt,pitchInput*1.6f*lookDt);
                UpdateCameraView(hwnd);
            }

            if(gEditingViewport){
                AdvanceEditorFly(hwnd,GetTickCount());
            } else if (gProjectHorizonDemo) {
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
        if(animatedCloud && !gEditingViewport && !gReducedMotion && !gMinimized && !gResizeFailed) {
            if(!renderer.SetWeatherTimeSecondsV1(std::chrono::duration<float>(now-weatherStart).count()))
                gResizeFailed=true;
            else gRenderDirty=true;
        }
        if(proofPath.empty() && !gEditingViewport && !gReducedMotion && gProjectHorizonDemo && gScene.BakedSkyLayerV1().enabled &&
           !gMinimized && !gResizeFailed && now-lastCloudPaint>=std::chrono::milliseconds(65)) {
            if(!renderer.SetWeatherTimeSecondsV1(std::chrono::duration<float>(now-weatherStart).count()))
                gResizeFailed=true;
            else {gRenderDirty=true;lastCloudPaint=now;}
        }
        // A new edit (including Undo or camera movement) is a new frame,
        // not another retry of the failed one. Never leave the editor stuck
        // on a stale image after the bounded retry budget for an old revision.
        if(gEditingViewport&&failedEditorFrame&&
           !black::app::editor_presentation::SameStamp(*failedEditorFrame,
               editor.CapturePresentation(ViewportFrame(hwnd)))){
            failedEditorFrame.reset();gRenderRetry.Reset();gRenderDirty=true;
        }
        if (!gMinimized && !gResizeFailed && gRenderRetry.Ready(now) && (gRenderDirty||!proofPath.empty())) {
            if(!proofPath.empty()){
                const float aspect=float(client.right)/float(client.bottom);
                renderer.SetProjection(gViewportProjection=black::math::PerspectiveFovRH(1.05f,aspect,.12f,5000.f));
                renderer.SetView(gViewportView=black::math::LookAtRH({-10,39,-24},{-.2f,40,4},{0,1,0}));
            }
            if(gEditingViewport&&!editor.SyncViewportVisibility(renderer)){
                reportRenderFailure(clock::now(),"Editor tag visibility reconciliation failed; previous frame preserved");continue;
            }
            const auto renderStamp=editor.CapturePresentation(ViewportFrame(hwnd));
            if(gEditingViewport)gRenderer->SetEditorDepthCaptureV1(editor.WantsDepthCapture());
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
                failedEditorFrame.reset();
                gRenderDirty=false;
                if(gEditingViewport&&editor.PublishPresentedFrame(renderStamp,gRenderer->Diagnostics().frameSerial,ViewportFrame(hwnd),gRenderer->LastEditorDepthFrameV1())
                   &&gDeferredViewportPointer.Active()){
                    const auto request=gDeferredViewportPointer.Take(renderStamp,editor.InteractionRevision());
                    const bool foreground=GetForegroundWindow()==GetAncestor(hwnd,GA_ROOT);
                    if(request&&foreground&&(request->released||GetCapture()==hwnd)){
                        const bool dragging=editor.ReplayDeferredPress(*request);
                        if(dragging&&!request->released&&editor.RelativeRotationDragging())
                            BeginEditorRelativePointer(hwnd,EditorRelativeKind::Rotation);
                        if((!dragging||request->released)&&GetCapture()==hwnd)ReleaseCapture();
                    }else if(GetCapture()==hwnd)ReleaseCapture();
                }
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
            const black::RendererDiagnostics diagnostics = gRenderer->Diagnostics();
            const black::ProcessDiagnostics process =
                black::QueryProcessDiagnostics(diagnostics.adapterName.c_str());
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
            SetAppStatus(hwnd, title);
            lastDiagnostics = clock::now();
        }
    }
    gRenderer = nullptr;
    return 0;
}
