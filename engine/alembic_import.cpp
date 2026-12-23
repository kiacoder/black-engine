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
#include <map>
#include <set>
#include <sstream>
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
    MaxPolygonWork = 8'000'000, MaxSourceElements = 12'000'000;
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
bool VisibilityValue(geom::ObjectVisibility value,bool inherited) {
    switch(value){
    case geom::kVisibilityDeferred:return inherited;
    case geom::kVisibilityHidden:return false;
    case geom::kVisibilityVisible:return true;
    default:throw std::runtime_error("invalid Alembic visibility value");
    }
}
void CheckOptions(const AlembicImportOptions& opt) {
    Require(std::isfinite(opt.metersPerUnit)&&opt.metersPerUnit>=1e-9&&
        opt.metersPerUnit<=1e6,"invalid source units");
    Require(opt.sourceUp==AlembicSourceUp::y||opt.sourceUp==AlembicSourceUp::z,
        "invalid source up-axis");
}
class Archive {
    std::istringstream stream;
public:
    abc::IArchive archive;
    explicit Archive(const std::wstring& path) {
        Require(!path.empty()&&path.size()<=32767&&path.find(L'\0')==std::wstring::npos,
            "invalid Alembic source path");
        const std::filesystem::path p(path);
        Require(std::filesystem::is_regular_file(p),"Alembic source must be a regular file");
        std::ifstream file(p,std::ios::binary|std::ios::ate);
        Require(file.good(),"cannot open Alembic source");
        const auto size=file.tellg();
        Require(size>=16&&size<=static_cast<std::streamoff>(MaxFile),
            "Alembic source exceeds file-size bound or is truncated");
        file.seekg(0);
        std::string bytes(static_cast<std::size_t>(size),'\0');
        file.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));
        Require(file.good()&&file.peek()==std::char_traits<char>::eof(),
            "Alembic source length changed during snapshot");
        Require(bytes.compare(0,5,"Ogawa")==0,
            "only native Ogawa Alembic archives supported (not HDF5)");
        // SDK reads only from the bounded private in-memory snapshot after open.
        // This is not a filesystem atomicity or third-party sandbox guarantee.
        stream.str(std::move(bytes));
        std::vector<std::istream*> streams{&stream};
        archive=abc::IArchive(Alembic::AbcCoreOgawa::ReadArchive(streams),"archive",
            abc::ErrorHandler::kThrowPolicy);
        Require(archive.valid(),"invalid Alembic archive");
    }
};
// Resolve the archive-local instance graph using raw SDK metadata, before
// constructing an IObject for any alias. The SDK's automatic resolver can
// follow paths recursively; do not invoke it on unchecked instance topology.
class InstanceGraph {
    using Raw=Alembic::AbcCoreAbstract::ObjectReaderPtr;
    static constexpr std::size_t NoParent=std::numeric_limits<std::size_t>::max();
    struct Node {Raw raw;std::string target;std::vector<std::size_t> children;};
    std::vector<Node> nodes;
    std::map<std::string,std::size_t> paths;
    std::set<std::size_t> active;
    std::set<std::string> logicalPaths;
    std::size_t Collect(const Raw& raw,std::size_t depth) {
        Require(raw&&depth<=MaxDepth&&nodes.size()<MaxObjects,"Alembic raw hierarchy budget exceeded");
        const auto& path=raw->getFullName();const auto& name=raw->getName();
        Require(path.size()<=4096&&name.size()<=1024&&(depth==0||(!name.empty()&&name.find('/')==std::string::npos))&&name.find('\0')==std::string::npos&&path.find('\0')==std::string::npos,"Alembic hierarchy name/path budget exceeded");
        const auto idx=nodes.size();
        Require(paths.emplace(path,idx).second,"duplicate Alembic raw object path");
        nodes.push_back({raw,{},{}});
        const auto tag=raw->getMetaData().get("isInstance");
        Require(tag.empty()||tag=="1","invalid Alembic instance metadata");
        const auto num=raw->getNumChildren();
        Require(num<=MaxObjects-nodes.size(),"Alembic raw child count exceeds hierarchy budget");
        if(tag=="1"){
            Require(depth>0&&num==0&&raw->getMetaData().get("schema").empty(),"invalid Alembic instance placeholder");
            abc::ICompoundProperty props(raw->getProperties(),abc::kWrapExisting,abc::ErrorHandler::kThrowPolicy);
            Require(props.valid()&&props.getNumProperties()==1&&props.getPropertyHeader(0).getName()==".instanceSource"&&
                abc::IStringProperty::matches(props.getPropertyHeader(0)),"invalid Alembic instance source property");
            abc::IStringProperty source(props,".instanceSource");
            Require(source.getNumSamples()==1,"animated Alembic instance target unsupported");
            auto target=source.getValue();
            Require(target.size()>1&&target.size()<=4096&&target.front()=='/'&&target.find('\0')==std::string::npos,
                    "invalid Alembic instance source path");
            nodes[idx].target=std::move(target);
        }else for(std::size_t n=0;n<num;++n){
            const auto child=Collect(raw->getChild(n),depth+1);
            nodes[idx].children.push_back(child);
        }
        return idx;
    }
    void Expand(std::size_t idx,std::string path,std::size_t parent,std::size_t depth) {
        Require(depth<=MaxDepth&&expanded.size()<MaxObjects&&path.size()<=4096,
                "Alembic expanded hierarchy budget exceeded");
        if(!nodes[idx].target.empty()){
            const auto it=paths.find(nodes[idx].target);
            Require(it!=paths.end()&&nodes[it->second].target.empty(),"missing or aliased Alembic instance source");
            idx=it->second;
            Require(!geom::IFaceSet::matches(nodes[idx].raw->getHeader()),
                    "Alembic face-set instance unsupported");
        }
        Require(active.insert(idx).second,"cyclic Alembic instance hierarchy");
        Require(logicalPaths.insert(path).second,"duplicate Alembic expanded object path");
        const auto slot=expanded.size();
        expanded.push_back({abc::IObject(nodes[idx].raw,abc::ErrorHandler::kThrowPolicy),std::move(path),parent});
        for(const auto child:nodes[idx].children){
            const auto childPath=(expanded[slot].path=="/"?std::string():expanded[slot].path)+"/"+nodes[child].raw->getName();
            Expand(child,childPath,slot,depth+1);
        }
        active.erase(idx);
    }
public:
    struct Entry {abc::IObject object;std::string path;std::size_t parent;};
    std::vector<Entry> expanded;
    explicit InstanceGraph(abc::IArchive& archive){
        // Keep all physical nodes and alias paths indexed. Expanded objects
        // are source readers with hierarchy paths supplied by the actual use
        // site, never source-parent world transforms or names.
        const auto root=Collect(archive.getPtr()->getTop(),0);
        Expand(root,nodes[root].raw->getFullName(),NoParent,0);
    }
    static bool IsRoot(const Entry& e){return e.parent==NoParent;}
};
template<class P> std::size_t ArrayLength(const P& property,const abc::ISampleSelector& selector,
                                         std::size_t limit,bool emptyAllowed=false) {
    Alembic::Util::Dimensions dimensions;
    Require(property.valid(),"missing Alembic array property");
    property.getDimensions(dimensions,selector);
    Require(dimensions.rank()==1&&dimensions[0]<=limit&&(emptyAllowed||dimensions[0]>0),
            "invalid/excessive Alembic array dimensions");
    return dimensions[0];
}
void ChargeSource(std::size_t& total,std::size_t elements) {
    Require(elements<=MaxSourceElements-total,"Alembic aggregate source array budget exceeded");
    total+=elements;
}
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
    void Visit(const InstanceGraph& graph,std::size_t idx) {
        const auto& entry=graph.expanded[idx];auto object=entry.object;
        const bool root=InstanceGraph::IsRoot(entry);
        Require(++objects<=MaxObjects,"Alembic hierarchy limit exceeded");
        const auto& header=object.getHeader();
        Require(entry.path.size()<=4096&&object.getName().size()<=1024,
                "Alembic hierarchy name/path budget exceeded");
        Require(object.getProperties().getNumProperties()<=1024,
                "Alembic object property budget exceeded");
        auto visibility=geom::GetVisibilityProperty(object);
        if(visibility.valid()){
            Property(visibility);
            // Validate every authored opinion before any sampled publication.
            // A face set is a partition of a polygon mesh, not a separately
            // renderable schema; hidden face-set opinions have no defined
            // triangle ownership semantics in this profile.
            for(std::size_t i=0;i<visibility.getNumSamples();++i){
                const auto raw=visibility.getValue(abc::ISampleSelector(static_cast<abc::index_t>(i)));
                const auto v=static_cast<geom::ObjectVisibility>(raw);
                (void)VisibilityValue(v,true);
                Require(!geom::IFaceSet::matches(header)||v==geom::kVisibilityDeferred,
                        "explicit face-set visibility unsupported");
            }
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
            // IXform::getTimeSampling() describes the inheritance property.
            // Its SDK evaluation samples .vals independently; include both
            // property schedules for low-level/externally authored archives.
            if(const auto* values=schema.getPropertyHeader(".vals")){
                if(values->isArray())Property(abc::IArrayProperty(schema,".vals"));
                else if(values->isScalar())Property(abc::IScalarProperty(schema,".vals"));
                else Require(false,"invalid Alembic transform value property");
            }
            Require(!schema.getArbGeomParams().valid()||schema.getArbGeomParams().getNumProperties()==0,
                "arbitrary Alembic transform attributes unsupported");
        }else if(geom::IPolyMesh::matches(header)){
            Require(++meshes<=MaxParts,"Alembic mesh-part limit exceeded");
            geom::IPolyMesh mesh(object,abc::kWrapExisting);
            auto& schema=mesh.getSchema();
            std::vector<std::string> faceSets; schema.getFaceSetNames(faceSets);
            Require(faceSets.size()<=MaxParts-meshes,"Alembic face-set partition count exceeded");
            meshes+=faceSets.size();
            if(schema.getArbGeomParams().valid() && schema.getArbGeomParams().getNumProperties()!=0) throw std::runtime_error("arbitrary geometry attribute unsupported: "+schema.getArbGeomParams().getPropertyHeader(0).getName());
            Property(schema.getPositionsProperty());
            Property(schema.getFaceCountsProperty());
            Property(schema.getFaceIndicesProperty());
            GeomParam(schema.getUVsParam());GeomParam(schema.getNormalsParam());
        }else if(geom::IFaceSet::matches(header)){
            Require(!root&&geom::IPolyMesh::matches(graph.expanded[entry.parent].object.getHeader())&&object.getNumChildren()==0,"Alembic face set must be a leaf child of polygon mesh");
            geom::IFaceSet fs(object,abc::kWrapExisting);auto& schema=fs.getSchema();
            Require(!schema.getArbGeomParams().valid()||schema.getArbGeomParams().getNumProperties()==0,"arbitrary Alembic face-set attributes unsupported");
            Property(schema.getFacesProperty());
        }else{
            // A plain grouping object is acceptable only if no authored schema
            // or property payload (other than optional visibility) would be lost.
            if(geom::IPoints::matches(header))throw std::runtime_error("Alembic Points schema needs native point primitives, unsupported by triangle cache");
            if(geom::ICurves::matches(header))throw std::runtime_error("Alembic Curves schema needs native curve primitives, unsupported by triangle cache");
            if(geom::ISubD::matches(header))throw std::runtime_error("Alembic SubD schema needs faithful subdivision evaluation, unsupported by triangle cache");
            if(geom::ICamera::matches(header))throw std::runtime_error("Alembic Camera schema needs native camera tracks, unsupported by triangle cache");
            Require(header.getMetaData().get("schema").empty(),"unsupported Alembic object schema");
            auto props=object.getProperties();
            for(std::size_t i=0;i<props.getNumProperties();++i)
                Require(props.getPropertyHeader(i).getName()==geom::kVisibilityPropertyName || (root && props.getPropertyHeader(i).getName()==".childBnds" && abc::IBox3dProperty::matches(props.getPropertyHeader(i))),
                        ("unsupported Alembic grouping object property: "+object.getFullName()+"/"+props.getPropertyHeader(i).getName()).c_str());
        }

    }
    AlembicClipInfo Inspect(const InstanceGraph& graph) {
        for(std::size_t idx=0;idx<graph.expanded.size();++idx)Visit(graph,idx);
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
            std::size_t positions,std::size_t faces,std::size_t corners,std::size_t& sourceElements) {
        if(!param.valid())return;
        scope=param.getScope();
        const auto count=ScopeCount(scope,positions,faces,corners);
        const auto valueCount=ArrayLength(param.getValueProperty(),sel,MaxVertices);
        ChargeSource(sourceElements,valueCount);
        if(param.isIndexed()){
            const auto idxCount=ArrayLength(param.getIndexProperty(),sel,MaxVertices);
            Require(idxCount==count,"invalid Alembic attribute index cardinality");
            ChargeSource(sourceElements,idxCount);
        }else Require(valueCount==count,"invalid Alembic attribute value cardinality");
        auto v=param.getValueProperty().getValue(sel);
        Require(v&&v->size()==valueCount&&count<=MaxVertices,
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
// Deterministic ear clipping for a single simple planar polygon.
// Retains original corner IDs (including face-varying UV/normal samples).
// Rejects crossing, coincident or collinear edges rather than inventing topology.
struct PolygonTriangles {
    V normal;
    std::vector<std::array<std::size_t,3>> triangles;
};
struct Point2 { double x=0,y=0; };
double Orient(Point2 a,Point2 b,Point2 c) {
    return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
}
PolygonTriangles TriangulatePolygon(const std::vector<V>& points,std::size_t& work) {
    const auto n=points.size();
    Require(n>=3&&n<=MaxFaceCorners,"invalid Alembic polygon corner count");
    auto charge=[&](){Require(work<MaxPolygonWork,"Alembic polygon work limit exceeded");++work;};
    V area(0.0);const auto origin=points[0];
    double extent=0;
    for(std::size_t i=1;i<n;++i)extent=std::max(extent,(points[i]-origin).length());
    Require(extent>1e-12&&std::isfinite(extent),"degenerate Alembic polygon");
    for(std::size_t i=0;i<n;++i)area+=Cross(points[i]-origin,points[(i+1)%n]-origin);
    Require(area.length()>extent*extent*1e-12,"degenerate Alembic polygon area");
    const auto normal=Unit(area);
    const double tolerance=extent*extent*1e-12;
    const auto absX=std::abs(normal.x),absY=std::abs(normal.y),absZ=std::abs(normal.z);
    const int axis=absX>=absY&&absX>=absZ?0:(absY>=absZ?1:2);
    std::vector<Point2> p; p.reserve(n);
    for(const auto& v:points){
        const auto q=v-origin;
        Require(std::abs(Dot(q,normal))<=extent*1e-5,"nonplanar Alembic polygon unsupported");
        p.push_back(axis==0?Point2{q.y,q.z}:axis==1?Point2{q.z,q.x}:Point2{q.x,q.y});
    }
    const double sign=(axis==0?normal.x:axis==1?normal.y:normal.z)>0?1.0:-1.0;
    auto turn=[&](std::size_t a,std::size_t b,std::size_t c){charge();return sign*Orient(p[a],p[b],p[c]);};
    auto inBox=[&](Point2 a,Point2 b,Point2 v){
        const double e=extent*1e-12;
        return v.x>=std::min(a.x,b.x)-e&&v.x<=std::max(a.x,b.x)+e&&v.y>=std::min(a.y,b.y)-e&&v.y<=std::max(a.y,b.y)+e;
    };
    auto edgesCross=[&](std::size_t a,std::size_t b,std::size_t c,std::size_t d){
        const auto abC=turn(a,b,c),abD=turn(a,b,d),cdA=turn(c,d,a),cdB=turn(c,d,b);
        auto opposite=[&](double u,double v){return (u>tolerance&&v< -tolerance)||(u< -tolerance&&v>tolerance);};
        return (opposite(abC,abD)&&opposite(cdA,cdB))||
           (std::abs(abC)<=tolerance&&inBox(p[a],p[b],p[c]))||
           (std::abs(abD)<=tolerance&&inBox(p[a],p[b],p[d]))||
           (std::abs(cdA)<=tolerance&&inBox(p[c],p[d],p[a]))||
           (std::abs(cdB)<=tolerance&&inBox(p[c],p[d],p[b]));
    };
    bool convex=true;
    for(std::size_t i=0;i<n;++i){
        const auto j=(i+1)%n,k=(i+2)%n;
        const auto bend=turn(i,j,k);
        Require(std::abs(bend)>tolerance,"collinear/duplicate Alembic polygon corners unsupported");
        convex=convex&&bend>0;
        for(std::size_t q=i+1;q<n;++q){
            const auto r=(q+1)%n;
            if(q==j||r==i)continue;
            Require(!edgesCross(i,j,q,r),"self-intersecting Alembic polygon unsupported");
        }
    }
    PolygonTriangles result{normal,{}};
    result.triangles.reserve(n-2);
    if(convex){
        // Keep the existing fan for strictly convex faces and stable cache IDs.
        for(std::size_t i=1;i+1<n;++i)result.triangles.push_back({0,i,i+1});
    }else{
        std::vector<std::size_t> active;active.reserve(n);
        for(std::size_t i=0;i<n;++i)active.push_back(i);
        while(active.size()>3){
            bool found=false;
            for(std::size_t i=0;i<active.size();++i){
                const auto a=active[(i+active.size()-1)%active.size()],b=active[i],c=active[(i+1)%active.size()];
                if(turn(a,b,c)<=tolerance)continue;
                bool blocked=false;
                for(auto v:active){
                    if(v==a||v==b||v==c)continue;
                    if(turn(a,b,v)>=-tolerance&&turn(b,c,v)>=-tolerance&&turn(c,a,v)>=-tolerance){blocked=true;break;}
                }
                if(blocked)continue;
                result.triangles.push_back({a,b,c});
                active.erase(active.begin()+static_cast<std::ptrdiff_t>(i));found=true;break;
            }
            Require(found,"Alembic polygon cannot be triangulated without degenerate ears");
        }
        Require(turn(active[0],active[1],active[2])>tolerance,"degenerate final Alembic polygon ear");
        result.triangles.push_back({active[0],active[1],active[2]});
    }
    // Area conservation and sign per output triangle detect unexpected numerical
    // or algorithm failure without renumbering authored corners.
    double triArea=0;
    for(const auto& t:result.triangles){
        const auto a=turn(t[0],t[1],t[2]);
        Require(a>tolerance,"degenerate Alembic triangulation");
        triArea+=a;
    }
    double signedArea=0;
    for(std::size_t i=0;i<n;++i){
        const auto j=(i+1)%n;
        signedArea+=sign*(p[i].x*p[j].y-p[i].y*p[j].x);
    }
    Require(std::abs(triArea-signedArea)<=std::max(tolerance*double(n)*8.0,std::abs(signedArea)*1e-10),
            "Alembic triangulation area mismatch");
    return result;
}

struct Sample {
    const AlembicImportOptions& options;
    abc::ISampleSelector selector;
    std::vector<ImportedStaticPart> parts;
    std::size_t totalVertices=0,totalIndices=0,work=0,objects=0,sourceElements=0;
    explicit Sample(const AlembicImportOptions& opt,double seconds)
        :options(opt),selector(seconds,abc::ISampleSelector::kFloorIndex){}
    void Mesh(geom::IPolyMesh shape,const M& world,bool publishVisible,const std::string& path) {
        auto& schema=shape.getSchema();
        auto positionsProperty=schema.getPositionsProperty();
        auto indicesProperty=schema.getFaceIndicesProperty();
        auto countsProperty=schema.getFaceCountsProperty();
        const auto npRaw=ArrayLength(positionsProperty,selector,MaxVertices);
        const auto ncRaw=ArrayLength(indicesProperty,selector,MaxVertices-totalVertices);
        const auto nfRaw=ArrayLength(countsProperty,selector,ncRaw/3);
        ChargeSource(sourceElements,npRaw);ChargeSource(sourceElements,ncRaw);ChargeSource(sourceElements,nfRaw);
        // Read only explicitly supported streams rather than materializing ignored schema fields.
        auto p=positionsProperty.getValue(selector);
        auto indices=indicesProperty.getValue(selector);
        auto counts=countsProperty.getValue(selector);
        Require(p&&indices&&counts&&p->size()==npRaw&&indices->size()==ncRaw&&counts->size()==nfRaw&&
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
        Attribute<geom::IV2fGeomParam,Imath::V2f> uv(schema.getUVsParam(),selector,np,nf,nc,sourceElements);
        Attribute<geom::IN3fGeomParam,Imath::V3f> norm(schema.getNormalsParam(),selector,np,nf,nc,sourceElements);
        for(const auto& v:uv.values)Require(Bounded(v.x)&&Bounded(v.y),"invalid Alembic UV");
        for(const auto& v:norm.values)Require(Bounded(V(v))&&V(v).length()>1e-15,"invalid Alembic normal");
        // Face sets retain their authored full path as stable geometry part name.
        // Set membership sampled independently; overlapping groups cannot be
        // flattened to unique draw ownership without silently duplicating faces.
        std::vector<std::string> faceSets;schema.getFaceSetNames(faceSets);
        std::sort(faceSets.begin(),faceSets.end());
        Require(faceSets.size()<MaxParts&&faceSets.size()+1<=MaxParts-parts.size(),"Alembic face-set partition limit exceeded");
        std::vector<ImportedStaticPart> partitions(faceSets.size()+1);
        partitions[0].name=path;
        std::vector<std::size_t> owners(nf,0);
        std::size_t membership=0;
        for(std::size_t slot=0;slot<faceSets.size();++slot){
            auto fs=schema.getFaceSet(faceSets[slot]);
            partitions[slot+1].name=path+"/"+faceSets[slot];
            const auto facesProperty=fs.getSchema().getFacesProperty();
            const auto faceLength=ArrayLength(facesProperty,selector,nf-membership,true);
            ChargeSource(sourceElements,faceLength);
            const auto faces=facesProperty.getValue(selector);
            Require(faces&&faces->size()==faceLength,"invalid Alembic face-set membership count");
            membership+=faces->size();
            for(std::size_t f=0;f<faces->size();++f){
                const auto index=(*faces)[f];
                Require(index>=0&&static_cast<std::size_t>(index)<nf,"Alembic face-set index out of bounds");
                auto& owner=owners[static_cast<std::size_t>(index)];
                Require(owner==0,"overlapping/duplicate Alembic face-set membership unsupported");
                owner=slot+1;
            }
        }
        for(const auto& part:partitions)Require(!part.name.empty()&&part.name.size()<=4096,"invalid Alembic part path identity");
        struct PartCount {std::size_t vertices=0,indices=0;};
        std::vector<PartCount> sizes(partitions.size());
        for(std::size_t f=0;f<nf;++f){
            auto& count=sizes[owners[f]];
            const auto corners=static_cast<std::size_t>((*counts)[f]);
            count.vertices+=corners;count.indices+=3u*(corners-2u);
        }
        for(std::size_t k=0;k<partitions.size();++k){
            auto& m=partitions[k].mesh;
            m.vertices.reserve(sizes[k].vertices);m.normals.reserve(sizes[k].vertices);m.indices.reserve(sizes[k].indices);
            if(!uv.values.empty())m.texcoords0.reserve(sizes[k].vertices);
        }
        std::size_t base=0;
        for(std::size_t f=0;f<nf;++f){
            auto& out=partitions[owners[f]].mesh;
            const auto emittedBase=out.vertices.size();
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
            const auto triangulated=TriangulatePolygon(polygon,work);
            auto generated=triangulated.normal;if(flip)generated=-generated;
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
            for(const auto& tri:triangulated.triangles){
                const auto a=static_cast<std::uint32_t>(emittedBase+tri[0]),b=static_cast<std::uint32_t>(emittedBase+tri[1]),
                    c=static_cast<std::uint32_t>(emittedBase+tri[2]);
                out.indices.push_back(a);out.indices.push_back(flip?c:b);out.indices.push_back(flip?b:c);
            }
            base+=corners;
        }
        for(auto& part:partitions){
            if(part.mesh.indices.empty())continue; // Empty sets/remaining group have no draw part.
            Require(ValidateMeshAttributeStreams(part.mesh),"Alembic runtime vertex stream validation failed");
            totalVertices+=part.mesh.vertices.size();totalIndices+=part.mesh.indices.size();if(publishVisible)parts.push_back(std::move(part));
        }
    }
    void Visit(const InstanceGraph& graph){
        std::vector<M> transforms;transforms.reserve(graph.expanded.size());
        std::vector<bool> visibilities;visibilities.reserve(graph.expanded.size());
        for(const auto& entry:graph.expanded){
            Require(++objects<=MaxObjects,"Alembic sample traversal exceeded");
            auto object=entry.object;
            const bool root=InstanceGraph::IsRoot(entry);
            M parent;parent.makeIdentity();if(!root)parent=transforms[entry.parent];
            M world=parent;
            const bool visible=VisibilityValue(geom::GetVisibility(object,selector),root?true:visibilities[entry.parent]);
            const auto& header=object.getHeader();
            if(geom::IXform::matches(header)){
                geom::IXform xf(object,abc::kWrapExisting);
                auto& schema=xf.getSchema();
                if(const auto* values=schema.getPropertyHeader(".vals");values&&values->isArray())
                    ChargeSource(sourceElements,ArrayLength(abc::IArrayProperty(schema,".vals"),selector,1024));
                const auto s=schema.getValue(selector);
                const auto local=s.getMatrix();CheckMatrix(local);
                world=s.getInheritsXforms()?local*parent:local;
                CheckMatrix(world);Determinant(world);
            }else if(geom::IPolyMesh::matches(header)){
                Mesh(geom::IPolyMesh(object,abc::kWrapExisting),world,visible,entry.path);
            }
            transforms.push_back(world);visibilities.push_back(visible);
        }
    }
};
} // namespace
bool InspectAlembicArchive(const std::wstring& path,AlembicClipInfo& output,std::string& error) {
    try{
        Archive source(path);InstanceGraph graph(source.archive);Scan scan;auto out=scan.Inspect(graph);
        output=std::move(out);error.clear();return true;
    }catch(const std::exception& e){error=std::string("Alembic inspect: ")+e.what();return false;}
}
bool SampleAlembicArchive(const std::wstring& path,double seconds,std::vector<ImportedStaticPart>& output,
                         std::string& error,const AlembicImportOptions& options) {
    try{
        CheckOptions(options);Require(Bounded(seconds,MaxTime),"invalid Alembic sample time");
        Archive source(path);InstanceGraph graph(source.archive);Scan scan;const auto info=scan.Inspect(graph);
        Require(seconds>=info.startSeconds&&seconds<=info.endSeconds,"Alembic sample time outside authored clip");
        Sample sampler(options,seconds);sampler.Visit(graph);
        // All meshes may be hidden at an authored event; no dummy geometry.
        output=std::move(sampler.parts);error.clear();return true;
    }catch(const std::exception& e){error=std::string("Alembic sample: ")+e.what();return false;}
}
bool ForEachAlembicSample(const std::wstring& path,const AlembicSampleVisitor& visitor,
                          AlembicClipReadStats& stats,std::string& error,const AlembicImportOptions& options) {
    AlembicClipReadStats run;
    try{
        CheckOptions(options);Require(bool(visitor),"missing Alembic sample visitor");
        Archive source(path);++run.archiveOpens;
        const InstanceGraph graph(source.archive);
        Scan scan;++run.scheduleScans;const auto info=scan.Inspect(graph);
        // Sequence limits cap aggregate decode effort independently of output
        // storage. The cache builder can impose a smaller byte budget.
        constexpr std::size_t MaxClipVertices=16'000'000,MaxClipIndices=48'000'000,
            MaxClipPredicates=128'000'000,MaxClipObjectVisits=16'000'000,MaxClipSourceElements=96'000'000;
        for(const auto seconds:info.sampleTimesSeconds){
            Sample sampler(options,seconds);sampler.Visit(graph);
            // All meshes may be hidden at an authored event; no dummy geometry.
            Require(sampler.totalVertices<=MaxClipVertices-run.decodedVertices&&
                sampler.totalIndices<=MaxClipIndices-run.decodedIndices&&sampler.work<=MaxClipPredicates-run.polygonPredicates&&
                sampler.objects<=MaxClipObjectVisits-run.objectVisits&&sampler.sourceElements<=MaxClipSourceElements-run.sourceArrayElements,"Alembic aggregate clip work limit exceeded");
            run.decodedVertices+=sampler.totalVertices;run.decodedIndices+=sampler.totalIndices;
            run.polygonPredicates+=sampler.work;run.objectVisits+=sampler.objects;run.sourceArrayElements+=sampler.sourceElements;
            run.peakSampleVertices=std::max(run.peakSampleVertices,sampler.totalVertices);
            run.peakSampleIndices=std::max(run.peakSampleIndices,sampler.totalIndices);
            ++run.validatedSamples;
            std::string consumerError;
            if(!visitor(seconds,sampler.parts,consumerError)){
                stats=run;error=consumerError.empty()?"Alembic sample visitor stopped":std::move(consumerError);return false;
            }
            ++run.deliveredSamples;
        }
        stats=run;error.clear();return true;
    }catch(const std::exception& e){stats=run;error=std::string("Alembic sequential read: ")+e.what();return false;}
}

}
