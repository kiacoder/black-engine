"""Native pack fixture derived from the exact room receiver test."""
from pathlib import Path
p=Path(__file__).resolve().parents[1]/"tests"
s=(p/"black_horizon_gi_room_gpu_tests.cpp").read_text()
def rep(a,b):
    global s
    assert s.count(a)==1,(a,s.count(a))
    s=s.replace(a,b)
rep('#include "shaders/black_horizon_gi_receiver_sources.h"','#include "shaders/black_horizon_gi_receiver_sources.h"\n#include "shaders/black_horizon_gi_pack_sources.h"\n#include "black_horizon_gi_surface_table.h"')
rep('ComputePipelineHandle sample,const char* path,const char* output','ComputePipelineHandle sample,ComputePipelineHandle pack,const char* path,const char* output,const char* reference,unsigned start')
rep('    const unsigned count=queries[0];','''    const unsigned count=queries[0];
    std::ifstream ref(reference,std::ios::binary|std::ios::ate);
    if(!ref||ref.tellg()!=1803012)return false;
    Words expected(1803012/4);ref.seekg(0);
    if(!ref.read(reinterpret_cast<char*>(expected.data()),expected.size()*4)||
        !ValidateGiSurfaceTableV1(expected,5)||start+count>112640)return false;
    const unsigned offset=193+4*start;
    Words seed=expected;
    for(unsigned i=offset;i<offset+count*4;++i)seed[i]=0xdeadbeefu;
    const std::uint64_t compactBytes=seed.size()*4ull;
    constexpr unsigned batch=8192;''')
rep('    auto lr=make(lbytes,std::uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);','''    auto lr=make(lbytes,std::uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);
    auto cb=make(compactBytes,rw|std::uint16_t(BufferUsage::CopyDestination),MemoryResidency::DeviceLocal,seed.data());
    auto cr=make(compactBytes,std::uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);
    std::vector<BufferHandle> configs;
    for(unsigned i=0;i<count;i+=batch){
        const unsigned cfg[]={(std::min)(batch,count-i),i,offset+i*4,unsigned(seed.size())};
        configs.push_back(make(sizeof(cfg),ro,MemoryResidency::DeviceLocal,cfg));
        if(!configs.back())return false;
    }''')
rep('if(!sb||!pb||!qb||!lb||!ob||!read||!lr)','if(!sb||!pb||!qb||!lb||!ob||!read||!lr||!cb||!cr)')
rep('dev.Dispatch(cmd,(count+63)/64,1,1)&&dev.EndGpuTimestamp(cmd,GpuTimestampScope::Compute)&&','''dev.Dispatch(cmd,(count+63)/64,1,1)&&
            dev.TransitionBuffer(cmd,ob,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,cb,BufferState::StorageReadWrite)&&
            dev.BindComputePipeline(cmd,pack);
        for(unsigned i=0;i<configs.size();++i){
            ok=ok&&dev.BindComputePipeline(cmd,pack)&&dev.TransitionBuffer(cmd,configs[i],BufferState::StorageRead)&&
                dev.BindStorageBuffer(cmd,0,ob,0,bytes)&&dev.BindStorageBuffer(cmd,1,configs[i],0,16)&&
                dev.BindStorageBuffer(cmd,2,cb,0,compactBytes)&&dev.Dispatch(cmd,((std::min)(batch,count-i*batch)+63)/64,1,1);
        }
        ok=ok&&dev.EndGpuTimestamp(cmd,GpuTimestampScope::Compute)&&
            dev.TransitionBuffer(cmd,cb,BufferState::CopySource)&&dev.TransitionBuffer(cmd,cr,BufferState::CopyDestination)&&
            dev.CopyBuffer(cmd,cb,0,cr,0,compactBytes)&&dev.TransitionBuffer(cmd,cr,BufferState::HostRead)&&''')
rep('    unsigned invalid=0,badProbes=0,lit=0,dark=0;','''    Words compact(seed.size());
    if(!dev.ReadBuffer(cr,0,compact.data(),compactBytes)||!ValidateGiSurfaceTableV1(compact,5))return false;
    unsigned packErrors=0,previousDifferences=0;
    for(unsigned i=0;i<compact.size();++i){
        if(i<offset||i>=offset+count*4){if(compact[i]!=seed[i])++packErrors;}
        if(compact[i]!=expected[i])++previousDifferences;
    }
    for(unsigned i=0;i<count;++i){
        const unsigned p=i*24,q=offset+i*4;
        const bool valid=out[p+3]==0&&real(out[p+7])>0;
        for(unsigned c=0;c<3;++c){
            const auto v=std::bit_cast<unsigned>(valid?real(out[p+c])+real(out[p+4+c]):0.f);
            if(compact[q+c]!=v)++packErrors;
        }
        if(compact[q+3]!=(valid?(256u|out[p+11]):0u))++packErrors;
    }
    std::cout<<"GI_PACK samples="<<count<<" batches="<<configs.size()<<" full_table_bytes="<<compactBytes
        <<" oracle_word_errors="<<packErrors<<" previous_table_word_differences="<<previousDifferences<<std::endl;
    if(packErrors)return false;
    std::ofstream packed(std::string(output)+".charts",std::ios::binary);
    packed.write(reinterpret_cast<const char*>(compact.data()),compactBytes);
    if(!packed)return false;
    unsigned invalid=0,badProbes=0,lit=0,dark=0;''')
rep('    for(auto b:{sb,pb,qb,lb,ob,read,lr})dev.Destroy(b);','    for(auto b:configs)dev.Destroy(b);\n    for(auto b:{sb,pb,qb,lb,ob,read,lr,cb,cr})dev.Destroy(b);')
rep('int main(int argc,char** argv){','#include "black_horizon_gi_pack_failure_test.h"\nint main(int argc,char** argv){')
rep('    if(argc!=4)return 2;','    if(argc!=6)return 2;')
rep('    if(!bake||!sample){std::cerr<<device->LastError();return 1;}','''    auto pack=create(vk?shaders::kGiPackComputeGlsl:shaders::kGiPackComputeHlsl,b,3);
    if(!bake||!sample||!pack){std::cerr<<device->LastError();return 1;}''')
rep('bool ok=run(*device,bake,sample,argv[2],argv[3]);device->Destroy(bake);device->Destroy(sample);return ok?0:1;','bool ok=packFailureOracle(*device,pack)&&run(*device,bake,sample,pack,argv[2],argv[3],argv[4],unsigned(std::stoul(argv[5])));device->Destroy(bake);device->Destroy(sample);device->Destroy(pack);return ok?0:1;')
(p/"black_horizon_gi_pack_gpu_tests.cpp").write_text(s,encoding="utf-8",newline="\n")
