#pragma once
#include <array>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>
namespace black::horizon {
// Bounded static room-chart ABI. Source fingerprint binds the regional
// transport field and manifest; light records must match the bake exactly.
// This is layout/provenance validation, not a proof of transport fidelity.
inline std::uint64_t BvgSurfaceFingerprintV1(std::span<const unsigned> words) noexcept {
    std::uint64_t h=14695981039346656037ull;
    for(unsigned w:words){h^=w;h*=1099511628211ull;}
    return h;
}
inline std::uint64_t BvgSurfaceManifestFingerprintV1(std::span<const unsigned char> bytes) noexcept {
    std::uint64_t h=14695981039346656037ull;
    for(auto w:bytes){h^=w;h*=1099511628211ull;}
    return h;
}
inline bool ValidateBvgSurfaceTransportV1(std::span<const unsigned> t,
    std::uint64_t baseHash,std::uint64_t manifestHash,
    const float* sunDirection,const float* sunColor,float extent,
    std::span<const std::array<float,4>> records) noexcept {
    if(t.size()<64||t.size()>1300000||(t[0]!=0x42534732u&&t[0]!=0x42534733u)||t[1]!=t.size()||
       (t[2]<6||t[2]>192||(t[0]==0x42534732u&&t[2]!=6))||!t[3]||t[3]>300000||records.size()!=32)return false;
    const auto real=[](unsigned w){return std::bit_cast<float>(w);};
    const unsigned head=4+10*t[2];
    const std::uint64_t meta=head+4ull*t[3];
    if(meta+141!=t.size())return false;
    unsigned cursor=head;
    for(unsigned i=0;i<t[2];++i){
        unsigned p=4+10*i,w=t[p+1],h=t[p+2];
        if((i<6?t[p]!=i:t[p]>5)||w<2||h<2||w>512||h>512||t[p+3]!=cursor||t[p+9]||
           cursor+4ull*w*h>meta)return false;
        for(unsigned j=4;j<=8;++j)if(!std::isfinite(real(t[p+j]))||std::abs(real(t[p+j]))>1e5f)return false;
        if(real(t[p+5])>=real(t[p+7])||real(t[p+6])>=real(t[p+8]))return false;
        if(i>6){unsigned prev=p-10;if(t[p]<t[prev]||(t[p]==t[prev]&&real(t[p+4])-real(t[prev+4])<.0039f))return false;}
        cursor+=4*w*h;
    }
    if(cursor!=meta)return false;
    for(unsigned i=head;i<cursor;i+=4){
        for(unsigned j=0;j<3;++j)if(!std::isfinite(real(t[i+j]))||real(t[i+j])<0||real(t[i+j])>1e6f)return false;
        if(real(t[i+3])!=1.f)return false;
    }
    auto hash=[&](unsigned p){return std::uint64_t(t[p])|(std::uint64_t(t[p+1])<<32);};
    if(hash(cursor)!=baseHash||hash(cursor+2)!=manifestHash)return false;
    cursor+=4;
    for(unsigned j=0;j<4;++j)if(t[cursor++]!=std::bit_cast<unsigned>(sunDirection[j]))return false;
    for(unsigned j=0;j<4;++j)if(t[cursor++]!=std::bit_cast<unsigned>(sunColor[j]))return false;
    if(t[cursor++]!=std::bit_cast<unsigned>(extent))return false;
    for(auto r:records)for(float v:r)if(t[cursor++]!=std::bit_cast<unsigned>(v))return false;
    return cursor==t.size();
}
// BOG1 append-only oriented rectangular patch table. The two hashes bind
// the exact regional GI field and validated BSG3 chart table.
inline bool ValidateBvgOrientedTransportV1(std::span<const unsigned> t,
    std::uint64_t fieldHash,std::uint64_t chartHash) noexcept {
    if(t.size()<32||t.size()>16+16*64+18*32768||t[0]!=0x424f4731u||t[1]!=t.size()||
       !t[2]||t[2]>64||!t[3]||t[3]>32768||t[14]||t[15])return false;
    auto hash=[&](unsigned p){return std::uint64_t(t[p])|(std::uint64_t(t[p+1])<<32);};
    if(hash(4)!=fieldHash||hash(6)!=chartHash)return false;
    const unsigned head=16+16*t[2];
    if(head+18ull*t[3]!=t.size())return false;
    auto real=[&](unsigned i){return double(std::bit_cast<float>(t[i]));};
    for(unsigned i=8;i<14;++i)if(!std::isfinite(real(i))||std::abs(real(i))>1.e5)return false;
    for(unsigned i=0;i<3;++i)if(real(8+i)>real(11+i))return false;
    unsigned cursor=head;
    for(unsigned i=0;i<t[2];++i){
        unsigned p=16+16*i,w=t[p+12],h=t[p+13];
        if(w<2||h<2||w>256||h>256||t[p+14]!=cursor||t[p+15]||cursor+18ull*w*h>t.size())return false;
        for(unsigned j=0;j<12;++j)if(!std::isfinite(real(p+j))||std::abs(real(p+j))>1.e5)return false;
        double uu=0,vv=0,nn=0,uv=0,un=0,vn=0;
        for(unsigned k=0;k<3;++k){
            double o=real(p+k),u=real(p+3+k),v=real(p+6+k),n=real(p+9+k);
            uu+=u*u;vv+=v*v;nn+=n*n;uv+=u*v;un+=u*n;vn+=v*n;
            if(o+std::min(0.,u)+std::min(0.,v)<real(8+k)-.00002||
               o+std::max(0.,u)+std::max(0.,v)>real(11+k)+.00002)return false;
        }
        if(uu<2.5e-7||vv<2.5e-7||std::abs(nn-1.)>1.e-4||real(p+10)<.9||
           std::abs(uv)>1.e-5*std::sqrt(uu*vv)||std::abs(un)>1.e-5*std::sqrt(uu)||std::abs(vn)>1.e-5*std::sqrt(vv))return false;
        cursor+=18*w*h;
    }
    if(cursor!=t.size())return false;
    for(unsigned i=head;i<cursor;++i)if(!std::isfinite(real(i))||real(i)<0||real(i)>1.e6)return false;
    return true;
}
// OGI1: transient conservative quarter-meter spatial mask, built only from
// a validated BOG1 table. Two words per cell, sorted original patch IDs.
inline std::vector<unsigned> BuildBvgOrientedGridV1(std::span<const unsigned> t){
    if(t.size()<32)return {};
    auto hash=[&](unsigned p){return std::uint64_t(t[p])|(std::uint64_t(t[p+1])<<32);};
    if(!ValidateBvgOrientedTransportV1(t,hash(4),hash(6)))return {};
    auto r=[&](unsigned i){return double(std::bit_cast<float>(t[i]));};
    std::array<int,3> origin{},dims{};
    unsigned cells=1;
    for(unsigned k=0;k<3;++k){
        // Bounded small regional scene only; preserve linear fallback for other domains.
        if(std::abs(r(8+k))>1000||std::abs(r(11+k))>1000)return {};
        origin[k]=int(std::floor(r(8+k)*4.))-1;
        dims[k]=int(std::floor(r(11+k)*4.))-origin[k]+2;
        if(dims[k]<1||dims[k]>128||cells>65536u/unsigned(dims[k]))return {};
        cells*=unsigned(dims[k]);
    }
    std::vector<unsigned> out(8+2*cells);
    out[0]=0x4f474931u;out[1]=unsigned(out.size());
    for(unsigned k=0;k<3;++k){out[2+k]=std::bit_cast<unsigned>(origin[k]);out[5+k]=unsigned(dims[k]);}
    for(unsigned i=0;i<t[2];++i){
        unsigned p=16+16*i;std::array<int,3> lo{},hi{};
        double pad=.01;
        for(unsigned k=0;k<3;++k)pad+=.0001*(std::abs(r(p+3+k))+std::abs(r(p+6+k)));
        for(unsigned k=0;k<3;++k){
            const double o=r(p+k),u=r(p+3+k),v=r(p+6+k);
            lo[k]=std::max(0,int(std::floor((o+std::min(0.,u)+std::min(0.,v)-pad)*4.))-origin[k]);
            hi[k]=std::min(dims[k]-1,int(std::floor((o+std::max(0.,u)+std::max(0.,v)+pad)*4.))-origin[k]);
        }
        for(int z=lo[2];z<=hi[2];++z)for(int y=lo[1];y<=hi[1];++y)for(int x=lo[0];x<=hi[0];++x)
            out[8+2*(x+dims[0]*(y+dims[1]*z))+i/32]|=1u<<(i%32);
    }
    return out;
}
// BTG1: bounded triangular barycentric irradiance lattice.
inline bool ValidateBvgTriangleTransportV1(std::span<const unsigned> t,
    std::uint64_t orientedHash,std::uint64_t chartHash,bool warped=false) noexcept {
    if(t.size()<32||t.size()>16+16*64+18*32768||t[0]!=(warped?0x42544732u:0x42544731u)||t[1]!=t.size()||
       !t[2]||t[2]>64||!t[3]||t[3]>32768||t[14]||t[15])return false;
    auto hash=[&](unsigned p){return std::uint64_t(t[p])|(std::uint64_t(t[p+1])<<32);};
    if(hash(4)!=orientedHash||hash(6)!=chartHash)return false;
    unsigned head=16+16*t[2],cursor=head;
    if(head+18ull*t[3]!=t.size())return false;
    auto r=[&](unsigned i){return double(std::bit_cast<float>(t[i]));};
    for(unsigned k=8;k<14;++k)if(!std::isfinite(r(k))||std::abs(r(k))>1000)return false;
    for(unsigned k=0;k<3;++k)if(r(8+k)>r(11+k))return false;
    for(unsigned i=0;i<t[2];++i){
        unsigned p=16+16*i,n=t[p+12];
        if(n<1||n>128||t[p+13]!=cursor||(warped?(t[p+14]<1||t[p+14]>2):t[p+14]!=0)||t[p+15])return false;
        unsigned count=(n+1)*(n+2)/2;
        if(cursor+18ull*count>t.size())return false;
        for(unsigned j=0;j<12;++j)if(!std::isfinite(r(p+j))||std::abs(r(p+j))>1000)return false;
        double uu=0,vv=0,nn=0,uv=0,un=0,vn=0;
        for(unsigned k=0;k<3;++k){
            double o=r(p+k),u=r(p+3+k),v=r(p+6+k),g=r(p+9+k);
            uu+=u*u;vv+=v*v;nn+=g*g;uv+=u*v;un+=u*g;vn+=v*g;
            if(o+std::min({0.,u,v})<r(8+k)-.00002||o+std::max({0.,u,v})>r(11+k)+.00002)return false;
        }
        if(uu<2.5e-7||vv<2.5e-7||uu*vv-uv*uv<1.e-16||std::abs(nn-1.)>1.e-4||
           std::abs(un)>1.e-5*std::sqrt(uu)||std::abs(vn)>1.e-5*std::sqrt(vv))return false;
        double facing=0;
        for(unsigned k=0;k<3;++k){unsigned a=(k+1)%3,b=(k+2)%3;facing+=(r(p+3+a)*r(p+6+b)-r(p+3+b)*r(p+6+a))*r(p+9+k);}
        if(facing<=0)return false;
        cursor+=18*count;
    }
    if(cursor!=t.size())return false;
    for(unsigned i=head;i<cursor;++i)if(!std::isfinite(r(i))||r(i)<0||r(i)>1.e6)return false;
    return true;
}
}
