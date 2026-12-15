// Bounded manifest-driven native capture; no editor or live scene service.
#include "renderer.h"
#include "black_horizon_gi_camera_demand.h"
#include "black_horizon_gi_world_field.h"
#include "scene.h"
#include "black_horizon_gi_scene.h"
#include "black_horizon_gi_probes.h"
#include "gltf_import.h"
#include "rhi_test_common.h"
#include <filesystem>
#include <chrono>
#include <iomanip>
#include <fstream>
#include <iostream>
#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>
#include <regex>
#include <sstream>
#include <string>
#include <vector>
using namespace black;
namespace fs=std::filesystem;
struct Item {std::string path;float x,y,z,s,normal;unsigned blackMesh=0;};
static bool valid(float v,float lo,float hi){return std::isfinite(v)&&v>=lo&&v<=hi;}
static bool inside(const fs::path& root,const fs::path& candidate){
    auto a=root.begin(),b=candidate.begin();
    for(;a!=root.end();++a,++b)if(b==candidate.end()||*a!=*b)return false;
    return b!=candidate.end();
}
int wmain(int argc,wchar_t**argv){
    if(argc<5||argc>10)return 2;
    const std::wstring spacing=argc>=9?argv[8]:L"standard";
    if(spacing!=L"standard"&&spacing!=L"standard4x"&&spacing!=L"wide"&&spacing!=L"wide2x"&&spacing!=L"wide4x"&&spacing!=L"precision1024")return 2;
    const std::wstring diagnostic=argc>=6?argv[5]:L"reference";
    const std::wstring resolution=argc>=7?argv[6]:L"720p";
    const std::wstring environment=argc>=8?argv[7]:L"off";
    if(environment!=L"off"&&environment!=L"skyfill"&&environment!=L"warmfill"&&environment!=L"filtered"&&environment!=L"forest"&&environment!=L"forestsoft"&&environment!=L"forestview"&&environment!=L"forestplane"&&environment!=L"foresthemi"&&environment!=L"cinematic"&&environment!=L"reflective"&&environment!=L"physicalsky"&&environment!=L"physicalreflection"&&environment!=L"physicalfast")return 2;
    if(resolution!=L"360p"&&resolution!=L"720p"&&resolution!=L"1080p"&&resolution!=L"2160p")return 2;
    if(diagnostic!=L"reference"&&diagnostic!=L"bias5"&&diagnostic!=L"bias20"&&diagnostic!=L"bypass"&&diagnostic!=L"ranges"&&diagnostic!=L"envelope"&&diagnostic!=L"endpoint"&&diagnostic!=L"prepared")return 2;
    try{
    auto root=fs::canonical(argv[1]);auto manifest=fs::canonical(argv[2]);auto out=fs::path(argv[3]);
    if(!inside(root,manifest)||fs::file_size(manifest)>65536||fs::exists(out))return 2;
    auto backend=std::wstring(argv[4]);if(backend!=L"vulkan"&&backend!=L"d3d12")return 2;
    std::ifstream in(manifest);std::string magic,weather;unsigned count=0;
    math::Vec3 eye{},target{};float fov,nearPlane,azimuth,elevation,lux;
    if(!(in>>magic>>count)||(magic!="HORIZON_SCENE_V1"&&magic!="HORIZON_SCENE_V2"&&magic!="HORIZON_SCENE_V3")||count<1||count>256)return 2;
    const bool highDensity=magic!="HORIZON_SCENE_V1";
    const bool authoredLights=magic=="HORIZON_SCENE_V3";
    const std::uint64_t triangleBudget=highDensity?3000000u:1000000u;
    if(!(in>>eye.x>>eye.y>>eye.z>>target.x>>target.y>>target.z>>fov>>nearPlane>>azimuth>>elevation>>lux>>weather))return 2;
    for(float v:{eye.x,eye.y,eye.z,target.x,target.y,target.z})if(!valid(v,-10000,10000))return 2;
    if(!valid(fov,30,100)||!valid(nearPlane,.1f,10)||!valid(azimuth,-360,360)||!valid(elevation,2,85)||!valid(lux,1,150)||
       (weather!="clear"&&weather!="mist"&&weather!="clouds"&&weather!="overcast"))return 2;
    if(std::hypot(eye.x-target.x,eye.z-target.z)<.1f)return 2;
    std::vector<Item> items(count);
    const std::regex safe("[A-Za-z0-9_-]+(/[A-Za-z0-9_-]+)+\\.glb");
    for(auto& i:items){
        if(!(in>>i.path>>i.x>>i.y>>i.z>>i.s>>i.normal)||i.path.size()>240||!std::regex_match(i.path,safe)||
            !valid(i.x,-10000,10000)||!valid(i.y,-10000,10000)||!valid(i.z,-10000,10000)||!valid(i.s,.01f,100)||!valid(i.normal,0,2))return 2;
        if(highDensity&&(!(in>>i.blackMesh)||i.blackMesh>1))return 2;
    }
    std::vector<horizon::LocalLightV1> localLights;
    if(authoredLights){
        unsigned n=0;if(!(in>>n)||n>64)return 2;
        localLights.resize(n);
        for(auto& l:localLights){
            if(!(in>>l.position[0]>>l.position[1]>>l.position[2]>>l.color[0]>>l.color[1]>>l.color[2]>>l.intensityCandela>>l.radius))return 2;
            for(float v:l.position)if(!valid(v,-10000,10000))return 2;
            for(float v:l.color)if(!valid(v,0,1))return 2;
            if(!valid(l.intensityCandela,0,10000)||!valid(l.radius,.1f,100)||!horizon::Validate(l))return 2;
        }
    }
    std::string extra;if(in>>extra)return 2;
    struct Pose {math::Vec3 eye,target;};
    std::vector<Pose> poses{{eye,target}};
    // Optional bounded offline sequence: one renderer/scene, no process
    // restart between poses. All input is validated before GPU creation.
    const bool live=argc==10&&std::wstring(argv[9])==L"--live-v1";
    if(argc==10&&!live){
        const auto path=fs::canonical(argv[9]);
        if(!inside(root,path)||!fs::is_regular_file(path)||fs::file_size(path)>65536)return 2;
        std::ifstream camera(path);std::string tag;unsigned frames=0;
        char benchLimitFlag[8]{};
        const bool extendedBenchmark=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_BENCH",benchLimitFlag,sizeof(benchLimitFlag))==1&&benchLimitFlag[0]=='1';
        if(!(camera>>tag>>frames)||tag!="HORIZON_CAMERA_V1"||frames<2||frames>(extendedBenchmark?320u:240u))return 2;
        poses.resize(frames);
        for(auto& p:poses){
            if(!(camera>>p.eye.x>>p.eye.y>>p.eye.z>>p.target.x>>p.target.y>>p.target.z))return 2;
            for(float v:{p.eye.x,p.eye.y,p.eye.z,p.target.x,p.target.y,p.target.z})if(!valid(v,-10000,10000))return 2;
            if(std::hypot(p.eye.x-p.target.x,p.eye.z-p.target.z)<.1f)return 2;
        }
        if(camera>>extra)return 2;
    }
    std::vector<EntityHandle> handles;handles.reserve(count);
    Scene scene;std::map<std::pair<std::string,float>,std::shared_ptr<MeshData>> cache;
    char glassFlag[8]{};
    const bool glass=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_THIN_GLASS",glassFlag,sizeof(glassFlag))==1&&glassFlag[0]=='1';
    char detailFlag[8]{};
    const bool detail=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_PACKED_DETAIL",detailFlag,sizeof(detailFlag))==1&&detailFlag[0]=='1';
    char microFlag[8]{};
    const bool micro=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_PACKED_NORMAL",microFlag,sizeof(microFlag))==1&&microFlag[0]=='1';
    char portableFlag[8]{};
    const bool portable=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_PORTABLE_FILTER",portableFlag,sizeof(portableFlag))==1&&portableFlag[0]=='1';
    char adaptiveFlag[8]{};
    const bool adaptive=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_ADAPTIVE_FILTER",adaptiveFlag,sizeof(adaptiveFlag))==1&&adaptiveFlag[0]=='1';
    if((micro&&!detail)||(portable&&!micro)||(adaptive&&!portable))return 2;
    std::uint64_t triangles=0,clusterTriangles=0;unsigned clusterEntities=0;
    for(const auto& i:items){
        auto key=std::make_pair(i.path,i.normal);
        auto& mesh=cache[key];
        if(!mesh){
            const auto path=fs::canonical(root/i.path);
            if(!inside(root,path)||!fs::is_regular_file(path)||fs::file_size(path)>64*1024*1024)return 2;
            mesh=std::make_shared<MeshData>();std::string error;
            auto imported=ImportGlbMeshV1(path.wstring(),*mesh,error);
            if(!imported||!mesh->material||mesh->normals.size()!=mesh->vertices.size()||mesh->texcoords0.size()!=mesh->vertices.size()||(mesh->material->normalMap.width&&mesh->tangents.size()!=mesh->vertices.size())||!ValidateMeshAttributeStreams(*mesh)){std::cerr<<"import "<<i.path<<": "<<error<<" (required PBR attributes)";return 1;}
            auto m=std::make_shared<horizon::MaterialAssetV1>(*mesh->material);
            if(m->alphaMode!=horizon::AlphaModeV1::Opaque){
                if(!glass||weather!="clear"||(environment!=L"physicalfast"&&environment!=L"physicalreflection")||m->alphaMode!=horizon::AlphaModeV1::Blend)return 2;
                m->nativeThinGlassV1=true;
                if(!horizon::ValidateMaterialAssetV1(*m))return 2;
            }
            if(!m->baseColor.width)m->baseColor={1,1,horizon::ColorEncodingV1::SRGB,{255,255,255,255}};
            if(detail&&(i.path=="textured/v56_packed_detail/valley.glb"||i.path=="textured/v57_packed_normal/valley.glb")){
                m->nativePackedTerrainDetailV1=true;
                m->nativePackedTerrainNormalV1=micro&&i.path=="textured/v57_packed_normal/valley.glb";
                m->nativePackedTerrainPortableFilterV1=portable&&m->nativePackedTerrainNormalV1;
                m->nativePackedTerrainAdaptiveFilterV1=adaptive&&m->nativePackedTerrainPortableFilterV1;
                if(!horizon::ValidateMaterialAssetV1(*m))return 2;
            }
            m->normalScale*=i.normal;mesh->material=m;
        }
        triangles+=mesh->indices.size()/3;if(triangles>triangleBudget)return 2;
        MeshInstance instance{mesh};instance.world=math::Identity();
        instance.world.at(0,0)=instance.world.at(1,1)=instance.world.at(2,2)=i.s;
        instance.world.at(3,0)=i.x;instance.world.at(3,1)=i.y;instance.world.at(3,2)=i.z;
        const auto handle=scene.Add(instance);if(!handle)return 1;
        handles.push_back(handle);
        if(i.blackMesh){
            if(mesh->material->nativeThinGlassV1)return 2;
            if(!scene.SetBlackMeshLodEnabled(handle,true))return 1;
            clusterTriangles+=mesh->indices.size()/3;++clusterEntities;
        }
    }
    auto atm=scene.AtmosphereV1();atm.enabled=true;
    auto light=scene.LightingV1();light.sun.enabled=true;constexpr float rad=.01745329252f;
    if(!horizon::SunDirectionToLightFromAnglesV1(azimuth*rad,elevation*rad,light.sun.directional.directionToLight))return 2;
    light.sun.directional.illuminanceLux=lux;light.sun.directional.color=elevation<20?horizon::Float3{1,.72f,.45f}:horizon::Float3{1,.96f,.91f};
    if(!scene.SetAtmosphereV1(atm)||!scene.SetLightingV1(light)||!scene.SetLocalLightsV1(localLights))return 1;
    char giExport[8]{};
    if(GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_GI_EXPORT",giExport,sizeof(giExport))==1&&giExport[0]=='1'){
        // Explicit Project Horizon interior diagnostic region, with margin.
        horizon::GiSceneExtractDescV1 region;region.lo={-2,30,-6};region.hi={13,39,8};
        horizon::GiSceneExtractV1 extracted;
        if(!horizon::ExtractGiSceneV1(scene,region,extracted)){std::cerr<<"GI extraction failed (budget or unsupported geometry)";return 1;}
        const auto& stats=extracted.stats;
        std::cout<<"GI_SCENE source="<<stats.sourceTriangles<<" retained="<<stats.retained<<" outside="<<stats.outside
            <<" transparent="<<stats.transparent<<" degenerate="<<stats.degenerate<<" entities="<<stats.retainedEntities<<"/"<<stats.entities
            <<" lights="<<extracted.lights.size()<<" spots_omitted="<<stats.spotLightsOmitted<<"\n";
        horizon::GiBvhV1 bvh;
        std::vector<std::uint32_t> geometry,transport,receivers;
        if(!bvh.Build(extracted.triangles)||!bvh.PackGpuTraceV1(geometry)){std::cerr<<"GI BVH pack failed";return 1;}
        horizon::GiProbeGridDescV1 grid;grid.origin={2,33.1,-2};grid.spacing={3,2.5,3};grid.dimensions={3,2,3};
        grid.rayBias=.002;grid.samplesPerLobe=64;
        horizon::GiGpuTransportDescV1 td;td.samples=grid.samplesPerLobe;
        constexpr horizon::GiVec3V1 axes[]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
        std::vector<horizon::GiReferenceDescV1> lobes;
        for(unsigned z=0;z<3;++z)for(unsigned y=0;y<2;++y)for(unsigned x=0;x<3;++x)for(auto n:axes){
            horizon::GiReferenceDescV1 q;q.position={2.+3*x,33.1+2.5*y,-2.+3*z};
            q.normal=n;q.samples=td.samples;q.rayBias=grid.rayBias;q.maxDistance=10;lobes.push_back(q);
        }
        std::vector<horizon::GiGpuProbeReceiverV1> queries;
        for(unsigned z=0;z<64;++z)for(unsigned x=0;x<64;++x){
            horizon::GiGpuProbeReceiverV1 q;q.query.position={2.+6*(x+.5)/64,33.2,-2.+6*(z+.5)/64};queries.push_back(q);
        }
        if(!horizon::PackGiGpuTransportV1(bvh,extracted.lights,lobes,td,transport)||
            !horizon::PackGiGpuProbeReceiversV1(grid,queries,65536,65536,receivers))return 1;
        std::ofstream file(out,std::ios::binary);
        const std::uint32_t header[]={0x47495331u,std::uint32_t(geometry.size()),std::uint32_t(transport.size()),std::uint32_t(receivers.size())};
        file.write(reinterpret_cast<const char*>(header),sizeof(header));
        for(const auto* v:{&geometry,&transport,&receivers})file.write(reinterpret_cast<const char*>(v->data()),v->size()*4);
        std::cout<<"GI_PACK nodes="<<bvh.NodeCount()<<" lobes="<<lobes.size()<<" receivers="<<queries.size()<<" bytes="<<(sizeof(header)+4*(geometry.size()+transport.size()+receivers.size()))<<"\n";
        return file?0:1;
    }
    if(weather!="clear"){
        horizon::WeatherEnvironmentV1 env;
        horizon::FogLayerV1 fog;fog.id="valley";fog.enabled=true;fog.modelId="fog.height.exp";
        fog.parameters={.006f,.018f,0,0,2500};env.fogLayers.push_back(fog);
        if(weather=="clouds"||weather=="overcast"){
            horizon::CloudLayerV1 cloud;cloud.id="sky_cloud";cloud.enabled=true;
            cloud.densityId=std::string(horizon::kCloudPlanetaryV1);cloud.lightingId=std::string(horizon::kCloudBroadLightV1);
            float R=atm.settings.planetRadiusMeters;
            cloud.densityParameters=weather=="overcast"?std::vector<float>{R,900,3000,.78f,6500,.85f,.002f}:std::vector<float>{R,1500,4500,.35f,12000,.85f,.0005f};
            cloud.lightingParameters={.95f,.35f,.4f};cloud.placement.originMeters={0,-R,0};env.cloudLayers.push_back(cloud);
        }
        if(!scene.SetWeatherV1(env,horizon::MakeBuiltinWeatherRegistryV1()))return 1;
    }
    const unsigned w=resolution==L"2160p"?3840:resolution==L"1080p"?1920:resolution==L"360p"?640:1280,h=resolution==L"2160p"?2160:resolution==L"1080p"?1080:resolution==L"360p"?360:720;
    _putenv_s("BLACK_ENGINE_D3D12_OFFLINE_SHADERS","1");
    auto hwnd=rhi_test::CreateHiddenWindow(L"Project Horizon manifest capture");if(!hwnd)return 1;
    struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
    char benchFlag[8]{};
    const bool benchmark=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_BENCH",benchFlag,sizeof(benchFlag))==1&&benchFlag[0]=='1';
    char hdrFlag[8]{};
    const bool exportHdr=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_HDR",hdrFlag,sizeof(hdrFlag))==1&&hdrFlag[0]=='1';
    auto hdrPath=out;hdrPath+=L".hdr";
    if(exportHdr&&(benchmark||fs::exists(hdrPath)))return 2;
    char editFlag[8]{};
    const bool editSun=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_SUN_EDIT",editFlag,sizeof(editFlag))==1&&editFlag[0]=='1';
    if(editSun&&(benchmark||poses.size()!=5||(environment!=L"physicalreflection"&&environment!=L"physicalfast")))return 2;
    char dynamicFlag[12]{};
    const auto dynamicLen=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_POINT_SHADOW_EDIT",dynamicFlag,sizeof(dynamicFlag));
    unsigned dynamicCaster=UINT32_MAX;
    if(dynamicLen){
        if(dynamicLen>=sizeof(dynamicFlag)||live||editSun||(!benchmark&&poses.size()!=7)||localLights.empty())return 2;
        const std::string value(dynamicFlag);
        if(value.find_first_not_of("0123456789")!=std::string::npos)return 2;
        dynamicCaster=std::stoul(value);if(dynamicCaster>=handles.size())return 2;
    }
    if(benchmark&&poses.size()<24)return 2;
    if(live&&(benchmark||editSun||exportHdr))return 2;
    if(live&&(!inside(root,fs::canonical(out.parent_path()))||out.filename()!=L"live"))return 2;
    if(benchmark)_putenv_s("BLACK_ENGINE_GPU_SHADOW_TIMING","1");
    Renderer r;r.SetGpuHint("nvidia");r.SetVsync(false);r.SetVerificationReadbackEnabled(!benchmark);
    RendererOptionsV1 options{RendererProfileV1::NativeHorizonV1,!benchmark,!benchmark};
    if(diagnostic==L"bias5")options.nativeShadowReceiverBiasV1=.0005f;
    if(diagnostic==L"bias20")options.nativeShadowReceiverBiasV1=.002f;
    // Independent receiver control: preserve the selected caster culling mode.
    char receiverBypassFlag[8]{};
    options.nativeShadowReceiverBypassV1=diagnostic==L"bypass"||
        (GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_RECEIVER_BYPASS",receiverBypassFlag,sizeof(receiverBypassFlag))==1&&receiverBypassFlag[0]=='1');
    options.nativeOrdinaryShadowRangesV1=diagnostic==L"ranges"||diagnostic==L"envelope"||diagnostic==L"endpoint"||diagnostic==L"prepared";
    options.nativeOrdinaryShadowEnvelopeV1=diagnostic==L"envelope"||diagnostic==L"endpoint"||diagnostic==L"prepared";
    options.nativeOrdinaryShadowEndpointV1=diagnostic==L"endpoint"||diagnostic==L"prepared";
    options.nativeOrdinaryShadowPreparedV1=diagnostic==L"prepared";
    options.nativeShadowClipmapExponentStepV1=(spacing==L"standard"||spacing==L"standard4x")?1:2;
    options.nativeShadowPageTexelsV1=spacing==L"precision1024"?1024:(spacing==L"wide4x"||spacing==L"standard4x")?512:spacing==L"wide2x"?256:128;
    if(environment==L"skyfill"||environment==L"filtered")options.nativeDiffuseEnvironmentV1={.42f,.57f,.82f};
    if(environment==L"forest"||environment==L"forestsoft"||environment==L"forestview"||environment==L"forestplane"||environment==L"foresthemi")options.nativeDiffuseEnvironmentV1={.95f,1.08f,1.20f};
    options.nativeOpaqueMaterialMipFilteringV1=environment==L"filtered"||environment==L"forest"||environment==L"forestsoft"||environment==L"forestview"||environment==L"forestplane"||environment==L"foresthemi"||environment==L"cinematic"||environment==L"reflective"||environment==L"physicalsky"||environment==L"physicalreflection"||environment==L"physicalfast";
    if(environment==L"physicalfast"){
        // Match the playable Project Horizon profile; previous fast captures
        // omitted its atmosphere, perspective view vector and tent receiver.
        options.nativePerspectiveMaterialViewV1=true;
        options.nativeShadowTentFilterV1=true;
        options.nativeAtmosphereDiffuseV1=true;
        options.nativeAtmosphereReflectionV1=true;
        options.nativeAtmosphereCachedLutV1=true;
    }
    char pointFlag[12]{};const auto pointLen=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_POINT_SHADOW",pointFlag,sizeof(pointFlag));
    if(dynamicCaster!=UINT32_MAX&&!pointLen)return 2;
    if(pointLen){if(pointLen>=sizeof(pointFlag))return 2;const std::string val(pointFlag);if(val.find_first_not_of("0123456789")!=std::string::npos||val.size()>4)return 2;options.nativePointShadowLightIndexV1=std::stoul(val);}
    bool giRuntime=false,giHalfControl=false,giRapid=false,giMoving=false,giMotion=false,giGeometry=false,giGeometryMotion=false,giCombined=false,giTwoBounce=false,giAtlas=false,giPaging=false,giDiskPaging=false,giAutoPaging=false,giPageControl=false;
    std::vector<horizon::GiPageChartBoundsV1> giPageBounds;
    std::vector<horizon::GiRegionPageFileV1> giPageFiles;
    horizon::GiRegionPageReaderV1 giPageReader;
    char worldFlag[8]{};
    const auto worldLen=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_GI_WORLD",worldFlag,sizeof(worldFlag));
    const bool worldLiveMode=worldLen==1&&(worldFlag[0]=='3'||worldFlag[0]=='4'||worldFlag[0]=='5');
    if(worldLen){
        if(worldLen!=1||(worldFlag[0]!='1'&&worldFlag[0]!='2'&&worldFlag[0]!='3'&&worldFlag[0]!='4'&&worldFlag[0]!='5')||
           !pointLen||dynamicCaster!=UINT32_MAX||diagnostic!=L"prepared"||editSun||
           (worldLiveMode&&(benchmark||poses.size()<30||localLights.size()<14)))return 2;
        const auto relativeManifest=fs::relative(manifest,root);
        const bool furnitureQuality=relativeManifest==fs::path("scenes/v58_furniture_quality/scene.txt");
        const bool cableQuality=relativeManifest==fs::path("scenes/v59_cable_quality/scene.txt")||relativeManifest==fs::path("scenes/v60_reflection_lab/scene.txt");
        const bool operationsRepaired=relativeManifest==fs::path("scenes/v63_operations_repaired/scene.txt");
        const bool operationsDetail=operationsRepaired||relativeManifest==fs::path("scenes/v62_operations_detail/scene.txt");
        const bool operations=operationsDetail||relativeManifest==fs::path("scenes/v61_operations/scene.txt");
        // Updated scene geometry requires its own field. Static Vulkan only.
        if((furnitureQuality||cableQuality||operations)&&(worldLiveMode||backend!=L"vulkan"))return 2;
        const auto fieldFolder=operationsRepaired?"analysis/gi_quality_v31_operations_repaired":operationsDetail?"analysis/gi_quality_v30_operations_detail":operations?"analysis/gi_quality_v29_operations":cableQuality?"analysis/gi_quality_v17_cables":furnitureQuality?"analysis/gi_quality_v16_furniture":"analysis/v99_gi_world_v9";
        if(cableQuality)std::cout<<"GI_WORLD_CABLE_QUALITY_FIELD\n";
        char reflectionFlag[8]{};
        const bool localReflection=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_LOCAL_REFLECTION",reflectionFlag,sizeof(reflectionFlag))==1&&reflectionFlag[0]=='1';
        if(localReflection&&(!(cableQuality||operations)||worldLiveMode||backend!=L"vulkan"||worldFlag[0]!='2'))return 2;
        char candidateFlag[8]{};
        const auto candidateLen=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_GI_CANDIDATES",candidateFlag,sizeof(candidateFlag));
        if(candidateLen&&(candidateLen!=1||candidateFlag[0]<'0'||candidateFlag[0]>'4'))return 2;
        const bool extendedCandidates=candidateLen==1&&candidateFlag[0]=='2';
        const bool candidates=candidateLen==1&&candidateFlag[0]!='0';
        const bool tightCandidates=candidateLen==1&&candidateFlag[0]=='3';
        const bool certifiedCandidates=candidateLen==1&&candidateFlag[0]=='4';
        if(candidates&&(!(cableQuality||operations)||worldLiveMode||backend!=L"vulkan"||worldFlag[0]!='2'))return 2;
        if(operations&&((candidates&&!tightCandidates)||(localReflection&&!tightCandidates)||worldFlag[0]!='2'))return 2;
        if(operations)std::cout<<"GI_WORLD_OPERATIONS_FIELD\n";
        const auto path=operations?(root/fieldFolder/(tightCandidates?(localReflection?"tight_reflections.field":"tight.field"):"vulkan.field")):certifiedCandidates?(localReflection?root/"analysis/gi_quality_v28_certified_combined/vulkan.field":root/"analysis/gi_quality_v28_certified/vulkan.field"):tightCandidates?(localReflection?root/"analysis/gi_quality_v28_tight_combined/vulkan.field":root/"analysis/gi_quality_v27_tight/vulkan.field"):extendedCandidates?(localReflection?root/"analysis/gi_quality_v27_extended_combined/vulkan.field":root/"analysis/gi_quality_v26_extended/vulkan.field"):candidates?(localReflection?root/"analysis/gi_quality_v25_combined/vulkan.field":root/"analysis/gi_quality_v25_leaf_candidates/vulkan.field"):localReflection?root/"analysis/gi_quality_v19_reflections/vulkan.field":root/fieldFolder/(backend==L"vulkan"?"vulkan.field":"d3d12.field");
        if(furnitureQuality)std::cout<<"GI_WORLD_FURNITURE_QUALITY_FIELD\n";
        const auto size=fs::file_size(path);
        if(!size||size%4||size>84ull*1024*1024)return 2;
        options.nativeGiWorldFieldV1.resize(size_t(size/4));
        std::ifstream f(path,std::ios::binary);
        auto& field=options.nativeGiWorldFieldV1;
        if(!f.read(reinterpret_cast<char*>(field.data()),size)||!horizon::ValidateGiWorldFieldV1(field))return 2;
        // Diagnostic only: compare smaller bounded traversal budgets with the
        // validated maximum. Never bypass the world field ABI budget limit.
        char giBudget[8]{};
        const auto giBudgetLen=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_GI_BUDGET",giBudget,sizeof(giBudget));
        if(candidates){if(field[0]!=(localReflection?horizon::kGiWorldMagicV6:horizon::kGiWorldMagicV5)||giBudgetLen)return 2;std::cout<<"GI_WORLD_CANDIDATE_FIELD\n";if(extendedCandidates)std::cout<<"GI_WORLD_EXTENDED_CANDIDATE_FIELD\n";if(tightCandidates)std::cout<<"GI_WORLD_TIGHT_CANDIDATE_FIELD\n";if(certifiedCandidates)std::cout<<"GI_WORLD_CERTIFIED_CANDIDATE_FIELD\n";}
        if(giBudgetLen){
            if(giBudgetLen>=sizeof(giBudget)||worldLiveMode)return 2;
            char* end=nullptr;const auto budget=std::strtoul(giBudget,&end,10);
            if(end==giBudget||*end||budget<1||budget>8192)return 2;
            field[6]=static_cast<unsigned>(budget);field[7]=static_cast<unsigned>(budget);
            if(!horizon::ValidateGiWorldFieldV1(field))return 2;
            std::cout<<"GI_WORLD_DIAGNOSTIC_BUDGET "<<budget<<"\n";
        }
        char fastUnknown[8]{};
        if(GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_GI_WORLD_FAST_UNKNOWN",fastUnknown,sizeof(fastUnknown))==1&&fastUnknown[0]=='1'){
            if(localReflection||candidates)return 2;
            field[0]=horizon::kGiWorldMagicV3;
        }
        if(localReflection){
            if(field[0]!=(candidates?horizon::kGiWorldMagicV6:horizon::kGiWorldMagicV4))return 2;
            std::cout<<"GI_WORLD_LOCAL_REFLECTION_FIELD\n";
        }
        if(worldFlag[0]=='1')std::fill(field.begin()+field[4]+96*field[5],field.end(),0u);
        if(worldLiveMode){
            const auto snapshotPath=root/"analysis/v90_gi_coherent/combined.gip";
            const auto snapshotBytes=fs::file_size(snapshotPath);
            if(!snapshotBytes||snapshotBytes%4||snapshotBytes>128ull*1024*1024)return 2;
            options.nativeGiLiveSnapshotV1.resize(std::size_t(snapshotBytes/4));
            std::ifstream snapshot(snapshotPath,std::ios::binary);
            if(!snapshot.read(reinterpret_cast<char*>(options.nativeGiLiveSnapshotV1.data()),snapshotBytes)||
               !horizon::GiWorldMatchesSnapshotV1(field,options.nativeGiLiveSnapshotV1))return 2;
            const auto tablePath=root/"analysis/v87_gi_furniture"/(backend==L"vulkan"?"vulkan.charts":"d3d12.charts");
            const auto tableBytes=fs::file_size(tablePath);
            if(!tableBytes||tableBytes%4||tableBytes>4ull*(1+16*12+4*262144))return 2;
            options.nativeGiSurfaceTableV1.resize(std::size_t(tableBytes/4));
            std::ifstream table(tablePath,std::ios::binary);
            if(!table.read(reinterpret_cast<char*>(options.nativeGiSurfaceTableV1.data()),tableBytes)||
               !horizon::ValidateGiSurfaceTableV1(options.nativeGiSurfaceTableV1,5))return 2;
            options.nativeGiLiveOptimizedV1=true;
            options.nativeGiLiveMovingLightsV1=true;
            options.nativeGiLiveTwoBounceV1=true;
            options.nativeGiLiveDynamicGeometryV1=worldFlag[0]=='5';
        }
    }
    char giRoom[8]{};
    const auto giRoomLen=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_GI_ROOM",giRoom,sizeof(giRoom));
    if(giRoomLen&&worldLen)return 2;
    if(giRoomLen){
        if(giRoomLen!=1||(giRoom[0]!='1'&&giRoom[0]!='2'&&giRoom[0]!='3'&&giRoom[0]!='4'&&giRoom[0]!='5'&&giRoom[0]!='6'&&giRoom[0]!='7'&&giRoom[0]!='8'&&giRoom[0]!='9'&&giRoom[0]!='A'&&giRoom[0]!='B'&&giRoom[0]!='C'&&giRoom[0]!='D'&&giRoom[0]!='E'&&giRoom[0]!='F'&&giRoom[0]!='G'&&giRoom[0]!='H'&&giRoom[0]!='I'&&giRoom[0]!='J'&&giRoom[0]!='K'&&giRoom[0]!='L'&&giRoom[0]!='M'&&giRoom[0]!='N'&&giRoom[0]!='O'&&giRoom[0]!='P'&&giRoom[0]!='Q'&&giRoom[0]!='R'&&giRoom[0]!='S'&&giRoom[0]!='T'&&giRoom[0]!='U'&&giRoom[0]!='V'&&giRoom[0]!='W'&&giRoom[0]!='X'&&giRoom[0]!='Y'&&giRoom[0]!='Z'&&giRoom[0]!='a'&&giRoom[0]!='b'&&giRoom[0]!='c'&&giRoom[0]!='d'&&giRoom[0]!='e'&&giRoom[0]!='f')||!pointLen||dynamicCaster!=UINT32_MAX||(benchmark&&giRoom[0]!='4'&&giRoom[0]!='5'&&giRoom[0]!='6'&&giRoom[0]!='7'&&giRoom[0]!='8'&&giRoom[0]!='9'&&giRoom[0]!='A'&&giRoom[0]!='B'&&giRoom[0]!='C'&&giRoom[0]!='D'&&giRoom[0]!='E'&&giRoom[0]!='F'&&giRoom[0]!='G'&&giRoom[0]!='H'&&giRoom[0]!='I'&&giRoom[0]!='J'&&giRoom[0]!='K'&&giRoom[0]!='L'&&giRoom[0]!='M'&&giRoom[0]!='N'&&giRoom[0]!='O'&&giRoom[0]!='P'&&giRoom[0]!='Q'&&giRoom[0]!='R'&&giRoom[0]!='S'&&giRoom[0]!='T'&&giRoom[0]!='U'&&giRoom[0]!='V'&&giRoom[0]!='W'&&giRoom[0]!='X'&&giRoom[0]!='Y'&&giRoom[0]!='Z'&&giRoom[0]!='a'&&giRoom[0]!='b'&&giRoom[0]!='c'&&giRoom[0]!='d'&&giRoom[0]!='e'&&giRoom[0]!='f')||diagnostic!=L"prepared")return 2;
        giCombined=giRoom[0]=='K'||giRoom[0]=='L'||giRoom[0]=='W'||giRoom[0]=='X';giGeometry=giRoom[0]=='H'||giRoom[0]=='I'||giRoom[0]=='J'||giCombined||giRoom[0]=='M'||giRoom[0]=='N'||giRoom[0]=='O'||giRoom[0]=='P'||giRoom[0]=='Q'||giRoom[0]=='R'||giRoom[0]=='S'||giRoom[0]=='T'||giRoom[0]=='e'||giRoom[0]=='f';giGeometryMotion=giRoom[0]=='J'||giRoom[0]=='K'||giRoom[0]=='N'||giRoom[0]=='P'||giRoom[0]=='R'||giRoom[0]=='T'||giRoom[0]=='X'||giRoom[0]=='f';
        giAutoPaging=giRoom[0]=='c';giPageControl=giRoom[0]=='d';giDiskPaging=giRoom[0]=='b'||giAutoPaging;giPaging=giRoom[0]=='a'||giDiskPaging||giPageControl;giAtlas=giRoom[0]=='Y'||giRoom[0]=='Z'||giPaging;giTwoBounce=giRoom[0]=='U'||giRoom[0]=='V'||giRoom[0]=='W'||giRoom[0]=='X';giMoving=giRoom[0]=='E'||giRoom[0]=='F'||giRoom[0]=='G'||giGeometry||giTwoBounce||giAtlas;giMotion=giRoom[0]=='G'||giRoom[0]=='K'||giRoom[0]=='V'||giRoom[0]=='X'||giRoom[0]=='Z';
        const bool furniture=giRoom[0]!='1';
        giRapid=giRoom[0]=='7'||giRoom[0]=='9'||giRoom[0]=='B'||giRoom[0]=='D';giRuntime=giRoom[0]=='4'||giRoom[0]=='6'||giRoom[0]=='8'||giRoom[0]=='A'||giRoom[0]=='C'||giRapid||giMoving;giHalfControl=giRoom[0]=='5';
        options.nativeGiLiveOptimizedV1=giRoom[0]=='6'||giRoom[0]=='8'||giRoom[0]=='A'||giRoom[0]=='C'||giRapid||giRoom[0]=='E'||giRoom[0]=='G'||giRoom[0]=='H'||giRoom[0]=='J'||giRoom[0]=='K'||giRoom[0]=='M'||giRoom[0]=='N'||giRoom[0]=='O'||giRoom[0]=='P'||giRoom[0]=='Q'||giRoom[0]=='R'||giRoom[0]=='S'||giRoom[0]=='T'||giTwoBounce||giRoom[0]=='e'||giRoom[0]=='f';
        options.nativeGiLiveCachedGeometryV1=giRoom[0]=='M'||giRoom[0]=='N'||giRoom[0]=='O'||giRoom[0]=='P'||giRoom[0]=='Q'||giRoom[0]=='R'||giRoom[0]=='S'||giRoom[0]=='T'||giRoom[0]=='W'||giRoom[0]=='X'||giRoom[0]=='e'||giRoom[0]=='f';
        options.nativeGiLiveAsyncGeometryV1=giRoom[0]=='O'||giRoom[0]=='P'||giRoom[0]=='Q'||giRoom[0]=='R'||giRoom[0]=='S'||giRoom[0]=='T'||giRoom[0]=='W'||giRoom[0]=='X'||giRoom[0]=='e'||giRoom[0]=='f';
        options.nativeGiLiveChunkedMaskV1=giRoom[0]=='Q'||giRoom[0]=='R'||giRoom[0]=='S'||giRoom[0]=='T'||giRoom[0]=='W'||giRoom[0]=='X'||giRoom[0]=='e'||giRoom[0]=='f';
        options.nativeGiLivePrecomputedBvhV1=giRoom[0]=='S'||giRoom[0]=='T'||giRoom[0]=='W'||giRoom[0]=='X'||giRoom[0]=='e'||giRoom[0]=='f';
        options.nativeGiLiveSelectiveMaskV1=giRoom[0]=='e'||giRoom[0]=='f';
        options.nativeGiLiveDynamicGeometryV1=giGeometry;
        options.nativeGiLiveMovingLightsV1=giMoving;
        options.nativeGiLiveTwoBounceV1=giTwoBounce;
        options.nativeGiLiveAdaptiveV1=giRoom[0]=='8'||giRoom[0]=='9'||giRoom[0]=='A'||giRoom[0]=='B';
        options.nativeGiLiveMarginalV1=giRoom[0]=='A'||giRoom[0]=='B';
        options.nativeGiLiveBlendFramesV1=(giRoom[0]=='C'||giRoom[0]=='D')?16u:0u;
        const bool halfReplay=giRoom[0]=='3'||giHalfControl;
        if(giRuntime&&(live||editSun||poses.size()<42))return 2;
        if(giMoving&&(localLights.size()!=16||poses.size()<80))return 2;
        const char* paths[]={"architecture/v54_contact_refresh/floor.glb","architecture/v54_contact_refresh/liner.glb","architecture/v34_material_final/shell.glb","architecture/v45_equipment_polished/wood.glb","architecture/v45_equipment_polished/fabric.glb"};
        for(unsigned i=0;i<(furniture?5u:3u);++i){
            std::shared_ptr<const horizon::MaterialAssetV1> m;
            for(const auto& [key,mesh]:cache)if(key.first==paths[i]){if(m)return 2;m=mesh->material;}
            if(!m)return 2;options.nativeGiSurfaceGroupsV1.push_back(m);
        }
        const auto tablePath=root/(halfReplay?"analysis/v90_gi_coherent/vulkan_half.charts":furniture?"analysis/v87_gi_furniture/vulkan.charts":"analysis/v86_gi_room/vulkan.charts");
        const auto bytes=fs::file_size(tablePath);
        if(!bytes||bytes%4||bytes>4ull*(1+16*12+4*262144))return 2;
        options.nativeGiSurfaceTableV1.resize(std::size_t(bytes/4));
        std::ifstream f(tablePath,std::ios::binary);
        if(!f.read(reinterpret_cast<char*>(options.nativeGiSurfaceTableV1.data()),bytes)||f.peek()!=EOF)return 2;
        if(giRuntime){
            const auto path=root/"analysis/v90_gi_coherent/combined.gip";
            const auto size=fs::file_size(path);
            if(!size||size%4||size>128ull*1024*1024)return 2;
            options.nativeGiLiveSnapshotV1.resize(std::size_t(size/4));
            std::ifstream snapshot(path,std::ios::binary);
            if(!snapshot.read(reinterpret_cast<char*>(options.nativeGiLiveSnapshotV1.data()),size)||snapshot.peek()!=EOF)return 2;
        }
        if(giAtlas){
            const auto& original=options.nativeGiSurfaceTableV1;
            const auto& snapshot=options.nativeGiLiveSnapshotV1;
            if(original[0]!=16||snapshot[3]!=16+112640*12)return 2;
            auto split=[&](unsigned first,unsigned charts,unsigned receiverFirst,unsigned count,unsigned groupBase,unsigned groups){
                horizon::GiRegionAssetV1 r;
                r.groupMap.resize(groups);for(unsigned i=0;i<groups;++i)r.groupMap[i]=groupBase+i+1;
                const unsigned header=1+charts*12;
                r.table.push_back(charts);
                for(unsigned j=0;j<charts;++j){
                    auto src=1+(first+j)*12,dst=unsigned(r.table.size());
                    r.table.insert(r.table.end(),original.begin()+src,original.begin()+src+12);
                    r.table[dst]-=groupBase;r.table[dst+10]=header+original[src+10]-193-receiverFirst*4;
                }
                r.table.insert(r.table.end(),original.begin()+193+receiverFirst*4,original.begin()+193+(receiverFirst+count)*4);
                const auto qbase=4+snapshot[1]+snapshot[2];
                r.snapshot.assign(snapshot.begin(),snapshot.begin()+qbase+16);
                r.snapshot[3]=16+count*12;r.snapshot[qbase]=count;
                r.snapshot.insert(r.snapshot.end(),snapshot.begin()+qbase+16+receiverFirst*12,snapshot.begin()+qbase+16+(receiverFirst+count)*12);
                options.nativeGiLiveRegionsV1.push_back(std::move(r));
            };
            split(0,6,0,65536,0,3);split(6,10,65536,47104,3,2);
            horizon::GiRegionAtlasLayoutV1 merged;
            if(!horizon::BuildGiRegionAtlasV1(options.nativeGiLiveRegionsV1,5,merged)||merged.table!=original)return 2;
            options.nativeGiSurfaceTableV1.clear();options.nativeGiLiveSnapshotV1.clear();options.nativeGiLiveMovingLightsV1=false;
            options.nativeGiRegionTwoBounceV1=true;
            options.nativeGiRegionPagingV1=giPaging;
            if(giDiskPaging)for(unsigned j=0;j<2;++j){
                const auto& a=options.nativeGiLiveRegionsV1[j];
                horizon::GiRegionPageFileV1 f;
                f.meta.id=j+1;f.meta.charts=a.table[0];f.meta.receivers=j?47104:65536;
                const auto name=j?"furniture":"room";
                f.snapshotPath=root/"analysis/v99_gi_page_assets"/(std::string(name)+".gip");
                f.tablePath=root/"analysis/v99_gi_page_assets"/(std::string(name)+".charts");
                f.snapshotBytes=a.snapshot.size()*4ull;f.tableBytes=a.table.size()*4ull;f.meta.assetBytes=f.snapshotBytes+f.tableBytes;
                f.groupMap=a.groupMap;giPageFiles.push_back(std::move(f));
                horizon::GiPageChartBoundsV1 bounds;
                if(!horizon::BuildGiPageChartBoundsV1(j+1,a.table,bounds))return 2;
                giPageBounds.push_back(std::move(bounds));
            }

        }
        if(giHalfControl){auto next=localLights;for(auto& l:next)l.intensityCandela*=.5f;if(!scene.SetLocalLightsV1(next))return 1;}
        std::cout<<"GI_ROOM chart_bytes="<<bytes<<" runtime="<<giRuntime<<" half_control="<<giHalfControl<<"\n";
    }
    unsigned giOccluder=UINT32_MAX;
    if(giGeometry){
        for(unsigned j=0;j<items.size();++j)if(items[j].path=="architecture/v52_material_polish/crates.glb"){if(giOccluder!=UINT32_MAX)return 2;giOccluder=j;}
        if(giOccluder==UINT32_MAX)return 2;
    }
    auto moveGiGeometry=[&](std::size_t step){
        const auto& item=items[giOccluder];auto w=math::Identity();
        w.at(0,0)=w.at(1,1)=w.at(2,2)=item.s;
        const float t=giGeometryMotion?float((std::min)(step,std::size_t(24)))/24.f:1.f;
        w.at(3,0)=item.x+1.25f*t;w.at(3,1)=item.y;w.at(3,2)=item.z-.75f*t;
        return scene.UpdateTransform(handles[giOccluder],w);
    };
    auto moveGiLight=[&](std::size_t step){
        auto next=localLights;auto& l=next[7];
        float t=giMotion?float((std::min)(step, std::size_t(24)))/24.f:1.f;
        l.position[0]+=1.25f*t;l.position[1]-=.4f*t;l.position[2]-=.75f*t;
        l.radius*=1.f+.15f*t;l.color[2]*=1.f-.35f*t;l.intensityCandela*=1.f+.25f*t;
        return scene.SetLocalLightsV1(next);
    };
    char giFloor[8]{};
    const auto giFloorLen=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_GI_FLOOR",giFloor,sizeof(giFloor));
    if(giFloorLen){
        if(giFloorLen!=1||giFloor[0]!='1'||!pointLen||dynamicCaster!=UINT32_MAX||benchmark||diagnostic!=L"prepared")return 2;
        for(const auto& [key,mesh]:cache)if(key.first=="architecture/v54_contact_refresh/floor.glb"){
            if(options.nativeGiFloorMaterialV1)return 2;options.nativeGiFloorMaterialV1=mesh->material;
        }
        if(!options.nativeGiFloorMaterialV1)return 2;
        std::ifstream gi(root/"analysis/v85_gi_floor/vulkan_floor.cache",std::ios::binary);
        options.nativeGiFloorCacheV1.resize(128u*128u*4u);
        if(!gi.read(reinterpret_cast<char*>(options.nativeGiFloorCacheV1.data()),options.nativeGiFloorCacheV1.size()*4)||gi.peek()!=EOF)return 2;
        std::cout<<"GI_FLOOR cache_bytes="<<options.nativeGiFloorCacheV1.size()*4<<" static shared Vulkan-baked chart\n";
    }
    char pointCount[8]{};
    const auto countLen=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT",pointCount,sizeof(pointCount));
    if(countLen){if(countLen!=1||pointCount[0]<'1'||pointCount[0]>'4'||!pointLen)return 2;options.nativePointShadowLightCountV1=pointCount[0]-'0';}
    char pointRanges[8]{};
    options.nativePointShadowRangesV1=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES",pointRanges,sizeof(pointRanges))==1&&pointRanges[0]=='1';
    char pointClusterRanges[8]{};
    options.nativePointShadowClusterRangesV1=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES",pointClusterRanges,sizeof(pointClusterRanges))==1&&pointClusterRanges[0]=='1';
    char pointFaces[8]{};
    options.nativePointShadowSelectiveFacesV1=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE",pointFaces,sizeof(pointFaces))==1&&pointFaces[0]=='1';
    char pointPcf[8]{};
    options.nativePointShadowPcfV1=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF",pointPcf,sizeof(pointPcf))==1&&pointPcf[0]=='1';
    char pointPlane[8]{};
    options.nativePointShadowReceiverPlaneV1=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE",pointPlane,sizeof(pointPlane))==1&&pointPlane[0]=='1';
    char emitterFlag[32]{};
    const auto emitterLen=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_POINT_EMITTER",emitterFlag,sizeof(emitterFlag));
    if(emitterLen){
        if(emitterLen>=sizeof(emitterFlag))return 2;
        char* end=nullptr;float value=std::strtof(emitterFlag,&end);
        if(!end||end==emitterFlag||*end||!std::isfinite(value)||value<.01f||value>.5f)return 2;
        options.nativePointShadowEmitterRadiusV1=value;
        std::cout<<"POINT_SHADOW_EMITTER_RADIUS "<<value<<"\n";
    }
    char afFlag[8]{};
    const auto afLen=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_ANISOTROPY",afFlag,sizeof(afFlag));
    if(afLen){if(afLen>=sizeof(afFlag))return 2;const std::string af(afFlag);if(af!="1"&&af!="2"&&af!="4"&&af!="8"&&af!="16")return 2;options.nativeOpaqueMaterialAnisotropyV1=std::stoul(af);}
    options.nativePerspectiveMaterialViewV1=environment==L"forestview"||environment==L"forestplane"||environment==L"foresthemi"||environment==L"cinematic"||environment==L"reflective"||environment==L"physicalsky"||environment==L"physicalreflection"||environment==L"physicalfast";
    // Orthogonal diagnostic controls: preserve geometry, material and culling mode.
    char planeFlag[8]{},biasFlag[32]{};
    const bool geometricPlane=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_GEOMETRIC_PLANE",planeFlag,sizeof(planeFlag))==1&&planeFlag[0]=='1';
    options.nativeGeometricReceiverPlaneV1=environment==L"forestplane"||geometricPlane;
    const auto biasLen=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_BIAS",biasFlag,sizeof(biasFlag));
    if(biasLen){
        if(biasLen>=sizeof(biasFlag))return 2;
        char* end=nullptr;const float bias=std::strtof(biasFlag,&end);
        if(end==biasFlag||*end||!valid(bias,0,.002f))return 2;
        options.nativeShadowReceiverBiasV1=bias;
    }
    options.nativeHemisphericalDiffuseV1=environment==L"foresthemi"||environment==L"cinematic"||environment==L"reflective";
    options.nativeShadowTentFilterV1=environment==L"forestsoft"||environment==L"cinematic"||environment==L"reflective"||environment==L"physicalsky"||environment==L"physicalreflection"||environment==L"physicalfast";
    char aoFlag[8]{};
    options.nativeBakedVertexOcclusionV1=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_BAKED_AO",aoFlag,sizeof(aoFlag))==1&&aoFlag[0]=='1';
    char aaFlag[8]{};
    options.nativeSpatialAntialiasV1=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_SPATIAL_AA",aaFlag,sizeof(aaFlag))==1&&aaFlag[0]=='1';
    char filmicFlag[8]{};
    options.nativeFilmicCompositeV1=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_FILMIC",filmicFlag,sizeof(filmicFlag))==1&&filmicFlag[0]=='1';
    char bloomFlag[8]{};
    options.nativeHdrBloomV1=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_BLOOM",bloomFlag,sizeof(bloomFlag))==1&&bloomFlag[0]=='1';
    char temporalFlag[8]{};
    options.nativeTemporalResolveV1=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_TEMPORAL",temporalFlag,sizeof(temporalFlag))==1&&temporalFlag[0]=='1';
    char tentFlag[8]{};
    options.nativeShadowContinuousTentV1=GetEnvironmentVariableA("BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT",tentFlag,sizeof(tentFlag))==1&&tentFlag[0]=='1';
    options.nativeAnalyticEnvironmentSpecularV1=environment==L"reflective";
    options.nativeAtmosphereDiffuseV1=environment==L"physicalsky"||environment==L"physicalreflection"||environment==L"physicalfast";
    options.nativeAtmosphereReflectionV1=environment==L"physicalreflection"||environment==L"physicalfast";
    options.nativeAtmosphereCachedLutV1=environment==L"physicalfast";
    if(environment==L"cinematic"||environment==L"reflective")options.nativeDiffuseEnvironmentV1={.52f,.72f,1.0f};
    if(environment==L"warmfill")options.nativeDiffuseEnvironmentV1={.55f,.46f,.36f};
    if(clusterEntities){
        options.nativeBlackMeshSourceTriangleBudget=clusterTriangles;options.nativeBlackMeshClusterRaster=true;
        if(options.nativeOrdinaryShadowEnvelopeV1){
            options.nativeBlackMeshShadowSourceRanges=true;options.nativeBlackMeshShadowSourceHierarchy=true;
        }
    }
    if(!r.Initialize(hwnd,w,h,backend==L"vulkan"?rhi::Api::Vulkan:rhi::Api::Direct3D,options)){std::cerr<<r.LastError();return 1;}
    if(giDiskPaging)std::vector<horizon::GiRegionAssetV1>().swap(options.nativeGiLiveRegionsV1);
    horizon::GiCameraPagePolicyV1 cameraPolicy;
    horizon::GiRegionPageReadV1 cameraRead;
    std::vector<unsigned> activePages{1,2},pendingPages,readingPages;
    std::uint64_t pageEpoch=0;
    auto pageTick=[&](std::size_t frame){
        if(!giPaging||giPageControl)return true;
        auto stage=[&](std::span<const horizon::GiRegionAssetV1> assets){
            const auto start=std::chrono::steady_clock::now();
            if(!r.StageNativeGiRegionPagesV1(assets))return false;
            std::cout<<"GI_PAGE_STAGE "<<frame<<" ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
            return true;
        };
        if(giAutoPaging){
            const auto diag=r.Diagnostics();
            if(diag.giRegionPageEpochV1!=pageEpoch){
                activePages=pendingPages;pendingPages.clear();pageEpoch=diag.giRegionPageEpochV1;
            }
            const auto& pose=poses[frame];
            const auto vp=math::Multiply(math::LookAtRH(pose.eye,pose.target,{0,1,0}),math::PerspectiveFovRH(fov*rad,float(w)/h,nearPlane,100000));
            horizon::GiCameraPageDemandV1 demand;std::vector<unsigned> target;
            if(!horizon::ComputeGiCameraDemandV1(giPageBounds,vp,2.,demand)||!cameraPolicy.Plan(demand,activePages,12,target))return false;
            const bool coverage=horizon::GiPagesContainV1(activePages,demand.required);
            std::cout<<"GI_CAMERA_DEMAND "<<frame<<" required="<<demand.required.size()<<" prefetch="<<demand.prefetch.size()<<" target="<<target.size()<<" covered="<<coverage<<std::endl;
            if(!pendingPages.empty()&&!horizon::GiPagesContainV1(pendingPages,demand.prefetch)){
                if(!r.CancelNativeGiRegionPagesV1())return false;pendingPages.clear();
                std::cout<<"GI_CAMERA_CANCEL "<<frame<<std::endl;
            }
            const int ready=giPageReader.Poll(cameraRead);
            if(ready<0)return false;
            if(ready>0){
                readingPages.clear();
                std::cout<<"GI_PAGE_IO "<<frame<<" bytes="<<cameraRead.bytes<<" ms="<<cameraRead.readMs<<std::endl;
            }
            if(cameraRead.ok&&cameraRead.ids!=target)cameraRead={};
            if(pendingPages.empty()&&target!=activePages){
                if(cameraRead.ok&&r.CanStageNativeGiRegionPagesV1()){
                    if(!stage(cameraRead.assets))return false;
                    pendingPages=cameraRead.ids;cameraRead={};
                }else if(!cameraRead.ok&&!giPageReader.Busy()){
                    if(!giPageReader.Start(giPageFiles,target,5,128ull*1024*1024))return false;
                    readingPages=target;
                }
            }
            return true;
        }
        if(!giDiskPaging){
            if(frame==80)return stage(std::span(options.nativeGiLiveRegionsV1).last(1));
            if(frame==150)return stage(options.nativeGiLiveRegionsV1);
            return true;
        }
        if(frame==80||frame==150){
            const unsigned ids[]={1,2};
            std::span<const unsigned> selected(ids);if(frame==80)selected=selected.last(1);
            if(!giPageReader.Start(giPageFiles,selected,5,128ull*1024*1024))return false;
        }
        horizon::GiRegionPageReadV1 read;
        const int ready=giPageReader.Poll(read);
        if(ready<0)return false;
        if(ready>0){
            std::cout<<"GI_PAGE_IO "<<frame<<" bytes="<<read.bytes<<" ms="<<read.readMs<<std::endl;
            return stage(read.assets);
        }
        return true;
    };
    if(authoredLights&&!r.SetLocalLightPolicyV1(LocalLightPolicyV1::Clustered))return 1;
    r.SetProjection(math::PerspectiveFovRH(fov*rad,float(w)/h,nearPlane,100000));
    std::vector<std::uint8_t> rgba,hdr;
    if(live){
        // Local stdio protocol only. Explicit commands, no arbitrary file paths.
        // Scene changes remain in this process; never write the source manifest.
        auto current=poses.front();
        unsigned frames=0;
        std::cout<<std::setprecision(9);
        auto reply=[&](const std::string& v){std::cout<<"HORIZON_LIVE "<<v<<std::endl;};
        reply("READY entities="+std::to_string(count)+" triangles="+std::to_string(triangles));
        for(unsigned commands=0;commands<256;++commands){
            std::string line;if(!std::getline(std::cin,line))return 0;
            if(line.size()>512){reply("ERR line_length");continue;}
            std::istringstream q(line);std::string op,tail;q>>op;
            if(op=="quit"&&!(q>>tail)){reply("BYE");return 0;}
            if(op=="status"&&!(q>>tail)){
                std::ostringstream a;a<<"OK frames="<<frames<<" scene_revision="<<scene.Revision()<<" transform_revision="<<scene.TransformRevision()<<" lighting_revision="<<scene.LightingRevision();
                reply(a.str());continue;
            }
            if(op=="inspect"){
                unsigned id;math::Mat4 world{};
                if(!(q>>id)||id>=handles.size()||(q>>tail)||!scene.GetTransform(handles[id],world)){reply("ERR entity");continue;}
                std::ostringstream a;a<<std::setprecision(9)<<"OK id="<<id<<" x="<<world.at(3,0)<<" y="<<world.at(3,1)<<" z="<<world.at(3,2)<<" scale="<<world.at(0,0);
                reply(a.str());continue;
            }
            if(op=="camera"){
                Pose next{};
                if(!(q>>next.eye.x>>next.eye.y>>next.eye.z>>next.target.x>>next.target.y>>next.target.z)||(q>>tail)){reply("ERR camera");continue;}
                bool ok=true;for(float v:{next.eye.x,next.eye.y,next.eye.z,next.target.x,next.target.y,next.target.z})ok&=valid(v,-10000,10000);
                if(!ok||std::hypot(next.eye.x-next.target.x,next.eye.z-next.target.z)<.1f){reply("ERR camera");continue;}
                current=next;reply("OK camera");continue;
            }
            if(op=="move"){
                unsigned id;float x,y,z,scale;
                if(!(q>>id>>x>>y>>z>>scale)||id>=handles.size()||(q>>tail)||!valid(x,-10000,10000)||!valid(y,-10000,10000)||!valid(z,-10000,10000)||!valid(scale,.01f,100)){reply("ERR move");continue;}
                auto world=math::Identity();world.at(0,0)=world.at(1,1)=world.at(2,2)=scale;world.at(3,0)=x;world.at(3,1)=y;world.at(3,2)=z;
                if(!scene.UpdateTransform(handles[id],world)){reply("ERR update");continue;}
                reply("OK move");continue;
            }
            if(op=="sun"){
                float az,el,intensity;
                if(!(q>>az>>el>>intensity)||(q>>tail)||!valid(az,-360,360)||!valid(el,2,85)||!valid(intensity,1,150)){reply("ERR sun");continue;}
                auto next=scene.LightingV1();
                if(!horizon::SunDirectionToLightFromAnglesV1(az*rad,el*rad,next.sun.directional.directionToLight)){reply("ERR sun");continue;}
                next.sun.directional.illuminanceLux=intensity;next.sun.directional.color=el<20?horizon::Float3{1,.72f,.45f}:horizon::Float3{1,.96f,.91f};
                if(!scene.SetLightingV1(next)){reply("ERR lighting");continue;}
                reply("OK sun");continue;
            }
            if(op=="render"&&!(q>>tail)){
                if(frames>=32){reply("ERR frame_budget");continue;}
                auto path=out.parent_path()/("frame_"+std::to_string(frames)+".rgba");
                if(fs::exists(path)){reply("ERR output_exists");continue;}
                r.SetView(math::LookAtRH(current.eye,current.target,{0,1,0}));
                if(!r.Render(scene)||!r.LastVerificationFramePixels(rgba)||rgba.size()!=w*h*4){reply("FATAL render");return 1;}
                const auto d=r.Diagnostics();
                if(!d.nativeHorizonProfile||!d.blackHorizonLitDrawCalls||d.nativeBlackMeshClusterRasterEntities!=clusterEntities){reply("FATAL diagnostics");return 1;}
                std::ofstream frameFile(path,std::ios::binary);frameFile.write(reinterpret_cast<const char*>(rgba.data()),rgba.size());frameFile.close();
                if(!frameFile){reply("FATAL output");return 1;}
                std::ostringstream a;a<<"OK frame="<<frames++<<" pages="<<d.sunClipmapPagesDrawn<<" draws="<<d.blackHorizonLitDrawCalls<<" clusters="<<d.nativeBlackMeshClusterRasterClusters<<" environment_builds="<<d.atmosphereEnvironmentBuildsV1<<" serial="<<d.lastSubmittedSerial;
                reply(a.str());continue;
            }
            reply("ERR command");
        }
        reply("BYE budget");return 0;
    }
    std::ofstream file(out,std::ios::binary);
    if(!file)return 1;
    if(benchmark){
        // Warmup and drain are excluded; correlate delayed GPU results by submission serial.
        struct Sample {double cpuMs;std::uint64_t pages,draws,triangles;};
        std::map<std::uint64_t,Sample> samples;
        std::map<std::uint64_t,std::uint64_t> frames,shadows,pointShadows,giTimes;
        constexpr std::size_t warmup=8,drain=8;
        for(std::size_t i=0;i<poses.size();++i){
            const auto tickStart=std::chrono::steady_clock::now();
            if(!pageTick(i))return 1;
            
            const auto& p=poses[i];r.SetView(math::LookAtRH(p.eye,p.target,{0,1,0}));
            const auto geomStart=giTwoBounce?32u:warmup;
            if(giGeometry&&i>=geomStart&&i<(giGeometryMotion?geomStart+24:geomStart+1)){if(!moveGiGeometry(i-geomStart+1))return 1;}
            const auto moveStart=giAtlas?80u:giTwoBounce?32u:warmup;
            if(giMoving&&!giPaging&&(!giGeometry||giCombined)&&i>=moveStart&&i<(giMotion?moveStart+24:moveStart+1)){if(!moveGiLight(i-moveStart+1))return 1;}
            if(giRuntime&&!giMoving&&(i==warmup||(giRapid&&(i==warmup+4||i==warmup+16)))){auto next=localLights;float factor=giRapid?(i==warmup?.25f:i==warmup+4?.75f:.5f):.5f;for(auto& l:next)l.intensityCandela*=factor;if(!scene.SetLocalLightsV1(next))return 1;}
            if(dynamicCaster!=UINT32_MAX&&i>=warmup&&i+drain<poses.size()){
                const auto& item=items[dynamicCaster];
                auto world=math::Identity();world.at(0,0)=world.at(1,1)=world.at(2,2)=item.s;
                world.at(3,0)=item.x+((i-warmup)%2==0?.5f:0.f);world.at(3,1)=item.y;world.at(3,2)=item.z;
                if(!scene.UpdateTransform(handles[dynamicCaster],world))return 1;
            }
            const auto begin=(giAutoPaging||giPageControl)?tickStart:std::chrono::steady_clock::now();
            if(!r.Render(scene)){std::cerr<<r.LastError();return 1;}
            const auto cpu=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
            const auto d=r.Diagnostics();
            if(giRuntime)std::cout<<"GI_BENCH "<<i<<" serial="<<d.lastSubmittedSerial<<" revision="<<d.giPublishedRevisionV1<<" building="<<d.giUpdateBuildingV1<<"\n";
            if(giRuntime)std::cout<<"GI_WORK "<<d.lastSubmittedSerial<<" stage="<<d.giBatchStageV1<<" count="<<d.giBatchCountV1<<" special="<<d.giBatchSpecialV1<<" matched="<<d.giTimingMatchedV1<<" base="<<d.giEstimatedBaseNsV1<<'\n';
            if(d.giGeometryBuildMsV1>0)std::cout<<"GI_BVH_BUILDER "<<i<<" precomputed="<<d.giGeometryPrecomputedV1<<'\n';
            if(d.giGeometryBuildMsV1>0)std::cout<<"GI_REBUILD "<<i<<" build="<<d.giGeometryBuildMsV1<<" upload="<<d.giGeometryUploadMsV1<<" changed="<<d.giGeometryChangedEntitiesV1<<" reused="<<d.giGeometryReusedEntitiesV1<<" refit="<<d.giGeometryRefittedV1<<" ratio="<<d.giGeometryRefitRatioV1<<'\n';
            if(giGeometry)std::cout<<"GI_MASK_FRAME "<<i<<" cursor="<<d.giMaskCursorV1<<" count="<<d.giMaskBatchV1<<" transport="<<d.giBatchCountV1<<'\n';
            if(giGeometry)std::cout<<"GI_SELECTIVE_MASK "<<i<<" active="<<d.giSelectiveMaskV1<<'\n';
            if(giGeometry)std::cout<<"GI_WORKER "<<i<<" launch="<<d.giGeometryLaunchMsV1<<" busy="<<d.giGeometryWorkerBusyV1<<" installed="<<d.giGeometryInstalledTransformV1<<" authored="<<scene.TransformRevision()<<'\n';
            if(giGeometry)std::cout<<"GI_GEOMETRY_BENCH "<<d.lastSubmittedSerial<<" generation="<<d.giGeometryGenerationV1<<" published="<<d.giPublishedGeometryV1<<'\n';
            if(giPaging)std::cout<<"GI_PAGE_FRAME "<<i<<" epoch="<<d.giRegionPageEpochV1<<" reused="<<d.giReusedRegionsV1<<'\n';
            if(giAtlas)std::cout<<"GI_ATLAS_FRAME "<<i<<" resident="<<d.giResidentRegionsV1<<" completed="<<d.giCompletedRegionsV1<<" revision="<<d.giPublishedRevisionV1<<" building="<<d.giUpdateBuildingV1<<'\n';
            if(giTwoBounce)std::cout<<"GI_BOUNCE_FRAME "<<i<<" order="<<d.giPublishedBouncesV1<<'\n';
            if(giMoving)std::cout<<"GI_MOVE_BENCH "<<d.lastSubmittedSerial<<" requested="<<d.giRequestedGenerationV1<<" published="<<d.giPublishedGenerationV1<<'\n';
            if(d.giBlendFramesV1)std::cout<<"GI_BLEND_BENCH "<<d.lastSubmittedSerial<<" step="<<d.giBlendStepV1<<" total="<<d.giBlendFramesV1<<'\n';
            if(!d.gpuTimingAvailable||!d.nativeHorizonProfile||!d.blackHorizonLitDrawCalls)return 1;
            if(i>=warmup&&i+drain<poses.size()){
                if(!d.lastSubmittedSerial||!samples.emplace(d.lastSubmittedSerial,Sample{cpu,d.sunClipmapPagesDrawn,d.sunShadowDraws,d.sunShadowSubmittedTriangles}).second)return 1;
            }
            for(unsigned j=0;j<d.gpuTimestampCount;++j){
                const auto& t=d.gpuTimestampResults[j];
                if(t.scope>=rhi::GpuTimestampScope::SceneRaster)
                    std::cout<<"GRAPH_GPU_TIMING serial="<<t.submissionSerial<<" scope="<<unsigned(t.scope)<<" ns="<<t.durationNanoseconds<<'\n';
                if(t.scope==rhi::GpuTimestampScope::Frame)frames.emplace(t.submissionSerial,t.durationNanoseconds);
                if(t.scope==rhi::GpuTimestampScope::SunShadow)shadows.emplace(t.submissionSerial,t.durationNanoseconds);
                if(t.scope==rhi::GpuTimestampScope::PointShadow)pointShadows.emplace(t.submissionSerial,t.durationNanoseconds);
                if(t.scope==rhi::GpuTimestampScope::GlobalIllumination)giTimes.emplace(t.submissionSerial,t.durationNanoseconds);
            }
        }
        file<<"serial,cpu_ms,gpu_frame_ns,gpu_shadow_ns,pages,draws,triangles,gpu_point_shadow_ns,gpu_gi_ns\n";
        for(const auto& [serial,m]:samples){
            if(!frames.contains(serial)||!shadows.contains(serial)||!frames.at(serial)){std::cerr<<"missing timestamp "<<serial;return 1;}
            if(pointLen&&!pointShadows.contains(serial)){std::cerr<<"missing point timestamp "<<serial;return 1;}
            if(giRuntime&&!giTimes.contains(serial)){std::cerr<<"missing GI timestamp "<<serial;return 1;}
            file<<serial<<','<<m.cpuMs<<','<<frames.at(serial)<<','<<shadows.at(serial)<<','<<m.pages<<','<<m.draws<<','<<m.triangles<<','<<(pointLen?pointShadows.at(serial):0)<<','<<(giRuntime?giTimes.at(serial):0)<<'\n';
        }
        file.flush();std::cout<<"HORIZON_BENCH samples="<<samples.size()<<" resolution="<<w<<"x"<<h<<" readback=off\n";
        return file?0:1;
    }
    std::ofstream hdrFile;
    if(exportHdr){hdrFile.open(hdrPath,std::ios::binary);if(!hdrFile)return 1;}
    const auto start=std::chrono::steady_clock::now();
    std::uint64_t totalDraws=0,totalPages=0,zeroPageFrames=0;
    for(std::size_t frame=0;frame<poses.size();++frame){
        if(!pageTick(frame))return 1;
        
        const unsigned geomStart=giTwoBounce?32u:1u;
        if(giGeometry&&frame>=geomStart&&frame<(giGeometryMotion?geomStart+24:geomStart+1)){if(!moveGiGeometry(frame-geomStart+1))return 1;}
        const unsigned moveStart=giAtlas?80u:giTwoBounce?32u:1u;
        if(giMoving&&!giPaging&&(!giGeometry||giCombined)&&frame>=moveStart&&frame<(giMotion?moveStart+24:moveStart+1)){if(!moveGiLight(frame-moveStart+1))return 1;}
        if(giRuntime&&!giMoving&&(frame==1||(giRapid&&(frame==5||frame==17)))){auto next=localLights;float factor=giRapid?(frame==1?.25f:frame==5?.75f:.5f):.5f;for(auto& l:next)l.intensityCandela*=factor;if(!scene.SetLocalLightsV1(next))return 1;}

        if(dynamicCaster!=UINT32_MAX){
            if(frame==2||frame==3){
                const auto& item=items[dynamicCaster];
                auto world=math::Identity();world.at(0,0)=world.at(1,1)=world.at(2,2)=item.s;
                world.at(3,0)=item.x+(frame==2?.5f:0.f);world.at(3,1)=item.y;world.at(3,2)=item.z;
                if(!scene.UpdateTransform(handles[dynamicCaster],world))return 1;
            }
            if(frame==4||frame==5){
                auto next=localLights;const auto index=options.nativePointShadowLightIndexV1;
                if(index>=next.size())return 2;
                next[index].intensityCandela*=.8f;
                if(frame==5)next[index].position[0]+=.25f;
                if(!scene.SetLocalLightsV1(next))return 1;
            }
            std::cout<<"POINT_EDIT frame="<<frame<<"\n";
        }
        if(editSun&&(frame==2||frame==4)){
            auto next=light;
            if(frame==2&&!horizon::SunDirectionToLightFromAnglesV1((azimuth+110)*rad,elevation*rad,next.sun.directional.directionToLight))return 2;
            if(!scene.SetLightingV1(next))return 1;
        }
        const auto& pose=poses[frame];
        r.SetView(math::LookAtRH(pose.eye,pose.target,{0,1,0}));
        if(worldLiveMode&&worldFlag[0]=='4'&&frame==16){
            auto next=localLights;next[7].intensityCandela*=1.5f;
            if(!scene.SetLocalLightsV1(next))return 1;
            localLights=std::move(next);
            std::cout<<"GI_WORLD_LIGHT_EDIT frame=16 mapped_light=7 intensity_scale=1.5\n";
        }
        if(worldLiveMode&&worldFlag[0]=='5'&&frame==16){
            auto entities=scene.Enumerate();unsigned moved=0;
            for(auto& e:entities){
                if(!e.instance.mesh)continue;
                const auto& m=e.instance.world.values;
                if(std::abs(m[12]-8.8f)<.06f&&std::abs(m[13]-32.76f)<.06f&&std::abs(m[14]+1.1f)<.06f){
                    auto next=e.instance.world;next.values[12]-=.5f;
                    if(!scene.UpdateTransform(e.handle,next))return 1;
                    ++moved;
                }
            }
            if(moved<2){std::cout<<"GI_WORLD_GEOMETRY_EDIT candidates="<<moved<<" entity_count="<<entities.size()<<std::endl;return 1;}
            std::cout<<"GI_WORLD_GEOMETRY_EDIT frame=16 cargo_parts="<<moved<<" offset_x=-0.5\n";
        }
        if(!r.Render(scene)||!r.LastVerificationFramePixels(rgba)||!r.LastVerificationLinearHdrV1(hdr)||rgba.size()!=w*h*4||hdr.size()!=w*h*8){std::cerr<<r.LastError();return 1;}
        const auto fd=r.Diagnostics();
        if(options.nativeTemporalResolveV1){
            if(!fd.temporalResolveEnabledV1)return 1;
            std::cout<<"TEMPORAL_FRAME "<<frame<<" history="<<fd.temporalHistoryUsedV1<<"\n";
        }
        if(giRuntime)std::cout<<"GI_FRAME "<<frame<<" revision="<<fd.giPublishedRevisionV1<<" building="<<fd.giUpdateBuildingV1<<"\n";
        if(worldLiveMode)std::cout<<"GI_WORLD_LIVE_FRAME "<<frame<<" revision="<<fd.giPublishedRevisionV1<<" building="<<fd.giUpdateBuildingV1<<" stage="<<fd.giBatchStageV1<<" count="<<fd.giBatchCountV1<<" generation="<<fd.giPublishedGenerationV1<<"\n";
        if(fd.giGeometryBuildMsV1>0)std::cout<<"GI_BVH_BUILDER "<<frame<<" precomputed="<<fd.giGeometryPrecomputedV1<<'\n';
        if(fd.giGeometryBuildMsV1>0)std::cout<<"GI_REBUILD "<<frame<<" build="<<fd.giGeometryBuildMsV1<<" upload="<<fd.giGeometryUploadMsV1<<" changed="<<fd.giGeometryChangedEntitiesV1<<" reused="<<fd.giGeometryReusedEntitiesV1<<" refit="<<fd.giGeometryRefittedV1<<" ratio="<<fd.giGeometryRefitRatioV1<<'\n';
        if(giGeometry)std::cout<<"GI_MASK_FRAME "<<frame<<" cursor="<<fd.giMaskCursorV1<<" count="<<fd.giMaskBatchV1<<" transport="<<fd.giBatchCountV1<<'\n';
        if(giGeometry)std::cout<<"GI_SELECTIVE_MASK "<<frame<<" active="<<fd.giSelectiveMaskV1<<'\n';
        if(giGeometry)std::cout<<"GI_WORKER "<<frame<<" launch="<<fd.giGeometryLaunchMsV1<<" busy="<<fd.giGeometryWorkerBusyV1<<" installed="<<fd.giGeometryInstalledTransformV1<<" authored="<<scene.TransformRevision()<<'\n';
        if(giGeometry)std::cout<<"GI_GEOMETRY_FRAME "<<frame<<" generation="<<fd.giGeometryGenerationV1<<" published="<<fd.giPublishedGeometryV1<<'\n';
        if(giPaging)std::cout<<"GI_PAGE_FRAME "<<frame<<" epoch="<<fd.giRegionPageEpochV1<<" reused="<<fd.giReusedRegionsV1<<'\n';
        if(giAtlas)std::cout<<"GI_ATLAS_FRAME "<<frame<<" resident="<<fd.giResidentRegionsV1<<" completed="<<fd.giCompletedRegionsV1<<" revision="<<fd.giPublishedRevisionV1<<" building="<<fd.giUpdateBuildingV1<<'\n';
        if(giTwoBounce)std::cout<<"GI_BOUNCE_FRAME "<<frame<<" order="<<fd.giPublishedBouncesV1<<'\n';
        if(giMoving)std::cout<<"GI_MOVE_FRAME "<<frame<<" requested="<<fd.giRequestedGenerationV1<<" published="<<fd.giPublishedGenerationV1<<'\n';
        if(fd.giBlendFramesV1)std::cout<<"GI_BLEND_FRAME "<<frame<<" step="<<fd.giBlendStepV1<<" total="<<fd.giBlendFramesV1<<'\n';
        if(!fd.nativeHorizonProfile||!fd.atmosphereEnabled||!fd.blackHorizonLitDrawCalls)return 1;
        if(fd.nativeBlackMeshClusterRasterEntities!=clusterEntities||
           fd.nativeBlackMeshSourceFallbackTriangles!=clusterTriangles||
           (clusterEntities&&!fd.nativeBlackMeshClusterRasterClusters))return 1;
        if((weather=="clouds"||weather=="overcast")&&!fd.weatherPlanetarySpecializationActive)return 1;
        file.write(reinterpret_cast<const char*>(rgba.data()),rgba.size());if(!file)return 1;
        if(exportHdr){hdrFile.write(reinterpret_cast<const char*>(hdr.data()),hdr.size());if(!hdrFile)return 1;}
        if(editSun){
            constexpr std::uint64_t expected[5]={1,1,2,2,3};
            if(fd.atmosphereEnvironmentBuildsV1!=expected[frame]){std::cerr<<"unexpected environment rebuild count";return 1;}
            std::cout<<"ENV_EDIT frame="<<frame<<" builds="<<fd.atmosphereEnvironmentBuildsV1<<" last_build_ms="<<fd.atmosphereEnvironmentBuildMsV1<<"\n";
        }
        totalDraws+=fd.sunShadowDraws;totalPages+=fd.sunClipmapPagesDrawn;zeroPageFrames+=fd.sunClipmapPagesDrawn==0;
        if(poses.size()>1)std::cout<<"HORIZON_FRAME "<<frame<<" pages="<<fd.sunClipmapPagesDrawn<<" draws="<<fd.sunShadowDraws<<" shadow_triangles="<<fd.sunShadowSubmittedTriangles<<" finest="<<fd.sunClipmapFinestTexelWorld<<" coarse="<<fd.sunClipmapCoarsestTexelWorld<<"\n";
    }
    file.flush();
    if(!file)return 1;
    if(exportHdr){hdrFile.flush();if(!hdrFile)return 1;}
    const auto d=r.Diagnostics();
    if(poses.size()>1)std::cout<<"HORIZON_SEQUENCE frames="<<poses.size()<<" shadow_draws="<<totalDraws<<" pages="<<totalPages<<" zero_page_frames="<<zeroPageFrames<<" capture_seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<"\n";
    std::cout<<"HORIZON_MANIFEST resolution="<<w<<"x"<<h<<" triangles="<<triangles<<" black_mesh_entities="<<d.nativeBlackMeshClusterRasterEntities<<" black_mesh_triangles="<<d.nativeBlackMeshSourceFallbackTriangles<<" black_mesh_clusters="<<d.nativeBlackMeshClusterRasterClusters<<" black_mesh_vertices="<<d.nativeBlackMeshClusterRasterVertices<<" entities="<<count<<" meshes="<<cache.size()<<" lit_draws="<<d.blackHorizonLitDrawCalls<<" shadow_draws="<<d.sunShadowDraws<<" shadow_triangles="<<d.sunShadowSubmittedTriangles<<" omitted="<<d.nativeShadowSourceTrianglesOmitted<<" bounds_tests="<<d.nativeShadowSourceBoundsTests<<" pages="<<d.sunClipmapPagesDrawn<<" weather="<<weather<<" near="<<nearPlane<<" bias="<<options.nativeShadowReceiverBiasV1<<" receiver_bypass="<<options.nativeShadowReceiverBypassV1<<" page_texels="<<options.nativeShadowPageTexelsV1<<" atlas_bytes="<<d.sunClipmapAtlasPayloadBytes<<" finest_texel="<<d.sunClipmapFinestTexelWorld<<" coarsest_texel="<<d.sunClipmapCoarsestTexelWorld<<" diffuse_fill="<<options.nativeDiffuseEnvironmentV1[0]<<","<<options.nativeDiffuseEnvironmentV1[1]<<","<<options.nativeDiffuseEnvironmentV1[2]<<"\n";
    return file?0:1;
    }catch(const std::exception& e){std::cerr<<e.what();return 1;}
}
