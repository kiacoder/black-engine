
#include "black_horizon_showcase.h"
#include "renderer.h"
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <string_view>

namespace {
using namespace black;
namespace fs=std::filesystem;
constexpr float tau=2.0f*std::numbers::pi_v<float>;
constexpr unsigned side=145;
constexpr float sunAzimuth=.20f, sunElevation=.66f;
bool running=true, paused=false;
unsigned frameWidth=960, frameHeight=540;
bool resized=false;

float Height(float x,float z) {
    auto peak=[=](float cx,float cz,float sx,float sz,float h) {
        const float u=(x-cx)/sx,v=(z-cz)/sz;
        return h*std::exp(-u*u-v*v);
    };
    float h=peak(-31,-49,19,24,39)+peak(-51,-68,18,29,25)
        +peak(34,-63,22,29,47)+peak(61,-99,28,37,43)
        +peak(4,-115,24,29,39)+peak(-42,-113,36,32,28)
        +peak(-30,9,20,19,13)+peak(37,6,25,24,14)
        +peak(-101,-129,54,31,24)+peak(104,-137,50,37,29);
    const float channel=x-(8.f*std::sin((z+13)*.045f)-3.f);
    h*=1.f-.8f*std::exp(-channel*channel/74.f);
    const float ridge=(std::sin(x*.31f+z*.13f)+std::sin(x*.16f-z*.29f))*.62f
        +std::sin(x*.83f+std::sin(z*.42f)*2.f)*.21f;
    return h-2.0f+ridge*std::clamp(h*.075f,.2f,2.4f);
}

std::shared_ptr<MeshData> Terrain() {
    auto m=std::make_shared<MeshData>();
    m->vertices.reserve(side*side);m->normals.reserve(side*side);
    m->indices.reserve(6*(side-1)*(side-1));
    for(unsigned row=0;row<side;++row)for(unsigned col=0;col<side;++col){
        const float x=-112.f+224.f*float(col)/float(side-1);
        const float z=-174.f+204.f*float(row)/float(side-1);
        const float y=Height(x,z);
        float dx=(Height(x+.28f,z)-Height(x-.28f,z))/.56f;
        float dz=(Height(x,z+.28f)-Height(x,z-.28f))/.56f;
        const float inv=1.f/std::sqrt(dx*dx+dz*dz+1.f);
        const float grain=.018f*std::sin(x*.52f+std::sin(z*.51f)*2.f);
        const float snow=std::clamp((y-28.f+4.f*inv)/14.f,0.f,1.f);
        const float rock=std::clamp((y-5.f)/30.f+(1.f-inv)*.6f,0.f,1.f);
        const std::array<float,3> grass{.12f+grain,.19f+grain,.135f+grain};
        const std::array<float,3> stone{.29f+grain,.28f+grain,.30f+grain};
        const std::array<float,3> ice{.72f,.80f,.86f};
        std::array<float,3> c{};
        // Bounded, asset-free terrain shadow: trace the generated heightfield
        // toward the same fixed sun. It deliberately excludes tree casting.
        float visibility=1.f;
        const float vx=std::sin(sunAzimuth),vz=std::cos(sunAzimuth);
        const float rise=std::tan(sunElevation);
        for(float s=2.f;s<94.f;s+=2.f){
            const float clearance=Height(x+vx*s,z+vz*s)-y-s*rise;
            visibility=std::min(visibility,1.f-.36f*std::clamp((clearance-.15f)/1.8f,0.f,1.f));
        }
        const float water=std::clamp((.55f-y)/1.20f,0.f,1.f);
        const std::array<float,3> blue{.042f+grain*.36f,.25f+grain,.32f+grain};
        for(unsigned k=0;k<3;++k)c[k]=std::lerp(
            std::lerp(std::lerp(grass[k],stone[k],rock),ice[k],snow)*visibility,blue[k],water);
        m->vertices.push_back({{x,std::max(y,-.16f),z},{c[0],c[1],c[2]}});
        m->normals.push_back(y<-.16f?MeshNormal{0,1,0}:MeshNormal{-dx*inv,inv,-dz*inv});
        if(row+1<side&&col+1<side){
            const auto a=row*side+col,b=a+side;
            m->indices.insert(m->indices.end(),{a,b,a+1,a+1,b,b+1});
        }
    }
    return m;
}

std::shared_ptr<MeshData> Forest() {
    auto m=std::make_shared<MeshData>();
    std::uint32_t random=2028;
    auto unit=[&]{random=1664525u*random+1013904223u;return float(random>>8)/16777216.f;};
    for(unsigned i=0;i<700;++i){
        const float u=unit(),v=unit(),size=unit();
        const float x=-63.f+126.f*u,z=-95.f+110.f*v,y=Height(x,z);
        if(y<.55f||y>24.f)continue;
        const float h=1.5f+2.6f*size;
        for(unsigned tier=0;tier<2;++tier)for(unsigned face=0;face<5;++face){
            const float a=tau*float(face)/5.f,b=tau*float(face+1)/5.f;
            const float r=h*(tier==0?.23f:.16f),lo=y+h*(tier==0?.12f:.49f),hi=y+h*(tier==0?.72f:1.f);
            const float tint=.055f+.028f*size;
            const auto k=static_cast<std::uint32_t>(m->vertices.size());
            m->vertices.push_back({{x+r*std::cos(a),lo,z+r*std::sin(a)},{tint,.105f+tint,.078f+tint}});
            m->vertices.push_back({{x,hi,z},{tint+.03f,.14f+tint,.10f+tint}});
            m->vertices.push_back({{x+r*std::cos(b),lo,z+r*std::sin(b)},{tint,.105f+tint,.078f+tint}});
            const float mid=(a+b)*.5f;
            for(unsigned j=0;j<3;++j)m->normals.push_back({.91f*std::cos(mid),.41f,.91f*std::sin(mid)});
            m->indices.insert(m->indices.end(),{k,k+1,k+2});
        }
    }
    return m;
}

void Paint(MeshData& mesh,unsigned width,unsigned height,std::array<float,3> solid={}) {
    auto material=std::make_shared<horizon::MaterialAssetV1>();
    material->metallicFactor=mesh.pbrMetallic;
    material->roughnessFactor=mesh.pbrRoughness;
    material->wrapU=material->wrapV=horizon::TextureAddressV1::Clamp;
    auto& image=material->baseColor;
    image.width=width;image.height=height;image.encoding=horizon::ColorEncodingV1::Linear;
    mesh.texcoords0.reserve(mesh.vertices.size());
    const bool constant=width==1&&height==1;
    auto put=[&](const float* rgb) {
        for(unsigned j=0;j<3;++j)image.rgba.push_back(static_cast<std::uint8_t>(
            std::lround(255.f*std::clamp(rgb[j],0.f,1.f))));
        image.rgba.push_back(255);
    };
    if(constant)put(solid.data());
    for(std::size_t i=0;i<mesh.vertices.size();++i){
        auto& v=mesh.vertices[i];
        if(!constant)put(v.color);
        mesh.texcoords0.push_back(constant?MeshTexcoord{.5f,.5f}:MeshTexcoord{
            (float(i%width)+.5f)/float(width),(float(i/width)+.5f)/float(height)});
        for(float& channel:v.color)channel=1.f;
    }
    mesh.material=std::move(material);
}

bool CreateScene(Scene& scene) {
    auto terrain=Terrain(),forest=Forest();
    if(terrain->vertices.size()!=side*side || terrain->indices.size()!=6*(side-1)*(side-1)
        || forest->indices.empty())return false;
    Paint(*terrain,side,side);
    Paint(*forest,1,1,{.075f,.16f,.12f});
    if(!showcase::AddMesh(scene,std::move(terrain),0,0,0)
        ||!showcase::AddMesh(scene,std::move(forest),0,0,0))
        return false;
    auto light=scene.LightingV1();
    light.sun.directional.illuminanceLux=4.2f;
    light.sun.directional.color={1.f,.93f,.83f};
    light.environment.ambientRadiance={.24f,.30f,.39f};
    auto atmo=scene.AtmosphereV1();
    atmo.enabled=true;atmo.worldGroundY=-5.f;
    return scene.SetLightingV1(light)&&scene.SetAtmosphereV1(atmo)&&scene.SetSunAnglesV1(sunAzimuth,sunElevation);
}

void SetCamera(Renderer& r,float phase) {
    const float x=8.f*std::sin(phase), z=47.f+2.f*std::cos(phase);
    r.SetView(math::LookAtRH({x,24.f,z},{-2.f,15.f,-49.f},{0,1,0}));
    r.SetProjection(math::PerspectiveFovRH(.93f,float(frameWidth)/float(frameHeight),.2f,360.f));
}
void Configure() {
    // Explicit, demo-owned settings. No runtime assets or installed SDK are read.
    for(const auto& [key,val]:std::array<std::pair<const wchar_t*,const wchar_t*>,8>{{
        {L"BLACK_ENGINE_BLACK_HORIZON",L"1"},{L"BLACK_ENGINE_FRAME_GRAPH",L"1"},
        {L"BLACK_ENGINE_HDR_SCENE",L"1"},{L"BLACK_ENGINE_HDR_EXPOSURE",L"3.2"},
        {L"BLACK_ENGINE_ATMOSPHERE",L"1"},{L"BLACK_ENGINE_SUN_SHADOWS",L"0"},
        {L"BLACK_ENGINE_SUN_SHADOW_CACHE",L"0"},{L"BLACK_ENGINE_H36B_FOG",L"0"}
    }}) SetEnvironmentVariableW(key,val);
}

LRESULT CALLBACK Wnd(HWND hwnd,UINT m,WPARAM w,LPARAM l) {
    if(m==WM_DESTROY){running=false;PostQuitMessage(0);return 0;}
    if(m==WM_SIZE&&w!=SIZE_MINIMIZED){
        frameWidth=LOWORD(l);frameHeight=HIWORD(l);resized=true;return 0;
    }
    if(m==WM_KEYDOWN && (l & (1LL<<30))==0){
        if(w==VK_ESCAPE){DestroyWindow(hwnd);return 0;}
        if(w==VK_SPACE){paused=!paused;return 0;}
    }
    return DefWindowProcW(hwnd,m,w,l);
}

int Fail(HWND hwnd,bool capture,const std::string& msg) {
    if(capture){std::ofstream out("mountain-error.txt");out<<msg<<'\n';}
    else MessageBoxA(hwnd,msg.c_str(),"Black Engine: Alpine Pass",MB_OK|MB_ICONERROR);
    return 2;
}

bool Capture(Renderer& r,const Scene& s) {
    fs::create_directory("mountain-frames");
    constexpr unsigned frames=48;
    for(unsigned i=0;i<frames;++i) {
        SetCamera(r,tau*float(i)/float(frames));
        if(!r.Render(s))return false;
        std::vector<std::uint8_t> v;
        if(!r.LastVerificationFramePixels(v)||v.size()!=std::size_t(frameWidth)*frameHeight*4)return false;
        char path[80]{};snprintf(path,sizeof(path),"mountain-frames/frame-%03u.ppm",i);
        std::ofstream f(path,std::ios::binary);
        f<<"P6\n"<<frameWidth<<' '<<frameHeight<<"\n255\n";
        for(std::size_t j=0;j<v.size();j+=4)
            f.write(reinterpret_cast<const char*>(v.data()+j),3);
        if(!f)return false;
    }
    return true;
}
} // namespace

int WINAPI wWinMain(HINSTANCE h,HINSTANCE,PWSTR command,int) {
    std::wstring_view args=command;
    const auto first=args.find_first_not_of(L" \t\r\n");
    if(first==std::wstring_view::npos)args={};
    else args=args.substr(first,args.find_last_not_of(L" \t\r\n")-first+1);
    Scene scene;
    if(!CreateScene(scene))return 3;
    if(args==L"--verify-terrain")return 0;
    const bool capture=args==L"--capture";
    if(!args.empty()&&!capture)return 4;
    if(capture){frameWidth=640;frameHeight=360;}
    Configure();
    SetProcessDPIAware();
    WNDCLASSW cls{};cls.hInstance=h;cls.lpfnWndProc=Wnd;cls.lpszClassName=L"BlackEngineAlpinePreview";
    cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    if(!RegisterClassW(&cls))return 1;
    RECT rect{0,0,LONG(frameWidth),LONG(frameHeight)};
    AdjustWindowRect(&rect,WS_OVERLAPPEDWINDOW,FALSE);
    HWND win=CreateWindowW(cls.lpszClassName,L"Black Engine: Alpine Pass | Space pause | Esc close",
        WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,h,nullptr);
    if(!win)return 1;
    if(!capture)ShowWindow(win,SW_SHOW);
    Renderer renderer;
    renderer.SetDirect3DGeneration({12,0});
    renderer.SetVsync(!capture);
    renderer.SetVerificationReadbackEnabled(capture);
    if(!renderer.Initialize(win,frameWidth,frameHeight,rhi::Api::Direct3D))
        return Fail(win,capture,"Could not start Direct3D 12. Check your Windows GPU driver.\n"+renderer.LastError());
    resized=false;
    if(capture) {
        if(!Capture(renderer,scene))return Fail(win,true,renderer.LastError());
        return 0;
    }
    using clock=std::chrono::steady_clock;
    auto now=clock::now();
    float phase=0.f;
    bool dirty=true,wasPaused=false;
    while(running) {
        MSG m{};
        while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){
            if(m.message==WM_QUIT){running=false;break;}
            TranslateMessage(&m);DispatchMessageW(&m);
        }
        if(!running)break;
        const auto next=clock::now();
        if(resized&&frameWidth&&frameHeight) {
            if(!renderer.Resize(frameWidth,frameHeight))return Fail(win,false,renderer.LastError());
            resized=false;dirty=true;
        }
        if(!paused)phase=std::fmod(phase+std::min(.10f,std::chrono::duration<float>(next-now).count())*tau/16.f,tau);
        if(!IsIconic(win)&&frameWidth&&frameHeight&&(!paused||dirty||!wasPaused)){
            SetCamera(renderer,phase);
            if(!renderer.Render(scene))return Fail(win,false,renderer.LastError());
            dirty=false;
        }
        wasPaused=paused;now=next;
        MsgWaitForMultipleObjects(0,nullptr,FALSE,paused||IsIconic(win)?100:16,QS_ALLINPUT);
    }
    return 0;
}
