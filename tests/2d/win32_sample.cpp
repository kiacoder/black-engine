#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include "sample_frontend.h"
#include "win32_best_store.h"
#include <chrono>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>
using namespace black::two_d;
using namespace black::two_d::sample;
namespace {
constexpr wchar_t class_name[]=L"BlackEngine2DReferenceSample";
struct WindowCleanup {
    HINSTANCE instance;
    HWND window=nullptr;
    ~WindowCleanup() {
        if(window&&IsWindow(window))DestroyWindow(window);
        UnregisterClassW(class_name,instance);
    }
};
std::wstring elapsed_text(std::uint64_t ticks) {
    std::wostringstream out;
    out<<std::fixed<<std::setprecision(2)<<static_cast<double>(ticks)/60.0<<L"s";
    return out.str();
}
struct WindowState {
    Frontend front;
    std::vector<std::uint32_t> pixels;
    bool closed=false,failed=false;
    std::wstring last_title;
    std::optional<fs::path> profile;
    std::wstring save_notice;
    std::uint32_t last_save_attempt=0;
    void restore_profile() noexcept {
        try {
            profile=best_profile_directory();
            if (const auto saved=load_local_best(*profile)) {
                front.restore_best(*saved);
                save_notice=L" | PB loaded";
            }
        } catch(...) {save_notice=L" | PB unavailable";}
    }
    void save_win() noexcept {
        const auto best=front.best_ticks();
        const auto& finish=front.trial_finish();
        if (!profile||!finish||!finish->new_best||!best||best==last_save_attempt) return;
        last_save_attempt=best;
        try {
            save_notice=save_local_best(*profile,front.best_trace())?L" | SAVED":L" | PB kept";
        } catch(...) {save_notice=L" | NOT SAVED";}
    }
    void refresh(){pixels=bgra_pixels(front.render());}
    void refresh_title(HWND window) {
        const auto snapshot=front.snapshot();
        std::wstring title=L"Black Engine 2D | ";
        if (front.replay_active()) {
            title+=front.demo_replay()?L"DEMO ":L"REPLAY ";
            title+=std::to_wstring(snapshot.ticks)+L"/"+std::to_wstring(front.replay_length());
            title+=front.replay_finished()?L" DONE":front.replay_playing()?L" PLAYING":L" PAUSED";
            if(snapshot.won)title+=L" | WIN";
            title+=L" | Space: pause  N: step  Home: rewind  T: live";
        } else {
            title+=front.ghost_snapshot()?L"GHOST TRIAL ":L"TIME TRIAL ";
            title+=elapsed_text(snapshot.win_tick.value_or(snapshot.ticks));
            if(front.best_ticks()) title+=L" | PB "+elapsed_text(front.best_ticks());
            if(const auto& finish=front.trial_finish();finish) {
                title+=finish->new_best?L" | NEW BEST":L" | FINISHED";
                if(finish->opponent_ticks) {
                    const auto pace=std::uint64_t(*finish->opponent_ticks);
                    if(finish->ticks==pace) title+=L" | TIED";
                    else if(finish->ticks<pace) title+=L" | -"+elapsed_text(pace-finish->ticks);
                    else title+=L" | +"+elapsed_text(finish->ticks-pace);
                }
            }
            if(!front.recording_complete())title+=L" (recording full)";
            title+=save_notice;
            title+=L" | R: retry  T: replay  D: demo";
        }
        if(title!=last_title && SetWindowTextW(window,title.c_str())) last_title=std::move(title);
    }
    void present(HWND window) {
        save_win(); refresh(); refresh_title(window); InvalidateRect(window,nullptr,FALSE);
    }
};
bool showcase_key(Frontend& front,WPARAM key) {
    switch(key) {
    case 'T':front.toggle_recorded_replay();return true;
    case 'D':front.play_demo();return true;
    case 'R':front.restart_live();return true;
    case VK_SPACE:front.toggle_pause();return true;
    case 'N':front.step_replay();return true;
    case VK_HOME:front.rewind_replay();return true;
    default:return false;
    }
}
bool best_store_smoke() {
    const auto dir=fs::temp_directory_path()/
        (L"black-ghost-smoke-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    if(!fs::create_directory(dir))return false;
    struct TestFiles {
        fs::path dir;
        ~TestFiles() {
            std::error_code ec;
            fs::remove(dir/best_run_filename,ec);
            fs::remove(dir/L"course-v1.lock",ec);
            fs::remove(dir,ec);
        }
    } files{dir};
    InputTrace2D slow,fast;
    slow.append(40,2);slow.append(24,8);slow.append(27,2);
    fast.append(20,2);fast.append(24,8);fast.append(27,2);
    const bool absent=!load_local_best(dir);
    const bool first=save_local_best(dir,slow);
    bool busy=false;
    {
        const auto lockfile=dir/L"course-v1.lock";
        const LocalFileHandle held(CreateFileW(lockfile.c_str(),GENERIC_WRITE,0,nullptr,
                                               OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));
        if(held.value==INVALID_HANDLE_VALUE)return false;
        try {save_local_best(dir,fast);}
        catch(const std::runtime_error&) {busy=true;}
    }
    const auto previous=load_local_best(dir);
    const bool preserved=previous&&previous->ticks()==91;
    const bool replace=save_local_best(dir,fast)&&!save_local_best(dir,slow);
    Frontend restarted;
    const auto loaded=load_local_best(dir);
    if(loaded)restarted.restore_best(*loaded);
    const bool boot=loaded&&restarted.best_ticks()==71&&restarted.ghost_snapshot()&&
                    restarted.ghost_snapshot()->ticks==0;
    bool ignored=false;
    {
        std::ofstream bad(dir/best_run_filename,std::ios::binary|std::ios::trunc);
        bad<<"BE2D-1\n1 0\n";
        bad.close();
        if(!bad)return false;
    }
    try {load_local_best(dir);}
    catch(const std::invalid_argument&) {ignored=true;}
    const bool repaired=save_local_best(dir,slow)&&load_local_best(dir).value().ticks()==91;
    std::cout<<"Best store: empty="<<absent<<" save="<<first<<" locked="<<busy
             <<" preserved="<<preserved<<" faster="<<replace<<" reload="<<boot
             <<" invalid="<<ignored<<" repair="<<repaired<<'\n';
    return absent&&first&&busy&&preserved&&replace&&boot&&ignored&&repaired;
}
std::optional<ReferenceGame2D::Button> map_key(WPARAM key) noexcept {
    switch(key) {
    case VK_LEFT:return ReferenceGame2D::left;
    case VK_RIGHT:return ReferenceGame2D::right;
    case VK_UP:return ReferenceGame2D::up;
    case VK_DOWN:return ReferenceGame2D::down;
    default:return {};
    }
}
bool paint_frame(HDC dc,const RECT& rect,const std::vector<std::uint32_t>& pixels) noexcept {
    if(!FillRect(dc,&rect,reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH))))return false;
    const auto viewport=fit_viewport(static_cast<int>(rect.right-rect.left),
                                     static_cast<int>(rect.bottom-rect.top));
    if(viewport.width<=0||viewport.height<=0)return true;
    if(pixels.size()!=160u*96u)return false;
    BITMAPINFO bitmap{};
    bitmap.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bitmap.bmiHeader.biWidth=160;bitmap.bmiHeader.biHeight=-96;
    bitmap.bmiHeader.biPlanes=1;bitmap.bmiHeader.biBitCount=32;
    bitmap.bmiHeader.biCompression=BI_RGB;
    if(!SetStretchBltMode(dc,COLORONCOLOR))return false;
    const int lines=StretchDIBits(dc,viewport.x,viewport.y,viewport.width,viewport.height,
                                 0,0,160,96,pixels.data(),&bitmap,DIB_RGB_COLORS,SRCCOPY);
    return lines!=0&&lines!=static_cast<int>(GDI_ERROR);
}
// Offscreen GDI presentation test; no user-visible window or hardware GPU claim.
bool blit_smoke(const std::vector<std::uint32_t>& pixels) noexcept {
    const HDC dc=CreateCompatibleDC(nullptr);
    if(!dc)return false;
    BITMAPINFO bitmap{};
    bitmap.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bitmap.bmiHeader.biWidth=320;bitmap.bmiHeader.biHeight=-240;
    bitmap.bmiHeader.biPlanes=1;bitmap.bmiHeader.biBitCount=32;
    bitmap.bmiHeader.biCompression=BI_RGB;
    void* bits=nullptr;
    const HBITMAP image=CreateDIBSection(dc,&bitmap,DIB_RGB_COLORS,&bits,nullptr,0);
    if(!image||!bits){if(image)DeleteObject(image);DeleteDC(dc);return false;}
    const HGDIOBJ previous=SelectObject(dc,image);
    bool ok=false;
    if(previous&&previous!=HGDI_ERROR) {
        const RECT rect{0,0,320,240};
        if(paint_frame(dc,rect,pixels)&&GdiFlush()) {
            const auto* p=static_cast<const std::uint32_t*>(bits);
            // 2x scale, 24-pixel top/bottom bars. Compare RGB only.
            ok=(p[0]&0xffffffu)==0;
            for(std::size_t y=0;y<96&&ok;++y)
                for(std::size_t x=0;x<160&&ok;++x)
                    ok=(p[(24+y*2)*320+x*2]&0xffffffu)==(pixels[y*160+x]&0xffffffu);
        }
        SelectObject(dc,previous);
    }
    DeleteObject(image);DeleteDC(dc);
    return ok;
}
LRESULT CALLBACK window_proc(HWND window,UINT message,WPARAM wp,LPARAM lp) noexcept {
    auto* state=reinterpret_cast<WindowState*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(message==WM_NCCREATE) {
        const auto* info=reinterpret_cast<const CREATESTRUCTW*>(lp);
        state=static_cast<WindowState*>(info->lpCreateParams);
        SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(state));
    }
    if(!state)return DefWindowProcW(window,message,wp,lp);
    try {
        switch(message) {
        case WM_KEYDOWN:case WM_KEYUP:
            if(wp==VK_ESCAPE&&message==WM_KEYDOWN){PostMessageW(window,WM_CLOSE,0,0);return 0;}
            if(message==WM_KEYDOWN && !(static_cast<ULONG_PTR>(lp)&(ULONG_PTR{1}<<30)) &&
               showcase_key(state->front,wp)){state->present(window);return 0;}
            if(auto button=map_key(wp)){state->front.key(*button,message==WM_KEYDOWN);return 0;}
            break;
        case WM_KILLFOCUS:state->front.focus_lost();return 0;
        case WM_ACTIVATEAPP:if(!wp)state->front.focus_lost();break;
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{
            PAINTSTRUCT paint{};
            const HDC dc=BeginPaint(window,&paint);
            if(dc) {
                RECT rect{};GetClientRect(window,&rect);
                if(!paint_frame(dc,rect,state->pixels))state->failed=true;
                EndPaint(window,&paint);
            } else state->failed=true;
            return 0;
        }
        case WM_CLOSE:if(!DestroyWindow(window))state->failed=true;return 0;
        case WM_DESTROY:state->closed=true;PostQuitMessage(state->failed?1:0);return 0;
        case WM_NCDESTROY:SetWindowLongPtrW(window,GWLP_USERDATA,0);break;
        default:break;
        }
    } catch(...) {state->failed=true;PostMessageW(window,WM_CLOSE,0,0);return 0;}
    return DefWindowProcW(window,message,wp,lp);
}
}
int main(int argc,char** argv) try {
    const bool smoke=argc==2&&std::string_view(argv[1])=="--smoke";
    if(argc!=1&&!smoke){std::cerr<<"Usage: black_2d_win32_sample [--smoke]\n";return 2;}
    WindowState state;
    if(!smoke)state.restore_profile();
    state.refresh();
    const HINSTANCE instance=GetModuleHandleW(nullptr);
    WNDCLASSW cls{};cls.lpfnWndProc=window_proc;cls.hInstance=instance;cls.lpszClassName=class_name;
    cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    if(!RegisterClassW(&cls))throw std::runtime_error("RegisterClassW failed");
    WindowCleanup cleanup{instance};
    const HWND window=CreateWindowExW(0,class_name,L"Black Engine 2D reference - arrows / Esc",
        WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,800,540,nullptr,nullptr,instance,&state);
    if(!window)throw std::runtime_error("CreateWindowExW failed");
    cleanup.window=window;
    state.refresh_title(window);
    if(smoke) {
        // Hidden window: exercise the native message path, without taking user focus.
        SendMessageW(window,WM_KEYDOWN,VK_RIGHT,0);
        state.front.advance(1.0/60.0);
        const bool moved=state.front.snapshot().body.min.x==22;
        SendMessageW(window,WM_KILLFOCUS,0,0);
        state.front.advance(1.0/60.0);
        const bool released=!state.front.down(ReferenceGame2D::right)&&state.front.snapshot().body.min.x==22;
        state.refresh();
        const bool blit=blit_smoke(state.pixels);
        SendMessageW(window,WM_KEYDOWN,'D',0);
        const bool demo=state.front.demo_replay()&&state.front.replay_length()==104;
        SendMessageW(window,WM_KEYDOWN,VK_SPACE,0);
        SendMessageW(window,WM_KEYDOWN,'N',0);
        // An autorepeated shortcut must not toggle mode or step again.
        SendMessageW(window,WM_KEYDOWN,'N',LPARAM{1}<<30);
        const bool step=state.front.snapshot().ticks==1&&!state.front.replay_playing();
        SendMessageW(window,WM_KEYDOWN,VK_HOME,0);
        const bool rewind=state.front.snapshot().ticks==0;
        wchar_t title[256]{};
        const bool label=GetWindowTextW(window,title,256)>0&&
            std::wstring_view(title).find(L"DEMO 0/104 PAUSED")!=std::wstring_view::npos;
        SendMessageW(window,WM_KEYDOWN,'T',0);
        const bool back=!state.front.replay_active()&&state.front.snapshot().ticks==2;
        // Win a live run via real window key messages, then retry against it.
        SendMessageW(window,WM_KEYDOWN,'R',0);
        const auto drive=[&](WPARAM key,int ticks) {
            SendMessageW(window,WM_KEYDOWN,key,0);
            for(int i=0;i<ticks;++i) state.front.advance(1.0/60.0);
            SendMessageW(window,WM_KEYUP,key,0);
        };
        drive(VK_RIGHT,40); drive(VK_DOWN,24); drive(VK_RIGHT,40);
        state.present(window);
        const auto pb=state.front.best_ticks();
        const bool best=pb!=0&&state.front.snapshot().won&&
            state.last_title.find(L"NEW BEST")!=std::wstring::npos;
        SendMessageW(window,WM_KEYDOWN,'R',0);
        const auto start=state.front.ghost_snapshot();
        drive(VK_RIGHT,1);
        const auto progress=state.front.ghost_snapshot();
        const bool ghost=start&&start->ticks==0&&progress&&progress->ticks==1&&
            progress->body.min.x==22&&state.front.snapshot().body.min.x==22;
        SendMessageW(window,WM_CLOSE,0,0);
        MSG msg{};const bool quit=PeekMessageW(&msg,nullptr,WM_QUIT,WM_QUIT,PM_REMOVE)!=0;
        const bool clean=state.closed&&!IsWindow(window)&&quit;
        std::cout<<"Native hidden smoke: input="<<moved<<" focus="<<released<<" blit="<<blit<<" close="<<clean<<'\n';
        std::cout<<"Replay hotkeys: demo="<<demo<<" step="<<step<<" rewind="<<rewind
                 <<" title="<<label<<" live="<<back<<'\n';
        std::cout<<"Ghost trial: best="<<best<<" retry="<<ghost<<" best_ticks="<<pb<<'\n';
        const bool persisted=best_store_smoke();
        return moved&&released&&blit&&clean&&demo&&step&&rewind&&label&&back&&best&&ghost&&persisted&&!state.failed?0:1;
    }
    ShowWindow(window,SW_SHOW);UpdateWindow(window);
    auto previous=std::chrono::steady_clock::now();
    bool running=true;
    while(running&&!state.failed) {
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
            if(msg.message==WM_QUIT){running=false;break;}
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        if(!running||state.closed||state.failed)break;
        const auto now=std::chrono::steady_clock::now();
        const double elapsed=std::chrono::duration<double>(now-previous).count();
        if(elapsed>=1.0/60.0) {
            previous=now;
            state.front.advance(elapsed);
            state.present(window);
        }
        MsgWaitForMultipleObjectsEx(0,nullptr,8,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
    }
    if(IsWindow(window)&&!DestroyWindow(window))state.failed=true;
    return state.failed?1:0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
