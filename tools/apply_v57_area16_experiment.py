from pathlib import Path
import shutil
root=Path.cwd()
backup=root/'artifacts/visual_guardian/v57_area16_source_checkpoint'
backup.mkdir(parents=True,exist_ok=False)
paths=['tests/black_scene_pbr_capture.cpp','engine/rhi/rhi_vulkan.cpp','tools/black_visual_guardian.py']
data={p:(root/p).read_text(encoding='utf-8') for p in paths}
def rep(p,a,b):
    if data[p].count(a)!=1:raise ValueError((p,a,data[p].count(a)))
    data[p]=data[p].replace(a,b)
cap=paths[0];rhi=paths[1];guard=paths[2]
variants=[('Area16Queue','black_bvg_live_queue_resolve_area16','kBvgLiveResolveSpirv'),
          ('Area16Zero','black_scene_pbr_gi_warped_triangle_resolve_area16','kScenePbrGiWarpedTriangleSpirv'),
          ('Area16Geom','black_scene_lit_planar_geometric_equal_area16','kSceneLitPlanarGeomEqualSpirv'),
          ('Area16Mapped','black_scene_lit_planar_mapped_equal_area16','kSceneLitPlanarMappedEqualSpirv')]
capture_headers=''.join('static constexpr char '+key+'Source[]=\n#include "../engine/shaders/generated/'+name+'_source.h"\n;\n' for key,name,_ in variants)
rep(cap,'struct alignas(16) CameraLights {',capture_headers+'struct alignas(16) CameraLights {')
rep(cap,'unsigned bvgView=0;','bool bvgArea16=false;\n    unsigned bvgView=0;')
rep(cap,'else if(arg==L"--bvg-area-lights"&&!bvgAreaLights)bvgAreaLights=true;',
    'else if(arg==L"--bvg-area-lights"&&!bvgAreaLights)bvgAreaLights=true;\n        else if(arg==L"--bvg-area16"&&!bvgArea16)bvgArea16=true;')
rep(cap,'    if(bvgLiveQueue&&(bvgFallbackFine!=1||bvgTraversalTelemetry))return 2;',
    '    if(bvgArea16&&(!bvgAreaLights||!bvgReceiverRepair||bvgMetricBias||!bvgFastPlanar||!bvgWarpedTriangle||!(bvgQueueVector||giZero)||bvgReflectionTelemetry||bvgPlanarEmpty||bvgPlanarZero||bvgPlanarVector))return 2;\n    if(bvgLiveQueue&&(bvgFallbackFine!=1||bvgTraversalTelemetry))return 2;')
rep(cap,'rs=shader(ShaderStage::Pixel,bvgLiveQueue?bvg_live::resolveSource:',
    'rs=shader(ShaderStage::Pixel,bvgArea16?(giZero?Area16ZeroSource:Area16QueueSource):bvgLiveQueue?bvg_live::resolveSource:')
rep(cap,'shader(ShaderStage::Pixel,bvgReflectionTelemetry?litPlanarGeomWorkloadSource:',
    'shader(ShaderStage::Pixel,bvgArea16?Area16GeomSource:bvgReflectionTelemetry?litPlanarGeomWorkloadSource:')
rep(cap,'shader(ShaderStage::Pixel,bvgReflectionTelemetry?litPlanarMappedWorkloadSource:',
    'shader(ShaderStage::Pixel,bvgArea16?Area16MappedSource:bvgReflectionTelemetry?litPlanarMappedWorkloadSource:')
rep(cap,'horizon::PointShadowAtlasDescV1 ad;ad.columns=12;ad.rows=8;ad.maxPayloadBytes=32ull*1024*1024;',
    'horizon::PointShadowAtlasDescV1 ad;ad.columns=12;ad.rows=8;ad.maxPayloadBytes=32ull*1024*1024;\n        if(bvgArea16){ad.faceTexels=512;ad.guardTexels=4;ad.maxPayloadBytes=128ull*1024*1024;}\n        const unsigned areaOrder=bvgArea16?4u:(bvgAreaLights?2u:1u),areaSamples=areaOrder*areaOrder;')
rep(cap,'sample<(bvgAreaLights?4u:1u);++sample','sample<areaSamples;++sample')
rep(cap,'pd.position[0]+=((sample&1u)?1.f:-1.f)*camera.padding[33]*gauss;\n                pd.position[1]+=camera.padding[35];\n                pd.position[2]+=((sample&2u)?1.f:-1.f)*camera.padding[34]*gauss;',
    'constexpr float nodes[4]={-.8611363116f,-.3399810436f,.3399810436f,.8611363116f};\n                pd.position[0]+=(bvgArea16?nodes[sample&3u]:((sample&1u)?gauss:-gauss))*camera.padding[33];\n                pd.position[1]+=camera.padding[35];\n                pd.position[2]+=(bvgArea16?nodes[sample>>2u]:((sample&2u)?gauss:-gauss))*camera.padding[34];')
rep(cap,'if(bvgAreaLights){t.extent/=2;t.x+=(sample&1u)*t.extent;t.y+=((sample>>1u)&1u)*t.extent;}',
    'if(bvgAreaLights){t.extent/=areaOrder;t.x+=(sample%areaOrder)*t.extent;t.y+=(sample/areaOrder)*t.extent;}')
rep(cap,'f<<"lights,faces,draws,atlas_bytes,raster_ns\\n"<<lights<<\',\'<<lights*6*(bvgAreaLights?4u:1u)<<\',\'<<draws<<\',\'<<atlas.payloadBytes<<\',\'<<ns<<\'\\n\';',
    'f<<"lights,faces,draws,atlas_bytes,raster_ns,area_samples,sample_tile_extent\\n"<<lights<<\',\'<<lights*6*areaSamples<<\',\'<<draws<<\',\'<<atlas.payloadBytes<<\',\'<<ns<<\',\'<<areaSamples<<\',\'<<atlas.tileExtent/areaOrder<<\'\\n\';')
headers=''.join('static constexpr char k'+key+'Glsl[]=\n#include "generated/'+name+'_source.h"\n;\nstatic const std::uint32_t k'+key+'Spirv[]=\n#include "generated/'+name+'_frag.h"\n;\n' for key,name,_ in variants)
rep(rhi,'static constexpr char kBvgLiveResolveGlsl[]=',headers+'static constexpr char kBvgLiveResolveGlsl[]=')
mapping=''.join('        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(k'+key+'Glsl) && std::memcmp(text,k'+key+'Glsl,length)==0) {\n            spirv=k'+key+'Spirv;spirvWords=sizeof(k'+key+'Spirv)/sizeof(std::uint32_t);\n        }\n' for key,_,_ in variants)
rep(rhi,'        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kBvgLiveResolveGlsl)',mapping+'        if (!spirv && stage == ShaderStage::Pixel && length == std::strlen(kBvgLiveResolveGlsl)')
rep(rhi,'spirv==kBvgLiveResolveSpirv?13:', '(spirv==kBvgLiveResolveSpirv||spirv==kArea16QueueSpirv)?13:')
for key,name,base in variants[1:]:
    rep(rhi,'spirv=='+base+'||','spirv=='+base+'||spirv==k'+key+'Spirv||')
rep(guard,'        for code,name,w,h in [("BVG-SHD-005","shadow_depth.raw",sun_width,2048),("BVG-SHD-006","point_depth.raw",3120,2080)]:',
    '''        # Explicit capture layout metadata; legacy evidence retains its original fixed extent.
        point_w,point_h=3120,2080
        with (self.root/"point_raster.csv").open(newline="",encoding="utf-8") as f:
            point_rows=list(csv.DictReader(f))
        if len(point_rows)!=1:raise ValueError("invalid point atlas metadata")
        point_meta=point_rows[0]
        if "area_samples" in point_meta:
            samples=int(point_meta["area_samples"]);tile=int(point_meta["sample_tile_extent"])
            if (samples,tile) not in ((1,260),(4,130),(16,130)):raise ValueError("unsupported point atlas layout")
            if int(point_meta["faces"])!=int(point_meta["lights"])*6*samples:raise ValueError("point atlas sample inventory")
            slot=tile*{1:1,4:2,16:4}[samples];point_w,point_h=slot*12,slot*8
        if int(point_meta["atlas_bytes"])!=point_w*point_h*4:raise ValueError("point atlas byte count")
        for code,name,w,h in [("BVG-SHD-005","shadow_depth.raw",sun_width,2048),("BVG-SHD-006","point_depth.raw",point_w,point_h)]:''')
for p in paths:
    dest=backup/p;dest.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(root/p,dest)
for p in paths:(root/p).write_text(data[p],encoding='utf-8',newline='\n')
print("Exact replacements complete. Existing source checkpoint:",backup)
