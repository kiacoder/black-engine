#include "black_horizon_gi_scene.h"
#include "black_horizon_gi_diagnostics.h"
#include <algorithm>
#include <cmath>
#include <bit>
#include <chrono>
namespace black::horizon {
namespace {
using V=GiVec3V1;
bool bounded(V v){return std::all_of(v.begin(),v.end(),[](double x){return std::isfinite(x)&&std::abs(x)<=1e5;});}
double linear(double x){return x<=.04045?x/12.92:std::pow((x+.055)/1.055,2.4);}
V sample(const MaterialImageRgba8V1& image,TextureAddressV1 u,TextureAddressV1 v,double x,double y){
    if(!image.width)return {1,1,1};
    auto addr=[](double q,TextureAddressV1 mode){return mode==TextureAddressV1::Repeat?q-std::floor(q):std::clamp(q,0.,1.);};
    // Explicit centroid nearest-texel approximation, decode sRGB before multiply.
    const auto ix=std::min(unsigned(addr(x,u)*image.width),image.width-1);
    const auto iy=std::min(unsigned(addr(y,v)*image.height),image.height-1);
    V out{};
    for(unsigned a=0;a<3;++a){const double c=image.rgba[(std::size_t(iy)*image.width+ix)*4+a]/255.;out[a]=image.encoding==ColorEncodingV1::SRGB?linear(c):c;}
    return out;
}
V sub(V a,V b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
bool ExtractEntity(const MeshData& m,const math::Mat4& w,const GiSceneExtractDescV1& d,GiSceneExtractV1& next){
            ++next.stats.entities;
            const auto count=m.indices.size()/3;
            if(count>d.maxSourceTriangles-next.stats.sourceTriangles)return false;
            next.stats.sourceTriangles+=count;
            if(m.material&&(m.material->alphaMode==AlphaModeV1::Blend||ClassifyShadowMaskCoverageV1(*m.material)==ShadowMaskCoverageV1::Empty)){
                next.stats.transparent+=count;return true;
            }
            // Scene validates indexed meshes; no deformed geometry yet.
            if(!m.jointIndices.empty())return false;
            for(float x:w.values)if(!std::isfinite(x))return false;
            if(w.at(0,3)!=0||w.at(1,3)!=0||w.at(2,3)!=0||w.at(3,3)!=1)return false;
            std::vector<V> vertices;vertices.reserve(m.vertices.size());
            for(const auto& v:m.vertices){
                math::Vec3 p{};if(!math::TryTransformPoint({v.position[0],v.position[1],v.position[2]},w,p))return false;
                V q{p.x,p.y,p.z};if(!bounded(q))return false;vertices.push_back(q);
            }
            bool retained=false;
            const auto coverage=m.material?ClassifyShadowMaskCoverageV1(*m.material):ShadowMaskCoverageV1::Full;
            for(std::size_t i=0;i<m.indices.size();i+=3){
                auto ia=m.indices[i],ib=m.indices[i+1],ic=m.indices[i+2];
                const auto a=vertices[ia],b=vertices[ib],c=vertices[ic];
                bool outside=false;
                for(unsigned j=0;j<3;++j)outside|=std::max({a[j],b[j],c[j]})<d.lo[j]||std::min({a[j],b[j],c[j]})>d.hi[j];
                if(outside){++next.stats.outside;continue;}
                if(coverage==ShadowMaskCoverageV1::Unresolved)return false;
                auto e=sub(b,a),f=sub(c,a);
                V n{e[1]*f[2]-e[2]*f[1],e[2]*f[0]-e[0]*f[2],e[0]*f[1]-e[1]*f[0]};
                if(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]<1e-20){++next.stats.degenerate;continue;}
                if(next.triangles.size()>=d.maxTriangles)return false;
                GiTriangleV1 t{a,b,c};double metal=m.pbrMetallic;
                if(m.material){
                    const auto& mat=*m.material;
                    double u=0,v=0;
                    if(!m.texcoords0.empty()){u=(double(m.texcoords0[ia][0])+m.texcoords0[ib][0]+m.texcoords0[ic][0])/3;v=(double(m.texcoords0[ia][1])+m.texcoords0[ib][1]+m.texcoords0[ic][1])/3;}
                    else if(mat.baseColor.width>1||mat.baseColor.height>1||mat.emissive.width>1||mat.emissive.height>1)return false;
                    const auto base=sample(mat.baseColor,mat.wrapU,mat.wrapV,u,v);
                    const auto emit=sample(mat.emissive,mat.emissiveWrapU,mat.emissiveWrapV,u,v);
                    const auto mr=sample(mat.metallicRoughness,mat.metallicRoughnessWrapU,mat.metallicRoughnessWrapV,u,v);
                    metal=mat.metallicFactor*mr[2];
                    for(unsigned j=0;j<3;++j){t.albedo[j]=base[j]*mat.baseColorFactor[j];t.emission[j]=emit[j]*mat.emissiveFactor[j];}
                }else for(unsigned j=0;j<3;++j)t.albedo[j]=std::clamp((double(m.vertices[ia].color[j])+m.vertices[ib].color[j]+m.vertices[ic].color[j])/3,0.,1.);
                for(auto& x:t.albedo)x*=1-metal;
                next.triangles.push_back(t);retained=true;
            }
            if(retained)++next.stats.retainedEntities;

    return true;
}

}
bool ExtractGiSceneV1(const Scene& scene,const GiSceneExtractDescV1& d,GiSceneExtractV1& out) noexcept{
    if(!bounded(d.lo)||!bounded(d.hi)||!d.maxTriangles||d.maxTriangles>1048576||
        !d.maxSourceTriangles||d.maxSourceTriangles>10000000)return false;
    for(unsigned a=0;a<3;++a)if(d.lo[a]>=d.hi[a])return false;
    try{
        GiSceneExtractV1 next;
        next.key={scene.IdentityV1(),scene.StructureRevision(),scene.MeshRevision(),scene.TransformRevision(),scene.LocalLightsRevisionV1()};
        if(!scene.VisitEntitiesV1([&](EntityHandle,const auto& owner,const auto& world){return ExtractEntity(*owner,world,d,next);}))return false;
        next.stats.retained=next.triangles.size();
        for(const auto& l:scene.LocalLightsV1()){
            if(l.spot){++next.stats.spotLightsOmitted;continue;}
            double d2=0;for(unsigned a=0;a<3;++a){const double x=l.position[a]-std::clamp(double(l.position[a]),d.lo[a],d.hi[a]);d2+=x*x;}
            if(d2>=double(l.radius)*l.radius)continue;
            if(next.lights.size()>=64)return false;
            GiPointLightV1 light;
            for(unsigned a=0;a<3;++a){light.position[a]=l.position[a];light.intensity[a]=double(l.color[a])*l.intensityCandela;}
            light.radius=l.radius;next.lights.push_back(light);
        }
        out=std::move(next);return true;
    }catch(...){ReportGiCaughtExceptionV1("scene", __func__);return false;}
}
namespace {
bool ValidTemplate(std::span<const std::uint32_t> t){
    return t.size()>=8&&t[0]>0&&t[0]<=3072&&t[4]<=64&&
       t[6]==8ull+t[5]*8ull&&t[7]==t[6]+t[4]*8ull&&
       t.size()==t[7]+t[0]*12ull;
}
bool PackGeometry(const GiBvhV1& bvh,std::span<const std::uint32_t> t,
    const GiSceneExtractStatsV1& stats,GiGeometrySnapshotV1& next){
    if(!bvh.PackGpuTraceV1(next.geometry))return false;
    const auto tris=bvh.Triangles();
    const auto n=std::uint32_t(tris.size());
    next.params.assign(t.begin(),t.begin()+8);
    next.params[5]=n;next.params[6]=8+n*8;next.params[7]=next.params[6]+t[4]*8;
    next.params.resize(next.params[6]);
    for(unsigned i=0;i<n;++i)for(unsigned c=0;c<3;++c){
        next.params[8+i*8+c]=std::bit_cast<unsigned>(float(tris[i].albedo[c]));
        next.params[12+i*8+c]=std::bit_cast<unsigned>(float(tris[i].emission[c]));
    }
    next.params.insert(next.params.end(),t.begin()+t[6],t.end());
    next.stats=stats;return true;
}
bool SameWorld(const math::Mat4& a,const math::Mat4& b){
    return std::equal(std::begin(a.values),std::end(a.values),std::begin(b.values));
}
}
bool RebuildGiGeometryV1(const Scene& scene,const GiSceneExtractDescV1& region,
    std::span<const std::uint32_t> t,GiGeometrySnapshotV1& out) noexcept{
    if(!ValidTemplate(t))return false;
    try{
        GiSceneExtractV1 extract;
        if(!ExtractGiSceneV1(scene,region,extract)||extract.triangles.empty())return false;
        GiBvhV1 bvh;GiGeometrySnapshotV1 next;
        if(!bvh.Build(extract.triangles)||!PackGeometry(bvh,t,extract.stats,next))return false;
        out=std::move(next);return true;
    }catch(...){ReportGiCaughtExceptionV1("scene", __func__);return false;}
}
bool GiGeometryCacheV1::Update(const Scene& scene,const GiSceneExtractDescV1& region,
    std::span<const std::uint32_t> t,GiGeometrySnapshotV1& out) noexcept{
    try{
        const auto entities=scene.Enumerate();
        return UpdateSnapshot(entities,{scene.IdentityV1(),scene.StructureRevision(),scene.MeshRevision()},region,t,out);
    }catch(...){ReportGiCaughtExceptionV1("scene", __func__);return false;}
}
bool GiGeometryCacheV1::UpdateSnapshot(std::span<const SceneEntity> entities,
    std::array<std::uint64_t,3> key,const GiSceneExtractDescV1& region,
    std::span<const std::uint32_t> t,GiGeometrySnapshotV1& out) noexcept{
    if(!ValidTemplate(t)||!bounded(region.lo)||!bounded(region.hi)||!region.maxTriangles||
       region.maxTriangles>1048576||!region.maxSourceTriangles||region.maxSourceTriangles>10000000)return false;
    for(unsigned a=0;a<3;++a)if(region.lo[a]>=region.hi[a])return false;
    try{
        const bool compatible=key==key_&&region.lo==region_.lo&&region.hi==region_.hi&&
            region.maxTriangles==region_.maxTriangles&&region.maxSourceTriangles==region_.maxSourceTriangles;
        std::vector<Entry> entries;entries.reserve(entities.size());
        GiSceneExtractStatsV1 stats{};
        unsigned changed=0,reused=0;
        bool stableRanges=compatible&&entities.size()==entries_.size();
        bool deltaKnown=stableRanges,visibilityChanged=false;
        GiVec3V1 dirtyLo{},dirtyHi{};
        auto include=[&](const GiSceneExtractV1& data){
            for(const auto& t:data.triangles)for(const auto& v:{t.a,t.b,t.c}){
                if(!visibilityChanged){dirtyLo=dirtyHi=v;visibilityChanged=true;}
                else for(unsigned a=0;a<3;++a){dirtyLo[a]=(std::min)(dirtyLo[a],v[a]);dirtyHi[a]=(std::max)(dirtyHi[a],v[a]);}
            }
        };
        for(unsigned i=0;i<entities.size();++i){
            const auto& e=entities[i];
            const bool match=compatible&&i<entries_.size()&&entries_[i].handle==e.handle&&entries_[i].mesh==e.instance.mesh;
            Entry entry{e.handle,e.instance.mesh,e.instance.world,{}};
            if(match&&SameWorld(entries_[i].world,e.instance.world)){
                entry.data=entries_[i].data;++reused;
            }else{
                auto data=std::make_shared<GiSceneExtractV1>();
                if(!ExtractEntity(*e.instance.mesh,e.instance.world,region,*data))return false;
                entry.data=std::move(data);++changed;
                if(match){include(*entries_[i].data);include(*entry.data);}
                else deltaKnown=false;
            }
            stableRanges=stableRanges&&match&&entry.data->triangles.size()==entries_[i].data->triangles.size();
            const auto& v=entry.data->stats;
            if(v.sourceTriangles>region.maxSourceTriangles-stats.sourceTriangles||
               entry.data->triangles.size()>region.maxTriangles-stats.retained)return false;
            stats.sourceTriangles+=v.sourceTriangles;stats.retained+=entry.data->triangles.size();
            stats.outside+=v.outside;stats.transparent+=v.transparent;stats.degenerate+=v.degenerate;
            stats.entities+=v.entities;stats.retainedEntities+=v.retainedEntities;
            entries.push_back(std::move(entry));
        }
        if(!stats.retained)return false;
        std::vector<GiTriangleV1> tris;tris.reserve(stats.retained);
        for(const auto& e:entries)tris.insert(tris.end(),e.data->triangles.begin(),e.data->triangles.end());
        GiBvhV1 candidate;
        bool refit=false;
        if(stableRanges){
            candidate=bvh_;
            refit=candidate.Refit(tris);
        }
        if(!refit&&!(precomputed_?candidate.BuildPrecomputedV1(tris):candidate.Build(tris)))return false;
        GiGeometrySnapshotV1 next;
        if(!PackGeometry(candidate,t,stats,next))return false;
        next.changedEntities=changed;next.reusedEntities=reused;
        next.visibilityDeltaKnown=deltaKnown;next.visibilityChanged=visibilityChanged;
        if(deltaKnown&&visibilityChanged)for(unsigned a=0;a<3;++a){
            // Covers quantization, tolerant triangle edges and reconstructed
            // receiver endpoints. Broad phase is deliberately conservative.
            const double pad=.02+1e-4*(std::max)({1.,std::abs(dirtyLo[a]),std::abs(dirtyHi[a]),dirtyHi[a]-dirtyLo[a]});
            next.visibilityLo[a]=dirtyLo[a]-pad;next.visibilityHi[a]=dirtyHi[a]+pad;
        }
        next.refitted=refit;next.precomputed=!refit&&precomputed_;next.refitCostRatio=candidate.RefitCostRatio();
        entries_=std::move(entries);bvh_=std::move(candidate);key_=key;region_=region;
        out=std::move(next);return true;
    }catch(...){ReportGiCaughtExceptionV1("scene", __func__);return false;}
}
bool GiGeometryWorkerV1::Initialize(const Scene& scene,const GiSceneExtractDescV1& region,
    std::span<const std::uint32_t> t,GiGeometrySnapshotV1& out) noexcept{
    return !Busy()&&cache_.Update(scene,region,t,out);
}
bool GiGeometryWorkerV1::Start(const Scene& scene,const GiSceneExtractDescV1& region,
    std::span<const std::uint32_t> t) noexcept{
    if(Busy()||!ValidTemplate(t))return false;
    try{
        const std::array<std::uint64_t,3> key{scene.IdentityV1(),scene.StructureRevision(),scene.MeshRevision()};
        const auto revision=scene.TransformRevision();
        auto entities=scene.Enumerate();
        // PackGeometry only needs header + light/lobe template; material data
        // is reconstructed anyway. Retain the ABI while avoiding a large copy.
        std::vector<std::uint32_t> words(t.begin(),t.begin()+8);
        words[5]=0;words[6]=8;words[7]=8+words[4]*8;
        words.insert(words.end(),t.begin()+t[6],t.end());
        pending_=std::async(std::launch::async,[this,key,revision,region,entities=std::move(entities),words=std::move(words)](){
            GiGeometryWorkerResultV1 result;result.revision=revision;
            const auto begin=std::chrono::steady_clock::now();
            result.ok=cache_.UpdateSnapshot(entities,key,region,words,result.snapshot);
            result.buildMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
            return result;
        });
        return true;
    }catch(...){ReportGiCaughtExceptionV1("scene", __func__);return false;}
}
int GiGeometryWorkerV1::Poll(GiGeometryWorkerResultV1& out) noexcept{
    if(!Busy()||pending_.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return 0;
    try{
        auto result=pending_.get();
        if(!result.ok)return -1;
        out=std::move(result);return 1;
    }catch(...){ReportGiCaughtExceptionV1("scene", __func__);return -1;}
}
}
