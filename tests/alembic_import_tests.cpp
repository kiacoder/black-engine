#include "alembic_import.h"
#include <Alembic/AbcGeom/All.h>
#include <Alembic/AbcCoreOgawa/All.h>
#include <array>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace {
namespace a=Alembic::Abc;
namespace g=Alembic::AbcGeom;
namespace o=Alembic::AbcCoreOgawa;
void Check(bool ok,const std::string& msg) { if(!ok) throw std::runtime_error(msg); }
bool Close(double x,double y){return std::abs(x-y)<1e-5;}
struct Temp {
    std::filesystem::path dir;
    Temp(){dir=std::filesystem::temp_directory_path()/("black-abc-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));std::filesystem::create_directory(dir);}
    ~Temp(){std::error_code e;std::filesystem::remove_all(dir,e);}
};
void Build(const std::filesystem::path& path,bool change=false,bool concave=false,bool hidden=false,int malformed=0) {
    a::OArchive archive(o::WriteArchive(),path.string());
    const auto t=archive.addTimeSampling(a::TimeSampling(0.5, 2.0));
    const auto tx=archive.addTimeSampling(a::TimeSampling(0.25, 2.0));
    g::OXform x(archive.getTop(),"root",tx);
    for(int i=0;i<3;++i){g::XformSample s;s.setTranslation(Imath::V3d(10.0+i,0.,0.));x.getSchema().set(s);}
    if(hidden){auto p=g::CreateVisibilityProperty(x,tx);p.set(g::kVisibilityHidden);}
    g::OPolyMesh m(x,"mesh",t);
    std::array<Imath::V3f,4> p{{{0,0,0},{0,1,0},{1,1,0},{1,0,0}}};
    const std::int32_t ids[]={0,1,2,3},counts[]={4},tri[]={0,1,2},tc[]={3};
    const Imath::V2f uv[]={{0,0},{0,1},{1,1},{1,0}};
    const std::uint32_t uidx[]={0,1,2,3};
    const Imath::V3f norms[]={{0,0,1}};
    g::OV2fGeomParam::Sample uvp(a::V2fArraySample(uv,4),a::UInt32ArraySample(uidx,4),g::kFacevaryingScope);
    g::ON3fGeomParam::Sample np(a::N3fArraySample(norms,1),g::kConstantScope);
    if(concave)p[2]=Imath::V3f(0.25f,0.25f,0);
    if(malformed==1){p[1]=Imath::V3f(1,1,0);p[2]=Imath::V3f(0,1,0);}
    if(malformed==2)p[2].z=0.25f;
    if(malformed==3)p[2]=p[1];
    g::OPolyMeshSchema::Sample s(a::P3fArraySample(p.data(),4),a::Int32ArraySample(ids,4),a::Int32ArraySample(counts,1),uvp,np);
    m.getSchema().set(s);
    for(auto& q:p)q.z=1.0f;
    if(change){
        g::OV2fGeomParam::Sample u(a::V2fArraySample(uv,4),a::UInt32ArraySample(uidx,3),g::kFacevaryingScope);
        g::OPolyMeshSchema::Sample ts(a::P3fArraySample(p.data(),4),a::Int32ArraySample(tri,3),a::Int32ArraySample(tc,1),u,np);
        m.getSchema().set(ts);
    }else{
        g::OPolyMeshSchema::Sample s2(a::P3fArraySample(p.data(),4),a::Int32ArraySample(ids,4),a::Int32ArraySample(counts,1),uvp,np);
        m.getSchema().set(s2);
    }
}

void BuildOverBudget(const std::filesystem::path& path,int mode){
    a::OArchive archive(o::WriteArchive(),path.string());
    auto top=archive.getTop();
    if(mode==0){
        a::OObject group(top,"group");
        for(std::size_t n=0;n<129;++n)group=a::OObject(group,"x");
        return;
    }
    if(mode==1){
        a::OObject group(top,std::string(1025,'x'));
        return;
    }
    if(mode==2){
        a::OObject group(top,"group");
        for(std::size_t n=0;n<1025;++n){a::OInt32Property prop(group.getProperties(),"p"+std::to_string(n));prop.set(0);}
        return;
    }
    g::OPolyMesh m(top,"mesh");
    std::vector<Imath::V3f> points(2'000'001,Imath::V3f(0,0,0));
    points[1]=Imath::V3f(0,1,0);points[2]=Imath::V3f(1,0,0);
    const std::int32_t ids[]={0,1,2},counts[]={3};
    m.getSchema().set(g::OPolyMeshSchema::Sample(a::P3fArraySample(points.data(),points.size()),a::Int32ArraySample(ids,3),a::Int32ArraySample(counts,1)));
}
void BuildInstances(const std::filesystem::path& path,int mode=0){
    a::OArchive archive(o::WriteArchive(),path.string());
    auto top=archive.getTop();
    if(mode==1||mode==2){
        a::OObject group(top,"group");
        if(mode==1){
            a::MetaData md;md.set("isInstance","1");
            a::OObject bad(group,"missing",md);
            a::OStringProperty source(bad.getProperties(),".instanceSource");source.set("/absent");
        }else{
            a::OObject other(top,"other");
            Check(group.addChildInstance(other,"ref")&&other.addChildInstance(group,"ref"),"SDK cyclic instance fixture");
        }
        return;
    }
    const auto clock=archive.addTimeSampling(a::TimeSampling(1.0,1.0));
    g::OXform proto(top,"prototype",clock);
    for(int i=0;i<2;++i){g::XformSample s;s.setTranslation(Imath::V3d(2.0+i,0.,0.));proto.getSchema().set(s);}
    g::OPolyMesh mesh(proto,"mesh",clock);
    std::array<Imath::V3f,3> points{{{0,0,0},{0,1,0},{1,0,0}}};
    const std::int32_t ids[]={0,1,2},counts[]={3};
    const Imath::V2f uv[]={{0,0},{0,1},{1,0}};
    const Imath::V3f normals[]={{0,0,1}};
    g::OV2fGeomParam::Sample uvp(a::V2fArraySample(uv,3),g::kFacevaryingScope);
    g::ON3fGeomParam::Sample np(a::N3fArraySample(normals,1),g::kConstantScope);
    for(int i=0;i<2;++i){
        for(auto& q:points)q.z=static_cast<float>(i);
        mesh.getSchema().set(g::OPolyMeshSchema::Sample(a::P3fArraySample(points.data(),3),a::Int32ArraySample(ids,3),a::Int32ArraySample(counts,1),uvp,np));
    }
    auto& set=mesh.getSchema().createFaceSet("surface");
    const std::int32_t faces[]={0};
    g::OFaceSetSchema::Sample fs(a::Int32ArraySample(faces,1));
    fs.setSelfBounds(Imath::Box3d(Imath::V3d(0,0,0),Imath::V3d(1,1,1)));set.getSchema().set(fs);
    if(mode==3){
        a::OObject previous=proto;
        for(int i=0;i<14;++i){
            a::OObject next(top,"fan"+std::to_string(i));
            Check(next.addChildInstance(previous,"a")&&next.addChildInstance(previous,"b"),"SDK expansion fixture");
            previous=next;
        }
        return;
    }
    g::OXform direct(top,"direct");
    g::XformSample d;d.setTranslation(Imath::V3d(10,0,0));direct.getSchema().set(d);
    auto visibility=g::CreateVisibilityProperty(direct,clock);visibility.set(g::kVisibilityVisible);visibility.set(g::kVisibilityHidden);
    Check(direct.addChildInstance(mesh,"copied"),"SDK direct shape instance");
    a::OObject bundle(top,"bundle");
    Check(bundle.addChildInstance(proto,"link"),"SDK subtree instance");
    g::OXform mirror(top,"mirror");
    Imath::M44d matrix;matrix.makeIdentity();matrix[0][0]=-2;matrix[3][0]=20;
    g::XformSample m;m.setMatrix(matrix);mirror.getSchema().set(m);
    Check(mirror.addChildInstance(bundle,"cluster"),"SDK nested acyclic instance");
}
void BuildFaceSets(const std::filesystem::path& path,int mode=0){
    a::OArchive archive(o::WriteArchive(),path.string());
    const auto t=archive.addTimeSampling(a::TimeSampling(0.5,2.0));
    g::OPolyMesh m(archive.getTop(),"sets",t);
    std::array<Imath::V3f,9> p{{{0,0,0},{0,1,0},{1,0,0},{2,0,0},{2,1,0},{3,0,0},{4,0,0},{4,1,0},{5,0,0}}};
    const std::int32_t ids[]={0,1,2,3,4,5,6,7,8},counts[]={3,3,3};
    const Imath::V2f uv[]={{0,0},{0,1},{1,0},{0,0},{0,1},{1,0},{0,0},{0,1},{1,0}};
    g::OV2fGeomParam::Sample uvp(a::V2fArraySample(uv,9),g::kFacevaryingScope);
    g::OPolyMeshSchema::Sample sample(a::P3fArraySample(p.data(),9),a::Int32ArraySample(ids,9),a::Int32ArraySample(counts,3),uvp);
    m.getSchema().set(sample);
    const std::int32_t f0[]={0},f1[]={1},f2[]={2},bad[]={3},duplicate[]={0,0};
    auto& alpha=m.getSchema().createFaceSet("Alpha");alpha.getSchema().setTimeSampling(t);
    const auto first=mode==1?a::Int32ArraySample(f2,1):mode==2?a::Int32ArraySample(bad,1):mode==3?a::Int32ArraySample(duplicate,2):a::Int32ArraySample(f0,1);
    auto Set=[](g::OFaceSetSchema& schema,const a::Int32ArraySample& values){
        g::OFaceSetSchema::Sample s(values);
        s.setSelfBounds(Imath::Box3d(Imath::V3d(0,0,0),Imath::V3d(5,1,0)));
        schema.set(s);
    };
    Set(alpha.getSchema(),first);
    Set(alpha.getSchema(),a::Int32ArraySample(f1,1));
    auto& beta=m.getSchema().createFaceSet("Beta");beta.getSchema().setTimeSampling(t);
    Set(beta.getSchema(),a::Int32ArraySample(f2,1));
}


void BuildLongClip(const std::filesystem::path& path,std::size_t count){
    a::OArchive archive(o::WriteArchive(),path.string());
    const auto t=archive.addTimeSampling(a::TimeSampling(1.0/30.0,5.0));
    g::OPolyMesh m(archive.getTop(),"longClip",t);
    std::array<Imath::V3f,3> p{{{0,0,0},{0,1,0},{1,0,0}}};
    const std::int32_t ids[]={0,1,2},counts[]={3};
    for(std::size_t i=0;i<count;++i){
        for(auto& q:p)q.z=static_cast<float>(i)*0.01f;
        g::OPolyMeshSchema::Sample sample(a::P3fArraySample(p.data(),3),a::Int32ArraySample(ids,3),a::Int32ArraySample(counts,1));
        m.getSchema().set(sample);
    }
}


void Retimestamp(a::OCompoundProperty schema,const char* name,std::uint32_t t){
    auto property=schema.getPtr()->getProperty(name);
    Check(bool(property),std::string("missing writer property ")+name);
    if(property->isArray())property->asArrayPtr()->setTimeSamplingIndex(t);
    else if(property->isScalar())property->asScalarPtr()->setTimeSamplingIndex(t);
    else Check(false,"unsupported writer compound retimestamp");
}
void BuildVisibility(const std::filesystem::path& path,bool invalid=false,bool malformedHidden=false){
    namespace core=Alembic::AbcCoreAbstract;
    a::OArchive archive(o::WriteArchive(),path.string());
    const auto geo=archive.addTimeSampling(a::TimeSampling(core::TimeSamplingType(2,1.0),{2.0,2.4}));
    const auto vals=archive.addTimeSampling(a::TimeSampling(core::TimeSamplingType(core::TimeSamplingType::kAcyclic),{2.0,2.2,3.2,3.4}));
    const auto parentVis=archive.addTimeSampling(a::TimeSampling(core::TimeSamplingType(core::TimeSamplingType::kAcyclic),{2.0,2.15,2.55,3.15,3.45}));
    const auto childVis=archive.addTimeSampling(a::TimeSampling(core::TimeSamplingType(core::TimeSamplingType::kAcyclic),{2.0,2.3,3.25,3.5}));
    const auto uvClock=archive.addTimeSampling(a::TimeSampling(core::TimeSamplingType(core::TimeSamplingType::kAcyclic),{2.0,2.25,3.1,3.4}));
    const auto normalClock=archive.addTimeSampling(a::TimeSampling(core::TimeSamplingType(core::TimeSamplingType::kAcyclic),{2.0,2.35,3.05,3.4}));
    g::OXform root(archive.getTop(),"root");g::XformSample p;p.setTranslation(Imath::V3d(100,0,0));root.getSchema().set(p);
    auto rv=g::CreateVisibilityProperty(root,parentVis);
    for(const auto v:{g::kVisibilityVisible,g::kVisibilityHidden,g::kVisibilityVisible,g::kVisibilityHidden,g::kVisibilityVisible})rv.set(static_cast<std::int8_t>(v));
    g::OXform tr(root,"transform",geo);
    for(int i=0;i<4;++i){
        g::XformSample s;s.setTranslation(Imath::V3d(10.0*i,0,0));s.setInheritsXforms(i!=2);tr.getSchema().set(s);
    }
    Retimestamp(tr.getSchema(),".vals",vals);
    for(int meshIndex=0;meshIndex<2;++meshIndex){
        g::OPolyMesh m(tr,meshIndex==0?"A":"B",geo);
        if(meshIndex==1){
            auto v=g::CreateVisibilityProperty(m,childVis);
            v.set(static_cast<std::int8_t>(g::kVisibilityVisible));
            v.set(static_cast<std::int8_t>(invalid?7:g::kVisibilityDeferred));
            v.set(static_cast<std::int8_t>(g::kVisibilityVisible));
            v.set(static_cast<std::int8_t>(g::kVisibilityHidden));
        }
        const std::int32_t ids[]={0,1,2},bad[]={0,1,9},counts[]={3};
        for(int i=0;i<4;++i){
            const auto o=static_cast<float>(meshIndex)*5.0f,z=static_cast<float>(i);
            const Imath::V3f pos[]={{o,0,z},{o,1,z},{o+1,0,z}};
            const Imath::V2f uv[]={{0,0},{0,1},{static_cast<float>(i+1),0}};
            const Imath::V3f normals[]={{0,static_cast<float>(i),1}};
            g::OV2fGeomParam::Sample u(a::V2fArraySample(uv,3),g::kFacevaryingScope);
            g::ON3fGeomParam::Sample n(a::N3fArraySample(normals,1),g::kConstantScope);
            g::OPolyMeshSchema::Sample sample(a::P3fArraySample(pos,3),
              a::Int32ArraySample(malformedHidden&&meshIndex==0&&i==1?bad:ids,3),
              a::Int32ArraySample(counts,1),u,n);
            m.getSchema().set(sample);
        }
        Retimestamp(m.getSchema(),"uv",uvClock);
        Retimestamp(m.getSchema(),"N",normalClock);
    }
}
void BuildUnsupported(const std::filesystem::path& path,int mode){
    a::OArchive archive(o::WriteArchive(),path.string());
    const Imath::V3f p[]={{0,0,0},{0,1,0},{1,0,0}};
    const std::uint64_t ids[]={7,8,9};
    const std::int32_t counts[]={3},indices[]={0,1,2};
    if(mode==0){
        g::OPoints obj(archive.getTop(),"points");
        obj.getSchema().set(g::OPointsSchema::Sample(a::P3fArraySample(p,3),a::UInt64ArraySample(ids,3)));
    }else if(mode==1){
        g::OCurves obj(archive.getTop(),"curves");
        obj.getSchema().set(g::OCurvesSchema::Sample(a::P3fArraySample(p,3),a::Int32ArraySample(counts,1),g::kLinear));
    }else if(mode==2){
        g::OSubD obj(archive.getTop(),"subd");
        obj.getSchema().set(g::OSubDSchema::Sample(a::P3fArraySample(p,3),a::Int32ArraySample(indices,3),a::Int32ArraySample(counts,1)));
    }else{
        g::OCamera obj(archive.getTop(),"camera");obj.getSchema().set(g::CameraSample());
    }
}

}
int main(int argc,char** argv){
    try{
        if(argc==3&&std::string(argv[1])=="--emit-instance-fixture"){
            const std::filesystem::path path(argv[2]);Check(!std::filesystem::exists(path),"refusing fixture overwrite");
            BuildInstances(path);return 0;
        }
        if(argc==3&&std::string(argv[1])=="--emit-visibility-fixture"){
            const auto path=std::filesystem::path(argv[2]);
            Check(!std::filesystem::exists(path),"refusing to overwrite visibility fixture");
            BuildVisibility(path);return 0;
        }
        Temp temp; const auto f=temp.dir/"native.abc";Build(f);
        black::AlembicClipInfo info;
        std::string e;
        Check(black::InspectAlembicArchive(f.wstring(),info,e),e);
        Check(info.sampleTimesSeconds==std::vector<double>({2,2.25,2.5}),"authored union");
        std::vector<black::ImportedStaticPart> parts;
        Check(black::SampleAlembicArchive(f.wstring(),2.49,parts,e),e);
        Check(parts.size()==1&&parts[0].name=="/root/mesh","stable source identity");
        const auto& mesh=parts[0].mesh;
        Check(mesh.vertices.size()==4&&mesh.indices==std::vector<std::uint32_t>({0,2,1,0,3,2}),"clockwise reversal");
        Check(Close(mesh.vertices[0].position[0],11)&&Close(mesh.vertices[0].position[2],0),"floor transform and geometry");
        Check(mesh.normals.size()==4&&mesh.texcoords0.size()==4,"UV/normal streams");
        Check(black::SampleAlembicArchive(f.wstring(),2.5,parts,e),e);
        Check(Close(parts[0].mesh.vertices[0].position[0],12)&&Close(parts[0].mesh.vertices[0].position[2],1),"second authored geometry");
        black::AlembicImportOptions opt;opt.metersPerUnit=0.1;opt.sourceUp=black::AlembicSourceUp::z;
        Check(black::SampleAlembicArchive(f.wstring(),2.5,parts,e,opt),e);
        Check(Close(parts[0].mesh.vertices[0].position[0],1.2)&&Close(parts[0].mesh.vertices[0].position[1],0.1),"explicit basis and units");
        Check(!black::SampleAlembicArchive(f.wstring(),1.0,parts,e)&&parts.size()==1,"transactional failed time");
        const auto bad=temp.dir/"bad.abc";{std::ofstream s(bad,std::ios::binary);s<<"Ogawa broken archive";}
        Check(!black::InspectAlembicArchive(bad.wstring(),info,e)&&info.sampleTimesSeconds.size()==3,"corrupt archive");
        const auto varying=temp.dir/"varying.abc";Build(varying,true);
        Check(black::InspectAlembicArchive(varying.wstring(),info,e),e);
        Check(black::SampleAlembicArchive(varying.wstring(),2.49,parts,e)&&parts[0].mesh.vertices.size()==4,"varying topology exact hold");
        Check(black::SampleAlembicArchive(varying.wstring(),2.5,parts,e)&&parts[0].mesh.vertices.size()==3&&parts[0].mesh.indices.size()==3,"varying topology second sample");
        const auto polygon=temp.dir/"nonconvex.abc";Build(polygon,false,true);
        Check(black::SampleAlembicArchive(polygon.wstring(),2.0,parts,e),e);
        const auto& concave=parts[0].mesh;
        Check(concave.vertices.size()==4&&concave.indices.size()==6,"concave corner identity and triangle count");
        double area=0;
        for(std::size_t n=0;n<concave.indices.size();n+=3){
            const auto& p=concave.vertices[concave.indices[n]].position;
            const auto& q=concave.vertices[concave.indices[n+1]].position;
            const auto& r=concave.vertices[concave.indices[n+2]].position;
            const auto twice=(q[0]-p[0])*(r[1]-p[1])-(q[1]-p[1])*(r[0]-p[0]);
            Check(twice>0,"concave triangle winding");area+=0.5*double(twice);
        }
        Check(Close(area,0.25),"concave area exactly conserved");
        Check(concave.texcoords0==std::vector<black::MeshTexcoord>({{0,1},{0,0},{1,0},{1,1}}),"face-varying UV corner fidelity");
        for(const auto& n:concave.normals)Check(Close(n[0],0)&&Close(n[1],0)&&Close(n[2],1),"authored normal fidelity");
        const auto old=concave.indices;
        for(int mode=1;mode<=3;++mode){
            const auto invalid=temp.dir/("invalid-poly-"+std::to_string(mode)+".abc");Build(invalid,false,false,false,mode);
            Check(!black::SampleAlembicArchive(invalid.wstring(),2.0,parts,e)&&parts[0].mesh.indices==old,"invalid polygon transactional refusal");
        }
        const auto sets=temp.dir/"sets.abc";BuildFaceSets(sets);
        Check(black::InspectAlembicArchive(sets.wstring(),info,e),e);
        Check(info.sampleTimesSeconds==std::vector<double>({2,2.5}),"face-set authored time event");
        for(double t:{2.0,2.5}){
            Check(black::SampleAlembicArchive(sets.wstring(),t,parts,e),e);
            Check(parts.size()==3&&parts[0].name=="/sets"&&parts[1].name=="/sets/Alpha"&&parts[2].name=="/sets/Beta","face-set identity and unassigned");
            Check(Close(parts[0].mesh.vertices[0].position[0],t==2.0?2.0:0.0)&&Close(parts[1].mesh.vertices[0].position[0],t==2.0?0.0:2.0),"authored membership changes without face duplication");
            for(const auto& part:parts){
                Check(part.mesh.vertices.size()==3&&part.mesh.indices==std::vector<std::uint32_t>({0,2,1}),"partition local indices");
                Check(part.mesh.texcoords0.size()==3&&Close(part.mesh.normals[0][2],1),"partition generated normals and UV");
            }
        }
        for(int mode=1;mode<=3;++mode){
            const auto invalid=temp.dir/("invalid-set-"+std::to_string(mode)+".abc");BuildFaceSets(invalid,mode);
            Check(!black::SampleAlembicArchive(invalid.wstring(),2.0,parts,e)&&parts.size()==3,"invalid/overlapping membership transactional refusal");
        }

        const auto invisible=temp.dir/"hidden.abc";Build(invisible,false,false,true);
        Check(black::InspectAlembicArchive(invisible.wstring(),info,e),e);
        Check(black::SampleAlembicArchive(invisible.wstring(),2.0,parts,e)&&parts.empty(),"hidden object emits empty sample");
        // Real authored long clip: benchmark the old inspect + N reopen/scan
        // path against the sequential reader, without flaky speed assertions.
        constexpr std::size_t frameCount=240;
        const auto longClip=temp.dir/"long.abc";BuildLongClip(longClip,frameCount);
        const auto oldStart=std::chrono::steady_clock::now();
        black::AlembicClipInfo longInfo;
        Check(black::InspectAlembicArchive(longClip.wstring(),longInfo,e),e);
        Check(longInfo.sampleTimesSeconds.size()==frameCount,"long clip count");
        std::vector<std::array<float,3>> previousPositions;
        previousPositions.reserve(frameCount);
        for(double t:longInfo.sampleTimesSeconds){
            Check(black::SampleAlembicArchive(longClip.wstring(),t,parts,e),e);
            Check(parts.size()==1&&parts[0].mesh.vertices.size()==3,"long clip legacy geometry");
            const auto& p=parts[0].mesh.vertices[0].position;
            previousPositions.push_back({p[0],p[1],p[2]});
        }
        const auto oldEnd=std::chrono::steady_clock::now();
        black::AlembicClipReadStats stats;
        std::size_t delivered=0;
        const auto seqStart=std::chrono::steady_clock::now();
        Check(black::ForEachAlembicSample(longClip.wstring(),[&](double t,std::span<const black::ImportedStaticPart> frame,std::string&){
            Check(delivered<frameCount&&Close(t,5+double(delivered)/30),"long clip authored time");
            Check(frame.size()==1&&frame[0].name=="/longClip"&&frame[0].mesh.vertices.size()==3&&
                  frame[0].mesh.indices==std::vector<std::uint32_t>({0,2,1}),"long clip sequential topology");
            const auto& p=frame[0].mesh.vertices[0].position;
            Check(Close(p[2],double(delivered)*0.01)&&previousPositions[delivered]==std::array<float,3>{p[0],p[1],p[2]},
                  "long clip exact parity and analytic motion");
            ++delivered;return true;
        },stats,e),e);
        const auto seqEnd=std::chrono::steady_clock::now();
        Check(delivered==frameCount&&stats.archiveOpens==1&&stats.scheduleScans==1&&stats.deliveredSamples==frameCount&&
              stats.validatedSamples==frameCount&&stats.decodedVertices==frameCount*3&&stats.decodedIndices==frameCount*3&&
              stats.peakSampleVertices==3&&stats.peakSampleIndices==3&&stats.objectVisits==frameCount*2&&stats.sourceArrayElements==frameCount*7,
              "long clip actual open scan and bounded sample counters");
        std::cout<<"Alembic 240-frame benchmark legacy_ms="
                 <<std::chrono::duration<double,std::milli>(oldEnd-oldStart).count()
                 <<" sequential_ms="<<std::chrono::duration<double,std::milli>(seqEnd-seqStart).count()
                 <<" opens="<<stats.archiveOpens<<" scans="<<stats.scheduleScans
                 <<" object_visits="<<stats.objectVisits<<" peak_vertices="<<stats.peakSampleVertices<<'\n';
        delivered=0;
        Check(!black::ForEachAlembicSample(longClip.wstring(),[&](double,std::span<const black::ImportedStaticPart>,std::string& why){
            if(delivered==3){why="test consumer stops";return false;}++delivered;return true;
        },stats,e)&&e=="test consumer stops"&&stats.archiveOpens==1&&stats.scheduleScans==1&&stats.deliveredSamples==3&&stats.validatedSamples==4,
              "visitor refusal stops without reading remaining frames");
        const auto tooLong=temp.dir/"too-long.abc";BuildLongClip(tooLong,4097);
        delivered=0;
        Check(!black::ForEachAlembicSample(tooLong.wstring(),[&](double,std::span<const black::ImportedStaticPart>,std::string&){
            ++delivered;return true;
        },stats,e)&&delivered==0&&stats.archiveOpens==1&&stats.scheduleScans==1,
              "4097 authored sample cap refuses before any callback");

        const auto visibility=temp.dir/"visibility.abc";BuildVisibility(visibility);
        Check(black::InspectAlembicArchive(visibility.wstring(),info,e),e);
        const std::vector<double> expectedEvents={2.0,2.15,2.2,2.25,2.3,2.35,2.4,2.55,3.0,3.05,3.1,3.15,3.2,3.25,3.4,3.45,3.5};
        Check(info.sampleTimesSeconds.size()==expectedEvents.size(),"independent cyclic/acyclic union event count");
        for(std::size_t n=0;n<expectedEvents.size();++n)
            Check(Close(info.sampleTimesSeconds[n],expectedEvents[n]),"independent transform/visibility/UV/normal union event");
        auto verifyVisible=[&](double t,std::vector<std::string> names,double x,double z,double u,double ny){
            Check(black::SampleAlembicArchive(visibility.wstring(),t,parts,e),e);
            Check(parts.size()==names.size(),"visible parts at t="+std::to_string(t));
            for(std::size_t n=0;n<names.size();++n){
                const auto& part=parts[n];const auto& m=part.mesh;
                Check(part.name=="/root/transform/"+names[n],"visible identity");
                Check(Close(m.vertices[0].position[0],x+(names[n]=="B"?5.0:0.0))&&Close(m.vertices[0].position[2],z),"transform inheritance/cyclic geometry at "+std::to_string(t));
                Check(Close(m.texcoords0[2][0],u)&&Close(m.normals[0][1],ny/std::sqrt(ny*ny+1.0)),"independent UV and normal clocks at "+std::to_string(t));
            }
        };
        verifyVisible(2.0,{"A","B"},100,0,1,0);
        verifyVisible(2.15,{"B"},100,0,1,0);
        verifyVisible(2.2,{"B"},110,0,1,0);
        verifyVisible(2.25,{"B"},110,0,2,0);
        verifyVisible(2.3,{},0,0,0,0);
        verifyVisible(2.5,{},0,0,0,0);
        verifyVisible(2.55,{"A","B"},110,1,2,1);
        verifyVisible(3.0,{"A","B"},10,2,2,1);
        verifyVisible(3.1,{"A","B"},10,2,3,2);
        verifyVisible(3.15,{},0,0,0,0);
        verifyVisible(3.25,{"B"},20,2,3,2);
        verifyVisible(3.4,{"B"},130,3,4,3);
        verifyVisible(3.45,{"A","B"},130,3,4,3);
        verifyVisible(3.5,{"A"},130,3,4,3);
        const auto invalidVisibility=temp.dir/"bad-visibility.abc";BuildVisibility(invalidVisibility,true);
        Check(!black::InspectAlembicArchive(invalidVisibility.wstring(),info,e)&&e.find("visibility")!=std::string::npos,"invalid future visibility refused before publication");
        const auto malformedVisibility=temp.dir/"bad-hidden-payload.abc";BuildVisibility(malformedVisibility,false,true);
        Check(!black::SampleAlembicArchive(malformedVisibility.wstring(),2.5,parts,e)&&parts.size()==1,"malformed hidden payload still fails transactionally");
        for(int i=0;i<4;++i){
            const auto unsupported=temp.dir/("unsupported-"+std::to_string(i)+".abc");BuildUnsupported(unsupported,i);
            const std::array<std::string,4> names={"Points","Curves","SubD","Camera"};
            Check(!black::InspectAlembicArchive(unsupported.wstring(),info,e)&&e.find(names[static_cast<std::size_t>(i)])!=std::string::npos,"unsupported schema explicit diagnostic");
        }

        const auto preservedParts=parts;
        const auto preservedTimes=info.sampleTimesSeconds;
        const auto checkInfo=[&](){Check(info.sampleTimesSeconds==preservedTimes,"failed inspect preserves output");};
        for(int mode=0;mode<4;++mode){
            const auto bounded=temp.dir/("bounded-"+std::to_string(mode)+".abc");BuildOverBudget(bounded,mode);
            if(mode<3){
                Check(!black::InspectAlembicArchive(bounded.wstring(),info,e)&&(e.find("budget")!=std::string::npos||(mode==0&&e.find("hierarchy limit")!=std::string::npos)),"hierarchy/property budget refusal: "+e);checkInfo();
            }else{
                Check(black::InspectAlembicArchive(bounded.wstring(),info,e),e);
                Check(!black::SampleAlembicArchive(bounded.wstring(),info.startSeconds,parts,e)&&e.find("array dimensions")!=std::string::npos&&parts.size()==preservedParts.size(),"oversize positions refused before materialization");
            }
        }
        Check(!black::InspectAlembicArchive(std::wstring(32768,L'x'),info,e)&&e.find("source path")!=std::string::npos,"source path length limit");
        Check(!black::InspectAlembicArchive(std::wstring(L"bad\0path",8),info,e)&&e.find("source path")!=std::string::npos,"source path embedded NUL refusal");
        const auto tooLarge=temp.dir/"oversize.abc";
        {std::ofstream file(tooLarge,std::ios::binary);file.write("Ogawa",5);}
        std::filesystem::resize_file(tooLarge,128u*1024u*1024u+1u);
        Check(!black::InspectAlembicArchive(tooLarge.wstring(),info,e)&&e.find("file-size")!=std::string::npos,"source size limit before snapshot");

        const auto inst=temp.dir/"instances.abc";BuildInstances(inst);
        Check(black::InspectAlembicArchive(inst.wstring(),info,e),e);
        Check(info.sampleTimesSeconds==std::vector<double>({1,2}),"instance shared authored clock");
        // Independent SDK high-level reader proves the exact source hierarchy
        // identities and direct alias path, not only our raw graph traversal.
        {
            a::IArchive actual(o::ReadArchive(),inst.string());
            auto root=actual.getTop();
            auto alias=root.getChild("direct").getChild("copied");
            Check(alias.isInstanceRoot()&&alias.instanceSourcePath()=="/prototype/mesh"&&alias.getFullName()=="/direct/copied","SDK alias identity and target");
            g::IPolyMesh source(alias,a::kWrapExisting);
            auto sample=source.getSchema().getValue(a::ISampleSelector(2.0,a::ISampleSelector::kFloorIndex));
            Check(Close((*sample.getPositions())[0].z,1),"SDK direct alias source position");
        }
        for(std::size_t n=0;n<2;++n){
            Check(black::SampleAlembicArchive(inst.wstring(),double(n)+1,parts,e),e);
            Check(parts.size()==(n==0?4u:3u),"instance per-parent visibility count");
            std::vector<std::string> names;
            for(const auto& part:parts){
                names.push_back(part.name);
                const auto& m=part.mesh;
                const bool mirrored=part.name=="/mirror/cluster/link/mesh/surface";
                const bool direct=part.name=="/direct/copied/surface";
                const double x=direct?10:mirrored?20-2*(2+double(n)):2+double(n);
                Check(m.vertices.size()==3&&m.normals.size()==3&&m.texcoords0.size()==3,"instance attribute cardinality");
                Check(Close(m.vertices[0].position[0],x)&&Close(m.vertices[2].position[0],x+(mirrored?-2:1))&&Close(m.vertices[0].position[2],double(n)),"instance use-site world transform and shared animated geometry");
                Check(Close(m.normals[0][2],1)&&Close(m.texcoords0[1][1],0)&&m.indices==std::vector<std::uint32_t>({0,mirrored?1u:2u,mirrored?2u:1u}),"instance normal UV and mirrored winding");
            }
            const auto expected=n==0?std::vector<std::string>{"/prototype/mesh/surface","/direct/copied/surface","/bundle/link/mesh/surface","/mirror/cluster/link/mesh/surface"}:
                std::vector<std::string>{"/prototype/mesh/surface","/bundle/link/mesh/surface","/mirror/cluster/link/mesh/surface"};
            Check(names==expected,"instance logical names are unique and stable");
        }
        for(int mode=1;mode<=3;++mode){
            const auto badGraph=temp.dir/("instance-negative-"+std::to_string(mode)+".abc");BuildInstances(badGraph,mode);
            const auto hold=info.sampleTimesSeconds;
            Check(!black::InspectAlembicArchive(badGraph.wstring(),info,e)&&info.sampleTimesSeconds==hold,"transactional unsafe instance graph refusal");
            const std::array<std::string,3> reasons={"instance source","cyclic","expanded hierarchy"};
            Check(e.find(reasons[static_cast<std::size_t>(mode-1)])!=std::string::npos,"specific instance graph diagnostic: "+e);
        }
        if(argc>1){
            auto real=std::filesystem::path(argv[1]);
            Check(black::InspectAlembicArchive(real.wstring(),info,e),e);
            Check(info.sampleTimesSeconds.size()>=2,"external exporter animation");
                        Check(info.sampleTimesSeconds.size()==3,"Blender authored 3 frame samples");
            for(std::size_t n=0;n<3;++n) {
                const auto t=info.sampleTimesSeconds[n];
                Check(Close(t,(double(n)+1)/24),"Blender authored seconds");
                Check(black::SampleAlembicArchive(real.wstring(),t,parts,e),e);
                Check(parts.size()==1,"Blender single mesh");
                const auto& m=parts.front().mesh;
                Check(m.vertices.size()==4&&m.indices.size()==6&&m.texcoords0.size()==4,"Blender mesh + UV topology");
                double minX=1e9,maxX=-1e9,minZ=1e9,maxZ=-1e9;
                for(const auto& v:m.vertices) {
                    const auto& p=v.position;
                    minX=std::min(minX,double(p[0]));maxX=std::max(maxX,double(p[0]));
                    minZ=std::min(minZ,double(p[2]));maxZ=std::max(maxZ,double(p[2]));
                    Check(Close(p[1],0.5*double(n)),"Blender shape deformation mapped to Y-up");
                }
                Check(Close(minX,double(n)+1)&&Close(maxX,double(n)+2)&&Close(minZ,-1)&&Close(maxZ,0),"Blender transform and canonical basis");
            }
        }
        if(argc>2){
            const auto real=std::filesystem::path(argv[2]);
            Check(black::InspectAlembicArchive(real.wstring(),info,e),e);
            Check(info.sampleTimesSeconds.size()==3,"Blender partition three frames");
            for(std::size_t k=0;k<3;++k){
                Check(black::SampleAlembicArchive(real.wstring(),info.sampleTimesSeconds[k],parts,e),e);
                Check(parts.size()==2,"Blender authored partition count");
                for(const auto& part:parts){
                    const bool stone=part.name.ends_with("/Stone"),metal=part.name.ends_with("/Metal");
                    Check(stone||metal,"Blender authored face-set path: "+part.name);
                    const auto& m=part.mesh;
                    Check(m.vertices.size()==(stone?6u:4u)&&m.indices.size()==(stone?12u:6u),"Blender concave/material partition counts");
                    double partitionArea=0;
                    for(std::size_t i=0;i<m.indices.size();i+=3){
                        const auto& a=m.vertices[m.indices[i]].position;
                        const auto& b=m.vertices[m.indices[i+1]].position;
                        const auto& c=m.vertices[m.indices[i+2]].position;
                        const double twice=(b[2]-a[2])*(c[0]-a[0])-(b[0]-a[0])*(c[2]-a[2]);
                        Check(twice>0,"Blender Y-up winding");partitionArea+=0.5*twice;
                    }
                    Check(Close(partitionArea,stone?3.0:1.0),"Blender concave/quad partition areas");
                    for(std::size_t i=0;i<m.vertices.size();++i){
                        const auto& p=m.vertices[i].position;
                        Check(Close(p[1],0.5*double(k))&&Close(m.normals[i][1],1),"Blender animated position and normal");
                        Check(Close(m.texcoords0[i][0],(p[0]-double(k)-1)/4.0)&&Close(m.texcoords0[i][1],1+p[2]/2.0),"Blender indexed UV fidelity");
                    }
                }
            }
        }

        std::cout<<"Native Alembic SDK Ogawa fixtures: PASS\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"Alembic test failure: "<<e.what()<<'\n';return 1;}
}
