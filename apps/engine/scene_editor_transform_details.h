#pragma once
#include "scene_editor_gizmo.h"
#include <charconv>
#include <string_view>

namespace black::app::editor_number {
// Show the shortest decimal that parses to the original float. This is not
// lossy decimal rounding: 0.460000008f becomes "0.46", but all significant
// digits of an arbitrary value are preserved. Signed zero is displayed as 0.
inline std::array<wchar_t,48> Format(float value)noexcept{
    std::array<wchar_t,48> out{};
    if(!std::isfinite(value))return out;
    if(value==0.f)value=0.f;
    char ascii[48]{};
    const auto result=std::to_chars(ascii,ascii+sizeof(ascii)-1,value,std::chars_format::general);
    if(result.ec!=std::errc{})return out;
    for(std::size_t i=0;i<static_cast<std::size_t>(result.ptr-ascii);++i)out[i]=static_cast<wchar_t>(ascii[i]);
    return out;
}
inline std::optional<float> Parse(std::wstring_view text)noexcept{
    const auto space=[](wchar_t c){return c==L' '||c==L'\t'||c==L'\r'||c==L'\n';};
    while(!text.empty()&&space(text.front()))text.remove_prefix(1);
    while(!text.empty()&&space(text.back()))text.remove_suffix(1);
    if(!text.empty()&&text.front()==L'+'){
        text.remove_prefix(1);
        if(!text.empty()&&text.front()==L'-')return {};
    }
    if(text.empty()||text.size()>=48||text.front()==L'+')return {};
    char ascii[48]{};
    for(std::size_t i=0;i<text.size();++i){
        if(static_cast<unsigned>(text[i])>127)return {};
        ascii[i]=static_cast<char>(text[i]);
    }
    float value=0;
    const auto result=std::from_chars(ascii,ascii+text.size(),value,std::chars_format::general);
    if(result.ec!=std::errc{}||result.ptr!=ascii+text.size()||!std::isfinite(value))return {};
    return value;
}
}

namespace black::app::transform_details {
namespace ev=black::editor::viewport;
using Triple=std::array<float,3>;
struct Values {Triple rotation{},scale{1,1,1};};
// Row vectors: local scale, then X/Y/Z rotations, then world translation.
// Mirrored matrices use a canonical negative X scale. Other sign choices
// are equivalent rotations; the exact original matrix survives no-op edits.
inline std::optional<Values> Read(const math::Mat4& world) noexcept {
    using namespace ev::detail;
    if(!ev::gizmo_detail::ValidTransform(world))return {};
    std::array<ev::Point3,3> rows{};
    Values v;
    for(int i=0;i<3;++i){
        const ev::Point3 r{world.at(i,0),world.at(i,1),world.at(i,2)};
        const double s=Length(r);v.scale[i]=float(s);rows[i]=Mul(r,1/s);
    }
    if(std::abs(Dot(rows[0],rows[1]))>2e-6||std::abs(Dot(rows[0],rows[2]))>2e-6||
       std::abs(Dot(rows[1],rows[2]))>2e-6)return {}; // shear: never silently remove it
    if(Dot(Cross(rows[0],rows[1]),rows[2])<0){v.scale[0]=-v.scale[0];rows[0]=Mul(rows[0],-1);}
    const double cy=std::hypot(rows[0].x,rows[0].y);
    const double y=std::atan2(-rows[0].z,cy);
    const double x=cy>1e-7?std::atan2(rows[1].z,rows[2].z):0;
    const double z=cy>1e-7?std::atan2(rows[0].y,rows[0].x):std::atan2(-rows[1].x,rows[1].y);
    constexpr double deg=180/std::numbers::pi;
    v.rotation={float(x*deg),float(y*deg),float(z*deg)};
    return v;
}
inline std::optional<math::Mat4> Candidate(const math::Mat4& original,const Triple& position,
                                         const Values* edited=nullptr) noexcept {
    auto out=original;
    for(int i=0;i<3;++i){
        if(!std::isfinite(position[i])||std::abs(position[i])>1e6)return {};
        if(position[i]!=original.at(3,i))out.at(3,i)=position[i];
    }
    if(!edited)return black::app::ValidEditorWorld(out)?std::optional{out}:std::nullopt;
    auto prior=Read(original);
    if(!prior)return {};
    for(int i=0;i<3;++i)if(!std::isfinite(edited->rotation[i])||std::abs(edited->rotation[i])>360000||
        !std::isfinite(edited->scale[i])||std::abs(edited->scale[i])<1e-6||std::abs(edited->scale[i])>1e6)return {};
    if(edited->rotation==prior->rotation){
        // A scale-only edit retains the exact original axis directions.
        for(int i=0;i<3;++i)if(edited->scale[i]!=prior->scale[i])
            for(int j=0;j<3;++j)out.at(i,j)=float(double(original.at(i,j))*edited->scale[i]/prior->scale[i]);
    }else{
        const auto angle=[&](int i){return std::remainder(double(edited->rotation[i]),360.)*std::numbers::pi/180.;};
        const double sx=std::sin(angle(0)),cx=std::cos(angle(0)),sy=std::sin(angle(1)),cy=std::cos(angle(1)),
            sz=std::sin(angle(2)),cz=std::cos(angle(2));
        const double basis[3][3]={{cy*cz,cy*sz,-sy},{sx*sy*cz-cx*sz,sx*sy*sz+cx*cz,sx*cy},
            {cx*sy*cz+sx*sz,cx*sy*sz-sx*cz,cx*cy}};
        for(int i=0;i<3;++i)for(int j=0;j<3;++j)out.at(i,j)=float(basis[i][j]*edited->scale[i]);
    }
    return ev::gizmo_detail::ValidTransform(out)?std::optional{out}:std::nullopt;
}
// Apply the primary's world delta to descendants, preserving their relative
// affine transforms. Pure position edits avoid a needless matrix inversion.
inline std::optional<math::Mat4> Descendant(const math::Mat4& original,const math::Mat4& target,
                                           const math::Mat4& child) noexcept {
    bool translationOnly=true;
    for(int i=0;i<3;++i)for(int j=0;j<4;++j)translationOnly=translationOnly&&original.at(i,j)==target.at(i,j);
    if(translationOnly){
        auto out=child;
        for(int i=0;i<3;++i){
            const double x=double(child.at(3,i))+double(target.at(3,i))-original.at(3,i);
            if(!std::isfinite(x)||std::abs(x)>1e6)return {};
            out.at(3,i)=float(x);
        }
        return black::app::ValidEditorWorld(out)?std::optional{out}:std::nullopt;
    }
    using namespace ev::detail;
    auto inv=Inverse(MultiplyDouble(original,math::Identity()));if(!inv)return {};
    MatrixD delta{};
    for(int i=0;i<4;++i)for(int j=0;j<4;++j)for(int k=0;k<4;++k)delta[i][j]+=(*inv)[i][k]*target.at(k,j);
    math::Mat4 out{};
    for(int i=0;i<4;++i)for(int j=0;j<3;++j){
        double x=0;for(int k=0;k<4;++k)x+=double(child.at(i,k))*delta[k][j];
        if(!std::isfinite(x)||std::abs(x)>(std::numeric_limits<float>::max)())return {};
        out.at(i,j)=float(x);
    }
    out.at(3,3)=1;
    return ev::gizmo_detail::ValidTransform(out)?std::optional{out}:std::nullopt;
}
}
