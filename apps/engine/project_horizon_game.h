#pragma once

#include "gltf_import.h"
#include "project_horizon_assets.h"
#include "project_horizon_editor_props.h"
#include "renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace black {
namespace fs = std::filesystem;

class ProjectHorizonGame {
    friend struct ProjectHorizonGroundingTest;
    struct Item {
        std::string path;
        float x=0, y=0, z=0, scale=1, normal=1;
        unsigned blackMesh=0;
    };
    struct Triangle {
        math::Vec3 a{}, b{}, c{};
        float minX=0, maxX=0, minZ=0, maxZ=0;
    };
    struct Obstacle {
        float minX=0, maxX=0, minZ=0, maxZ=0, minY=0, maxY=0;
        float cx=0, cz=0, radius=0;
        bool circle=false;
    };
    struct Part {
        EntityHandle handle{};
        math::Vec3 pivot{};   // joint origin in player-local space
        math::Vec3 offset{};  // mesh centre relative to the joint
        math::Vec3 scale{1,1,1};
        int animation=0;      // 0 root, 1 torso, 2 head, 3/4 arms, 5/6 forearms, 7/8 hands, 9/10 thighs, 11/12 shins, 13/14 feet
        float side=1;
    };

    class TerrainSampler {
        friend struct ProjectHorizonGroundingTest;
    public:
        bool Build(const MeshData& mesh, const Item& item) {
            triangles_.clear(); cells_.clear(); large_.clear();
            if(mesh.vertices.empty() || mesh.indices.size()<3) return false;
            constexpr float maxFloat=(std::numeric_limits<float>::max)();
            float minX=maxFloat,maxX=-maxFloat,minZ=maxFloat,maxZ=-maxFloat;
            for(const auto& v:mesh.vertices) {
                const float x=v.position[0]*item.scale+item.x;
                const float y=v.position[1]*item.scale+item.y;
                const float z=v.position[2]*item.scale+item.z;
                if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z)) return false;
                minX=(std::min)(minX,x); maxX=(std::max)(maxX,x);
                minZ=(std::min)(minZ,z); maxZ=(std::max)(maxZ,z);
            }
            if(!(maxX>minX && maxZ>minZ)) return false;
            const double spanX=double(maxX)-minX,spanZ=double(maxZ)-minZ;
            constexpr double intMax=(std::numeric_limits<int>::max)();
            constexpr double cellBudget=600000;
            minX_=minX; minZ_=minZ; cellSize_=2.5;
            auto count=[&](double span){return std::ceil(span/cellSize_)+1.0;};
            double width=count(spanX),height=count(spanZ);
            if(width>intMax||height>intMax) return false;
            if(width*height>cellBudget) {
                cellSize_=(std::max)(2.5,std::sqrt(spanX*spanZ/cellBudget));
                width=count(spanX);height=count(spanZ);
                // Ceil and highly elongated terrain can exceed the nominal
                // area estimate. Coarsen until the actual grid fits.
                while(width*height>cellBudget) {
                    cellSize_*=(std::max)(1.01,std::sqrt(width*height/cellBudget));
                    width=count(spanX);height=count(spanZ);
                }
            }
            width_=static_cast<int>(width);height_=static_cast<int>(height);
            cells_.resize(std::size_t(width_)*height_);
            triangles_.reserve(mesh.indices.size()/3);
            for(std::size_t i=0;i+2<mesh.indices.size();i+=3) {
                const auto ia=mesh.indices[i], ib=mesh.indices[i+1], ic=mesh.indices[i+2];
                if(ia>=mesh.vertices.size()||ib>=mesh.vertices.size()||ic>=mesh.vertices.size()) continue;
                auto point=[&](std::uint32_t n) {
                    const auto& p=mesh.vertices[n].position;
                    return math::Vec3{p[0]*item.scale+item.x,p[1]*item.scale+item.y,p[2]*item.scale+item.z};
                };
                Triangle t; t.a=point(ia); t.b=point(ib); t.c=point(ic);
                t.minX=(std::min)({t.a.x,t.b.x,t.c.x}); t.maxX=(std::max)({t.a.x,t.b.x,t.c.x});
                t.minZ=(std::min)({t.a.z,t.b.z,t.c.z}); t.maxZ=(std::max)({t.a.z,t.b.z,t.c.z});
                const auto id=static_cast<std::uint32_t>(triangles_.size());
                triangles_.push_back(t);
                int x0=CellX(t.minX), x1=CellX(t.maxX), z0=CellZ(t.minZ), z1=CellZ(t.maxZ);
                const std::uint64_t covered=std::uint64_t(x1-x0+1)*std::uint64_t(z1-z0+1);
                if(covered>96) { large_.push_back(id); continue; }
                for(int z=z0;z<=z1;++z) for(int x=x0;x<=x1;++x)
                    cells_[std::size_t(z)*width_+x].push_back(id);
            }
            return !triangles_.empty();
        }

        bool Sample(float x,float z,float& outY) const {
            if(cells_.empty()||!std::isfinite(x)||!std::isfinite(z)) return false;
            float best=-(std::numeric_limits<float>::max)(); bool found=false;
            auto test=[&](std::uint32_t id) {
                const auto& t=triangles_[id];
                if(x<t.minX-0.001f||x>t.maxX+0.001f||z<t.minZ-0.001f||z>t.maxZ+0.001f) return;
                const float denom=(t.b.z-t.c.z)*(t.a.x-t.c.x)+(t.c.x-t.b.x)*(t.a.z-t.c.z);
                if(std::abs(denom)<1e-8f) return;
                const float a=((t.b.z-t.c.z)*(x-t.c.x)+(t.c.x-t.b.x)*(z-t.c.z))/denom;
                const float b=((t.c.z-t.a.z)*(x-t.c.x)+(t.a.x-t.c.x)*(z-t.c.z))/denom;
                const float c=1.0f-a-b;
                if(a>=-1e-4f&&b>=-1e-4f&&c>=-1e-4f) {
                    const float y=a*t.a.y+b*t.b.y+c*t.c.y;
                    if(std::isfinite(y)&&(!found||y>best)) { best=y; found=true; }
                }
            };
            const int cx=CellX(x), cz=CellZ(z);
            if(cx>=0&&cx<width_&&cz>=0&&cz<height_)
                for(auto id:cells_[std::size_t(cz)*width_+cx]) test(id);
            for(auto id:large_) test(id);
            if(found) outY=best;
            return found;
        }
    private:
        // Clamp in floating point before conversion, including queries far
        // outside the terrain's bounds.
        int Cell(float coord,float minimum,int size) const {
            return static_cast<int>((std::clamp)(std::floor((double(coord)-minimum)/cellSize_),
                                                 0.0,double((std::max)(0,size-1))));
        }
        int CellX(float x) const { return Cell(x,minX_,width_); }
        int CellZ(float z) const { return Cell(z,minZ_,height_); }
        float minX_=0,minZ_=0;
        double cellSize_=2.5;
        int width_=0,height_=0;
        std::vector<Triangle> triangles_;
        std::vector<std::vector<std::uint32_t>> cells_;
        std::vector<std::uint32_t> large_;
    };

public:
    bool Load(Scene& scene,const fs::path& repoRoot,std::string& error,bool remaster=false,std::ostream* diagnostics=nullptr,bool separateEditorProps=false,bool fullEditorProps=false) {
        // The application owns the per-run log. Headless callers can opt
        // out without generating a file in their working directory.
        std::ostream discarded(nullptr);
        std::ostream& loadLog=diagnostics?*diagnostics:discarded;
        loadLog<<"\nLOAD START\n"<<std::flush;
        fs::path root, manifest;
        if(!horizon_assets::ResolveWorld(repoRoot,root) ||
           !horizon_assets::ResolveFile(root,remaster?horizon_assets::kRemaster:horizon_assets::kScene,65536,manifest)) {
            error="Project Horizon scene manifest is missing, outside its bundle, or oversized."; return false;
        }
        loadLog<<"ROOT "<<root.string()<<"\n"<<std::flush;
        std::ifstream in(manifest);
        std::string magic,weather; unsigned count=0;
        math::Vec3 eye{},target{}; float fov=70,nearPlane=.12f,azimuth=105,elevation=28,lux=20;
        if(!(in>>magic>>count)||(magic!="HORIZON_SCENE_V1"&&magic!="HORIZON_SCENE_V2"&&magic!="HORIZON_SCENE_V3")||count<1||count>256) {
            error="Unsupported Project Horizon scene manifest."; return false;
        }
        const bool highDensity=magic!="HORIZON_SCENE_V1", authoredLights=magic=="HORIZON_SCENE_V3";
        if(!(in>>eye.x>>eye.y>>eye.z>>target.x>>target.y>>target.z>>fov>>nearPlane>>azimuth>>elevation>>lux>>weather) ||
           !horizon_assets::ValidSceneHeader({eye.x,eye.y,eye.z,target.x,target.y,target.z,
                                               fov,nearPlane,azimuth,elevation,lux})) {
            error="Invalid Project Horizon camera/lighting header."; return false;
        }
        if(weather!="clear") { error="The playable build currently requires the accepted clear-weather v63 scene."; return false; }
        loadLog<<"HEADER parsed count="<<count<<" weather="<<weather<<"\n"<<std::flush;
        std::vector<Item> items(count);
        editorAssetNames_.clear();editorAssetNames_.reserve(count);
        for(auto& item:items) {
            if(!(in>>item.path>>item.x>>item.y>>item.z>>item.scale>>item.normal) ||
               !horizon_assets::AssetName(item.path)||!std::isfinite(item.x)||!std::isfinite(item.y)||!std::isfinite(item.z)||
               !std::isfinite(item.scale)||item.scale<.01f||item.scale>100||!std::isfinite(item.normal)||item.normal<0||item.normal>2) {
                error="Invalid Project Horizon asset record."; return false;
            }
            if(highDensity && (!(in>>item.blackMesh)||item.blackMesh>1)) { error="Invalid Black-Mesh flag."; return false; }
        }
        std::vector<horizon::LocalLightV1> lights;
        if(authoredLights) {
            unsigned n=0; if(!(in>>n)||n>64) { error="Invalid authored light count."; return false; }
            lights.resize(n);
            for(auto& l:lights) {
                if(!(in>>l.position[0]>>l.position[1]>>l.position[2]>>l.color[0]>>l.color[1]>>l.color[2]>>l.intensityCandela>>l.radius) ||
                   !horizon::Validate(l)) { error="Invalid authored light record."; return false; }
            }
        }
        std::string extra; if(in>>extra) { error="Unexpected data at end of scene manifest."; return false; }

        loadLog<<"ITEMS parsed lights="<<lights.size()<<"\n"<<std::flush;
        std::map<std::pair<std::string,float>,std::shared_ptr<MeshData>> cache;
        std::shared_ptr<MeshData> terrainMesh,cliffMesh;
        Item terrainItem{},cliffItem{};
        for(std::size_t itemIndex=0;itemIndex<items.size();++itemIndex) {
            const auto& item=items[itemIndex];
            loadLog<<"ITEM "<<itemIndex<<" "<<item.path<<" begin\n"<<std::flush;
            const auto key=std::make_pair(item.path,item.normal);
            auto& mesh=cache[key];
            if(!mesh) {
                fs::path path;
                if(!horizon_assets::ResolveFile(root,fs::path(item.path),horizon_assets::kMaxGlb,path)) {
                    error="Project Horizon asset path escaped its asset root or exceeded the size limit."; return false;
                }
                mesh=std::make_shared<MeshData>(); std::string importError;
                loadLog<<"  IMPORT "<<path.string()<<"\n"<<std::flush;
                if(!ImportGlbMeshV1(path.wstring(),*mesh,importError)||!mesh->material||
                   mesh->normals.size()!=mesh->vertices.size()||mesh->texcoords0.size()!=mesh->vertices.size()||
                   !ValidateMeshAttributeStreams(*mesh)) {
                    error="GLB import failed for "+item.path+": "+importError; loadLog<<"  IMPORT FAIL "<<error<<"\n"<<std::flush; return false;
                }
                loadLog<<"  IMPORT OK vertices="<<mesh->vertices.size()<<" triangles="<<mesh->indices.size()/3<<"\n"<<std::flush;
                auto material=std::make_shared<horizon::MaterialAssetV1>(*mesh->material);
                if(material->alphaMode!=horizon::AlphaModeV1::Opaque) {
                    if(material->alphaMode!=horizon::AlphaModeV1::Blend||!material->doubleSided||material->metallicFactor!=0.f) {
                        error="Unsupported transparent material in "+item.path; return false;
                    }
                    material->nativeThinGlassV1=true;
                }
                if(!material->baseColor.width)
                    material->baseColor={1,1,horizon::ColorEncodingV1::SRGB,{255,255,255,255}};
                if(item.path=="textured/v57_packed_normal/valley.glb") {
                    material->nativePackedTerrainDetailV1=true;
                    material->nativePackedTerrainNormalV1=true;
                }
                material->normalScale*=item.normal;
                if(!horizon::ValidateMaterialAssetV1(*material)) { error="Material validation failed for "+item.path; return false; }
                mesh->material=material;
            }
            const auto triangles=mesh->indices.size()/3;
            MeshInstance instance{mesh};
            instance.world.at(0,0)=instance.world.at(1,1)=instance.world.at(2,2)=item.scale;
            instance.world.at(3,0)=item.x; instance.world.at(3,1)=item.y; instance.world.at(3,2)=item.z;
            const auto plan=fullEditorProps&&!remaster?horizon_editor_props::FullLayout(item.path,*mesh):
                std::optional{separateEditorProps&&!remaster?horizon_editor_props::ReviewedLayout(item.path):horizon_editor_props::Layout{}};
            if(!plan){error="Editor object geometry does not match "+item.path;return false;}
            const auto& layout=*plan;
            if(!layout.groups.empty()){
                std::vector<horizon_editor_props::Part> parts;
                if(!horizon_editor_props::Split(*mesh,layout,parts)){
                    error="Editor prop partition no longer matches "+item.path;return false;
                }
                std::vector<MeshInstance> instances;instances.reserve(parts.size());
                std::vector<EntityHandle> handles(parts.size());
                for(const auto& part:parts)instances.push_back({part.mesh,instance.world});
                if(scene.Size()+parts.size()>4000){error="Editor object budget exceeded";return false;}
                for(std::size_t i=0;i<parts.size();i+=Scene::kStructureBatchLimitV1){
                    const auto n=(std::min)(parts.size()-i,Scene::kStructureBatchLimitV1);
                    if(!scene.AddBatchV1(std::span<const MeshInstance>(instances).subspan(i,n),std::span<EntityHandle>(handles).subspan(i,n))){
                        error="Scene rejected independent editor props "+item.path;return false;
                    }
                }
                for(std::size_t i=0;i<parts.size();++i)
                    editorAssetNames_.emplace_back(handles[i],horizon_editor_props::SourceLabel(item.path,parts[i].label,*parts[i].mesh,fullEditorProps));
                loadLog<<"  EDITOR PROPS "<<item.path<<" count="<<parts.size()<<"\n"<<std::flush;
            }else{
                const auto handle=scene.Add(std::move(instance));
                if(!handle) { error="Scene rejected asset "+item.path; loadLog<<"  SCENE ADD FAIL "<<error<<"\n"<<std::flush; return false; }
                loadLog<<"  SCENE ADD OK\n"<<std::flush;
                editorAssetNames_.emplace_back(handle,horizon_editor_props::SourceLabel(item.path,{},*mesh,fullEditorProps&&!remaster));
            }
            // The authored v63 manifest retains Black-Mesh flags, but this
            // playable third-person path keeps current submissions ordinary so
            // the native sun-shadow and local-light paths can process them.
            if(item.blackMesh) { clusterTriangles_+=triangles; ++clusterEntities_; }
            if(item.path=="textured/v57_packed_normal/valley.glb" && item.scale==1.0f) {
                terrainMesh=mesh; terrainItem=item;
            }
            if(item.path=="textured/dec07_seam_repair/cliffs.glb"||item.path=="textured/v32_high_density/cliffs.glb") {
                cliffMesh=mesh; cliffItem=item;
            }
            AddObstacle(item,*mesh);
        }
        loadLog<<"TERRAIN BUILD begin verts="<<(terrainMesh?terrainMesh->vertices.size():0)<<" tris="<<(terrainMesh?terrainMesh->indices.size()/3:0)<<"\n"<<std::flush;
        if(!terrainMesh||!terrain_.Build(*terrainMesh,terrainItem)) {
            error="Could not build the Project Horizon terrain sampler."; loadLog<<"TERRAIN BUILD FAIL\n"<<std::flush; return false;
        }
        if(!cliffMesh||!cliffTerrain_.Build(*cliffMesh,cliffItem)) {
            error="Could not build the Project Horizon cliff sampler."; return false;
        }
        loadLog<<"TERRAIN BUILD ok (valley and cliffs)\n"<<std::flush;
        auto atmosphere=scene.AtmosphereV1(); atmosphere.enabled=true;
        auto lighting=scene.LightingV1(); lighting.sun.enabled=true;
        constexpr float rad=.01745329252f;
        if(!horizon::SunDirectionToLightFromAnglesV1(azimuth*rad,elevation*rad,lighting.sun.directional.directionToLight)) {
            error="Invalid sun direction in scene manifest."; return false;
        }
        lighting.sun.directional.illuminanceLux=lux;
        lighting.sun.directional.color=elevation<20?horizon::Float3{1,.72f,.45f}:horizon::Float3{1,.96f,.91f};
        // Ordinary PBR instances keep the accepted local-light preview path valid.
        if(!scene.SetAtmosphereV1(atmosphere)||!scene.SetLightingV1(lighting)||!scene.SetLocalLightsV1(lights)) {
            error="Could not apply Project Horizon environment and lighting."; return false;
        }
        hasLights_=!lights.empty();
        loadLog<<"AUTHORED_LOCAL_LIGHTS enabled="<<lights.size()<<"\n"<<std::flush;
        loadLog<<"ENVIRONMENT ok\nSPAWN sample\n"<<std::flush;
        spawn_={0.0f,GroundAt(0.0f,30.0f),30.0f};
        loadLog<<"SPAWN ground="<<spawn_.y<<"\n"<<std::flush;
        position_=spawn_;
        playerYaw_=3.14159265f;
        return true;
    }

    RendererOptionsV1 RendererOptions() const {
        RendererOptionsV1 o{RendererProfileV1::NativeHorizonV1,false,false};
        o.nativeHemisphericalDiffuseV1=false;
        o.nativeAnalyticEnvironmentSpecularV1=false;
        o.nativeDiffuseEnvironmentV1={0.f,0.f,0.f};
        o.nativeBlackMeshSourceTriangleBudget=0;
        o.nativeBlackMeshClusterRaster=false;
        o.nativeBlackMeshShadowSourceRanges=false;
        o.nativeBlackMeshShadowSourceHierarchy=false;
        // The dynamic third-person rig is opaque PBR geometry. Keep it in the
        // ordinary native sun-clipmap caster/receiver path until Black-Mesh
        // shadow-source support is qualified for the playable scene.
        o.nativeOrdinaryShadowRangesV1=true;
        o.nativeOrdinaryShadowEnvelopeV1=true;
        o.nativeOrdinaryShadowEndpointV1=true;
        o.nativeOrdinaryShadowPreparedV1=true;
        o.nativeShadowClipmapExponentStepV1=2;
        o.nativeShadowPageTexelsV1=1024;
        o.nativeOpaqueMaterialMipFilteringV1=true;
        o.nativePerspectiveMaterialViewV1=true;
        o.nativeShadowTentFilterV1=true;
        o.nativeAtmosphereDiffuseV1=true;
        o.nativeAtmosphereReflectionV1=true;
        o.nativeAtmosphereCachedLutV1=true;
        return o;
    }
    std::uint64_t ClusterTriangles() const { return clusterTriangles_; }
    unsigned ClusterEntities() const { return clusterEntities_; }
    bool HasLights() const { return hasLights_; }
    std::size_t PlayerPartCount() const { return parts_.size(); }

    bool CreatePlayer(Scene& scene) {
        parts_.clear();
        const auto suit=Material({.075f,.145f,.19f,1},.08f,.68f);
        const auto suitDark=Material({.028f,.052f,.075f,1},.12f,.74f);
        const auto pants=Material({.095f,.125f,.15f,1},.02f,.88f);
        const auto teal=Material({.025f,.56f,.51f,1},.22f,.45f);
        const auto bright=Material({.07f,.94f,.82f,1},.28f,.34f);
        const auto metal=Material({.38f,.50f,.56f,1},.72f,.30f);
        const auto orange=Material({.95f,.34f,.07f,1},.18f,.44f);
        const auto skin=Material({.68f,.44f,.33f,1},.0f,.84f);
        const auto skinShade=Material({.34f,.19f,.15f,1},.0f,.9f);
        const auto hair=Material({.018f,.014f,.014f,1},.02f,.92f);
        const auto eyeWhite=Material({.78f,.84f,.82f,1},.0f,.36f);
        const auto iris=Material({.018f,.16f,.17f,1},.12f,.28f);
        const auto eyeGlint=Material({.98f,.99f,1,1},0,.18f);
        const auto mouthMaterial=Material({.24f,.085f,.075f,1},0,.88f);
        const auto sole=Material({.018f,.028f,.038f,1},.05f,.8f);

        auto torso=RoundedBoxMesh(suit,{.255f,.335f,.155f},.075f);
        auto pelvis=RoundedBoxMesh(suitDark,{.215f,.145f,.145f},.055f);
        auto vest=RoundedBoxMesh(suitDark,{.195f,.235f,.025f},.018f);
        auto chestPanel=RoundedBoxMesh(teal,{.074f,.105f,.018f},.014f);
        auto belt=RoundedBoxMesh(suitDark,{.235f,.045f,.16f},.018f);
        auto buckle=RoundedBoxMesh(metal,{.052f,.034f,.014f},.01f);
        auto pocket=RoundedBoxMesh(suit,{.061f,.071f,.024f},.014f);
        auto strap=RoundedBoxMesh(suitDark,{.025f,.25f,.018f},.012f);
        auto pack=RoundedBoxMesh(suitDark,{.19f,.265f,.105f},.055f);
        auto packPocket=RoundedBoxMesh(suit,{.125f,.075f,.025f},.02f);
        auto packSide=RoundedBoxMesh(suit,{.045f,.105f,.055f},.018f);
        auto zipper=RoundedBoxMesh(bright,{.008f,.215f,.012f},.005f);
        auto beltPouch=RoundedBoxMesh(suit,{.058f,.07f,.045f},.016f);
        auto bootLace=RoundedBoxMesh(metal,{.045f,.008f,.008f},.004f);
        auto collar=RoundedBoxMesh(teal,{.105f,.045f,.045f},.018f);
        auto badge=RoundedBoxMesh(orange,{.035f,.045f,.012f},.008f);
        auto shoulder=RoundedBoxMesh(suit,{.135f,.105f,.145f},.05f);
        auto armPatch=RoundedBoxMesh(bright,{.043f,.064f,.012f},.009f);
        auto forearmGuard=RoundedBoxMesh(suitDark,{.082f,.115f,.032f},.025f);
        auto cuff=RoundedBoxMesh(metal,{.083f,.028f,.075f},.012f);
        auto glove=RoundedBoxMesh(suitDark,{.068f,.085f,.06f},.025f);
        auto thighStripe=RoundedBoxMesh(teal,{.018f,.23f,.012f},.008f);
        auto kneePad=RoundedBoxMesh(suitDark,{.09f,.085f,.032f},.025f);
        auto boot=RoundedBoxMesh(suitDark,{.14f,.105f,.225f},.045f);
        auto bootSole=RoundedBoxMesh(sole,{.145f,.025f,.23f},.012f);
        auto bootToe=RoundedBoxMesh(suit,{.105f,.055f,.085f},.028f);
        auto neck=SphereMesh(skin);
        auto head=SphereMesh(skin);
        auto hairCap=SphereMesh(hair);
        auto hairBack=SphereMesh(hair);
        auto ear=SphereMesh(skin);
        auto eye=SphereMesh(eyeWhite);
        auto pupil=SphereMesh(iris);
        auto eyeHighlight=SphereMesh(eyeGlint);
        auto brow=RoundedBoxMesh(hair,{.052f,.012f,.012f},.006f);
        auto nose=SphereMesh(skinShade);
        auto mouth=RoundedBoxMesh(mouthMaterial,{.038f,.006f,.006f},.004f);
        auto upperArm=LimbMesh(suit,.355f,.112f,.086f,.012f);
        auto forearm=LimbMesh(suit,.315f,.088f,.066f,.008f);
        auto upperLeg=LimbMesh(pants,.425f,.128f,.105f,.012f);
        auto lowerLeg=LimbMesh(pants,.415f,.096f,.072f,.008f);
        auto hand=SphereMesh(skin);
        if(!torso||!pelvis||!vest||!chestPanel||!belt||!buckle||!pocket||!strap||!pack||
           !packPocket||!packSide||!zipper||!beltPouch||!bootLace||!collar||!badge||!shoulder||!armPatch||!forearmGuard||!cuff||!glove||
           !thighStripe||!kneePad||!boot||!bootSole||!bootToe||!neck||!head||!hairCap||
           !hairBack||!ear||!eye||!pupil||!eyeHighlight||!brow||!nose||!mouth||!upperArm||!forearm||
           !upperLeg||!lowerLeg||!hand) return false;

        auto add=[&](std::shared_ptr<MeshData> mesh,math::Vec3 pivot,math::Vec3 offset,
                     math::Vec3 scale,int animation=0,float side=1.f) {
            MeshInstance instance{mesh};
            instance.world=Transform(AddVec(position_,RotateLocal(AddVec(pivot,offset),playerYaw_,0)),scale,playerYaw_,0);
            auto h=scene.Add(std::move(instance));
            if(!h)return false;
            parts_.push_back({h,pivot,offset,scale,animation,side});
            return true;
        };
        const math::Vec3 root{0,0,0};
        const auto torsoPart=[&](auto mesh,math::Vec3 offset,math::Vec3 scale={1,1,1}) {
            return add(mesh,root,offset,scale,1);
        };
        const auto headPart=[&](auto mesh,math::Vec3 offset,math::Vec3 scale) {
            return add(mesh,{0,1.43f,0},offset,scale,2);
        };

        // Torso, layered field jacket, utility belt and a compact expedition pack.
        if(!torsoPart(pelvis,{0,.82f,0}) ||
           !torsoPart(torso,{0,1.19f,0}) ||
           !torsoPart(vest,{0,1.22f,-.163f}) ||
           !torsoPart(chestPanel,{-.105f,1.31f,-.194f}) ||
           !torsoPart(chestPanel,{.105f,1.31f,-.194f}) ||
           !torsoPart(belt,{0,.835f,-.005f}) ||
           !torsoPart(buckle,{0,.84f,-.174f}) ||
           !torsoPart(pocket,{-.145f,1.08f,-.174f}) ||
           !torsoPart(pocket,{.145f,1.08f,-.174f}) ||
           !torsoPart(strap,{-.145f,1.27f,-.17f}) ||
           !torsoPart(strap,{.145f,1.27f,-.17f}) ||
           !torsoPart(pack,{0,1.13f,.205f}) ||
           !torsoPart(packPocket,{0,1.00f,.316f}) ||
           !torsoPart(packSide,{-.205f,1.10f,.22f}) ||
           !torsoPart(packSide,{.205f,1.10f,.22f}) ||
           !torsoPart(zipper,{0,1.22f,-.193f}) ||
           !torsoPart(beltPouch,{-.255f,.835f,-.02f}) ||
           !torsoPart(beltPouch,{.255f,.835f,-.02f}) ||
           !torsoPart(collar,{0,1.49f,-.015f}) ||
           !torsoPart(badge,{.19f,1.35f,-.194f})) return false;

        // Neck, face, ears, swept hair and readable facial features.
        // SphereMesh has radius 0.5, so the head scale below gives actual
        // half-extents {0.1275, 0.1625, 0.1175}; facial pieces sit just
        // proud of that ellipsoid instead of floating in front of it.
        if(!torsoPart(neck,{0,1.48f,0},{.12f,.15f,.12f}) ||
           !headPart(head,{0,.245f,0},{.255f,.325f,.235f}) ||
           !headPart(hairCap,{0,.43f,.018f},{.263f,.155f,.245f}) ||
           !headPart(hairBack,{0,.22f,.105f},{.245f,.245f,.16f}) ||
           !headPart(ear,{-.128f,.22f,0},{.05f,.07f,.045f}) ||
           !headPart(ear,{.128f,.22f,0},{.05f,.07f,.045f}) ||
           !headPart(eye,{-.07f,.265f,-.103f},{.05f,.04f,.022f}) ||
           !headPart(eye,{.07f,.265f,-.103f},{.05f,.04f,.022f}) ||
           !headPart(pupil,{-.07f,.265f,-.114f},{.022f,.028f,.012f}) ||
           !headPart(pupil,{.07f,.265f,-.114f},{.022f,.028f,.012f}) ||
           !headPart(eyeHighlight,{-.066f,.272f,-.121f},{.009f,.009f,.006f}) ||
           !headPart(eyeHighlight,{.066f,.272f,-.121f},{.009f,.009f,.006f}) ||
           !headPart(brow,{-.07f,.314f,-.094f},{.9f,.9f,.8f}) ||
           !headPart(brow,{.07f,.314f,-.094f},{.9f,.9f,.8f}) ||
           !headPart(nose,{0,.205f,-.119f},{.026f,.04f,.026f}) ||
           !headPart(mouth,{0,.125f,-.079f},{1,1,1})) return false;

        // Articulated arms: separate upper arms, forearms, wrists and hands.
        for(const float side:{-1.f,1.f}) {
            const int upperAnim=side<0?3:4, lowerAnim=side<0?5:6, handAnim=side<0?7:8;
            if(!add(shoulder,{side*.32f,1.435f,0},{0,-.035f,0},{1,1,1},upperAnim,side) ||
               !add(upperArm,{side*.32f,1.415f,0},{0,0,0},{1,1,1},upperAnim,side) ||
               !add(armPatch,{side*.32f,1.415f,0},{side*.0f,-.105f,-.086f},{1,1,1},upperAnim,side) ||
               !add(forearm,{0,0,0},{0,0,0},{1,1,1},lowerAnim,side) ||
               !add(forearmGuard,{0,0,0},{0,-.165f,-.066f},{1,1,1},lowerAnim,side) ||
               !add(cuff,{0,0,0},{0,-.295f,0},{1,1,1},lowerAnim,side) ||
               !add(glove,{0,0,0},{0,-.055f,-.012f},{1,1,1},handAnim,side) ||
               !add(hand,{0,0,0},{side*.018f,-.055f,-.015f},{.045f,.055f,.045f},handAnim,side)) return false;
        }

        // Articulated legs with layered knee protection and proper boots.
        for(const float side:{-1.f,1.f}) {
            const int thighAnim=side<0?9:10, shinAnim=side<0?11:12, footAnim=side<0?13:14;
            if(!add(upperLeg,{side*.15f,.835f,0},{0,0,0},{1,1,1},thighAnim,side) ||
               !add(thighStripe,{side*.15f,.835f,0},{side*.078f,-.19f,-.104f},{1,1,1},thighAnim,side) ||
               !add(lowerLeg,{0,0,0},{0,0,0},{1,1,1},shinAnim,side) ||
               !add(kneePad,{0,0,0},{0,-.105f,-.075f},{1,1,1},shinAnim,side) ||
               !add(boot,{0,0,0},{0,-.085f,-.13f},{1,1,1},footAnim,side) ||
               !add(bootSole,{0,0,0},{0,-.17f,-.13f},{1,1,1},footAnim,side) ||
               !add(bootToe,{0,0,0},{0,-.085f,-.285f},{1,1,1},footAnim,side) ||
               !add(bootLace,{0,0,0},{0,-.055f,-.342f},{1,1,1},footAnim,side) ||
               !add(bootLace,{0,0,0},{0,-.095f,-.342f},{1,1,1},footAnim,side) ||
               !add(bootLace,{0,0,0},{0,-.135f,-.342f},{1,1,1},footAnim,side)) return false;
        }
        UpdateParts(scene);
        return true;
    }

    bool Update(Scene& scene,float dt,bool forward,bool back,bool left,bool right,
                bool sprint,bool jump,float cameraYaw) {
        dt=(std::clamp)(dt,0.0f,.05f);
        if(dt<=0) return false;
        animationTime_+=dt;
        const float inputForward=float(forward)-float(back);
        const float inputRight=float(right)-float(left);
        float dx=std::sin(cameraYaw)*inputForward+std::cos(cameraYaw)*inputRight;
        float dz=-std::cos(cameraYaw)*inputForward+std::sin(cameraYaw)*inputRight;
        const float len=std::sqrt(dx*dx+dz*dz);
        moving_=len>.001f;
        const float targetMove=moving_?1.0f:0.0f;
        const float targetSprint=moving_&&sprint?1.0f:0.0f;
        moveBlend_+=(targetMove-moveBlend_)*(std::min)(1.0f,dt*9.5f);
        sprintBlend_+=(targetSprint-sprintBlend_)*(std::min)(1.0f,dt*7.0f);

        if(moving_) {
            dx/=len; dz/=len;
            const float speed=sprint?6.6f:3.7f;
            float nx=position_.x+dx*speed*dt, nz=position_.z+dz*speed*dt;
            nx=(std::clamp)(nx,-115.0f,115.0f); nz=(std::clamp)(nz,-115.0f,115.0f);
            ResolveObstacles(nx,nz,position_.y);
            const float ground=GroundAt(nx,nz);
            // Grounded movement can step up; in the air the feet must
            // actually clear the new surface before lateral entry. Otherwise
            // the landing clamp teleports the player onto a tall cliff.
            const float allowedRise=grounded_?.48f:.02f;
            if(ground<=position_.y+allowedRise) {
                position_.x=nx; position_.z=nz;
                if(grounded_) {
                    const float drop=position_.y-ground;
                    if(drop<=.42f) {
                        // Follow ordinary downhill terrain immediately so the
                        // player root and the sampled ground stay in lockstep.
                        position_.y=ground;
                    } else {
                        // A larger drop is a real ledge, not a reason to keep
                        // the grounded player suspended at the old elevation.
                        grounded_=false;
                        verticalVelocity_=0.0f;
                    }
                }
            }
            const float targetYaw=std::atan2(-dx,-dz);
            const float yawDelta=std::remainder(targetYaw-playerYaw_,6.28318530718f);
            playerYaw_+=yawDelta*(std::min)(1.0f,dt*11.0f);
            walkPhase_+=dt*(7.8f+3.8f*sprintBlend_);
        }

        if(jump&&!jumpWasDown_&&grounded_) {
            verticalVelocity_=5.7f; grounded_=false; landingPulse_=0;
        }
        jumpWasDown_=jump;
        if(!grounded_) {
            verticalVelocity_-=17.5f*dt;
            position_.y+=verticalVelocity_*dt;
            const float ground=GroundAt(position_.x,position_.z);
            if(position_.y<=ground) {
                position_.y=ground; verticalVelocity_=0; grounded_=true;
                landingPulse_=1.0f;
            }
        }
        landingPulse_=(std::max)(0.0f,landingPulse_-dt*3.8f);
        if(position_.y<-100.f) {
            position_=spawn_; verticalVelocity_=0; grounded_=true;
            moveBlend_=sprintBlend_=landingPulse_=0;
        }
        // The procedural rig has an animated breathing idle, so the pose and
        // its shadow must be refreshed even when the movement keys are released.
        UpdateParts(scene);
        return true;
    }

    math::Mat4 View(float yaw,float pitch) const {
        pitch=(std::clamp)(pitch,-.68f,.24f);
        const float cp=std::cos(pitch);
        const math::Vec3 forward{std::sin(yaw)*cp,std::sin(pitch),-std::cos(yaw)*cp};
        const math::Vec3 target{position_.x,position_.y+1.36f,position_.z};
        const float distance=CameraDistance(target,{-forward.x,-forward.y,-forward.z});
        const math::Vec3 eye{target.x-forward.x*distance,target.y-forward.y*distance,target.z-forward.z*distance};
        return math::LookAtRH(eye,target,{0,1,0});
    }
    void Reset(Scene& scene) { position_=spawn_; verticalVelocity_=0; grounded_=true; moving_=jumpWasDown_=false; playerYaw_=3.14159265f; walkPhase_=animationTime_=0; moveBlend_=sprintBlend_=landingPulse_=0; UpdateParts(scene); }
    bool IsMoving() const { return moving_||!grounded_; }
    std::span<const std::pair<EntityHandle,std::string>> EditorAssetNames()const noexcept{return editorAssetNames_;}

private:
    // Demo-local camera boom against inflated gameplay proxies and sampled terrain.
    float CameraDistance(math::Vec3 target,math::Vec3 direction) const {
        constexpr float desired=4.35f, clearance=.22f, minimum=.12f;
        float limit=desired;
        for(const auto& o:obstacles_) {
            const float lo[3]={(o.circle?o.cx-o.radius:o.minX)-clearance,
                o.minY-clearance,(o.circle?o.cz-o.radius:o.minZ)-clearance};
            const float hi[3]={(o.circle?o.cx+o.radius:o.maxX)+clearance,
                o.maxY+clearance,(o.circle?o.cz+o.radius:o.maxZ)+clearance};
            const float origin[3]={target.x,target.y,target.z};
            const float dir[3]={direction.x,direction.y,direction.z};
            float enter=0.f,exit=limit;
            bool hit=true;
            for(int axis=0;axis<3;++axis) {
                if(std::abs(dir[axis])<1e-6f) {
                    if(origin[axis]<lo[axis]||origin[axis]>hi[axis]) {hit=false;break;}
                    continue;
                }
                float a=(lo[axis]-origin[axis])/dir[axis],b=(hi[axis]-origin[axis])/dir[axis];
                if(a>b)std::swap(a,b);
                enter=(std::max)(enter,a);exit=(std::min)(exit,b);
                if(enter>exit){hit=false;break;}
            }
            // Let an already-overlapping pivot exit its proxy.
            if(hit&&enter>0.f)limit=(std::min)(limit,enter-.025f);
        }
        auto blocked=[&](float d) {
            return target.y+direction.y*d<GroundAt(target.x+direction.x*d,target.z+direction.z*d)+clearance;
        };
        if(!blocked(0.f)) {
            float previous=0.f;
            const int steps=(std::max)(1,int(std::ceil(limit/.10f)));
            for(int i=1;i<=steps;++i) {
                const float d=limit*float(i)/float(steps);
                if(blocked(d)) {
                    float low=previous,high=d;
                    for(int j=0;j<8;++j) {
                        const float mid=(low+high)*.5f;
                        if(blocked(mid))high=mid;else low=mid;
                    }
                    limit=low;break;
                }
                previous=d;
            }
        }
        return (std::clamp)(limit,minimum,desired);
    }

    static std::shared_ptr<const horizon::MaterialAssetV1> Material(std::array<float,4> color,float metallic,float roughness) {
        auto m=std::make_shared<horizon::MaterialAssetV1>();
        m->baseColor={1,1,horizon::ColorEncodingV1::SRGB,{255,255,255,255}};
        m->baseColorFactor=color; m->metallicFactor=metallic; m->roughnessFactor=roughness;
        return m;
    }
    static math::Vec3 AddVec(math::Vec3 a,math::Vec3 b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
    static math::Vec3 RotateLocal(math::Vec3 v,float yaw,float pitch) {
        const float cx=std::cos(pitch),sx=std::sin(pitch);
        const float cy=std::cos(yaw),sy=std::sin(yaw);
        const float y=v.y*cx-v.z*sx;
        const float z=v.y*sx+v.z*cx;
        return {v.x*cy+z*sy,y,-v.x*sy+z*cy};
    }
    static std::shared_ptr<MeshData> RoundedBoxMesh(
        std::shared_ptr<const horizon::MaterialAssetV1> material,math::Vec3 half,float radius) {
        auto mesh=std::make_shared<MeshData>();
        mesh->material=std::move(material);
        mesh->pbrMetallic=mesh->material->metallicFactor;
        mesh->pbrRoughness=mesh->material->roughnessFactor;
        struct Face { math::Vec3 n; std::array<math::Vec3,4> p; };
        const float x=half.x,y=half.y,z=half.z;
        const std::array<Face,6> faces{{
            {{1,0,0},{{{x,-y,-z},{x,-y,z},{x,y,z},{x,y,-z}}}},
            {{-1,0,0},{{{-x,-y,z},{-x,-y,-z},{-x,y,-z},{-x,y,z}}}},
            {{0,1,0},{{{-x,y,-z},{x,y,-z},{x,y,z},{-x,y,z}}}},
            {{0,-1,0},{{{-x,-y,z},{x,-y,z},{x,-y,-z},{-x,-y,-z}}}},
            {{0,0,1},{{{-x,-y,z},{-x,y,z},{x,y,z},{x,-y,z}}}},
            {{0,0,-1},{{{x,-y,-z},{x,y,-z},{-x,y,-z},{-x,-y,-z}}}}
        }};
        radius=(std::clamp)(radius,.001f,(std::min)({half.x,half.y,half.z})*.9f);
        constexpr unsigned steps=5;
        for(const auto& face:faces) {
            const auto base=static_cast<std::uint32_t>(mesh->vertices.size());
            for(unsigned iy=0;iy<=steps;++iy) for(unsigned ix=0;ix<=steps;++ix) {
                const float u=float(ix)/steps,v=float(iy)/steps;
                const auto& a=face.p[0]; const auto& b=face.p[1];
                const auto& c=face.p[2]; const auto& d=face.p[3];
                math::Vec3 p{
                    a.x*(1-u)*(1-v)+b.x*u*(1-v)+c.x*u*v+d.x*(1-u)*v,
                    a.y*(1-u)*(1-v)+b.y*u*(1-v)+c.y*u*v+d.y*(1-u)*v,
                    a.z*(1-u)*(1-v)+b.z*u*(1-v)+c.z*u*v+d.z*(1-u)*v
                };
                const math::Vec3 q{
                    (std::clamp)(p.x,-half.x+radius,half.x-radius),
                    (std::clamp)(p.y,-half.y+radius,half.y-radius),
                    (std::clamp)(p.z,-half.z+radius,half.z-radius)
                };
                math::Vec3 n{p.x-q.x,p.y-q.y,p.z-q.z};
                const float nl=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);
                if(nl>1e-6f){n.x/=nl;n.y/=nl;n.z/=nl;}else n=face.n;
                const math::Vec3 pos{q.x+n.x*radius,q.y+n.y*radius,q.z+n.z*radius};
                mesh->vertices.push_back({{pos.x,pos.y,pos.z},{1,1,1}});
                mesh->normals.push_back({n.x,n.y,n.z});
                mesh->texcoords0.push_back({u,v});
            }
            for(unsigned iy=0;iy<steps;++iy) for(unsigned ix=0;ix<steps;++ix) {
                const auto a=base+iy*(steps+1)+ix,b=a+1,d=a+steps+1,c=d+1;
                mesh->indices.insert(mesh->indices.end(),{a,c,b,a,d,c});
            }
        }
        return mesh;
    }
    static std::shared_ptr<MeshData> LimbMesh(
        std::shared_ptr<const horizon::MaterialAssetV1> material,
        float length,float topRadius,float bottomRadius,float bulge) {
        auto mesh=std::make_shared<MeshData>();
        mesh->material=std::move(material);
        mesh->pbrMetallic=mesh->material->metallicFactor;
        mesh->pbrRoughness=mesh->material->roughnessFactor;
        constexpr unsigned segments=16,rings=8;
        constexpr float pi=3.14159265358979323846f;
        for(unsigned ring=0;ring<=rings;++ring) {
            const float t=float(ring)/rings;
            const float r=topRadius+(bottomRadius-topRadius)*t+std::sin(pi*t)*bulge;
            // y=-length*t; outward normal includes the radius derivative.
            const float ny=(bottomRadius-topRadius+pi*std::cos(pi*t)*bulge)/length;
            for(unsigned i=0;i<=segments;++i) {
                const float a=2*pi*float(i)/segments,c=std::cos(a),s=std::sin(a);
                const float nl=std::sqrt(1.f+ny*ny);
                mesh->vertices.push_back({{r*c,-length*t,r*s},{1,1,1}});
                mesh->normals.push_back({c/nl,ny/nl,s/nl});
                mesh->texcoords0.push_back({float(i)/segments,t});
            }
        }
        for(unsigned ring=0;ring<rings;++ring) for(unsigned i=0;i<segments;++i) {
            const auto a=ring*(segments+1)+i,b=a+1,d=a+segments+1,c=d+1;
            mesh->indices.insert(mesh->indices.end(),{a,b,c,a,c,d});
        }
        const auto topCenter=static_cast<std::uint32_t>(mesh->vertices.size());
        mesh->vertices.push_back({{0,0,0},{1,1,1}});
        mesh->normals.push_back({0,1,0});mesh->texcoords0.push_back({.5f,.5f});
        const auto bottomCenter=static_cast<std::uint32_t>(mesh->vertices.size());
        mesh->vertices.push_back({{0,-length,0},{1,1,1}});
        mesh->normals.push_back({0,-1,0});mesh->texcoords0.push_back({.5f,.5f});
        // Independent cap rims prevent interpolation of curved side normals.
        const auto topRim=static_cast<std::uint32_t>(mesh->vertices.size());
        for(unsigned i=0;i<=segments;++i) {
            const auto v=mesh->vertices[i];
            mesh->vertices.push_back(v);
            mesh->normals.push_back({0,1,0});
            mesh->texcoords0.push_back({.5f+.5f*v.position[0]/topRadius,.5f+.5f*v.position[2]/topRadius});
        }
        const auto bottomRim=static_cast<std::uint32_t>(mesh->vertices.size());
        for(unsigned i=0;i<=segments;++i) {
            const auto v=mesh->vertices[rings*(segments+1)+i];
            mesh->vertices.push_back(v);
            mesh->normals.push_back({0,-1,0});
            mesh->texcoords0.push_back({.5f+.5f*v.position[0]/bottomRadius,.5f+.5f*v.position[2]/bottomRadius});
        }
        for(unsigned i=0;i<segments;++i) {
            mesh->indices.insert(mesh->indices.end(),{topCenter,topRim+i+1,topRim+i});
            mesh->indices.insert(mesh->indices.end(),{bottomCenter,bottomRim+i,bottomRim+i+1});
        }
        return mesh;
    }
    static std::shared_ptr<MeshData> BoxMesh(std::shared_ptr<const horizon::MaterialAssetV1> material) {
        auto mesh=std::make_shared<MeshData>(); mesh->material=std::move(material); mesh->pbrMetallic=mesh->material->metallicFactor; mesh->pbrRoughness=mesh->material->roughnessFactor;
        struct Face { math::Vec3 n; std::array<math::Vec3,4> p; };
        const float x=.5f,y=.5f,z=.5f;
        const std::array<Face,6> faces{{
            {{1,0,0},{{{x,-y,-z},{x,-y,z},{x,y,z},{x,y,-z}}}},
            {{-1,0,0},{{{-x,-y,z},{-x,-y,-z},{-x,y,-z},{-x,y,z}}}},
            {{0,1,0},{{{-x,y,-z},{x,y,-z},{x,y,z},{-x,y,z}}}},
            {{0,-1,0},{{{-x,-y,z},{x,-y,z},{x,-y,-z},{-x,-y,-z}}}},
            {{0,0,1},{{{-x,-y,z},{-x,y,z},{x,y,z},{x,-y,z}}}},
            {{0,0,-1},{{{x,-y,-z},{x,y,-z},{-x,y,-z},{-x,-y,-z}}}}
        }};
        const std::array<std::array<float,2>,4> faceUv{{{{0,0}},{{1,0}},{{1,1}},{{0,1}}}};
        for(const auto& face:faces) {
            const auto base=static_cast<std::uint32_t>(mesh->vertices.size());
            for(unsigned i=0;i<4;++i) {
                const auto& p=face.p[i];
                mesh->vertices.push_back({{p.x,p.y,p.z},{1,1,1}});
                mesh->normals.push_back({face.n.x,face.n.y,face.n.z});
                mesh->texcoords0.push_back(faceUv[i]);
            }
            mesh->indices.insert(mesh->indices.end(),{base,base+2,base+1,base,base+3,base+2});
        }
        return mesh;
    }
    static std::shared_ptr<MeshData> SphereMesh(std::shared_ptr<const horizon::MaterialAssetV1> material) {
        auto mesh=std::make_shared<MeshData>(); mesh->material=std::move(material); mesh->pbrMetallic=mesh->material->metallicFactor; mesh->pbrRoughness=mesh->material->roughnessFactor;
        constexpr unsigned seg=32,rings=20; constexpr float pi=3.14159265358979323846f;
        for(unsigned y=0;y<=rings;++y) for(unsigned x=0;x<=seg;++x) {
            const float theta=pi*float(y)/rings,phi=2*pi*float(x)/seg;
            const float ny=std::cos(theta),rad=std::sin(theta),nx=rad*std::cos(phi),nz=rad*std::sin(phi);
            mesh->vertices.push_back({{.5f*nx,.5f*ny,.5f*nz},{1,1,1}});
            mesh->normals.push_back({nx,ny,nz});
            mesh->texcoords0.push_back({float(x)/seg,float(y)/rings});
        }
        for(unsigned y=0;y<rings;++y) for(unsigned x=0;x<seg;++x) {
            const auto a=y*(seg+1)+x,b=a+seg+1;
            mesh->indices.insert(mesh->indices.end(),{a,a+1,b,a+1,b+1,b});
        }
        return mesh;
    }
    static math::Mat4 Transform(math::Vec3 p,math::Vec3 s,float yaw,float pitch) {
        const float cy=std::cos(yaw),sy=std::sin(yaw),cx=std::cos(pitch),sx=std::sin(pitch);
        auto m=math::Identity();
        m.at(0,0)=s.x*cy; m.at(0,2)=-s.x*sy;
        m.at(1,0)=s.y*sx*sy; m.at(1,1)=s.y*cx; m.at(1,2)=s.y*sx*cy;
        m.at(2,0)=s.z*cx*sy; m.at(2,1)=-s.z*sx; m.at(2,2)=s.z*cx*cy;
        m.at(3,0)=p.x; m.at(3,1)=p.y; m.at(3,2)=p.z;
        return m;
    }
    void UpdateParts(Scene& scene) {
        const float move=(std::clamp)(moveBlend_,0.0f,1.0f);
        const float sprint=(std::clamp)(sprintBlend_,0.0f,1.0f);
        const float air=grounded_?0.0f:1.0f;
        const float phase=walkPhase_;
        const float stride=(.34f+.17f*sprint)*move;
        const float leftLeg=-std::sin(phase)*stride;
        const float rightLeg=std::sin(phase)*stride;
        const float kneeAmount=(.20f+.42f*sprint)*move;
        const float leftKnee=(std::max)(0.0f,-std::sin(phase))*kneeAmount;
        const float rightKnee=(std::max)(0.0f,std::sin(phase))*kneeAmount;
        const float idleBreath=std::sin(animationTime_*2.15f)*(1.0f-move)*.012f;
        const float idleSway=std::sin(animationTime_*1.1f)*(1.0f-move)*.018f;
        const float torsoPitch=-.035f*move-.055f*sprint*move+idleSway*.25f;
        const float torsoBob=std::abs(std::sin(phase*2.0f))*.028f*move+
            idleBreath-.045f*landingPulse_;
        const float headPitch=torsoPitch*.30f+std::sin(animationTime_*1.35f)*.009f*(1.0f-move);
        float leftArm=-leftLeg*.78f+idleSway;
        float rightArm=-rightLeg*.78f-idleSway;
        float leftElbow=.12f+.20f*move+.18f*sprint*move;
        float rightElbow=.12f+.20f*move+.18f*sprint*move;
        float lThigh=torsoPitch+leftLeg,rThigh=torsoPitch+rightLeg;
        float lShin=lThigh-leftKnee,rShin=rThigh-rightKnee;
        if(air>0.5f) {
            leftArm=.86f;rightArm=.86f;
            leftElbow=.52f;rightElbow=.52f;
            lThigh=torsoPitch+.22f;rThigh=torsoPitch+.22f;
            lShin=lThigh-.62f;rShin=rThigh-.62f;
        } else {
            const float land=landingPulse_*.32f;
            lShin-=land;rShin-=land;
            leftElbow+=land*.25f;rightElbow+=land*.25f;
        }
        const float leftForearm=leftArm-leftElbow;
        const float rightForearm=rightArm-rightElbow;
        // position_ is the collision ground/air reference, not the pelvis.
        // Match the sole geometry to the terrain; do not move the gameplay root.
        math::Vec3 root=position_;
        root.y+=.20f; // neutral rig: .835-.425-.415-.195 = -.200 m
        if(grounded_) {
            float correction=-1e30f;
            for(const float side:{-1.f,1.f}) {
                const float thigh=side<0?lThigh:rThigh;
                const float shin=side<0?lShin:rShin;
                auto ankle=AddVec(root,RotateLocal({side*.15f,.835f+torsoBob*.25f,0},playerYaw_,torsoPitch*.2f));
                ankle=AddVec(ankle,RotateLocal({0,-.425f,0},playerYaw_,thigh));
                ankle=AddVec(ankle,RotateLocal({0,-.415f,0},playerYaw_,shin));
                // Nine points on the flat underside of the rounded sole.
                // Keep the most penetrating support point on the surface.
                for(const float x:{-.133f,0.f,.133f})for(const float z:{-.348f,-.13f,.088f}) {
                    const auto sole=AddVec(ankle,RotateLocal({x,-.195f,z},playerYaw_,shin));
                    correction=(std::max)(correction,GroundAt(sole.x,sole.z)-sole.y);
                }
            }
            // Avoid pulling the rig up a wall or onto a remote ledge.
            root.y+=(std::clamp)(correction,-.35f,.48f);
        }

        auto shoulderWorld=[&](float side) {
            return AddVec(root,RotateLocal({side*.32f,1.415f+torsoBob,0},playerYaw_,torsoPitch));
        };
        auto elbowWorld=[&](float side,float armPitch) {
            return AddVec(shoulderWorld(side),RotateLocal({0,-.355f,0},playerYaw_,armPitch));
        };
        auto wristWorld=[&](float side,float armPitch,float forearmPitch) {
            return AddVec(elbowWorld(side,armPitch),RotateLocal({0,-.315f,0},playerYaw_,forearmPitch));
        };
        auto hipWorld=[&](float side) {
            return AddVec(root,RotateLocal({side*.15f,.835f+torsoBob*.25f,0},playerYaw_,torsoPitch*.2f));
        };
        auto kneeWorld=[&](float side,float thighPitch) {
            return AddVec(hipWorld(side),RotateLocal({0,-.425f,0},playerYaw_,thighPitch));
        };
        auto ankleWorld=[&](float side,float thighPitch,float shinPitch) {
            return AddVec(kneeWorld(side,thighPitch),RotateLocal({0,-.415f,0},playerYaw_,shinPitch));
        };

        for(const auto& part:parts_) {
            math::Vec3 pivotWorld=root;
            float pitch=0;
            switch(part.animation) {
            case 1:
                pivotWorld=AddVec(root,RotateLocal(part.pivot,playerYaw_,torsoPitch));
                pitch=torsoPitch;
                break;
            case 2:
                pivotWorld=AddVec(root,RotateLocal(part.pivot,playerYaw_,torsoPitch));
                pivotWorld.y+=torsoBob;
                pitch=headPitch;
                break;
            case 3: case 4:
                pivotWorld=shoulderWorld(part.side);
                pitch=torsoPitch+(part.side<0?leftArm:rightArm);
                break;
            case 5: case 6: {
                const float arm=torsoPitch+(part.side<0?leftArm:rightArm);
                const float forearm=torsoPitch+(part.side<0?leftForearm:rightForearm);
                pivotWorld=elbowWorld(part.side,arm);
                pitch=forearm;
                break;
            }
            case 7: case 8: {
                const float arm=torsoPitch+(part.side<0?leftArm:rightArm);
                const float forearm=torsoPitch+(part.side<0?leftForearm:rightForearm);
                pivotWorld=wristWorld(part.side,arm,forearm);
                pitch=forearm;
                break;
            }
            case 9: case 10:
                pivotWorld=hipWorld(part.side);
                pitch=part.side<0?lThigh:rThigh;
                break;
            case 11: case 12: {
                const float thigh=part.side<0?lThigh:rThigh;
                pivotWorld=kneeWorld(part.side,thigh);
                pitch=part.side<0?lShin:rShin;
                break;
            }
            case 13: case 14: {
                const float thigh=part.side<0?lThigh:rThigh;
                const float shin=part.side<0?lShin:rShin;
                pivotWorld=ankleWorld(part.side,thigh,shin);
                pitch=shin-(air>.5f?.12f:0.0f);
                break;
            }
            default:
                pivotWorld=AddVec(root,RotateLocal(part.pivot,playerYaw_,0));
                break;
            }
            const auto offset=RotateLocal(part.offset,playerYaw_,pitch);
            const math::Vec3 world{pivotWorld.x+offset.x,
                                   pivotWorld.y+offset.y+torsoBob*(part.animation==1?1.0f:0.0f),
                                   pivotWorld.z+offset.z};
            scene.UpdateTransform(part.handle,Transform(world,part.scale,playerYaw_,pitch));
        }
    }
    float GroundAt(float x,float z) const {
        if(x>-7.7f&&x<7.7f&&z>-11.0f&&z<11.0f) return 32.76f;
        float y=32.76f;
        if(terrain_.Sample(x,z,y)) return y;
        cliffTerrain_.Sample(x,z,y);
        return y;
    }
    void AddObstacle(const Item& item,const MeshData& mesh) {
        const auto& path=item.path;
        if(path.find("tree")!=std::string::npos) {
            obstacles_.push_back({0,0,0,0,item.y,item.y+2.6f*item.scale,item.x,item.z,.23f*item.scale,true});
            return;
        }
        const bool candidate=path.find("rock")!=std::string::npos||path.find("crate")!=std::string::npos||
            path.find("cargo")!=std::string::npos||path.find("cabinet")!=std::string::npos||
            path.find("bench")!=std::string::npos||path.find("generator")!=std::string::npos||
            path.find("service")!=std::string::npos||path.find("duct")!=std::string::npos||
            path.find("pipe")!=std::string::npos||path.find("equipment")!=std::string::npos;
        if(!candidate||mesh.vertices.empty()) return;
        float minX=1e30f,maxX=-1e30f,minY=1e30f,maxY=-1e30f,minZ=1e30f,maxZ=-1e30f;
        for(const auto& v:mesh.vertices) {
            const float x=v.position[0]*item.scale+item.x,y=v.position[1]*item.scale+item.y,z=v.position[2]*item.scale+item.z;
            minX=(std::min)(minX,x);maxX=(std::max)(maxX,x);minY=(std::min)(minY,y);maxY=(std::max)(maxY,y);minZ=(std::min)(minZ,z);maxZ=(std::max)(maxZ,z);
        }
        if(maxX-minX>8||maxZ-minZ>8||maxY-minY>8) return;
        obstacles_.push_back({minX,maxX,minZ,maxZ,minY,maxY,0,0,0,false});
    }
    void ResolveObstacles(float& x,float& z,float y) const {
        constexpr float radius=.32f,height=1.82f;
        for(int pass=0;pass<2;++pass) for(const auto& o:obstacles_) {
            if(y+height<o.minY||y>o.maxY) continue;
            if(o.circle) {
                float dx=x-o.cx,dz=z-o.cz,d=std::sqrt(dx*dx+dz*dz),limit=radius+o.radius;
                if(d<limit) {
                    if(d<1e-5f) {dx=1;dz=0;d=1;}
                    x+=dx/d*(limit-d);z+=dz/d*(limit-d);
                }
            } else {
                const float qx=(std::clamp)(x,o.minX,o.maxX),qz=(std::clamp)(z,o.minZ,o.maxZ);
                float dx=x-qx,dz=z-qz,d=std::sqrt(dx*dx+dz*dz);
                if(d<radius) {
                    if(d<1e-5f) {
                        const float l=x-o.minX,r=o.maxX-x,b=z-o.minZ,t=o.maxZ-z;
                        const float nearest=(std::min)({l,r,b,t});
                        if(nearest==l)x=o.minX-radius-.01f;
                        else if(nearest==r)x=o.maxX+radius+.01f;
                        else if(nearest==b)z=o.minZ-radius-.01f;
                        else z=o.maxZ+radius+.01f;
                    } else {x+=dx/d*(radius-d);z+=dz/d*(radius-d);}
                }
            }
        }
    }

    TerrainSampler terrain_,cliffTerrain_;
    std::vector<Obstacle> obstacles_;
    std::vector<Part> parts_;
    std::vector<std::pair<EntityHandle,std::string>> editorAssetNames_;
    math::Vec3 spawn_{0,32.76f,13.5f},position_{0,32.76f,13.5f};
    float playerYaw_=0,verticalVelocity_=0,walkPhase_=0,animationTime_=0;
    float moveBlend_=0,sprintBlend_=0,landingPulse_=0;
    std::uint64_t clusterTriangles_=0;
    unsigned clusterEntities_=0;
    bool hasLights_=false,grounded_=true,jumpWasDown_=false,moving_=false;
};

} // namespace black
