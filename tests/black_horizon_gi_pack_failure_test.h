// Native GPU packing failure-path oracle. No scene fixture dependency.
static bool packFailureOracle(IDevice& dev,ComputePipelineHandle pack){
    constexpr unsigned count=12,offset=5,total=offset+count*4+7;
    const auto bits=[](float f){return std::bit_cast<unsigned>(f);};
    Words records(count*24,0),seed(total,0xdeadbeefu),expected=seed;
    for(unsigned i=0;i<count;++i){
        auto p=i*24;records[p]=bits(.25f);records[p+4]=bits(.5f);records[p+1]=bits(.125f);
        records[p+7]=bits(.5f);records[p+11]=4;
    }
    records[1*24+7]=0;records[1*24+11]=0; // valid zero coverage
    records[2*24+3]=1; // failed traversal
    records[3*24+7]=0x7fc00000u; // NaN coverage
    records[4*24+7]=bits(-.1f);
    records[5*24+7]=bits(1.1f);
    records[6*24+11]=9;
    records[7*24+11]=0;
    records[8*24]=bits(-1.f);
    records[9*24+4]=0x7f800000u;
    records[10*24+1]=0x7fc00000u;
    records[11*24+4]=bits(1.e7f);
    for(unsigned i=0;i<count;++i){
        auto p=offset+i*4;expected[p]=i==0?bits(.75f):0;
        expected[p+1]=i==0?bits(.125f):0;expected[p+2]=0;
        expected[p+3]=i==0?260u:i==1?0u:0x80000000u;
    }
    const unsigned cfg[]{count,0,offset,total};
    const auto ro=std::uint16_t(BufferUsage::StorageReadOnly)|std::uint16_t(BufferUsage::CopyDestination);
    const auto rw=std::uint16_t(BufferUsage::Storage)|std::uint16_t(BufferUsage::CopySource)|std::uint16_t(BufferUsage::CopyDestination);
    auto make=[&](std::uint64_t size,std::uint16_t usage,MemoryResidency residency,const void* initial=nullptr){
        BufferDesc b{};b.sizeBytes=size;b.usage=usage;b.residency=residency;b.initialData=initial;return dev.CreateBuffer(b);
    };
    auto src=make(records.size()*4,ro,MemoryResidency::DeviceLocal,records.data());
    auto config=make(sizeof(cfg),ro,MemoryResidency::DeviceLocal,cfg);
    auto dst=make(seed.size()*4,rw,MemoryResidency::DeviceLocal,seed.data());
    auto read=make(seed.size()*4,std::uint16_t(BufferUsage::CopyDestination),MemoryResidency::Readback);
    if(!src||!config||!dst||!read)return false;
    auto cmd=dev.BeginCommandList();if(!cmd)return false;
    bool ok=dev.TransitionBuffer(cmd,src,BufferState::StorageRead)&&dev.TransitionBuffer(cmd,config,BufferState::StorageRead)&&
        dev.TransitionBuffer(cmd,dst,BufferState::StorageReadWrite)&&dev.BindComputePipeline(cmd,pack)&&
        dev.BindStorageBuffer(cmd,0,src,0,records.size()*4)&&dev.BindStorageBuffer(cmd,1,config,0,sizeof(cfg))&&
        dev.BindStorageBuffer(cmd,2,dst,0,seed.size()*4)&&dev.Dispatch(cmd,1,1,1)&&
        dev.TransitionBuffer(cmd,dst,BufferState::CopySource)&&dev.TransitionBuffer(cmd,read,BufferState::CopyDestination)&&
        dev.CopyBuffer(cmd,dst,0,read,0,seed.size()*4)&&dev.TransitionBuffer(cmd,read,BufferState::HostRead);
    dev.EndCommandList(cmd);if(!ok)return false;
    auto fence=dev.Submit(cmd);if(!fence||!dev.WaitForValue(fence))return false;
    Words actual(total);ok=dev.ReadBuffer(read,0,actual.data(),actual.size()*4)&&actual==expected;
    for(auto b:{src,config,dst,read})dev.Destroy(b);
    std::cout<<"GI_PACK_FAILURE valid=1 zero_coverage=1 rejected=10 guard_words=12 exact="<<ok<<std::endl;
    return ok;
}
