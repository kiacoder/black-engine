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
void Build(const std::filesystem::path& path,bool change=false,bool concave=false,bool hidden=false) {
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
}
int main(int argc,char** argv){
    try{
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
        Check(!black::SampleAlembicArchive(polygon.wstring(),2.0,parts,e),"concave polygon must refuse");
        const auto invisible=temp.dir/"hidden.abc";Build(invisible,false,false,true);
        Check(!black::InspectAlembicArchive(invisible.wstring(),info,e),"hidden object must refuse");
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
        std::cout<<"Native Alembic SDK Ogawa fixtures: PASS\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"Alembic test failure: "<<e.what()<<'\n';return 1;}
}
