#include "skin_deform.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
namespace black {
namespace {
using D3=std::array<double,3>;
D3 cross(const D3& a,const D3& b) {
    return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
}
double dot(const D3& a,const D3& b) {return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
bool normalize(D3& a) {
    const double n=std::hypot(a[0],a[1],a[2]);
    if(!std::isfinite(n)||n<=0) return false;
    for(auto& c:a) c/=n;
    return true;
}
template<typename T>
D3 transform(const T& value,const D3& a,const D3& b,const D3& c) {
    D3 out{};
    for(std::size_t k=0;k<3;++k) out[k]=value[0]*a[k]+value[1]*b[k]+value[2]*c[k];
    return out;
}
bool validPalette(const math::Mat4& m) {
    return std::all_of(m.values.begin(),m.values.end(),[](float v){return std::isfinite(v);})&&
        m.at(0,3)==0&&m.at(1,3)==0&&m.at(2,3)==0&&m.at(3,3)==1;
}
}
bool BuildSkinPaletteWorldV1(std::span<const ImportedMotionNodeV1> pose,
    std::span<const std::uint32_t> joints,std::span<const math::Mat4> inverseBind,
    std::vector<math::Mat4>& palette,std::string& error) {
    const auto fail=[&](const char* m){error=m;return false;};
    try {
        if(joints.empty()||joints.size()>8192||joints.size()!=inverseBind.size())
            return fail("Invalid palette joint/bind count");
        std::vector<math::Mat4> result(joints.size());
        for(std::size_t i=0;i<joints.size();++i) {
            if(joints[i]>=pose.size()||!validPalette(pose[joints[i]].world)||!validPalette(inverseBind[i]))
                return fail("Invalid palette pose or bind matrix");
            for(int r=0;r<4;++r)for(int c=0;c<4;++c) {
                double v=0;
                for(int k=0;k<4;++k) v+=double(inverseBind[i].at(r,k))*pose[joints[i]].world.at(k,c);
                if(!std::isfinite(v)||std::abs(v)>std::numeric_limits<float>::max())
                    return fail("Joint palette outside numeric range");
                result[i].at(r,c)=static_cast<float>(v);
            }
        }
        palette=std::move(result);error.clear();return true;
    } catch(const std::exception&) {return fail("Joint palette allocation failed");}
}
bool DeformSkinMeshWorldV1(const MeshData& bindMesh,
    std::span<const math::Mat4> palette, MeshData& output,std::string& error) {
    const auto fail=[&](const char* m){error=m;return false;};
    try {
        const auto count=bindMesh.vertices.size();
        if(count==0||count>2'000'000||bindMesh.indices.empty()||bindMesh.indices.size()>6'000'000||
           bindMesh.indices.size()%3||palette.empty()||palette.size()>8192||
           bindMesh.jointIndices.size()!=count||bindMesh.jointWeights.size()!=count||
           !ValidateMeshAttributeStreams(bindMesh)||
           (!bindMesh.tangents.empty()&&bindMesh.normals.empty()))
            return fail("Invalid or oversized skin input");
        for(auto index:bindMesh.indices) if(index>=count) return fail("Invalid skin index");
        for(const auto& m:palette) if(!validPalette(m)) return fail("Invalid affine joint palette");
        MeshData result=bindMesh;
        for(std::size_t i=0;i<count;++i) {
            for(float color:bindMesh.vertices[i].color)
                if(!std::isfinite(color)) return fail("Invalid bind vertex color");
            std::array<double,16> blend{};
            std::array<D3,3> normalRows{};
            double sum=0;
            const auto accumulate=[&](const MeshJointIndices& joints,const MeshJointWeights& weights) {
                for(std::size_t k=0;k<4;++k) {
                    if(joints[k]>=palette.size()) return false;
                    sum+=weights[k];
                    if(weights[k]==0) continue;
                    const auto& m=palette[joints[k]].values;
                    for(std::size_t j=0;j<16;++j) blend[j]+=double(weights[k])*m[j];
                    if(bindMesh.jointInverseTransposeNormals&&!bindMesh.normals.empty()) {
                        const D3 x{m[0],m[1],m[2]},y{m[4],m[5],m[6]},z{m[8],m[9],m[10]};
                        const std::array<D3,3> cof{cross(y,z),cross(z,x),cross(x,y)};
                        const double d=dot(x,cof[0]);
                        const double lengths=std::sqrt(dot(x,x)*dot(y,y)*dot(z,z));
                        if(!std::isfinite(d)||!(lengths>0)||std::abs(d)<=1e-12*lengths)return false;
                        for(unsigned row=0;row<3;++row)for(unsigned col=0;col<3;++col)
                            normalRows[row][col]+=double(weights[k])*cof[row][col]/d;
                    }
                }
                return true;
            };
            if(!accumulate(bindMesh.jointIndices[i],bindMesh.jointWeights[i])||
               (!bindMesh.jointIndices1.empty()&&
                !accumulate(bindMesh.jointIndices1[i],bindMesh.jointWeights1[i])))
                return fail("Invalid joint index or singular joint normal transform");
            if(!std::isfinite(sum)||sum<=0) return fail("Invalid skin weight sum");
            for(auto& v:blend) v/=sum;
            const D3 a{blend[0],blend[1],blend[2]},b{blend[4],blend[5],blend[6]},c{blend[8],blend[9],blend[10]};
            auto point=transform(bindMesh.vertices[i].position,a,b,c);
            for(std::size_t k=0;k<3;++k) {
                point[k]+=blend[12+k];
                if(!std::isfinite(point[k])||std::abs(point[k])>std::numeric_limits<float>::max())
                    return fail("Skinned vertex outside numeric range");
                result.vertices[i].position[k]=static_cast<float>(point[k]);
            }
            if(!bindMesh.normals.empty()) {
                const auto u=cross(b,c),v=cross(c,a),w=cross(a,b);
                const double det=dot(a,u);
                const double magnitude=std::hypot(a[0],a[1],a[2])*std::hypot(b[0],b[1],b[2])*std::hypot(c[0],c[1],c[2]);
                if(!std::isfinite(det)||!std::isfinite(magnitude)||magnitude==0||
                   std::abs(det)<=1e-12*magnitude) return fail("Singular blended skin normal matrix");
                auto normal=transform(bindMesh.normals[i],u,v,w);
                if(bindMesh.jointInverseTransposeNormals)
                    normal=transform(bindMesh.normals[i],normalRows[0],normalRows[1],normalRows[2]);
                else if(det<0) for(auto& n:normal) n=-n;
                if(!normalize(normal)) return fail("Invalid skinned normal");
                for(std::size_t k=0;k<3;++k) result.normals[i][k]=static_cast<float>(normal[k]);
                if(!bindMesh.tangents.empty()) {
                    auto tangent=transform(bindMesh.tangents[i],a,b,c);
                    const auto projection=dot(tangent,normal);
                    for(std::size_t k=0;k<3;++k) tangent[k]-=projection*normal[k];
                    if(!normalize(tangent)) return fail("Invalid skinned tangent");
                    for(std::size_t k=0;k<3;++k) result.tangents[i][k]=static_cast<float>(tangent[k]);
                    const auto sign=bindMesh.tangents[i][3];
                    if(sign!=1.f&&sign!=-1.f) return fail("Invalid bind tangent handedness");
                    result.tangents[i][3]=det<0?-sign:sign;
                }
            }
        }
        // Per-vertex varying determinants cannot be corrected by one winding
        // flip. Preserve authored topology; the caller evaluates culling.
        result.jointInverseTransposeNormals=false;
        result.jointIndices.clear();
        result.jointWeights.clear();
        result.jointIndices1.clear();
        result.jointWeights1.clear();
        output=std::move(result); error.clear(); return true;
    } catch(const std::exception&) {return fail("Skin deformation allocation failed");}
}
}
