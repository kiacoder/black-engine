from pathlib import Path
p=Path(__file__).resolve().parents[1]
def edit(path,edits):
    path=p/path;s=path.read_text()
    for a,b in edits:
        assert s.count(a)==1,(str(path),a,s.count(a));s=s.replace(a,b)
    path.write_text(s,encoding="utf-8",newline="\n")
edit("tools/generate_gi_fast_receiver_sources.py",[
('out+="}\\n";path=root/"black_horizon_gi_fast_receiver_sources.h"',r'''for lang in ("Hlsl","Glsl"):
    h=lang=="Hlsl"
    src=(root/"black_horizon_gi_update_sources.h").read_text()
    s=re.search(r'kGiUpdateTransportCompute'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',src,re.S).group(1)
    if h:s="StructuredBuffer<uint> lightEnergy:register(t3);\n"+s
    else:s=s.replace("#version 450","#version 450\nlayout(std430,set=0,binding=4) readonly buffer LightEnergy {uint lightEnergy[];};",1)
    assert s.count("read3(light+4u)")==1
    s=s.replace("read3(light+4u)","V3(F(lightEnergy[l*3u]),F(lightEnergy[l*3u+1u]),F(lightEnergy[l*3u+2u]))")
    out+=f'inline constexpr char kGiFastTransportCompute{lang}[] = R"BH({s})BH";\n'
out+="}\n";path=root/"black_horizon_gi_fast_receiver_sources.h"''')
])
edit("tools/compile_gi_fast_receiver_shader.py",[
('("FastReceiver","black_horizon_gi_fast_receiver"))','("FastReceiver","black_horizon_gi_fast_receiver"),("FastTransport","black_horizon_gi_fast_transport"))')
])
edit("engine/rhi/rhi_vulkan.cpp",[
("static const std::uint32_t kGiVisibilityComputeSpirv[] =",'''static const std::uint32_t kGiFastTransportComputeSpirv[] =
#include "generated/black_horizon_gi_fast_transport_comp.h"
;
static const std::uint32_t kGiVisibilityComputeSpirv[] ='''),
("        if (!spirv && stage == ShaderStage::Compute &&\n                   length == std::strlen(black::horizon::shaders::kGiVisibilityComputeGlsl) &&",'''        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiFastTransportComputeGlsl) &&
                   std::memcmp(text,black::horizon::shaders::kGiFastTransportComputeGlsl,length)==0) {
            spirv=kGiFastTransportComputeSpirv;
            spirvWords=sizeof(kGiFastTransportComputeSpirv)/sizeof(std::uint32_t);
        }
        if (!spirv && stage == ShaderStage::Compute &&
                   length == std::strlen(black::horizon::shaders::kGiVisibilityComputeGlsl) &&''')
])
edit("engine/black_horizon_gi_live_update.h",[
("slots_[2]{},paramsGpu_{};","slots_[2]{},paramsGpu_{},staticParams_{};"),
("static constexpr unsigned probeBudget=64,receiverBudget=4096;","static constexpr unsigned probeBudget=64;\n    unsigned ReceiverBudget()const noexcept{return fast_?16384u:4096u;}"),
("budget=probe?probeBudget:receiverBudget","budget=probe?probeBudget:ReceiverBudget()"),
("if(fast_)mask_=Make(count_*4ull,rw);else receivers_=Make(receiverBytes_,rw);","if(fast_){mask_=Make(count_*4ull,rw);staticParams_=Upload(params);}else receivers_=Make(receiverBytes_,rw);"),
("bake_=Pipeline(shaders::kGiUpdateTransportComputeHlsl,shaders::kGiUpdateTransportComputeGlsl,t);","const rhi::ComputeStorageBindingDesc ft[]={{0,A::ReadOnly},{1,A::ReadOnly},{2,A::ReadWrite},{3,A::ReadOnly},{4,A::ReadOnly}};\n        bake_=fast_?Pipeline(shaders::kGiFastTransportComputeHlsl,shaders::kGiFastTransportComputeGlsl,ft):Pipeline(shaders::kGiUpdateTransportComputeHlsl,shaders::kGiUpdateTransportComputeGlsl,t);"),
("(fast_?(mask_&&visibility_)","(fast_?(mask_&&visibility_&&staticParams_)"),
('''            auto data=params_;for(unsigned i=0;i<14;++i)for(unsigned c=0;c<3;++c)data[data[6]+i*8+4+c]=requested_[i*3+c];
            rhi::BufferDesc b{};b.sizeBytes=data.size()*4ull;b.usage=ro;b.initialData=data.data();
            paramsGpu_=dev_->CreateBuffer(b);if(!paramsGpu_)return false;''','''            rhi::BufferDesc b{};b.usage=ro;
            Words data;
            if(fast_){b.sizeBytes=requested_.size()*4ull;b.initialData=requested_.data();}
            else{data=params_;for(unsigned i=0;i<14;++i)for(unsigned c=0;c<3;++c)data[data[6]+i*8+4+c]=requested_[i*3+c];b.sizeBytes=data.size()*4ull;b.initialData=data.data();}
            paramsGpu_=dev_->CreateBuffer(b);if(!paramsGpu_)return false;'''),
("schedule_.Next(probeBudget,receiverBudget)","schedule_.Next(probeBudget,ReceiverBudget())"),
("receiverCfg_[range.first/receiverBudget]","receiverCfg_[range.first/ReceiverBudget()]"),
('''            ok=ok&&transition(paramsGpu_,State::StorageRead)&&transition(lobes_,State::StorageReadWrite)&&
                dev_->BindComputePipeline(cmd,bake_)&&bind(0,scene_,sceneBytes_)&&bind(1,paramsGpu_,params_.size()*4ull)&&bind(2,lobes_,lobeBytes_)&&bind(3,cfg.range,16)&&dev_->Dispatch(cmd,range.count,1,1);''','''            auto input=fast_?staticParams_:paramsGpu_;
            ok=ok&&transition(input,State::StorageRead)&&transition(paramsGpu_,State::StorageRead)&&transition(lobes_,State::StorageReadWrite)&&
                dev_->BindComputePipeline(cmd,bake_)&&bind(0,scene_,sceneBytes_)&&bind(1,input,params_.size()*4ull)&&bind(2,lobes_,lobeBytes_)&&bind(3,cfg.range,16);
            if(fast_)ok=ok&&bind(4,paramsGpu_,requested_.size()*4ull);
            ok=ok&&dev_->Dispatch(cmd,range.count,1,1);''')
])
edit("tests/project_horizon_manifest_capture.cpp",[
("i==warmup+4||i==warmup+8","i==warmup+4||i==warmup+16"),
("frame==5||frame==9","frame==5||frame==17")
])
print("Compact light updates and enlarged receiver batches installed.")
