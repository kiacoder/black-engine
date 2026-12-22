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
        Check(!black::InspectAlembicArchive(invisible.wstring(),info,e),"hidden object must refuse");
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
              stats.peakSampleVertices==3&&stats.peakSampleIndices==3&&stats.objectVisits==frameCount*2,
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
