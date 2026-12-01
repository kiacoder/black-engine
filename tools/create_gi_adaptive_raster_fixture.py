from pathlib import Path
p=Path(__file__).resolve().parents[1]/"tests"
s=(p/"black_horizon_gi_surface_gpu_tests.cpp").read_text()
a=s.index("static bool renderSurface(");b=s.index("static bool run(",a)
f=s[a:b].replace("unsigned mode,const std::string& output","unsigned mode,unsigned refined,const std::string& output").replace("kGiSurfacePixel","kGiAdaptiveSurfacePixel").replace("const unsigned cfg[]{side,extent,mode,0,","const unsigned cfg[]{side,extent,mode,refined,")
prefix=s[:a].replace("black_horizon_gi_surface_sources.h","black_horizon_gi_adaptive_surface_sources.h")
main=s[s.index("int main("):s.index("    const ComputeStorageBindingDesc b[]=",s.index("int main("))]
main+=r'''
    std::ifstream file(argv[2],std::ios::binary);unsigned h[3]{};
    if(!file.read(reinterpret_cast<char*>(h),sizeof(h))||h[0]!=0x47494131u||h[1]>16384||
       h[2]!=(4096+h[1])*4+16384)return 1;
    Words words(h[2]);if(!file.read(reinterpret_cast<char*>(words.data()),words.size()*4)||file.peek()!=EOF)return 1;
    for(unsigned i=0;i<4096+h[1];++i)for(unsigned c=0;c<3;++c)
        if(!std::isfinite(real(words[4*i+c]))||real(words[4*i+c])<0)return 1;
    for(unsigned i=(4096+h[1])*4;i<words.size();++i)if(words[i]!=UINT32_MAX&&words[i]>=h[1])return 1;
    BufferDesc b{};b.sizeBytes=words.size()*4;b.usage=std::uint16_t(BufferUsage::StorageReadOnly);b.initialData=words.data();b.residency=MemoryResidency::DeviceLocal;
    auto cache=device->CreateBuffer(b);if(!cache)return 1;
    bool ok=renderSurface(*device,cache,64,128,1,h[1],std::string(argv[3])+"_adaptive128")&&
        renderSurface(*device,cache,64,128,2,h[1],std::string(argv[3])+"_metal128")&&
        renderSurface(*device,cache,64,1024,1,h[1],std::string(argv[3])+"_adaptive1024");
    device->Destroy(cache);return ok?0:1;
}
'''
(p/"black_horizon_gi_adaptive_raster_tests.cpp").write_text(prefix+f+main,encoding="utf-8",newline="\n")
