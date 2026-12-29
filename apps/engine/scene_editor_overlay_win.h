#pragma once
#include "scene_editor_gizmo.h"
#include <windows.h>
#include <cstring>

namespace black::app {
// Independent alpha-composited Win32 popup: never touches a swapchain or the
// scene. Mouse events pass through to the real viewport. No global topmost.
class SceneGizmoOverlay {
    HWND window_=nullptr;
    POINT offset_{};bool ready_=false;
    std::vector<editor::viewport::GizmoSurfaceSample> surfaceScratch_;
    using Pixel=editor::viewport::Pixel;
    using Shape=editor::viewport::GizmoShape;
    using Handle=editor::viewport::GizmoHandle;
    static std::uint32_t Color(Handle h,bool hot,unsigned alpha,float illumination=1) noexcept {
        unsigned r=210,g=215,b=225;
        if(hot){r=255;g=222;b=69;}
        else switch(h){
        case Handle::X:r=242;g=75;b=72;break;
        case Handle::Y:r=86;g=217;b=105;break;
        case Handle::Z:r=83;g=155;b=255;break;
        case Handle::XY:r=225;g=201;b=80;break;
        case Handle::XZ:r=222;g=105;b=204;break;
        case Handle::YZ:r=86;g=207;b=213;break;
        default:break;
        }
        auto shade=[&](unsigned channel){return unsigned((std::clamp)(float(channel)*illumination,0.f,255.f));};
        r=shade(r);g=shade(g);b=shade(b);
        return (alpha<<24)|((r*alpha/255)<<16)|((g*alpha/255)<<8)|(b*alpha/255);
    }
    static bool Inside(const Shape& s,Pixel p) noexcept {
        bool hit=false;
        for(std::size_t i=0,j=s.points.size()-1;i<s.points.size();j=i++){
            auto a=s.points[i],b=s.points[j];
            if((a.y>p.y)!=(b.y>p.y)&&p.x<(b.x-a.x)*(p.y-a.y)/(b.y-a.y)+a.x)hit=!hit;
        }
        return hit;
    }
public:
    ~SceneGizmoOverlay(){if(window_)DestroyWindow(window_);}
    SceneGizmoOverlay()=default;
    SceneGizmoOverlay(const SceneGizmoOverlay&)=delete;
    SceneGizmoOverlay& operator=(const SceneGizmoOverlay&)=delete;
    void Hide()noexcept{if(window_)ShowWindow(window_,SW_HIDE);}
    bool Position(HWND owner)noexcept{
        if(!ready_||!window_||!owner||IsIconic(GetAncestor(owner,GA_ROOT))||GetForegroundWindow()!=GetAncestor(owner,GA_ROOT)){Hide();return false;}
        POINT pos=offset_;ClientToScreen(owner,&pos);SetWindowPos(window_,HWND_TOP,pos.x,pos.y,0,0,SWP_NOSIZE|SWP_NOACTIVATE);ShowWindow(window_,SW_SHOWNOACTIVATE);return true;
    }
    bool Draw(HWND owner,const editor::viewport::GizmoLayout& layout,
                   std::optional<Handle> hot={}) {
        ready_=false;
        if(!owner||IsIconic(GetAncestor(owner,GA_ROOT))||GetForegroundWindow()!=GetAncestor(owner,GA_ROOT)||layout.shapes.empty()){Hide();return false;}
        RECT client{};if(!GetClientRect(owner,&client)){Hide();return false;}
        double l=layout.center.x,r=l,t=layout.center.y,b=t;
        for(const auto& s:layout.shapes)for(auto p:s.points){
            if(!std::isfinite(p.x)||!std::isfinite(p.y)){Hide();return false;}
            l=(std::min)(l,p.x);r=(std::max)(r,p.x);t=(std::min)(t,p.y);b=(std::max)(b,p.y);
        }
        for(const auto& facet:layout.facets)for(const auto& q:facet.projected){
            const auto p=q.pixel;if(!std::isfinite(p.x)||!std::isfinite(p.y)){Hide();return false;}
            l=(std::min)(l,p.x);r=(std::max)(r,p.x);t=(std::min)(t,p.y);b=(std::max)(b,p.y);
        }
        for(const auto& label:layout.labels){
            const auto p=label.position;if(!std::isfinite(p.x)||!std::isfinite(p.y))continue;
            const double margin=12*layout.radius/80;
            l=(std::min)(l,p.x-margin);r=(std::max)(r,p.x+margin);
            t=(std::min)(t,p.y-margin);b=(std::max)(b,p.y+margin);
        }
        if(r-l>500||b-t>500){Hide();return false;}
        const int x=(std::max)(0,int(std::floor(l))-5),y=(std::max)(0,int(std::floor(t))-5);
        const int w=(std::min)(int(client.right),int(std::ceil(r))+6)-x;
        const int h=(std::min)(int(client.bottom),int(std::ceil(b))+6)-y;
        if(w<=0||h<=0||w>512||h>512){Hide();return false;}
        // Allocate and rasterize before acquiring GDI resources. The same
        // portable multisample surface also defines the geometry hit test.
        if(!layout.facets.empty()&&!editor::viewport::RasterGizmoSurface(layout,x,y,unsigned(w),unsigned(h),surfaceScratch_)){Hide();return false;}
        if(!window_){
            window_=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,
                L"STATIC",L"",WS_POPUP,0,0,w,h,GetAncestor(owner,GA_ROOT),nullptr,GetModuleHandleW(nullptr),nullptr);
            if(!window_)return false;
        }
        HDC screen=GetDC(nullptr);if(!screen){Hide();return false;}
        HDC dc=CreateCompatibleDC(screen);
        BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;
        info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
        void* raw=nullptr;HBITMAP bitmap=dc?CreateDIBSection(dc,&info,DIB_RGB_COLORS,&raw,nullptr,0):nullptr;
        if(!bitmap||!raw){if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);ReleaseDC(nullptr,screen);Hide();return false;}
        HGDIOBJ old=SelectObject(dc,bitmap);auto* pixels=static_cast<std::uint32_t*>(raw);
        std::fill_n(pixels,std::size_t(w)*h,0u);
        auto bounds=[&](double minX,double minY,double maxX,double maxY,auto&& draw){
            const int a=(std::max)(0,int(std::floor(minX))-x),z=(std::min)(w-1,int(std::ceil(maxX))-x);
            const int c=(std::max)(0,int(std::floor(minY))-y),d=(std::min)(h-1,int(std::ceil(maxY))-y);
            for(int iy=c;iy<=d;++iy)for(int ix=a;ix<=z;++ix)draw(Pixel{double(x+ix)+.5,double(y+iy)+.5},pixels[std::size_t(iy)*w+ix]);
        };
        const double unit=layout.radius/80;
        for(const auto& shape:layout.shapes){
            if(!shape.paint||shape.points.size()<2)continue;
            const bool hovered=hot&&*hot==shape.handle;
            const bool plane=shape.handle==Handle::XY||shape.handle==Handle::XZ||shape.handle==Handle::YZ;
            if(shape.filled&&shape.points.size()>2){
                double a=shape.points[0].x,z=a,c=shape.points[0].y,d=c;
                for(auto p:shape.points){a=(std::min)(a,p.x);z=(std::max)(z,p.x);c=(std::min)(c,p.y);d=(std::max)(d,p.y);}
                bounds(a,c,z,d,[&](Pixel p,std::uint32_t& dst){if(Inside(shape,p))dst=Color(shape.handle,hovered,plane?(hovered?205:115):255);});
            }
            const auto count=shape.closed?shape.points.size():shape.points.size()-1;
            for(std::size_t i=0;i<count;++i){
                auto a=shape.points[i],end=shape.points[(i+1)%shape.points.size()];
                const double dx=end.x-a.x,dy=end.y-a.y,n=dx*dx+dy*dy;if(n<1e-8)continue;
                const double halo=3.0*unit+1;
                bounds((std::min)(a.x,end.x)-halo,(std::min)(a.y,end.y)-halo,(std::max)(a.x,end.x)+halo,(std::max)(a.y,end.y)+halo,
                    [&](Pixel p,std::uint32_t& dst){
                        const double u=(std::clamp)(((p.x-a.x)*dx+(p.y-a.y)*dy)/n,0.,1.);
                        const double dist=std::hypot(p.x-a.x-u*dx,p.y-a.y-u*dy);
                        const double core=(hovered?2.3:1.75)*unit;
                        const auto alpha=static_cast<unsigned>((std::clamp)(core+.5-dist,0.,1.)*255);
                        if(alpha>0&&(dst>>24)<alpha)dst=Color(shape.handle,hovered,alpha);
                        else if(dist<=halo&&dst==0)dst=0x9b101010u;
                    });
            }
        }
        // Composite smooth, self-occluding solid shafts, cones, scale cubes,
        // spheres and toroidal rings over the plane controls. Every sample
        // uses the closest actual projected world-space facet and its light.
        if(!layout.facets.empty())for(std::size_t i=0;i<std::size_t(w)*h;++i){
            unsigned r=0,g=0,b=0,a=0;
            for(unsigned k=0;k<4;++k){
                const auto& sample=surfaceScratch_[i*4+k];
                if(!editor::viewport::SurfaceCovered(sample))continue;
                const auto color=Color(sample.handle,hot&&*hot==sample.handle,255,sample.light);
                r+=(color>>16)&255;g+=(color>>8)&255;b+=color&255;a+=255;
            }
            if(!a)continue;
            r=(r+2)/4;g=(g+2)/4;b=(b+2)/4;a=(a+2)/4;
            const auto back=pixels[i];const unsigned inv=255-a;
            const auto blend=[&](unsigned front,unsigned old){return (std::min)(255u,front+(old*inv+127)/255);};
            pixels[i]=(blend(a,back>>24)<<24)|(blend(r,(back>>16)&255)<<16)|(blend(g,(back>>8)&255)<<8)|blend(b,back&255);
        }
        // Small, high-contrast axis labels are painted in the same DPI-sized
        // overlay as the handles. The colored shape itself remains the hit area.
        constexpr unsigned glyphs[3][7]={{17,17,10,4,10,17,17},{17,17,10,4,4,4,4},{31,1,2,4,8,16,31}};
        const int glyphScale=(std::clamp)(int(std::lround(unit)),1,3);
        for(const auto& label:layout.labels){
            const auto index=static_cast<unsigned>(label.handle);if(index>=3)continue;
            const int ox=int(std::lround(label.position.x))-x-5*glyphScale/2;
            const int oy=int(std::lround(label.position.y))-y-7*glyphScale/2;
            for(int gy=-1;gy<7*glyphScale+1;++gy)for(int gx=-1;gx<5*glyphScale+1;++gx){
                const int ix=ox+gx,iy=oy+gy;if(ix<0||iy<0||ix>=w||iy>=h)continue;
                auto& dst=pixels[std::size_t(iy)*w+ix];
                if(gx>=0&&gy>=0&&gx<5*glyphScale&&gy<7*glyphScale&&
                   (glyphs[index][gy/glyphScale]&(1u<<(4-gx/glyphScale))))
                    dst=Color(label.handle,hot&&*hot==label.handle,255);
                else if(dst==0)dst=0xb0101010u;
            }
        }
        offset_={x,y};POINT pos=offset_;ClientToScreen(owner,&pos);
        POINT source{};SIZE size{w,h};BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        const bool ok=UpdateLayeredWindow(window_,screen,&pos,&size,dc,&source,0,&blend,ULW_ALPHA)!=FALSE;
        SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);ReleaseDC(nullptr,screen);
        ready_=ok;
        if(ok){ShowWindow(window_,SW_SHOWNOACTIVATE);SetWindowPos(window_,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);}else Hide();
        return ok;
    }
};
} // namespace black::app
