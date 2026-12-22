#include "alembic_import.h"
#include <Alembic/AbcGeom/All.h>
#include <Alembic/AbcMaterial/All.h>
#include <Alembic/AbcCoreOgawa/All.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

namespace black {
namespace {
namespace abc = Alembic::Abc;
namespace geom = Alembic::AbcGeom;
namespace material = Alembic::AbcMaterial;
using V = Imath::V3d;
using M = Imath::M44d;
constexpr std::size_t MaxFile = 128u*1024u*1024u, MaxObjects = 8192,
    MaxParts = 4096, MaxDepth = 128, MaxSamples = 4096, MaxTimeWork = 2'000'000,
    MaxVertices = 2'000'000, MaxIndices = 6'000'000, MaxFaceCorners = 128,
    MaxPolygonWork = 8'000'000;
constexpr double MaxCoordinate = 1e8, MaxTime = 3600.0*24.0*365.0;
void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
bool Bounded(double x, double limit = MaxCoordinate) {
    return std::isfinite(x) && std::abs(x)<=limit;
}
bool Bounded(const V& v) { return Bounded(v.x)&&Bounded(v.y)&&Bounded(v.z); }
double Dot(const V& u,const V& v) { return u.dot(v); }
V Cross(const V& u,const V& v) { return u.cross(v); }
V Unit(const V& v) {
    const double n = v.length();
    Require(std::isfinite(n)&&n>1e-15,"degenerate polygon or normal");
    return v/n;
}
void CheckMatrix(const M& m) {
    for (int r=0;r<4;++r) for(int c=0;c<4;++c)
        Require(Bounded(m[r][c]),"nonfinite/excessive transform");
    Require(std::abs(m[0][3])<=1e-12 && std::abs(m[1][3])<=1e-12 &&
            std::abs(m[2][3])<=1e-12 && std::abs(m[3][3]-1.0)<=1e-12,
            "nonaffine transform unsupported");
}
double Determinant(const M& m) {
    const V a(m[0][0],m[0][1],m[0][2]),b(m[1][0],m[1][1],m[1][2]),
            c(m[2][0],m[2][1],m[2][2]);
    const double d=Dot(a,Cross(b,c)), s=a.length()*b.length()*c.length();
    Require(std::isfinite(d)&&std::isfinite(s)&&s>0&&std::abs(d)>s*1e-12,
            "singular or ill-conditioned transform");
    return d;
}
V Up(const V& v,const AlembicImportOptions& opt) {
    if(opt.sourceUp==AlembicSourceUp::z) return V(v.x,v.z,-v.y);
    return v;
}
MeshNormal Normal(const V& v) {
    const auto n=Unit(v);
    return {static_cast<float>(n.x),static_cast<float>(n.y),static_cast<float>(n.z)};
}
void CheckOptions(const AlembicImportOptions& opt) {
    Require(std::isfinite(opt.metersPerUnit)&&opt.metersPerUnit>=1e-9&&
        opt.metersPerUnit<=1e6,"invalid source units");
    Require(opt.sourceUp==AlembicSourceUp::y||opt.sourceUp==AlembicSourceUp::z,
        "invalid source up-axis");
}
class Archive {
    std::ifstream stream;
public:
    abc::IArchive archive;
    explicit Archive(const std::wstring& path) {
        const std::filesystem::path p(path);
        Require(std::filesystem::is_regular_file(p),"Alembic source must be a regular file");
        const auto size = std::filesystem::file_size(p);
        Require(size>=16&&size<=MaxFile,"Alembic source exceeds file-size bound or is truncated");
        stream.open(p,std::ios::binary);
        Require(stream.good(),"cannot open Alembic source");
        std::array<char,5> magic{};
        stream.read(magic.data(),static_cast<std::streamsize>(magic.size()));
        Require(stream.good()&&std::string(magic.data(),magic.size())=="Ogawa",
            "only native Ogawa Alembic archives supported (not HDF5)");
        stream.seekg(0);
        std::vector<std::istream*> streams{&stream};
        archive=abc::IArchive(Alembic::AbcCoreOgawa::ReadArchive(streams),"archive",
            abc::ErrorHandler::kThrowPolicy);
        Require(archive.valid(),"invalid Alembic archive");
    }
};
struct Scan {
    std::set<double> animated;
    double firstStatic=std::numeric_limits<double>::infinity();
    std::size_t timeWork=0, objects=0, meshes=0;
    void Times(const Alembic::AbcCoreAbstract::TimeSamplingPtr& ts,std::size_t count) {
        Require(ts&&count>0&&count<=MaxSamples&&count<=MaxTimeWork-timeWork,
                "invalid or excessive Alembic sample count");
        timeWork+=count;
        double previous=-std::numeric_limits<double>::infinity();
        for(std::size_t i=0;i<count;++i) {
            const double t=ts->getSampleTime(static_cast<abc::index_t>(i));
            Require(Bounded(t,MaxTime)&&t>previous,"nonfinite or unordered Alembic sample times");
            previous=t;
            if(count==1) firstStatic=std::min(firstStatic,t);
            else {
                animated.insert(t);
                Require(animated.size()<=MaxSamples,"too many distinct Alembic sample times");
            }
        }
    }
    template<class P> void Property(const P& p) {
        Require(p.valid(),"missing Alembic sample property");
        Times(p.getTimeSampling(),p.getNumSamples());
    }
    template<class Param> void GeomParam(Param p) {
        if(!p.valid())return;
        Property(p.getValueProperty());
        if(p.isIndexed())Property(p.getIndexProperty());
    }
    void Visit(abc::IObject object,std::size_t level) {
        Require(level<=MaxDepth&&++objects<=MaxObjects,"Alembic hierarchy limit exceeded");
        Require(!object.isInstanceRoot()&&!object.isInstanceDescendant(),
                "Alembic instances unsupported in fixed mesh profile");
        const auto& header=object.getHeader();
        auto visibility=geom::GetVisibilityProperty(object);
        if(visibility.valid()){
            Require(visibility.isConstant()&&visibility.getNumSamples()>0,
                    "animated visibility unsupported");
            const auto v=geom::GetVisibility(object);
            Require(v==geom::kVisibilityDeferred||v==geom::kVisibilityVisible,
                    "hidden/invalid visibility unsupported");
        }
        std::string assignment;
        material::IMaterialSchema localMaterial;
        Require(!material::getMaterialAssignmentPath(object,assignment)&&
                !material::hasMaterial(object,localMaterial),"Alembic authored materials unsupported");
        if(geom::IXform::matches(header)){
            geom::IXform x(object,abc::kWrapExisting);
            auto& schema=x.getSchema();
            Require(schema.getNumOps()<=64,"too many Alembic transform operations");
            Times(schema.getTimeSampling(),schema.getNumSamples());
            Require(!schema.getArbGeomParams().valid()||schema.getArbGeomParams().getNumProperties()==0,
                "arbitrary Alembic transform attributes unsupported");
        }else if(geom::IPolyMesh::matches(header)){
            Require(++meshes<=MaxParts,"Alembic mesh-part limit exceeded");
            geom::IPolyMesh mesh(object,abc::kWrapExisting);
            auto& schema=mesh.getSchema();
            std::vector<std::string> faceSets; schema.getFaceSetNames(faceSets);
            Require(faceSets.empty(),"Alembic face sets/material slots unsupported");
            if(schema.getArbGeomParams().valid() && schema.getArbGeomParams().getNumProperties()!=0) throw std::runtime_error("arbitrary geometry attribute unsupported: "+schema.getArbGeomParams().getPropertyHeader(0).getName());
            Property(schema.getPositionsProperty());
            Property(schema.getFaceCountsProperty());
            Property(schema.getFaceIndicesProperty());
            GeomParam(schema.getUVsParam());GeomParam(schema.getNormalsParam());
        }else{
            // A plain grouping object is acceptable only if no authored schema
            // or property payload (other than optional visibility) would be lost.
            Require(header.getMetaData().get("schema").empty(),"unsupported Alembic object schema");
            auto props=object.getProperties();
            for(std::size_t i=0;i<props.getNumProperties();++i)
                Require(props.getPropertyHeader(i).getName()==geom::kVisibilityPropertyName || (level==0 && props.getPropertyHeader(i).getName()==".childBnds" && abc::IBox3dProperty::matches(props.getPropertyHeader(i))),
                        ("unsupported Alembic grouping object property: "+object.getFullName()+"/"+props.getPropertyHeader(i).getName()).c_str());
        }
        const auto n=object.getNumChildren();
        Require(n<=MaxObjects-objects,"Alembic child count exceeds hierarchy budget");
        for(std::size_t i=0;i<n;++i)Visit(object.getChild(i),level+1);
    }
    AlembicClipInfo Inspect(abc::IObject top) {
        Visit(std::move(top),0);
        Require(meshes>0,"Alembic archive has no supported polygon mesh");
        AlembicClipInfo out;
        if(animated.empty()){
            Require(std::isfinite(firstStatic),"Alembic archive has no authored time samples");
            out.sampleTimesSeconds={firstStatic};
        }else out.sampleTimesSeconds.assign(animated.begin(),animated.end());
        out.startSeconds=out.sampleTimesSeconds.front();out.endSeconds=out.sampleTimesSeconds.back();
        return out;
    }
};
std::size_t ScopeCount(geom::GeometryScope scope,std::size_t positions,std::size_t faces,std::size_t corners) {
    switch(scope){
    case geom::kConstantScope: return 1;
    case geom::kUniformScope: return faces;
    case geom::kVertexScope: case geom::kVaryingScope: return positions;
    case geom::kFacevaryingScope: return corners;
    default: throw std::runtime_error("unknown Alembic geometry scope");
    }
}
std::size_t ScopeIndex(geom::GeometryScope scope,std::size_t p,std::size_t face,std::size_t corner) {
    switch(scope){
    case geom::kConstantScope: return 0;
    case geom::kUniformScope: return face;
    case geom::kVertexScope: case geom::kVaryingScope: return p;
    case geom::kFacevaryingScope: return corner;
    default: throw std::runtime_error("unknown Alembic geometry scope");
    }
}
template<class Param,class Vec> struct Attribute {
    geom::GeometryScope scope=geom::kUnknownScope;
    std::vector<Vec> values;
    Attribute(Param param,const abc::ISampleSelector& sel,
            std::size_t positions,std::size_t faces,std::size_t corners) {
        if(!param.valid())return;
        scope=param.getScope();
        auto v=param.getValueProperty().getValue(sel);
        const auto count=ScopeCount(scope,positions,faces,corners);
        Require(v&&v->size()>0&&v->size()<=MaxVertices&&count<=MaxVertices,
                "invalid/excessive Alembic attribute values");
        if(param.isIndexed()){
            auto indices=param.getIndexProperty().getValue(sel);
            Require(indices&&indices->size()==count,"invalid Alembic attribute index cardinality");
            values.reserve(count);
            for(std::size_t i=0;i<count;++i){
                const auto k=(*indices)[i];Require(k<v->size(),"Alembic attribute index out of bounds");
                values.emplace_back((*v)[k]);
            }
        }else{
            Require(v->size()==count,"invalid Alembic attribute value cardinality");
            values.reserve(count);
            for(std::size_t i=0;i<count;++i)values.emplace_back((*v)[i]);
        }
    }
    const Vec& At(std::size_t p,std::size_t face,std::size_t corner)const{
        return values.at(ScopeIndex(scope,p,face,corner));
    }
};
// Strict convex planar input: all other vertices lie strictly inside the
// directed edge half-plane. This also rejects self-intersecting stars and
// collinear/duplicate corners without fragile fan triangulation assumptions.
V ConvexNormal(const std::vector<V>& points,std::size_t& work) {
    const auto n=points.size();Require(n>=3&&n<=MaxFaceCorners&&n*n<=MaxPolygonWork-work,
            "invalid or excessive Alembic polygon work");
    work+=n*n;
    V area(0.0);const auto origin=points[0];
    double extent=0;
    for(std::size_t i=1;i<n;++i)extent=std::max(extent,(points[i]-origin).length());
    Require(extent>1e-12&&std::isfinite(extent),"degenerate Alembic polygon");
    for(std::size_t i=0;i<n;++i)
        area+=Cross(points[i]-origin,points[(i+1)%n]-origin);
    Require(area.length()>extent*extent*1e-12,"degenerate Alembic polygon area");
    const auto normal=Unit(area);
    const double tolerance=extent*extent*1e-12;
    for(const auto& p:points)
        Require(std::abs(Dot(p-origin,normal))<=extent*1e-5,"nonplanar Alembic polygon unsupported");
    for(std::size_t i=0;i<n;++i){
        const auto j=(i+1)%n; const V edge=points[j]-points[i];
        for(std::size_t k=0;k<n;++k) if(k!=i&&k!=j)
            Require(Dot(Cross(edge,points[k]-points[i]),normal)>tolerance,
                    "concave/self-intersecting/collinear Alembic polygon unsupported");
    }
    return normal;
}
struct Sample {
    const AlembicImportOptions& options;
    abc::ISampleSelector selector;
    std::vector<ImportedStaticPart> parts;
    std::size_t totalVertices=0,totalIndices=0,work=0,objects=0;
    explicit Sample(const AlembicImportOptions& opt,double seconds)
        :options(opt),selector(seconds,abc::ISampleSelector::kFloorIndex){}
    void Mesh(geom::IPolyMesh shape,const M& world) {
        auto& schema=shape.getSchema();
        const auto sample=schema.getValue(selector);
        auto p=sample.getPositions(); auto indices=sample.getFaceIndices(); auto counts=sample.getFaceCounts();
        Require(p&&indices&&counts&&p->size()>0&&p->size()<=MaxVertices&&
                indices->size()>0&&indices->size()<=MaxVertices-totalVertices&&
                counts->size()>0&&counts->size()<=indices->size()/3,"invalid Alembic mesh stream counts");
        const std::size_t nc=indices->size(),nf=counts->size(),np=p->size();
        Require(parts.size()<MaxParts,"too many Alembic parts");
        // Validate sum before reading corners, including count arithmetic.
        std::size_t countSum=0,triangleIndices=0;
        for(std::size_t f=0;f<nf;++f){
            const auto c=(*counts)[f];
            Require(c>=3&&static_cast<std::size_t>(c)<=MaxFaceCorners&&
                static_cast<std::size_t>(c)<=nc-countSum,"invalid Alembic face count");
            countSum+=static_cast<std::size_t>(c);
            const auto emit=3u*(static_cast<std::size_t>(c)-2u);
            Require(emit<=MaxIndices-totalIndices-triangleIndices,"Alembic aggregate index bound exceeded");
            triangleIndices+=emit;
        }
        Require(countSum==nc,"Alembic face counts do not match index stream");
        std::vector<V> positions;positions.reserve(np);
        CheckMatrix(world);
        const double determinant=Determinant(world);
        auto inv=world.inverse(true).transposed();
        const bool flip=options.clockwiseFaces!=(determinant<0);
        for(std::size_t i=0;i<np;++i){
            const V local((*p)[i]);Require(Bounded(local),"invalid Alembic source position");
            V x;world.multVecMatrix(local,x);x=Up(x,options)*options.metersPerUnit;
            Require(Bounded(x),"invalid transformed Alembic position");positions.push_back(x);
        }
        Attribute<geom::IV2fGeomParam,Imath::V2f> uv(schema.getUVsParam(),selector,np,nf,nc);
        Attribute<geom::IN3fGeomParam,Imath::V3f> norm(schema.getNormalsParam(),selector,np,nf,nc);
        for(const auto& v:uv.values)Require(Bounded(v.x)&&Bounded(v.y),"invalid Alembic UV");
        for(const auto& v:norm.values)Require(Bounded(V(v))&&V(v).length()>1e-15,"invalid Alembic normal");
        ImportedStaticPart part;
        part.name=shape.getFullName();Require(!part.name.empty()&&part.name.size()<=4096,"invalid Alembic path identity");
        auto& out=part.mesh;
        out.vertices.reserve(nc); out.normals.reserve(nc);out.indices.reserve(triangleIndices);
        if(!uv.values.empty())out.texcoords0.reserve(nc);
        std::size_t base=0;
        for(std::size_t f=0;f<nf;++f){
            const auto corners=static_cast<std::size_t>((*counts)[f]);
            std::vector<V> polygon;polygon.reserve(corners);
            std::vector<std::size_t> pointIndices;pointIndices.reserve(corners);
            // Preserve source corner identity even when mirrored; only winding of
            // emitted triangles changes. This makes topology differences explicit.
            for(std::size_t i=0;i<corners;++i){
                const auto idx=(*indices)[base+i];
                Require(idx>=0&&static_cast<std::size_t>(idx)<np,"Alembic position index out of bounds");
                const auto pi=static_cast<std::size_t>(idx);
                pointIndices.push_back(pi);polygon.push_back(positions[pi]);
            }
            auto generated=ConvexNormal(polygon,work);if(flip)generated=-generated;
            for(std::size_t i=0;i<corners;++i){
                const auto q=polygon[i];
                out.vertices.push_back({{static_cast<float>(q.x),static_cast<float>(q.y),static_cast<float>(q.z)},
                    {1.0f,1.0f,1.0f}});
                if(norm.values.empty())out.normals.push_back(Normal(generated));
                else{
                    V v;inv.multDirMatrix(V(norm.At(pointIndices[i],f,base+i)),v);
                    out.normals.push_back(Normal(Up(v,options)));
                }
                if(!uv.values.empty()){
                    const auto v=uv.At(pointIndices[i],f,base+i);
                    out.texcoords0.push_back({v.x,1.0f-v.y});
                }
            }
            for(std::size_t i=1;i+1<corners;++i){
                const auto a=static_cast<std::uint32_t>(base), b=static_cast<std::uint32_t>(base+i),
                    c=static_cast<std::uint32_t>(base+i+1);
                out.indices.push_back(a);out.indices.push_back(flip?c:b);out.indices.push_back(flip?b:c);
            }
            base+=corners;
        }
        Require(ValidateMeshAttributeStreams(out),"Alembic runtime vertex stream validation failed");
        totalVertices+=out.vertices.size();totalIndices+=out.indices.size();parts.push_back(std::move(part));
    }
    void Visit(abc::IObject object,const M& parent,std::size_t level){
        Require(level<=MaxDepth&&++objects<=MaxObjects,"Alembic sample traversal exceeded");
        M world=parent;
        const auto& header=object.getHeader();
        if(geom::IXform::matches(header)){
            geom::IXform xf(object,abc::kWrapExisting);
            const auto s=xf.getSchema().getValue(selector);
            const auto local=s.getMatrix();CheckMatrix(local);
            world=s.getInheritsXforms()?local*parent:local;
            CheckMatrix(world);Determinant(world);
        }else if(geom::IPolyMesh::matches(header)){
            Mesh(geom::IPolyMesh(object,abc::kWrapExisting),world);
        }
        for(std::size_t i=0;i<object.getNumChildren();++i)Visit(object.getChild(i),world,level+1);
    }
};
} // namespace
bool InspectAlembicArchive(const std::wstring& path,AlembicClipInfo& output,std::string& error) {
    try{
        Archive source(path);Scan scan;auto out=scan.Inspect(source.archive.getTop());
        output=std::move(out);error.clear();return true;
    }catch(const std::exception& e){error=std::string("Alembic inspect: ")+e.what();return false;}
}
bool SampleAlembicArchive(const std::wstring& path,double seconds,std::vector<ImportedStaticPart>& output,
                         std::string& error,const AlembicImportOptions& options) {
    try{
        CheckOptions(options);Require(Bounded(seconds,MaxTime),"invalid Alembic sample time");
        Archive source(path);Scan scan;const auto info=scan.Inspect(source.archive.getTop());
        Require(seconds>=info.startSeconds&&seconds<=info.endSeconds,"Alembic sample time outside authored clip");
        Sample sampler(options,seconds);M identity;identity.makeIdentity();sampler.Visit(source.archive.getTop(),identity,0);
        Require(!sampler.parts.empty(),"empty Alembic sample");
        output=std::move(sampler.parts);error.clear();return true;
    }catch(const std::exception& e){error=std::string("Alembic sample: ")+e.what();return false;}
}
}
