#include "skin_deform.h"
#include <algorithm>
#include <bit>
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
// USD classicLinear normals blend the individual inverse-transpose
// transforms. Retain the cofactor and determinant separately so that the
// weighted multiply/divide order stays identical to the vertex path.
struct JointNormalBasis {
    std::array<D3,3> cofactors{};
    double determinant=0;
    bool valid=false;
};
JointNormalBasis prepareJointNormalBasis(const math::Mat4& matrix) {
    const auto& m=matrix.values;
    const D3 x{m[0],m[1],m[2]},y{m[4],m[5],m[6]},z{m[8],m[9],m[10]};
    JointNormalBasis basis;
    basis.cofactors={cross(y,z),cross(z,x),cross(x,y)};
    basis.determinant=dot(x,basis.cofactors[0]);
    const double lengths=std::sqrt(dot(x,x)*dot(y,y)*dot(z,z));
    basis.valid=std::isfinite(basis.determinant)&&lengths>0&&
        std::abs(basis.determinant)>1e-12*lengths;
    return basis;
}
using Q4=std::array<double,4>;
Q4 qmul(const Q4& a,const Q4& b) {
    return {a[3]*b[0]+a[0]*b[3]+a[1]*b[2]-a[2]*b[1],
            a[3]*b[1]+a[1]*b[3]+a[2]*b[0]-a[0]*b[2],
            a[3]*b[2]+a[2]*b[3]+a[0]*b[1]-a[1]*b[0],
            a[3]*b[3]-a[0]*b[0]-a[1]*b[1]-a[2]*b[2]};
}
double qdot(const Q4& a,const Q4& b) {
    double d=0;for(unsigned i=0;i<4;++i)d+=a[i]*b[i];return d;
}
D3 qrot(const Q4& q,const D3& p) {
    const D3 v{q[0],q[1],q[2]};auto s=cross(v,p);
    for(auto& x:s)x*=2;
    const auto t=cross(v,s);
    return {p[0]+q[3]*s[0]+t[0],p[1]+q[3]*s[1]+t[1],p[2]+q[3]*s[2]+t[2]};
}
bool dqBlend(const MeshData& mesh,std::size_t vertex,std::span<const std::array<float,8>> palette,
             std::array<double,16>& blend) {
    std::array<unsigned,8> ids{};std::array<double,8> weights{};
    unsigned count=4;
    for(unsigned k=0;k<4;++k){ids[k]=mesh.jointIndices[vertex][k];weights[k]=mesh.jointWeights[vertex][k];}
    if(!mesh.jointIndices1.empty()){count=8;for(unsigned k=0;k<4;++k){ids[4+k]=mesh.jointIndices1[vertex][k];weights[4+k]=mesh.jointWeights1[vertex][k];}}
    unsigned pivot=0;
    for(unsigned k=0;k<count;++k){if(ids[k]>=palette.size())return false;if(weights[k]>weights[pivot])pivot=k;}
    Q4 ref{},r{},d{};
    for(unsigned k=0;k<4;++k)ref[k]=palette[ids[pivot]][k];
    for(unsigned k=0;k<count;++k) {
        const auto& q=palette[ids[k]];Q4 qr{q[0],q[1],q[2],q[3]};
        double w=weights[k];if(qdot(qr,ref)<0)w=-w;
        for(unsigned j=0;j<4;++j){r[j]+=w*q[j];d[j]+=w*q[j+4];}
    }
    const double n=std::sqrt(qdot(r,r));if(!std::isfinite(n)||n<=1.e-10)return false;
    for(unsigned j=0;j<4;++j){r[j]/=n;d[j]/=n;}
    const Q4 trans=qmul(d,{-r[0],-r[1],-r[2],r[3]});
    for(unsigned k=0;k<3;++k){D3 e{};e[k]=1;const auto row=qrot(r,e);for(unsigned j=0;j<3;++j)blend[4*k+j]=row[j];}
    for(unsigned k=0;k<3;++k)blend[12+k]=2*trans[k];
    blend[15]=1;
    return true;
}
}
bool RigidDualQuaternionV1(const math::Mat4& m,std::array<float,8>& output) noexcept {
    if(!validPalette(m))return false;
    const D3 a{m.at(0,0),m.at(0,1),m.at(0,2)},b{m.at(1,0),m.at(1,1),m.at(1,2)},c{m.at(2,0),m.at(2,1),m.at(2,2)};
    // Tolerance covers FLOAT accumulation but never allows meaningful scale/shear.
    if(std::abs(dot(a,a)-1)>2.e-4||std::abs(dot(b,b)-1)>2.e-4||std::abs(dot(c,c)-1)>2.e-4||
       std::abs(dot(a,b))>2.e-4||std::abs(dot(a,c))>2.e-4||std::abs(dot(b,c))>2.e-4||std::abs(dot(a,cross(b,c))-1)>3.e-4)return false;
    const double x=a[0],y=b[1],z=c[2],trace=x+y+z;Q4 q{};
    if(trace>0){const double s=2*std::sqrt(trace+1);q={(b[2]-c[1])/s,(c[0]-a[2])/s,(a[1]-b[0])/s,s*.25};}
    else if(x>=y&&x>=z){const double s=2*std::sqrt(1+x-y-z);q={s*.25,(a[1]+b[0])/s,(a[2]+c[0])/s,(b[2]-c[1])/s};}
    else if(y>=z){const double s=2*std::sqrt(1+y-x-z);q={(a[1]+b[0])/s,s*.25,(b[2]+c[1])/s,(c[0]-a[2])/s};}
    else {const double s=2*std::sqrt(1+z-x-y);q={(a[2]+c[0])/s,(b[2]+c[1])/s,s*.25,(a[1]-b[0])/s};}
    const double n=std::sqrt(qdot(q,q));if(!std::isfinite(n)||n<=0)return false;for(auto& i:q)i/=n;
    const Q4 t{m.at(3,0),m.at(3,1),m.at(3,2),0};const Q4 d=qmul(t,q);
    std::array<float,8> result{};for(unsigned i=0;i<4;++i){result[i]=static_cast<float>(q[i]);result[i+4]=static_cast<float>(.5*d[i]);}
    for(auto i:result)if(!std::isfinite(i))return false;
    output=result;return true;
}
bool AppendDqsHemisphereMaskV1(std::vector<std::uint32_t>& words,std::size_t joints) {
    if(joints==0||joints>kRigidDqsMaxJointsV1||words.size()<joints*12u)return false;
    const auto stride=(joints+31u)/32u;const auto start=words.size();
    words.resize(start+joints*stride,0u);
    for(std::size_t i=0;i<joints;++i)for(std::size_t j=0;j<joints;++j){
        double d=0;
        for(unsigned k=0;k<4;++k)d+=double(std::bit_cast<float>(words[12u*i+k]))*std::bit_cast<float>(words[12u*j+k]);
        if(d<0)words[start+i*stride+j/32u]|=std::uint32_t(1)<<(j%32u);
    }
    return true;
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
        std::vector<std::array<float,8>> dual;
        if(bindMesh.dualQuaternionSkinning) {
            if(palette.size()>kRigidDqsMaxJointsV1)return fail("DQS joint palette budget exceeded");
            dual.resize(palette.size());
            for(std::size_t j=0;j<palette.size();++j)
                if(!RigidDualQuaternionV1(palette[j],dual[j]))return fail("DQS requires a proper rigid palette");
        }
        std::vector<JointNormalBasis> jointNormalBases;
        if(bindMesh.jointInverseTransposeNormals) {
            jointNormalBases.reserve(palette.size());
            for(const auto& matrix:palette)
                jointNormalBases.push_back(prepareJointNormalBasis(matrix));
        }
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
                    if(bindMesh.jointInverseTransposeNormals) {
                        // Only nonzero influences require an invertible joint.
                        // Unused singular joints remain legal, as before.
                        const auto& basis=jointNormalBases[joints[k]];
                        if(!basis.valid)return false;
                        for(unsigned row=0;row<3;++row)for(unsigned col=0;col<3;++col)
                            normalRows[row][col]+=
                                double(weights[k])*basis.cofactors[row][col]/basis.determinant;
                    }
                }
                return true;
            };
            if(bindMesh.dualQuaternionSkinning) {
                if(!dqBlend(bindMesh,i,dual,blend))return fail("Invalid dual quaternion blend");
                sum=1;
            } else if(!accumulate(bindMesh.jointIndices[i],bindMesh.jointWeights[i])||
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
        result.dualQuaternionSkinning=false;
        result.jointIndices.clear();
        result.jointWeights.clear();
        result.jointIndices1.clear();
        result.jointWeights1.clear();
        output=std::move(result); error.clear(); return true;
    } catch(const std::exception&) {return fail("Skin deformation allocation failed");}
}
}
