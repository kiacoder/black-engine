#include "character_cook.h"
#include "asset_import.h"
#include "fbx_skin_import.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <vector>

namespace {
namespace fs=std::filesystem;
int failures=0;
void Check(bool ok,const char* text) {if(!ok){std::cerr<<"FAIL "<<text<<'\n';++failures;}}
std::vector<std::uint8_t> Read(const fs::path& path) {
    std::ifstream in(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
bool Write(const fs::path& path,const std::vector<std::uint8_t>& bytes) {
    std::ofstream out(path,std::ios::binary|std::ios::trunc);
    return bool(out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())));
}
std::uint32_t Crc(std::span<const std::uint8_t> bytes) {
    std::uint32_t x=0xffffffffu;
    for(auto byte:bytes){x^=byte;for(int j=0;j<8;++j)x=(x>>1)^((0u-(x&1u))&0xedb88320u);}
    return ~x;
}
void Put32(std::vector<std::uint8_t>& b,std::size_t p,std::uint32_t x) {
    for(std::size_t i=0;i<4;++i)b[p+i]=static_cast<std::uint8_t>(x>>(8*i));
}
struct Workspace {
    fs::path path;
    std::vector<fs::path> files;
    ~Workspace() {
        std::error_code e;
        for(const auto& file:files)fs::remove(file,e);
        fs::remove(path,e);
    }
    fs::path Create(const char* name){auto p=path/name;files.push_back(p);return p;}
};
double Compare(const std::vector<black::DeformedSkinPartV1>& a,
               const std::vector<black::DeformedSkinPartV1>& b) {
    if(a.size()!=b.size())return 1e30;
    double maxError=0;
    for(std::size_t i=0;i<a.size();++i) {
        const auto& x=a[i];const auto& y=b[i];
        if(x.nodeIndex!=y.nodeIndex||x.meshIndex!=y.meshIndex||x.skinIndex!=y.skinIndex||
           x.primitiveIndex!=y.primitiveIndex)return 1e30;
        const auto& m=x.worldMesh;const auto& n=y.worldMesh;
        if(m.indices!=n.indices||m.vertices.size()!=n.vertices.size()||m.normals.size()!=n.normals.size()||
           m.tangents.size()!=n.tangents.size()||m.texcoords0!=n.texcoords0||m.triangleMaterialIds!=n.triangleMaterialIds)
            return 1e30;
        for(std::size_t v=0;v<m.vertices.size();++v)
            for(int k=0;k<3;++k)maxError=std::max(maxError,std::abs(double(m.vertices[v].position[k])-n.vertices[v].position[k]));
        for(std::size_t v=0;v<m.normals.size();++v)
            for(int k=0;k<3;++k)maxError=std::max(maxError,std::abs(double(m.normals[v][k])-n.normals[v][k]));
        for(std::size_t v=0;v<m.tangents.size();++v)
            for(int k=0;k<4;++k)maxError=std::max(maxError,std::abs(double(m.tangents[v][k])-n.tangents[v][k]));
    }
    return maxError;
}
bool SameMaterial(const std::shared_ptr<const black::horizon::MaterialAssetV1>& a,
                  const std::shared_ptr<const black::horizon::MaterialAssetV1>& b) {
    if(bool(a)!=bool(b))return false;
    if(!a)return true;
    const auto image=[](const auto& x,const auto& y){return x.width==y.width&&x.height==y.height&&
        x.encoding==y.encoding&&x.rgba==y.rgba;};
    return a->baseColorFactor==b->baseColorFactor&&a->metallicFactor==b->metallicFactor&&
        a->roughnessFactor==b->roughnessFactor&&a->wrapU==b->wrapU&&a->wrapV==b->wrapV&&
        a->metallicRoughnessWrapU==b->metallicRoughnessWrapU&&a->metallicRoughnessWrapV==b->metallicRoughnessWrapV&&
        a->normalWrapU==b->normalWrapU&&a->normalWrapV==b->normalWrapV&&a->normalScale==b->normalScale&&
        a->emissiveFactor==b->emissiveFactor&&a->emissiveWrapU==b->emissiveWrapU&&a->emissiveWrapV==b->emissiveWrapV&&
        a->alphaMode==b->alphaMode&&a->alphaCutoff==b->alphaCutoff&&a->doubleSided==b->doubleSided&&
        a->bakedVertexOcclusionV1==b->bakedVertexOcclusionV1&&
        a->nativeThinGlassV1==b->nativeThinGlassV1&&
        a->nativePackedTerrainDetailV1==b->nativePackedTerrainDetailV1&&
        a->nativePackedTerrainNormalV1==b->nativePackedTerrainNormalV1&&
        a->nativePackedTerrainPortableFilterV1==b->nativePackedTerrainPortableFilterV1&&
        a->nativePackedTerrainAdaptiveFilterV1==b->nativePackedTerrainAdaptiveFilterV1&&
        image(a->baseColor,b->baseColor)&&image(a->metallicRoughness,b->metallicRoughness)&&
        image(a->normalMap,b->normalMap)&&image(a->emissive,b->emissive);
}
template<class Source> bool CompareData(const Source& source,const black::CookedCharacterSourceV1& cooked) {
    if(source.Parts().size()!=cooked.Parts().size()||source.Skins().size()!=cooked.Skins().size()||
       source.Clips().size()!=cooked.Clips().size()||source.RestPose().size()!=cooked.RestPose().size()||
       source.RestMorphWeights()!=cooked.RestMorphWeights())return false;
    for(std::size_t i=0;i<source.RestPose().size();++i) {
        const auto& x=source.RestPose()[i];const auto& y=cooked.RestPose()[i];
        if(x.sourceId!=y.sourceId||x.parentIndex!=y.parentIndex||x.name!=y.name||x.mesh!=y.mesh||
           x.bone!=y.bone||x.camera!=y.camera||x.light!=y.light||x.local.values!=y.local.values||
           x.world.values!=y.world.values||x.geometryWorld.values!=y.geometryWorld.values)return false;
    }
    for(std::size_t i=0;i<source.Skins().size();++i) {
        const auto& a=source.Skins()[i];const auto& b=cooked.Skins()[i];
        if(a.name!=b.name||a.joints!=b.joints||a.inverseBind.size()!=b.inverseBind.size())return false;
        for(std::size_t j=0;j<a.inverseBind.size();++j)
            if(a.inverseBind[j].values!=b.inverseBind[j].values)return false;
        if constexpr(requires{a.jointSourceIds;}) {
            if(a.sourceId!=b.sourceId||a.jointSourceIds!=b.jointSourceIds||a.clusters!=b.clusters)return false;
        } else if(a.skeletonNode!=b.skeletonNode)return false;
    }
    for(std::size_t i=0;i<source.Clips().size();++i) {
        const auto& a=source.Clips()[i];const auto& b=cooked.Clips()[i];
        if(a.name!=b.name||a.startSeconds!=b.startSeconds||a.durationSeconds!=b.durationSeconds)return false;
    }
    for(std::size_t i=0;i<source.Parts().size();++i) {
        const auto& a=source.Parts()[i];const auto& b=cooked.Parts()[i];
        const auto& m=a.bindMesh;const auto& n=b.bindMesh;
        if(a.nodeIndex!=b.nodeIndex||a.meshIndex!=b.meshIndex||a.primitiveIndex!=b.primitiveIndex||a.skinIndex!=b.skinIndex||
           a.morphTargets.size()!=b.morphTargets.size()||m.vertices.size()!=n.vertices.size()||m.indices!=n.indices||
           m.normals!=n.normals||m.tangents!=n.tangents||m.texcoords0!=n.texcoords0||
           m.jointIndices!=n.jointIndices||m.jointWeights!=n.jointWeights||m.jointIndices1!=n.jointIndices1||
           m.jointWeights1!=n.jointWeights1||m.triangleMaterialIds!=n.triangleMaterialIds||
           m.pbrMetallic!=n.pbrMetallic||m.pbrRoughness!=n.pbrRoughness||!SameMaterial(m.material,n.material))return false;
        for(std::size_t v=0;v<m.vertices.size();++v)for(int k=0;k<3;++k)
            if(m.vertices[v].position[k]!=n.vertices[v].position[k]||m.vertices[v].color[k]!=n.vertices[v].color[k])return false;
        for(std::size_t t=0;t<a.morphTargets.size();++t) {
            const auto& x=a.morphTargets[t];const auto& y=b.morphTargets[t];
            if(x.name!=y.name||x.position!=y.position||x.normal!=y.normal||x.tangent!=y.tangent)return false;
        }
    }
    return true;
}
template<class Source> double Parity(const Source& source,const black::CookedCharacterSourceV1& cooked,
                                    std::string& error) {
    std::vector<black::DeformedSkinPartV1> a,b;
    if(!source.DeformRest(a,error)||!cooked.DeformRest(b,error))return 1e30;
    double maximum=Compare(a,b);
    for(std::size_t clip=0;clip<source.Clips().size();++clip) {
        const double duration=source.Clips()[clip].durationSeconds;
        for(double f:{0.,.137,.25,.5,.731,1.}) {
            const double t=duration*f;
            if(!source.SampleDeformed(clip,t,a,error)||!cooked.SampleDeformed(clip,t,b,error))return 1e30;
            maximum=std::max(maximum,Compare(a,b));
        }
    }
    return maximum;
}
}
int main() {
    const auto root=fs::path(BLACK_ENGINE_SOURCE_DIR)/"tests/assets";
    Workspace work;
    work.path=fs::temp_directory_path()/("black-character-cook-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    if(!fs::create_directory(work.path))return 1;
    const auto sourceCopy=work.Create("source.gltf"),output=work.Create("figure.bchar"),
               repeat=work.Create("repeat.bchar"),bad=work.Create("bad.bchar");
    fs::copy_file(root/"interchange_skin8/eight_morph.gltf",sourceCopy);
    std::string error;
    black::GltfSkinSourceV1 source;
    if(!source.Load(sourceCopy.wstring(),error)||
       !black::CookCharacterAssetV1(sourceCopy.wstring(),output.wstring(),60,error)||
       !black::CookCharacterAssetV1(sourceCopy.wstring(),repeat.wstring(),60,error)) {
        std::cerr<<error<<'\n';return 1;
    }
    const auto pristine=Read(output);
    Check(pristine.size()>100&&pristine==Read(repeat),"repeat cook deterministic payload");
    fs::remove(sourceCopy);
    black::CookedCharacterSourceV1 cooked;
    if(!cooked.Load(output.wstring(),error)){std::cerr<<error<<'\n';return 1;}
    Check(cooked.SamplesPerSecond()==60&&CompareData(source,cooked),"source-independent exact bind metadata and texture");
    Check(cooked.HasExactGltfCurves()&&!cooked.HasAuthoredFbxSchedule(),"v2 glTF exact curve lane selected");
    const double analytic=Parity(source,cooked,error);
    Check(analytic<1e-5,"8-influence texture+morph sampled CPU parity");
    std::cout<<"Cooked eight influence interpolation max error "<<analytic<<'\n';
    Check(!black::CookCharacterAssetV1(sourceCopy.wstring(),output.wstring(),60,error)&&Read(output)==pristine,
          "failed cook preserves last good output");
    Check(!black::CookCharacterAssetV1((root/"interchange_skin8/eight_morph.gltf").wstring(),output.wstring(),0,error)&&
          Read(output)==pristine,"invalid rate preserves last good output");
    auto invalidPose=source.RestPose();
    Check(!cooked.SamplePose(0,-1,invalidPose,error)&&invalidPose.size()==source.RestPose().size()&&
          invalidPose[0].local.values==source.RestPose()[0].local.values,"invalid sample preserves prior pose");
    for(int test=0;test<5;++test) {
        auto corrupt=pristine;
        if(test==0)corrupt.back()^=0x40;
        if(test==1)corrupt.pop_back();
        if(test==2)Put32(corrupt,8,7);
        if(test==3)Put32(corrupt,12,1);
        if(test==4){Put32(corrupt,24,121);Put32(corrupt,20,Crc(std::span<const std::uint8_t>(corrupt).subspan(24)));}
        Check(Write(bad,corrupt)&&!cooked.Load(bad.wstring(),error)&&CompareData(source,cooked),
              "corrupt/version/truncated/semantic file rejected transactionally");
    }
    const auto testOther=[&](auto& original,const fs::path& input,const char* name,double tolerance) {
        const auto target=work.Create(name);
        black::CookedCharacterSourceV1 baked;
        if(!original.Load(input.wstring(),error)||!black::CookCharacterAssetV1(input.wstring(),target.wstring(),120,error)||
           !baked.Load(target.wstring(),error)) {
            std::cerr<<name<<": "<<error<<'\n';++failures;return;
        }
        Check(CompareData(original,baked),"cooked source metadata exactly preserved");
        const auto max=Parity(original,baked,error);
        std::cout<<name<<" 120 Hz sample/interpolation max error "<<max<<'\n';
        Check(max<tolerance,"cooked real asset deform parity");
    };
    black::GltfSkinSourceV1 face,walker,staticFace;
    black::FbxSkinSourceV1 ribbon,embedded,morphOnly;
    testOther(face,root/"interchange_morph/blender_face.glb","face.bchar",.002);
    testOther(walker,root/"interchange_skin/blender_walker.glb","walker.bchar",.002);
    testOther(staticFace,root/"interchange_morph/face_static.gltf","static_face.bchar",.002);
    // Two independent armatures must remain distinct after exact-track cook
    // and source removal; the second palette has a joint index invalid in A.
    {
        const auto input=work.Create("multi_armature.gltf");
        const auto sidecar=work.Create("multi_armature.bin");
        const auto target=work.Create("multi_armature.bchar");
        const auto sourceDir=root/"interchange_skin";
        fs::copy_file(sourceDir/"multi_armature.gltf",input);
        fs::copy_file(sourceDir/"multi_armature.bin",sidecar);
        black::GltfSkinSourceV1 multi;
        black::CookedCharacterSourceV1 reader;
        if(!multi.Load(input.wstring(),error)||
           !black::CookCharacterAssetV1(input.wstring(),target.wstring(),60,error)) {
            std::cerr<<error<<'\n';return 1;
        }
        const auto original=Read(target);
        Check(!black::CookCharacterAssetV1((sourceDir/"bad_multi_armature_palette.gltf").wstring(),
              target.wstring(),60,error)&&Read(target)==original,"bad second palette cannot replace cooked asset");
        fs::remove(input);fs::remove(sidecar);
        if(!reader.Load(target.wstring(),error)){std::cerr<<error<<'\n';return 1;}
        Check(reader.HasExactGltfCurves()&&reader.Skins().size()==2&&reader.Parts().size()==2&&
              reader.Skins()[0].jointSourceIds==std::vector<std::uint32_t>{0,1}&&
              reader.Skins()[1].jointSourceIds==std::vector<std::uint32_t>{3,4,5}&&
              reader.Parts()[0].skinIndex==0&&reader.Parts()[1].skinIndex==1,
              "independent skin identities and roots survive source-free cook");
        Check(CompareData(multi,reader)&&Parity(multi,reader,error)<1e-6,
              "multi-armature exact source/cooked pose and material parity");
        std::vector<black::DeformedSkinPartV1> out;
        Check(reader.SampleDeformed(0,1,out,error)&&out.size()==2&&
              out[1].worldMesh.vertices[2].position[0]==11.f&&
              out[1].worldMesh.vertices[2].position[1]==3.f&&
              out[1].worldMesh.vertices[2].position[2]==1.5f,
              "source-free cooked three-joint palette owns second trajectory");
    }

    // Source-free mixed character round-trip, including rigid animation under
    // the joint ancestor and a separate rigid node with an authored transform.
    {
        const auto sourceCopy=work.Create("mixed_rigid.gltf");
        const auto bufferCopy=work.Create("ribbon.bin");
        const auto target=work.Create("mixed_rigid.bchar");
        const auto dir=root/"interchange_skin";
        fs::copy_file(dir/"mixed_rigid.gltf",sourceCopy);
        fs::copy_file(dir/"ribbon.bin",bufferCopy);
        black::GltfSkinSourceV1 mixed;
        black::CookedCharacterSourceV1 reader;
        if(!mixed.Load(sourceCopy.wstring(),error)||
           !black::CookCharacterAssetV1(sourceCopy.wstring(),target.wstring(),60,error)) {
            std::cerr<<error<<'\n';return 1;
        }
        const auto original=Read(target);
        Check(!black::CookCharacterAssetV1((dir/"bad_mixed_rigid.gltf").wstring(),target.wstring(),60,error)&&
              Read(target)==original,"malformed mixed rigid cook preserves output");
        fs::remove(sourceCopy);fs::remove(bufferCopy);
        if(!reader.Load(target.wstring(),error)){std::cerr<<error<<'\n';return 1;}
        Check(reader.Parts().size()==3&&reader.Skins().size()==1&&
              reader.Parts()[1].skinIndex==UINT32_MAX&&reader.Parts()[2].skinIndex==UINT32_MAX,
              "mixed character retains both rigid meshes in cooked file");
        Check(CompareData(mixed,reader)&&Parity(mixed,reader,error)<1e-6,
              "mixed rigid native source and source-free cooked playback parity");
        std::vector<black::DeformedSkinPartV1> out;
        Check(reader.SampleDeformed(0,2,out,error)&&out.size()==3&&
              out[1].worldMesh.vertices[2].position[0]==3.f&&
              out[1].worldMesh.vertices[2].position[1]==4.f&&
              out[2].worldMesh.vertices[0].position[0]==7.f,
              "mixed cooked animation preserves rigid world transforms");
    }

    testOther(ribbon,root/"interchange_fbx_skin/ribbon.fbx","ribbon.bchar",.002);
    const auto fbxRoot=root/"interchange_fbx_skin_fidelity";
    testOther(embedded,fbxRoot/"rig_embedded.fbx","embedded_morph.bchar",.002);
    testOther(morphOnly,fbxRoot/"morph_only.fbx","morph_only.bchar",.002);
    // Copy an external-textured FBX fixture and only its explicit data
    // dependencies into the disposable workspace; do not mutate source repo.
    const auto external=work.Create("rig_external.fbx"),externalCook=work.Create("external_morph.bchar");
    const auto depDir=work.path/"rig_external.fbm";fs::create_directory(depDir);
    work.files.push_back(depDir); // remove after contained files manually below
    fs::copy_file(fbxRoot/"rig_external.fbx",external);
    for(const auto* name:{"base.png","normal.png","emissive.png"}) {
        const auto dep=depDir/name;
        fs::copy_file(fbxRoot/"rig_external.fbm"/name,dep);
        work.files.insert(work.files.begin(),dep);
    }
    black::FbxSkinSourceV1 externalSource;
    black::CookedCharacterSourceV1 externalReader;
    if(!externalSource.Load(external.wstring(),error)||
       !black::CookCharacterAssetV1(external.wstring(),externalCook.wstring(),120,error)) {
        std::cerr<<"external-textured FBX: "<<error<<'\n';++failures;
    } else {
        for(const auto* name:{"base.png","normal.png","emissive.png"})fs::remove(depDir/name);
        fs::remove(depDir);fs::remove(external);
        if(!externalReader.Load(externalCook.wstring(),error)) {
            std::cerr<<"cooked external FBX reload: "<<error<<'\n';++failures;
        } else {
            Check(CompareData(externalSource,externalReader),"FBX source and all external texture files removed before reload");
            const auto max=Parity(externalSource,externalReader,error);
            std::cout<<"external-textured FBX cooked max error "<<max<<'\n';
            Check(max<.002,"external textured FBX source/cooked parity");
        }
    }
    // Explicit static packaging: native draw-ready geometry has no skeleton,
    // no fabricated motion, and a constant one-second preview clip.
    const auto staticRoundtrip=[&](const fs::path& input,const char* name,bool removeInput) {
        const auto target=work.Create(name);
        std::vector<black::ImportedStaticPart> original;
        black::CookedCharacterSourceV1 reader;
        if(!black::ImportStaticAssetParts(input.wstring(),original,error)||
           !black::CookStaticCharacterAssetV1(input.wstring(),target.wstring(),error)) {
            std::cerr<<name<<": "<<error<<'\n';++failures;return;
        }
        if(removeInput) {
            fs::remove(input);
            for(const auto* dependency:{"mirrored_opaque.mtl","albedo_opaque.png","normal.png"})
                fs::remove(input.parent_path()/dependency);
        }
        if(!reader.Load(target.wstring(),error)) {
            std::cerr<<name<<" reload: "<<error<<'\n';++failures;return;
        }
        Check(reader.IsStaticAsset()&&reader.Skins().empty()&&reader.Parts().size()==original.size()&&
              reader.Clips().size()==1&&reader.Clips()[0].name=="Static"&&reader.Clips()[0].durationSeconds==1,
              "static asset cook contract");
        if(reader.Parts().size()!=original.size())return;
        std::vector<black::DeformedSkinPartV1> expected;
        for(std::size_t i=0;i<original.size();++i) {
            const auto id=static_cast<std::uint32_t>(i);
            const auto& m=original[i].mesh;const auto& p=reader.Parts()[i];const auto& q=p.bindMesh;
            Check(reader.RestPose()[i].sourceId==id&&reader.RestPose()[i].name==original[i].name&&
                  p.nodeIndex==id&&p.meshIndex==id&&p.skinIndex==UINT32_MAX&&q.jointIndices.empty()&&q.jointIndices1.empty()&&
                  p.morphTargets.empty(),"static partition identity and no authored skeleton");
            Check(SameMaterial(m.material,q.material)&&m.normals==q.normals&&m.tangents==q.tangents&&m.texcoords0==q.texcoords0,
                  "static immutable material, normals, tangents and UV exact");
            Check(m.vertices.size()==q.vertices.size(),"static vertex count exact");
            if(m.vertices.size()==q.vertices.size())for(std::size_t v=0;v<m.vertices.size();++v)
                for(int k=0;k<3;++k)Check(m.vertices[v].color[k]==q.vertices[v].color[k],
                                         "static vertex color exact");
            expected.push_back({id,id,0,UINT32_MAX,m});
        }
        std::vector<black::DeformedSkinPartV1> actual;
        Check(reader.DeformRest(actual,error)&&Compare(expected,actual)==0,"static exact rest geometry");
        for(double time:{0.,.5,1.})Check(reader.SampleDeformed(0,time,actual,error)&&Compare(expected,actual)==0,
                                        "constant static clip exact geometry");
        const auto before=Read(target);
        Check(!black::CookStaticCharacterAssetV1((root/"interchange_skin8/eight_morph.gltf").wstring(),target.wstring(),error)&&
              Read(target)==before,"static cooker cannot silently discard animated rig");
        std::cout<<name<<" exact static part count "<<original.size()<<'\n';
    };
    const auto objRoot=root/"interchange_obj_mtl";
    for(const auto* name:{"mirrored_opaque.obj","mirrored_opaque.mtl","albedo_opaque.png","normal.png"})
        fs::copy_file(objRoot/name,work.Create(name));
    staticRoundtrip(work.path/"mirrored_opaque.obj","obj_static.bchar",true);
    staticRoundtrip(root/"interchange_parts/panels.glb","glb_static.bchar",false);
    staticRoundtrip(root/"interchange_parts/panels.gltf","gltf_static.bchar",false);
    staticRoundtrip(root/"interchange_parts/panels.fbx","fbx_static.bchar",false);
    staticRoundtrip(root/"interchange_parts/texture_embedded.fbx","fbx_textured_static.bchar",false);
    Check(!black::CookCharacterAssetV1((objRoot/"mirrored_opaque.obj").wstring(),output.wstring(),60,error)&&
          Read(output)==pristine,"explicit static route only, no rig fallback");
    Check(!black::CookStaticCharacterAssetV1((objRoot/"mirrored_opaque.mtl").wstring(),output.wstring(),error)&&
          Read(output)==pristine,"MTL is a dependency, not independent geometry");
    // Independent v1 compatibility fixture: old uniform payload has no
    // mode tag, and remains readable without recooking its source.
    const auto curvesRoot=root/"interchange_cook_curves";
    black::CookedCharacterSourceV1 legacy;
    std::vector<black::DeformedSkinPartV1> legacyFrame;
    Check(legacy.Load((curvesRoot/"legacy_static_v1.bchar").wstring(),error)&&legacy.IsStaticAsset()&&
          !legacy.HasExactGltfCurves()&&!legacy.HasAuthoredFbxSchedule()&&
          legacy.SampleDeformed(0,.37,legacyFrame,error)&&legacyFrame.size()==1&&
          legacyFrame[0].worldMesh.vertices[1].position[0]==1.f,
          "v1 compatibility, exact static source-independent playback");
    // Cook at deliberately inadequate 1 Hz to prove that authored STEP and
    // cubic glTF semantics now survive independently of bake rate.
    const auto exactCheck=[&](const fs::path& input,const char* name) {
        const auto target=work.Create(name);
        black::GltfSkinSourceV1 original;
        black::CookedCharacterSourceV1 reader;
        if(!original.Load(input.wstring(),error)||
           !black::CookCharacterAssetV1(input.wstring(),target.wstring(),1,error)||
           !reader.Load(target.wstring(),error)){
            std::cerr<<name<<": "<<error<<'\n';++failures;return;
        }
        Check(reader.HasExactGltfCurves()&&CompareData(original,reader),"authored glTF core curves selected");
        double maximum=0;
        for(std::size_t clip=0;clip<original.Clips().size();++clip) {
            const double duration=original.Clips()[clip].durationSeconds;
            for(double t:{0.,.013,.219,.732,1.005,1.719,std::nextafter(duration,0.0),duration}) {
                if(t>duration)continue;
                std::vector<black::ImportedMotionNodeV1> a,b;
                black::MorphWeightsV1 aw,bw;
                std::vector<black::DeformedSkinPartV1> ad,bd;
                if(!original.SamplePose(clip,t,a,error)||!reader.SamplePose(clip,t,b,error)||
                   !original.SampleMorphWeights(clip,t,aw,error)||!reader.SampleMorphWeights(clip,t,bw,error)||
                   !original.SampleDeformed(clip,t,ad,error)||!reader.SampleDeformed(clip,t,bd,error)) {
                    std::cerr<<error<<'\n';++failures;continue;
                }
                Check(aw==bw&&a.size()==b.size(),"exact sampled authored weights");
                if(a.size()==b.size())for(std::size_t n=0;n<a.size();++n)
                    Check(a[n].local.values==b[n].local.values&&a[n].world.values==b[n].world.values&&
                          a[n].geometryWorld.values==b[n].geometryWorld.values,"exact authored sampled TRS");
                maximum=std::max(maximum,Compare(ad,bd));
            }
        }
        std::cout<<name<<" 1 Hz request, authored curve maximum error "<<maximum<<'\n';
        Check(maximum<1e-6,"exact authored glTF curve deformation");
        // Malformed loaded curves must fail closed while retaining previous data.
        black::GltfCurveDataV1 curves;
        black::GltfCurveSamplerV1 sampler;
        Check(original.ExportCurves(curves,error)&&
              sampler.Load(curves,original.RestPose(),original.Clips(),original.RestMorphWeights(),error),
              "public exact curve sampler load");
        if(!curves.clips.empty()&&!curves.clips[0].empty()) {
            auto invalid=curves;
            invalid.clips[0][0].interpolation=static_cast<black::GltfCurveInterpolationV1>(99);
            Check(!sampler.Load(invalid,original.RestPose(),original.Clips(),original.RestMorphWeights(),error),
                  "invalid cooked interpolation rejected");
            invalid=curves;invalid.clips[0][0].times[0]=std::numeric_limits<float>::quiet_NaN();
            Check(!sampler.Load(invalid,original.RestPose(),original.Clips(),original.RestMorphWeights(),error),
                  "invalid cooked time rejected");
            std::vector<black::ImportedMotionNodeV1> pose;
            Check(sampler.SamplePose(0,0,pose,error)&&pose.size()==original.RestPose().size(),
                  "failed curve loading preserves prior sampler");
        }
    };
    exactCheck(root/"interchange_morph/face.gltf","exact_morph_step_cubic.bchar");
    exactCheck(curvesRoot/"step_rig.gltf","exact_step_rig.bchar");
    black::FbxSkinSourceV1 mixed;
    testOther(mixed,fbxRoot/"rig_mixed.fbx","mixed_rigid_skinned.bchar",.002);
    black::CookedCharacterSourceV1 scheduled;
    Check(scheduled.Load((work.path/"mixed_rigid_skinned.bchar").wstring(),error)&&scheduled.HasAuthoredFbxSchedule()&&
          !scheduled.HasExactGltfCurves(),"v2 mixed FBX authored schedule mode");
    // FBX constant and constant-next keys create authored one-sided
    // discontinuities. The event-aware cook must avoid blending across them.
    const auto stepFbx=root/"interchange_motion/curve_schedule_ascii.fbx";
    const auto stepOutput=work.Create("fbx_step_schedule.bchar");
    black::FbxSkinSourceV1 nativeStep;
    black::CookedCharacterSourceV1 cookedStep;
    if(!nativeStep.Load(stepFbx.wstring(),error)||
       !black::CookCharacterAssetV1(stepFbx.wstring(),stepOutput.wstring(),1,error)||
       !cookedStep.Load(stepOutput.wstring(),error)) {
        std::cerr<<"FBX STEP cook: "<<error<<'\n';++failures;
    } else {
        Check(cookedStep.HasAuthoredFbxSchedule(),"FBX side-aware schedule selected");
        double stepError=0;
        for(double t:{0.,.1,.8,.999999,.99999999999,1.,1.00000000001,1.000001,1.2,1.8,2.}) {
            std::vector<black::DeformedSkinPartV1> a,b;
            if(!nativeStep.SampleDeformed(0,t,a,error)||!cookedStep.SampleDeformed(0,t,b,error)) {
                std::cerr<<error<<'\n';++failures;continue;
            }
            stepError=std::max(stepError,Compare(a,b));
        }
        Check(stepError<1e-5,"FBX authored constant/constant-next side sampling");
        std::cout<<"FBX STEP/constant-next max error "<<stepError<<'\n';
    }
    return failures?1:0;
}
