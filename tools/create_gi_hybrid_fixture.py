from pathlib import Path
p=Path(__file__).resolve().parents[1]/"tests"
s=(p/"black_horizon_gi_visibility_gpu_tests.cpp").read_text()
def rep(a,b):
    global s
    assert s.count(a)==1,(a,s.count(a))
    s=s.replace(a,b)
rep('#include "shaders/black_horizon_gi_visibility_sources.h"','#include "shaders/black_horizon_gi_visibility_sources.h"\n#include "shaders/black_horizon_gi_hybrid_sources.h"')
rep('filter>1','filter>3')
rep('std::bit_cast<unsigned>(.005f),filter','std::bit_cast<unsigned>(filter==0?.02f:filter==1?.10f:filter==2?.30f:.60f),filter')
rep('dev.BindStorageBuffer(cmd,0,db,0,depthBytes)','dev.BindStorageBuffer(cmd,0,sb,0,scene.size()*4)')
rep('dev.BindStorageBuffer(cmd,3,ob,0,bytes)&&','dev.BindStorageBuffer(cmd,3,ob,0,bytes)&&dev.BindStorageBuffer(cmd,4,db,0,depthBytes)&&')
rep('std::uint64_t nodes=0,triangles=0;','std::uint64_t nodes=0,triangles=0,fallback=0,fast=0;')
rep('nodes+=out[p+16];triangles+=out[p+17];','nodes+=out[p+16];triangles+=out[p+17];fallback+=out[p+18];fast+=out[p+19];')
rep('<<" receiver_node_tests="<<nodes','<<" fallback="<<fallback<<" fast="<<fast<<" receiver_node_tests="<<nodes')
rep('GI_VISIBILITY resolution=','GI_HYBRID resolution=')
rep('const ComputeStorageBindingDesc s[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadOnly},{3,StorageBufferAccess::ReadWrite}};','const ComputeStorageBindingDesc s[]={{0,StorageBufferAccess::ReadOnly},{1,StorageBufferAccess::ReadOnly},{2,StorageBufferAccess::ReadOnly},{3,StorageBufferAccess::ReadWrite},{4,StorageBufferAccess::ReadOnly}};')
rep('auto sample=create(vk?shaders::kGiVisibilitySampleComputeGlsl:shaders::kGiVisibilitySampleComputeHlsl,s,4);','auto sample=create(vk?shaders::kGiHybridComputeGlsl:shaders::kGiHybridComputeHlsl,s,5);')
(p/"black_horizon_gi_hybrid_gpu_tests.cpp").write_text(s,encoding="utf-8",newline="\n")
