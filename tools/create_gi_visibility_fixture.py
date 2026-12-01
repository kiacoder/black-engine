from pathlib import Path
p=Path(__file__).resolve().parents[1]/"tests"
s=(p/"black_horizon_gi_scene_gpu_tests.cpp").read_text()
def rep(a,b):
    global s
    assert s.count(a)==1,(a,s.count(a))
    s=s.replace(a,b)
rep('#include "shaders/black_horizon_gi_receiver_sources.h"','#include "shaders/black_horizon_gi_visibility_sources.h"')
rep('ComputePipelineHandle sample,const char* path,const char* output','ComputePipelineHandle cache,ComputePipelineHandle sample,const char* path,const char* output,unsigned res,unsigned filter')
rep('    const unsigned count=queries[0];','''    const unsigned count=queries[0];
    if((res!=16&&res!=32&&res!=64)||filter>1)return false;
    queries.insert(queries.end(),{res,std::bit_cast<unsigned>(12.f),std::bit_cast<unsigned>(.005f),filter});
    const unsigned depthCount=queries[3]*6*res*res;
    const std::uint64_t depthBytes=depthCount*4ull;''')
rep('    auto ob=make(bytes,rw,MemoryResidency::DeviceLocal);','''    auto db=make(depthBytes,rw,MemoryResidency::DeviceLocal);
    auto ob=make(bytes,rw,MemoryResidency::DeviceLocal);''')
rep('if(!sb||!pb||!qb||!lb||!ob||!read||!lr)','if(!sb||!pb||!qb||!lb||!db||!ob||!read||!lr)')
rep('        ok=ok&&dev.TransitionBuffer(cmd,lb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,qb,BufferState::StorageRead)&&','''        if(update)ok=ok&&dev.TransitionBuffer(cmd,qb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,db,BufferState::StorageReadWrite)&&
            dev.BindComputePipeline(cmd,cache)&&dev.BindStorageBuffer(cmd,0,sb,0,scene.size()*4)&&
            dev.BindStorageBuffer(cmd,1,qb,0,queries.size()*4)&&dev.BindStorageBuffer(cmd,2,db,0,depthBytes)&&dev.Dispatch(cmd,(depthCount+63)/64,1,1);
        ok=ok&&dev.TransitionBuffer(cmd,db,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,lb,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,qb,BufferState::StorageRead)&&''')
rep('dev.BindStorageBuffer(cmd,0,sb,0,scene.size()*4)&&dev.BindStorageBuffer(cmd,1,qb,0,queries.size()*4)&&\n            dev.BindStorageBuffer(cmd,2,lb','dev.BindStorageBuffer(cmd,0,db,0,depthBytes)&&dev.BindStorageBuffer(cmd,1,qb,0,queries.size()*4)&&\n            dev.BindStorageBuffer(cmd,2,lb')
rep('    std::cout<<"GI_SCENE_GPU triangles="','    std::cout<<"GI_VISIBILITY resolution="<<res<<" filter="<<filter<<" depth_bytes="<<depthBytes<<" triangles="')
rep('for(auto b:{sb,pb,qb,lb,ob,read,lr})','for(auto b:{sb,pb,qb,lb,db,ob,read,lr})')
rep('if(argc!=4)return 2;','if(argc!=6)return 2;')
rep('auto sample=create(vk?shaders::kGiReceiverComputeGlsl:shaders::kGiReceiverComputeHlsl,s,4);','''auto cache=create(vk?shaders::kGiVisibilityBakeComputeGlsl:shaders::kGiVisibilityBakeComputeHlsl,b,3);
    auto sample=create(vk?shaders::kGiVisibilitySampleComputeGlsl:shaders::kGiVisibilitySampleComputeHlsl,s,4);''')
rep('if(!bake||!sample)','if(!bake||!cache||!sample)')
rep('bool ok=run(*device,bake,sample,argv[2],argv[3]);device->Destroy(bake);device->Destroy(sample);','bool ok=run(*device,bake,cache,sample,argv[2],argv[3],unsigned(std::stoi(argv[4])),unsigned(std::stoi(argv[5])));device->Destroy(bake);device->Destroy(cache);device->Destroy(sample);')
(p/"black_horizon_gi_visibility_gpu_tests.cpp").write_text(s,encoding="utf-8",newline="\n")
