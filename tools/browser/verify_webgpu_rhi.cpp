// Host-only ABI-shaped transport fake: links the actual C++ WebGPU backend.
// The JavaScript queue behavior is independently tested by verify_webgpu_shim;
// real browser execution belongs to the available-adapter smoke gate.
#include "apps/wasm/wasm_host_contract.h"
#include "rhi/rhi_webgpu.h"
#include "rhi/rhi_webgpu_abi.h"
#include <cmath>
#include <iostream>
#include <limits>
#include <vector>

using namespace black::rhi;
namespace {
int issued=11,completed=10,nextId=1,aborts=0,surfaceReleases=0,retireCalls=0,lastVertex=0,lastFragment=0;
std::uint32_t lastVertexBytes=0,lastFragmentBytes=0;
bool recording=false,failSignal=false,failSubmit=false,failUpdate=false;
std::uint32_t dynamicCapacity=0,writeOffset=0,writeBytes=0;
int updateCalls=0,updateId=0,instancePipelineCalls=0,probeReleases=0;
struct InstanceDraw {int indexes,count,first,buffer,page,offset;};
std::vector<InstanceDraw> instanceDraws;
std::vector<int> freed;
struct Retirement {int kind,id,fence;};
std::vector<Retirement> retirements;
void flushRetirements() {
    auto keep=retirements.begin();
    for(const auto& r:retirements) {
        if(r.fence>completed)*keep++=r;
        else if(r.kind==0)freed.push_back(r.id);
    }
    retirements.erase(keep,retirements.end());
}

int error(const char* msg){std::cerr<<"FAIL: "<<msg<<'\n';return 1;}
}
extern "C" {
int BE_WGPU_Ready(){return 1;}
int BE_WGPU_Configure(int,int){return 1;}
int BE_WGPU_Resize(int,int){return 1;}
int BE_WGPU_CopyLastError(char*,int){return 0;}
int BE_WGPU_DeviceErrorCount(){return 0;}
int BE_WGPU_CreateBuffer(std::uint32_t,int){return nextId++;}
int BE_WGPU_WriteBuffer(int,std::uint32_t,std::uint32_t){return 1;}
int BE_WGPU_CreateUpdateableBuffer(std::uint32_t bytes,int){dynamicCapacity=bytes;return nextId++;}
int BE_WGPU_UpdateBufferRange(int id,std::uint32_t offset,std::uint32_t,std::uint32_t bytes){
    ++updateCalls;updateId=id;writeOffset=offset;writeBytes=bytes;return failUpdate?0:1;
}
int BE_WGPU_CreateShaderModule(std::uint32_t,std::uint32_t){return nextId++;}
int BE_WGPU_ShaderValidationState(int){return 1;}
int BE_WGPU_CreatePipeline(int){return nextId++;}
int BE_WGPU_CreateStorageComputePipeline(int,std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t){return nextId++;}
int BE_WGPU_DispatchStorageCompute(int,std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t){recording=true;return 1;}
int BE_WGPU_DispatchStorageComputeIndirect(int,std::uint32_t,std::uint32_t,int,std::uint32_t){recording=true;return 1;}
int BE_WGPU_DrawIndexedIndirect(int,std::uint32_t,std::uint32_t,int,int){return recording?1:0;}
int BE_WGPU_SubmitStorageCompute(){return BE_WGPU_Submit();}
int BE_WGPU_CopyBufferRange(int,std::uint32_t,int,std::uint32_t,std::uint32_t){recording=true;return 1;}
int BE_WGPU_CreateSampledTexture2D(std::uint32_t,std::uint32_t,std::uint32_t,int){return nextId++;}
int BE_WGPU_CreateTexturedPipelineStages(int,int,std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t){return nextId++;}
int BE_WGPU_DrawIndexedTextured(int,int,int,int,int){return recording?1:0;}

int BE_WGPU_CopyBufferToSampledTexture2D(int,std::uint32_t,std::uint32_t,int,std::uint32_t){recording=true;return 1;}
void BE_WGPU_DestroySampledTexture2D(int){}

int fakeReadback=0,fakeReady=0;
int BE_WGPU_BeginBufferReadback(int,std::uint32_t,std::uint32_t){++issued;fakeReady=0;return fakeReadback=nextId++;}
int BE_WGPU_PollBufferReadback(int id,std::uint32_t,std::uint32_t){if(id!=fakeReadback)return -2;if(!fakeReady)return 0;fakeReadback=0;return 1;}
void BE_WGPU_CancelBufferReadback(int id){if(id==fakeReadback)fakeReadback=0;}

int BE_WGPU_CreatePipelineStages(int vs,int fs,std::uint32_t,std::uint32_t vsBytes,std::uint32_t,std::uint32_t fsBytes){
    lastVertex=vs;lastFragment=fs;lastVertexBytes=vsBytes;lastFragmentBytes=fsBytes;
    return nextId++;
}
int BE_WGPU_CreateInstancePipelineStages(int vs,int fs,std::uint32_t vp,std::uint32_t vb,std::uint32_t fp,std::uint32_t fb){
    ++instancePipelineCalls;return BE_WGPU_CreatePipelineStages(vs,fs,vp,vb,fp,fb);
}
void BE_WGPU_DestroyBuffer(int id){freed.push_back(id);}
void BE_WGPU_DestroyShaderModule(int){}
void BE_WGPU_DestroyPipeline(int){}
int BE_WGPU_BeginFrame(std::uint32_t,int,int,int){recording=true;return 1;}
int BE_WGPU_CreateInstanceProbeSurface(int w,int h){return w==64&&h==64;}
void BE_WGPU_ReleaseInstanceProbeSurface(){++probeReleases;}
int BE_WGPU_BeginInstanceProbeFrame(std::uint32_t ptr,int depth,int w,int h){return BE_WGPU_BeginFrame(ptr,depth,w,h);}
void BE_WGPU_SetPipeline(int){}
void BE_WGPU_SetVertexBuffer(int){}
void BE_WGPU_SetIndexBuffer(int){}
int BE_WGPU_DrawIndexed(int,int,int){return 1;}
int BE_WGPU_DrawIndexedInstanced(int index,int count,int first,int buffer,int page,int offset){
    instanceDraws.push_back({index,count,first,buffer,page,offset});return 1;
}
void BE_WGPU_AbortFrame(){recording=false;++aborts;}
int BE_WGPU_LastDrawCount(){return 0;}
void BE_WGPU_EndFrame(){}
int BE_WGPU_Submit(){if(failSubmit||!recording)return 0;recording=false;return ++issued;}
int BE_WGPU_Signal(){return failSignal||recording?0:++issued;}
int BE_WGPU_SubmittedFrames(){return issued;}
int BE_WGPU_CompletedFrames(){flushRetirements();return completed;}
int BE_WGPU_RequestReadback(int,int){return 0;}
double BE_WGPU_ReadbackResult(){return -2;}
int BE_WGPU_CreateDepth(int,int){return nextId++;}
void BE_WGPU_DestroyDepth(int){}
void BE_WGPU_RetireResource(int kind,int id){++retireCalls;retirements.push_back({kind,id,issued});}
void BE_WGPU_ReleaseSurface(){++surfaceReleases;}
void BE_WGPU_RetireUniformPage(int id){BE_WGPU_RetireResource(0,id);}
}
int main(){
    using namespace black::wasm;
    for(const auto& dims:{std::pair{-1,200},std::pair{320,0},std::pair{std::numeric_limits<int>::max(),200}})
        if(ValidInitialExtent(dims.first,dims.second))return error("signed initial extent accepted");
    if(!ValidInitialExtent(320,200))return error("normal extent rejected");
    float dt=.25f;
    for(double invalid:{-.05,std::numeric_limits<double>::quiet_NaN(),
        std::numeric_limits<double>::infinity(),-std::numeric_limits<double>::infinity()})
        if(TryFrameSeconds(invalid,dt)||dt!=.25f)return error("invalid dt mutated output");
    if(!TryFrameSeconds(0.,dt)||dt!=0.f||!TryFrameSeconds(1.,dt)||dt!=.05f)
        return error("zero/clamped timestep");
    DeviceDesc desc{};desc.surfaceWidth=320;desc.surfaceHeight=200;
    std::string err;auto device=CreateWebGPUDevice(desc,err);
    if(!device||device->CompletedValue()!=10)return error("existing queue baseline not adopted");
    BufferDesc bd{};bd.sizeBytes=16;bd.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);
    const auto buffer=device->CreateBuffer(bd);
    if(!buffer||device->Signal()!=12)return error("did not return actual Signal ordinal");
    device->Destroy(buffer);
    if(!freed.empty()||device->WaitForValue(12))return error("released before completion");
    completed=12;
    if(!device->WaitForValue(12)||freed.size()!=1||freed[0]!=1)return error("completion did not retire buffer");
    const auto swap=device->CreateSwapChain(desc);
    TextureDesc td{};td.width=320;td.height=200;td.format=TextureFormat::Depth32_Float;
    td.usage=static_cast<std::uint16_t>(TextureUsage::DepthStencil);
    const auto depth=device->CreateTexture(td);
    const float clear[4]={};
    const auto record=[&](){
        const auto cmd=device->BeginCommandList();
        if(!cmd||device->Signal()!=0||!device->BeginRenderPass(cmd,swap,depth,clear))
            return CommandListHandle{};
        device->EndRenderPass(cmd);device->EndCommandList(cmd);return cmd;
    };
    issued+=2; // other renderer/marker advanced the shared queue.
    auto cmd=record();
    if(!cmd||device->Submit(cmd)!=15)return error("C++ Submit invented independent ordinal");
    completed=14;if(device->CompletedValue()!=14||device->WaitForValue(15))return error("false completion");
    completed=15;if(!device->WaitForValue(15))return error("actual completion rejected");
    failSignal=true;if(device->Signal()!=0||issued!=15)return error("failed Signal issued a serial");
    failSignal=false;cmd=record();
    failSubmit=true;
    if(!cmd||device->Submit(cmd)!=0||issued!=15||aborts!=1||recording)return error("failed submit did not abort");
    failSubmit=false;
    if(device->Signal()!=16)return error("queue recovery Signal");
    completed=16;
    // Removal while recording must wait for successful queue submission,
    // even after EndCommandList. Abort retires only already queued work.
    const auto recorded=device->CreateBuffer(bd);
    cmd=record();
    const int before=retireCalls;
    device->Destroy(recorded);
    if(retireCalls!=before||device->Signal()!=0||device->BeginCommandList())return error("recorded resource retired or replaced too early");
    if(device->Submit(cmd)!=17||retireCalls!=before+1)return error("submitted recording did not publish retirement");
    device->CompletedValue();
    if(freed.size()!=1)return error("recorded resource retired before queue proof");
    completed=17;device->CompletedValue();
    if(freed.size()!=2)return error("submitted retirement not completed");
    const auto abandoned=device->CreateBuffer(bd);
    cmd=record();device->Destroy(abandoned);
    if(!device->AbortCommandList(cmd))return error("explicit abort rejected");
    device->CompletedValue();
    if(freed.size()!=3)return error("aborted recording did not retire its resource");
    const char vertexCode[]="@vertex fn customVertex()->@builtin(position) vec4<f32>{return vec4<f32>(0,0,0,1);}";
    const char fragmentCode[]="@fragment fn customFragment()->@location(0) vec4<f32>{return vec4<f32>(1,0,0,1);}";
    const auto vs=device->CreateShader(ShaderStage::Vertex,vertexCode,sizeof(vertexCode),"customVertex","wgsl");
    const auto fs=device->CreateShader(ShaderStage::Pixel,fragmentCode,sizeof(fragmentCode)-1,"customFragment","wgsl");
    if(!vs||!fs||device->CreateShader(static_cast<ShaderStage>(255),vertexCode,sizeof(vertexCode),"bad","wgsl")||
       device->CreateShader(ShaderStage::Vertex,vertexCode,sizeof(vertexCode),"bad name","wgsl"))
        return error("independent shader source/stage/entry validation");
    PipelineDesc pd{};pd.vertexShader=fs;pd.pixelShader=vs;
    if(device->CreatePipeline(pd))return error("mismatched shader stages accepted");
    pd.vertexShader=vs;pd.pixelShader=fs;
    const auto pipe=device->CreatePipeline(pd);
    if(!pipe||lastVertex==lastFragment||lastVertexBytes!=12||lastFragmentBytes!=14)
        return error("independent module and entry transport");
    pd.normalStreamV1=true;
    if(device->CreatePipeline(pd))return error("unqualified pipeline layout accepted");
    const auto live=device->CreateBuffer(bd);
    if(!live)return error("live object fixture");
    const int finalCalls=retireCalls;
    device.reset();
    flushRetirements();
    if(retireCalls!=finalCalls+5||surfaceReleases!=1||freed.size()!=4)
        return error("live buffer/depth and surface not retired at device teardown");
    auto updateDevice=CreateWebGPUDevice(desc,err);
    if(!updateDevice||!updateDevice->SupportsBufferUpdates()||updateDevice->SupportsCompletionWait()||
       !updateDevice->SupportsInstanceStream()||!updateDevice->SupportsQueueOrderedInstanceUpdateV1())
        return error("instance/update capability without synchronous wait");
    BufferDesc dynamic=bd;dynamic.sizeBytes=15;dynamic.persistentMap=true;
    const std::uint8_t payload[15]={};
    dynamic.initialData=payload;
    if(updateDevice->CreateBuffer(dynamic))return error("DeviceLocal persistentMap accepted");
    dynamic.residency=MemoryResidency::Sparse;
    if(updateDevice->CreateBuffer(dynamic))return error("sparse updates accepted");
    dynamic.residency=MemoryResidency::Readback;
    if(updateDevice->CreateBuffer(dynamic))return error("readback updates accepted");
    dynamic.residency=MemoryResidency::HostVisible;
    dynamic.usage=static_cast<std::uint16_t>(BufferUsage::Storage);
    if(updateDevice->CreateBuffer(dynamic))return error("GPU-writable shadow accepted");
    dynamic.usage=bd.usage;
    const auto update=updateDevice->CreateBuffer(dynamic);
    if(!update||dynamicCapacity!=15||updateCalls!=1||writeOffset!=0||writeBytes!=15)
        return error("odd-sized initial data did not use update transport");
    const int id=updateId;
    if(!updateDevice->UpdateBuffer(update,3,payload,7)||updateId!=id||
        writeOffset!=3||writeBytes!=7||updateCalls!=2)
        return error("byte offset and size were not transported");
    if(updateDevice->UpdateBuffer(update,14,payload,2)||updateDevice->UpdateBuffer(update,0,nullptr,1)||
       updateDevice->UpdateBuffer(update,0,payload,0)||
       updateDevice->UpdateBuffer(update,std::numeric_limits<std::uint64_t>::max(),payload,1)||
       updateCalls!=2)return error("invalid span reached upload transport");
    failUpdate=true;
    if(updateDevice->UpdateBuffer(update,0,payload,4)||updateCalls!=3)
        return error("failed upload did not propagate");
    failUpdate=false;
    const auto staticBuffer=updateDevice->CreateBuffer(bd);
    if(!staticBuffer||updateDevice->UpdateBuffer(staticBuffer,0,payload,4))
        return error("non-updateable buffer accepted");
    const auto updateSwap=updateDevice->CreateSwapChain(desc);
    const auto updateCmd=updateDevice->BeginCommandList();
    if(!updateSwap||!updateCmd||updateDevice->UpdateBuffer(update,0,payload,4)||
       updateCalls!=3||!updateDevice->AbortCommandList(updateCmd))
        return error("pending encoder did not prohibit update");
    if(!updateDevice->UpdateBuffer(update,14,payload,1)||updateCalls!=4)
        return error("tail byte update after abort refused");
    updateDevice->Destroy(update);
    if(updateDevice->UpdateBuffer(update,0,payload,4)||updateCalls!=4)
        return error("stale handle accepted");
    DeviceDesc probeDesc{};probeDesc.surfaceWidth=probeDesc.surfaceHeight=64;
    auto inst=CreateWebGPUInstanceProbeDevice(probeDesc,err);
    if(!inst)return error("isolated probe creation");
    const auto probeSwap=inst->CreateSwapChain(probeDesc);
    td.width=td.height=64;const auto probeDepth=inst->CreateTexture(td);
    const auto ivs=inst->CreateShader(ShaderStage::Vertex,vertexCode,sizeof(vertexCode),"customVertex","wgsl");
    const auto ifs=inst->CreateShader(ShaderStage::Pixel,fragmentCode,sizeof(fragmentCode),"customFragment","wgsl");
    PipelineDesc ipd{};ipd.vertexShader=ivs;ipd.pixelShader=ifs;
    const auto ip=inst->CreateInstancePipelineV1(ipd);
    const auto ordinary=inst->CreatePipeline(ipd);
    BufferDesc stream=bd;stream.sizeBytes=256;stream.residency=MemoryResidency::HostVisible;stream.persistentMap=true;
    const auto matrices=inst->CreateBuffer(stream);
    stream.residency=MemoryResidency::DeviceLocal;stream.persistentMap=false;
    stream.sizeBytes=72;const auto vbuf=inst->CreateBuffer(stream);
    stream.usage=static_cast<std::uint16_t>(BufferUsage::Index);stream.sizeBytes=12;
    const auto ibuf=inst->CreateBuffer(stream);
    if(!probeSwap||!probeDepth||!ip||!ordinary||!matrices||!vbuf||!ibuf||instancePipelineCalls!=1)
        return error("instance layout fixture");
    const auto start=[&](PipelineHandle p,BufferHandle b,std::uint32_t stride){
        auto cmd=inst->BeginCommandList();
        if(!cmd||!inst->BeginRenderPass(cmd,probeSwap,probeDepth,clear))return CommandListHandle{};
        float wvp[16]{};
        inst->SetPipeline(cmd,p);inst->SetPushConstants(cmd,wvp,sizeof(wvp));
        inst->BindVertexBuffer(cmd,vbuf,24);inst->BindIndexBuffer(cmd,ibuf);
        inst->BindInstanceBuffer(cmd,b,stride);return cmd;
    };
    auto icmd=start(ip,{},0);
    if(!icmd)return error("instance command");
    float matrix[16]{};
    const int preUseCalls=updateCalls;
    if(inst->UpdateBuffer(matrices,0,matrix,64)||
       inst->QueueOrderedInstanceUpdateV1(icmd,matrices,1,matrix,64)||
       !inst->QueueOrderedInstanceUpdateV1(icmd,matrices,64,matrix,64)||
       updateCalls!=preUseCalls+1||writeOffset!=64||writeBytes!=64)
        return error("pre-use ordered matrix upload did not preserve generic pending refusal/bounds");
    inst->BindInstanceBuffer(icmd,matrices,64);
    if(inst->QueueOrderedInstanceUpdateV1(icmd,matrices,0,matrix,64)||updateCalls!=preUseCalls+1)
        return error("late matrix upload altered an unsubmitted binding");
    inst->DrawIndexedInstanced(icmd,3,2,1);inst->DrawIndexedInstanced(icmd,3,1,3);
    if(instanceDraws.size()!=2||instanceDraws[0].count!=2||instanceDraws[0].first!=1||
       instanceDraws[1].first!=3||instanceDraws[1].buffer!=instanceDraws[0].buffer||
       instanceDraws[0].offset!=0||instanceDraws[1].offset!=256)
        return error("native firstInstance/one-uniform-slot-per-draw transport");
    inst->EndRenderPass(icmd);inst->EndCommandList(icmd);
    const auto firstFence=inst->Submit(icmd);
    if(!firstFence||inst->CompletedValue()>=firstFence)return error("expected previous frame still pending");
    icmd=start(ip,{},0);
    if(!icmd||!inst->QueueOrderedInstanceUpdateV1(icmd,matrices,192,matrix,64)||
       updateCalls!=preUseCalls+2||writeOffset!=192)
        return error("queue-ordered reuse refused prior in-flight frame");
    inst->BindInstanceBuffer(icmd,matrices,64);
    if(!inst->AbortCommandList(icmd))return error("ordered recording abort");
    const int beforeInvalid=issued;
    icmd=start(ip,matrices,64);inst->DrawIndexedInstanced(icmd,3,2,3);
    inst->EndRenderPass(icmd);inst->EndCommandList(icmd);
    if(inst->Submit(icmd)||issued!=beforeInvalid||instanceDraws.size()!=2)
        return error("out of range instance read reached API");
    icmd=start(ordinary,matrices,64);inst->DrawIndexedInstanced(icmd,3,1,0);
    inst->EndRenderPass(icmd);inst->EndCommandList(icmd);
    if(inst->Submit(icmd)||instanceDraws.size()!=2)return error("ordinary pipeline accepted real stream");
    icmd=start(ordinary,{},0);inst->DrawIndexedInstanced(icmd,3,4,0);
    inst->EndRenderPass(icmd);inst->EndCommandList(icmd);
    if(!inst->Submit(icmd)||instanceDraws.size()!=3||instanceDraws[2].count!=4||instanceDraws[2].buffer!=0)
        return error("ordinary repeat fallback did not use one native draw");
    inst->Destroy(matrices);
    icmd=start(ip,matrices,64);inst->DrawIndexedInstanced(icmd,3,1,0);
    inst->EndRenderPass(icmd);inst->EndCommandList(icmd);
    if(inst->Submit(icmd)||instanceDraws.size()!=3)return error("stale matrix handle accepted");
    inst.reset();
    if(probeReleases!=1||surfaceReleases!=1)return error("probe unconfigured normal canvas");
    auto computeDevice=CreateWebGPUDevice(desc,err);
    if(!computeDevice)return error("headless compute device");
    // Standalone compute is explicitly advertised, not broad native parity.
    auto cs=computeDevice->CreateShader(ShaderStage::Compute,"compute",7,"transform","wgsl");
    ComputeStorageBindingDesc layout[]={{1,StorageBufferAccess::ReadOnly},{4,StorageBufferAccess::ReadWrite}};
    ComputePipelineDesc cp{cs,layout,2};
    if(!computeDevice->SupportsStorageComputeV1()||computeDevice->SupportsCompute()||computeDevice->SupportsStorageBuffers())return error("compute scope");
    auto compute=computeDevice->CreateComputePipeline(cp);
    layout[1].binding=1;if(computeDevice->CreateComputePipeline(cp))return error("duplicate binding");
    layout[1].binding=4;
    BufferDesc sb{};sb.sizeBytes=64;sb.usage=static_cast<std::uint16_t>(BufferUsage::StorageReadOnly);
    auto input=computeDevice->CreateBuffer(sb);sb.usage=static_cast<std::uint16_t>(BufferUsage::Storage);
    auto output=computeDevice->CreateBuffer(sb);
    auto computeCmd=computeDevice->BeginCommandList();
    if(!compute||!input||!output||!computeCmd||!computeDevice->BindComputePipeline(computeCmd,compute)||
       computeDevice->Dispatch(computeCmd,1,1,1)||computeDevice->BindStorageBuffer(computeCmd,4,input,0,64)||
       computeDevice->BindStorageBuffer(computeCmd,1,input,4,60)||!computeDevice->BindStorageBuffer(computeCmd,1,input,0,64)||
       !computeDevice->BindStorageBuffer(computeCmd,4,output,0,64)||!computeDevice->Dispatch(computeCmd,1,1,1)||
       computeDevice->BindStorageBuffer(computeCmd,1,output,0,64)||!computeDevice->Dispatch(computeCmd,1,1,1))
        return error("storage compute binding snapshot");
    computeDevice->EndCommandList(computeCmd);if(!computeDevice->Submit(computeCmd))return error("storage compute submit");
    computeDevice->Destroy(compute);computeDevice->Destroy(input);computeDevice->Destroy(output);
    BufferDesc indirectDesc{};indirectDesc.sizeBytes=16;indirectDesc.usage=static_cast<std::uint16_t>(BufferUsage::IndirectArgs);
    auto dimArgs=computeDevice->CreateBuffer(indirectDesc);
    computeCmd=computeDevice->BeginCommandList();
    if(!dimArgs||!computeDevice->SupportsStorageComputeIndirectV1()||!computeDevice->BindComputePipeline(computeCmd,computeDevice->CreateComputePipeline(cp))||
       !computeDevice->BindStorageBuffer(computeCmd,1,computeDevice->CreateBuffer(sb),0,64)||
       !computeDevice->BindStorageBuffer(computeCmd,4,computeDevice->CreateBuffer(sb),0,64)||
       computeDevice->DispatchIndirect(computeCmd,dimArgs,4)||!computeDevice->TransitionBuffer(computeCmd,dimArgs,BufferState::IndirectArgument)||
       computeDevice->DispatchIndirect(computeCmd,dimArgs,2)||computeDevice->DispatchIndirect(computeCmd,dimArgs,8)||
       !computeDevice->DispatchIndirect(computeCmd,dimArgs,4))return error("indirect dispatch state and range");
    computeDevice->EndCommandList(computeCmd);if(!computeDevice->Submit(computeCmd))return error("indirect dispatch submit");
    auto other=CreateWebGPUDevice(desc,err);
    const auto mixedSwap=computeDevice->CreateSwapChain(desc);auto mixedDepth=computeDevice->CreateTexture(td);
    PipelineDesc mixedPd{};
    mixedPd.vertexShader=computeDevice->CreateShader(ShaderStage::Vertex,vertexCode,sizeof(vertexCode),"customVertex","wgsl");
    mixedPd.pixelShader=computeDevice->CreateShader(ShaderStage::Pixel,fragmentCode,sizeof(fragmentCode),"customFragment","wgsl");
    auto mixedGraphics=computeDevice->CreatePipeline(mixedPd);
    auto mixedVertex=computeDevice->CreateBuffer(bd);
    BufferDesc mixedIndexDesc{};mixedIndexDesc.sizeBytes=12;mixedIndexDesc.usage=static_cast<std::uint16_t>(BufferUsage::Index);
    auto mixedIndex=computeDevice->CreateBuffer(mixedIndexDesc);
    BufferDesc mixedArgsDesc{};mixedArgsDesc.sizeBytes=84;mixedArgsDesc.usage=static_cast<std::uint16_t>(BufferUsage::IndirectArgs)|static_cast<std::uint16_t>(BufferUsage::Storage);
    auto mixedArgs=computeDevice->CreateBuffer(mixedArgsDesc);
    auto mixedCompute=computeDevice->CreateComputePipeline(cp);
    auto mixedInput=computeDevice->CreateBuffer(sb);
    computeCmd=computeDevice->BeginCommandList();
    if(!other||!mixedSwap||!mixedDepth||!mixedGraphics||!mixedVertex||!mixedIndex||!mixedArgs||
       !mixedCompute||!mixedInput||!computeCmd||other->BeginCommandList()||
       !computeDevice->BindComputePipeline(computeCmd,mixedCompute)||
       !computeDevice->BindStorageBuffer(computeCmd,1,mixedInput,0,64)||
       !computeDevice->BindStorageBuffer(computeCmd,4,mixedArgs,0,84)||
       !computeDevice->TransitionBuffer(computeCmd,mixedArgs,BufferState::IndirectArgument)||
       !computeDevice->Dispatch(computeCmd,1,1,1)||computeDevice->DispatchIndirect(computeCmd,mixedArgs,4)||
       !computeDevice->TransitionBuffer(computeCmd,mixedArgs,BufferState::IndirectArgument)||
       !computeDevice->BeginRenderPass(computeCmd,mixedSwap,mixedDepth,clear))return error("mixed encoder/ownership or state invalidation");
    const float mixedIdentity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    computeDevice->SetPipeline(computeCmd,mixedGraphics);
    computeDevice->SetPushConstants(computeCmd,mixedIdentity,sizeof(mixedIdentity));
    computeDevice->BindVertexBuffer(computeCmd,mixedVertex,24);computeDevice->BindIndexBuffer(computeCmd,mixedIndex);
    if(computeDevice->DrawIndexedIndirect(computeCmd,mixedArgs,2,4,20)||
       computeDevice->DrawIndexedIndirect(computeCmd,mixedArgs,4,5,20)||
       !computeDevice->DrawIndexedIndirect(computeCmd,mixedArgs,4,4,20))
        return error("indirect draw bounds");
    computeDevice->EndRenderPass(computeCmd);computeDevice->EndCommandList(computeCmd);
    if(!computeDevice->Submit(computeCmd))return error("mixed compute/render submit");
    const auto otherCmd=other->BeginCommandList();
    if(!otherCmd||!other->AbortCommandList(otherCmd))return error("shared encoder owner not released");
    other.reset();
    // A uniform can be CPU-owned, but may never be a copy destination.
    ComputeStorageBindingDesc ub{6,StorageBufferAccess::ReadOnly,false,true};
    auto uniformPipeline=computeDevice->CreateComputePipeline({cs,&ub,1});
    BufferDesc ubd{};ubd.sizeBytes=16;ubd.usage=static_cast<std::uint16_t>(BufferUsage::Uniform)|static_cast<std::uint16_t>(BufferUsage::CopySource)|static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    ubd.residency=MemoryResidency::HostVisible;ubd.persistentMap=true;
    auto uniformBuffer=computeDevice->CreateBuffer(ubd);
    BufferDesc cbd{};cbd.sizeBytes=32;cbd.usage=static_cast<std::uint16_t>(BufferUsage::CopySource)|static_cast<std::uint16_t>(BufferUsage::CopyDestination);
    auto transfer=computeDevice->CreateBuffer(cbd);
    computeCmd=computeDevice->BeginCommandList();
    if(!computeDevice->SupportsComputeUniformTransferV1()||!uniformPipeline||!uniformBuffer||!transfer||
       !computeCmd||!computeDevice->BindComputePipeline(computeCmd,uniformPipeline)||
       computeDevice->BindStorageBuffer(computeCmd,6,uniformBuffer,0,16)||
       !computeDevice->BindComputeUniformBuffer(computeCmd,6,uniformBuffer)||!computeDevice->Dispatch(computeCmd,1,1,1)||
       computeDevice->CopyBuffer(computeCmd,uniformBuffer,0,transfer,8,16)||
       computeDevice->TransitionBuffer(computeCmd,uniformBuffer,BufferState::CopyDestination)||
       !computeDevice->TransitionBuffer(computeCmd,uniformBuffer,BufferState::CopySource)||
       !computeDevice->TransitionBuffer(computeCmd,transfer,BufferState::CopyDestination)||
       computeDevice->CopyBuffer(computeCmd,uniformBuffer,2,transfer,8,12)||
       !computeDevice->CopyBuffer(computeCmd,uniformBuffer,0,transfer,8,16)||
       computeDevice->BeginBufferReadbackV1(transfer,0,32))return error("uniform and copy scope");
    computeDevice->EndCommandList(computeCmd);if(!computeDevice->Submit(computeCmd))return error("transfer submit");
    std::uint8_t readback[32]{};
    if(computeDevice->BeginBufferReadbackV1(transfer,4,32)||!computeDevice->BeginBufferReadbackV1(transfer,0,32)||
       computeDevice->BeginBufferReadbackV1(transfer,0,32)||computeDevice->PollBufferReadbackV1(readback,28)!=-2||
       computeDevice->PollBufferReadbackV1(readback,32)!=0)return error("readback pending/invalid state");
    fakeReady=1;
    if(computeDevice->PollBufferReadbackV1(readback,32)!=1||computeDevice->PollBufferReadbackV1(readback,32)!=-2||
       !computeDevice->BeginBufferReadbackV1(transfer,0,32))return error("readback consume/reuse");
    computeDevice->CancelBufferReadbackV1();if(fakeReadback||computeDevice->PollBufferReadbackV1(readback,32)!=-2)return error("readback cancel");
    TextureDesc sampledDesc{};sampledDesc.width=3;sampledDesc.height=2;sampledDesc.mipLevels=2;
    sampledDesc.format=TextureFormat::RGBA8_Unorm;
    sampledDesc.usage=static_cast<std::uint16_t>(TextureUsage::Sampled)|static_cast<std::uint16_t>(TextureUsage::CopyDestination);
    auto sampledTex=computeDevice->CreateTexture(sampledDesc);
    sampledDesc.mipLevels=3;
    if(computeDevice->CreateTexture(sampledDesc))return error("invalid texture mip count");
    BufferDesc uploadDesc{};uploadDesc.sizeBytes=768;uploadDesc.residency=MemoryResidency::HostVisible;
    uploadDesc.usage=static_cast<std::uint16_t>(BufferUsage::CopySource);
    auto upload=computeDevice->CreateBuffer(uploadDesc);
    ComputeStorageBindingDesc textureBinding{3,StorageBufferAccess::ReadOnly,true,false};
    auto sampledPipeline=computeDevice->CreateComputePipeline({cs,&textureBinding,1});
    computeCmd=computeDevice->BeginCommandList();
    if(!computeDevice->SupportsSampledComputeTextureUploadV1()||!sampledTex||!upload||!sampledPipeline||
       !computeCmd||computeDevice->CopyBufferToTexture2DMipV1(computeCmd,upload,0,256,sampledTex,0)||
       !computeDevice->TransitionBuffer(computeCmd,upload,BufferState::CopySource)||
       !computeDevice->TransitionTexture(computeCmd,sampledTex,TextureState::CopyDestination)||
       computeDevice->CopyBufferToTexture2DMipV1(computeCmd,upload,4,256,sampledTex,0)||
       computeDevice->CopyBufferToTexture2DMipV1(computeCmd,upload,0,256,sampledTex,2)||
       !computeDevice->CopyBufferToTexture2DMipV1(computeCmd,upload,0,256,sampledTex,0)||
       !computeDevice->CopyBufferToTexture2DMipV1(computeCmd,upload,512,256,sampledTex,1)||
       !computeDevice->BindComputePipeline(computeCmd,sampledPipeline)||
       computeDevice->BindComputeSampledTexture2D(computeCmd,3,sampledTex)||
       !computeDevice->TransitionTexture(computeCmd,sampledTex,TextureState::ShaderRead)||
       !computeDevice->BindComputeSampledTexture2D(computeCmd,3,sampledTex)||
       !computeDevice->TransitionTexture(computeCmd,sampledTex,TextureState::CopyDestination)||
       computeDevice->Dispatch(computeCmd,1,1,1)||
       !computeDevice->TransitionTexture(computeCmd,sampledTex,TextureState::ShaderRead)||
       !computeDevice->Dispatch(computeCmd,1,1,1))return error("sampled texture upload/state/binding");
    computeDevice->Destroy(sampledTex);
    computeDevice->EndCommandList(computeCmd);if(!computeDevice->Submit(computeCmd))return error("sampled compute submit");
    sampledDesc.mipLevels=2;sampledTex=computeDevice->CreateTexture(sampledDesc);
    PipelineDesc texturedPd=mixedPd;texturedPd.texcoordStreamV1=true;texturedPd.sampledColorTextureV1=true;
    auto texturedPipeline=computeDevice->CreatePipeline(texturedPd);
    texturedPd.texcoordStreamV1=false;
    if(computeDevice->CreatePipeline(texturedPd))return error("texture without UV layout");
    texturedPd.texcoordStreamV1=true;
    if(computeDevice->CreateInstancePipelineV1(texturedPd))return error("unsupported textured instancing");
    BufferDesc uvDesc{};uvDesc.sizeBytes=24;uvDesc.usage=static_cast<std::uint16_t>(BufferUsage::Vertex);
    auto uvBuffer=computeDevice->CreateBuffer(uvDesc);
    computeCmd=computeDevice->BeginCommandList();
    if(!sampledTex||!texturedPipeline||!uvBuffer||!computeCmd||
       !computeDevice->TransitionTexture(computeCmd,sampledTex,TextureState::ShaderRead)||
       !computeDevice->BeginRenderPass(computeCmd,mixedSwap,mixedDepth,clear))return error("textured preview setup");
    computeDevice->SetPipeline(computeCmd,texturedPipeline);computeDevice->SetPushConstants(computeCmd,mixedIdentity,sizeof(mixedIdentity));
    computeDevice->BindVertexBuffer(computeCmd,mixedVertex,24);computeDevice->BindIndexBuffer(computeCmd,mixedIndex);
    if(computeDevice->BindTexcoordBufferV1(computeCmd,uvBuffer,12)||computeDevice->BindSampledColorTextureV1(computeCmd,mixedDepth)||
       !computeDevice->BindTexcoordBufferV1(computeCmd,uvBuffer,8)||!computeDevice->BindSampledColorTextureV1(computeCmd,sampledTex))
        return error("textured preview bindings");
    computeDevice->DrawIndexed(computeCmd,3);
    computeDevice->EndRenderPass(computeCmd);computeDevice->EndCommandList(computeCmd);
    if(!computeDevice->Submit(computeCmd))return error("textured draw submit");
    computeDevice.reset();
    std::cout<<"PASS: textured ordinary pipeline UV stream and sampled texture binding\n";
    std::cout<<"PASS: sampled RGBA8 mip upload, texture state and typed binding snapshot\n";
    std::cout<<"PASS: compute uniform binding, aligned GPU copy, asynchronous readback request/poll/cancel\n";
    std::cout<<"PASS: mixed compute/render recording, GPU arguments, explicit state invalidation and shared encoder ownership\n";
    std::cout<<"PASS: standalone storage compute command recording and frozen binding snapshot\n";
    std::cout<<"PASS: actual C++ backend shared queue/retirement, independent stages, byte ranges, explicit instance pipeline, firstInstance native transport, pre-use queue ordering/late-write rejection, invalid range/stale abort and isolated probe ownership; signed host input\n";
}
