"""Historical GI migration for its original pre-mode6/7 source snapshot.

Modern main already contains the feature; never reapply this migration there.
With no arguments this script only validates the original anchors.
"""
import argparse
from pathlib import Path
import sys


def prepare_edit(source, path, replacements):
    for old, new in replacements:
        count = source.count(old)
        if count != 1:
            raise ValueError(f"{path}: expected one historical anchor, found {count}")
        source = source.replace(old, new)
    return source


def plan(root, finish_only=False):
    candidates = {}

    def edit(path, replacements):
        target = root / path
        source = candidates.get(target)
        if source is None:
            source = target.read_text(encoding="utf-8")
        candidates[target] = prepare_edit(source, path, replacements)

    if not finish_only:
        edit('engine/rhi/rhi_vulkan.cpp', [
            ('#include "../shaders/black_horizon_gi_publication_sources.h"',
             '#include "../shaders/black_horizon_gi_publication_sources.h"\n#include "../shaders/black_horizon_gi_fast_receiver_sources.h"'),
            ('static const std::uint32_t kGiUpdateTransportComputeSpirv[] =',
             'static const std::uint32_t kGiVisibilityComputeSpirv[] =\n#include "generated/black_horizon_gi_visibility_comp.h"\n;\nstatic const std::uint32_t kGiFastReceiverComputeSpirv[] =\n#include "generated/black_horizon_gi_fast_receiver_comp.h"\n;\nstatic const std::uint32_t kGiUpdateTransportComputeSpirv[] ='),
            ('        if (!spirv && stage == ShaderStage::Compute &&\n                   length == std::strlen(black::horizon::shaders::kGiUpdateTransportComputeGlsl) &&',
             '        if (!spirv && stage == ShaderStage::Compute &&\n                   length == std::strlen(black::horizon::shaders::kGiVisibilityComputeGlsl) &&\n                   std::memcmp(text,black::horizon::shaders::kGiVisibilityComputeGlsl,length)==0) {\n            spirv=kGiVisibilityComputeSpirv;\n            spirvWords=sizeof(kGiVisibilityComputeSpirv)/sizeof(std::uint32_t);\n        }\n        if (!spirv && stage == ShaderStage::Compute &&\n                   length == std::strlen(black::horizon::shaders::kGiFastReceiverComputeGlsl) &&\n                   std::memcmp(text,black::horizon::shaders::kGiFastReceiverComputeGlsl,length)==0) {\n            spirv=kGiFastReceiverComputeSpirv;\n            spirvWords=sizeof(kGiFastReceiverComputeSpirv)/sizeof(std::uint32_t);\n        }\n        if (!spirv && stage == ShaderStage::Compute &&\n                   length == std::strlen(black::horizon::shaders::kGiUpdateTransportComputeGlsl) &&'),
        ])
        edit('engine/black_horizon_gi_live_update.h', [
            ('#include "black_horizon_gi_update.h"',
             '#include "black_horizon_gi_pipeline_schedule.h"\n#include "shaders/black_horizon_gi_fast_receiver_sources.h"'),
            ('    GiUpdateScheduleV1 schedule_;\n    Words params_,requested_,job_,publishedParams_,failedParams_;',
             '    GiPipelineScheduleV1<4> schedule_;\n    Words params_;\n    using Energy=std::array<unsigned,42>;\n    Energy requested_{},job_{},publishedParams_{},failedParams_{};\n    bool failed_=false,fast_=false,maskBuilt_=false,maskRecorded_=false;'),
            ('    B scene_{},queries_{},lobes_{},receivers_{},status_{},read_{},slots_[2]{},paramsGpu_{};',
             '    B scene_{},queries_{},lobes_{},receivers_{},mask_{},status_{},read_[4]{},slots_[2]{},paramsGpu_{};'),
            ('    P bake_{},sample_{},pack_{},scan_{};',
             '    P bake_{},sample_{},pack_{},scan_{},visibility_{};'),
            ('tableBytes_=0,pendingFence_=0,revision_=0;',
             'tableBytes_=0,revision_=0;'),
            ('const unsigned rc[]{first,size,0,0}',
             'const unsigned rc[]{first,size,offset_,unsigned(tableBytes_/4)}'),
            ('probe?B{}:Upload(pc)',
             '(probe||fast_)?B{}:Upload(pc)'),
            ('(!probe&&!b.pack)',
             '(!probe&&!fast_&&!b.pack)'),
            ('for(auto p:{bake_,sample_,pack_,scan_})',
             'for(auto p:{bake_,sample_,pack_,scan_,visibility_})'),
            ('std::span<const LocalLightV1> lights){\n        if(dev_',
             'std::span<const LocalLightV1> lights,bool fast=false){\n        if(dev_'),
            ('initialLights_.assign(lights.begin(),lights.end());params_.assign(params.begin(),params.end());requested_=params_;job_=params_;publishedParams_=params_;',
             'initialLights_.assign(lights.begin(),lights.end());params_.assign(params.begin(),params.end());fast_=fast;\n        for(unsigned i=0;i<14;++i)for(unsigned c=0;c<3;++c)requested_[i*3+c]=params_[params_[6]+i*8+4+c];\n        job_=publishedParams_=requested_;'),
            ('lobes_=Make(lobeBytes_,rw);receivers_=Make(receiverBytes_,rw);',
             'lobes_=Make(lobeBytes_,rw);\n        if(fast_)mask_=Make(count_*4ull,rw);else receivers_=Make(receiverBytes_,rw);'),
            ('status_=Make(4,rw);read_=Make(4,std::uint16_t(rhi::BufferUsage::CopyDestination),nullptr,rhi::MemoryResidency::Readback);',
             'status_=Make(4,rw);\n        for(auto& slot:read_)slot=Make(4,std::uint16_t(rhi::BufferUsage::CopyDestination),nullptr,rhi::MemoryResidency::Readback);'),
            ('sample_=Pipeline(shaders::kGiUpdateReceiverComputeHlsl,shaders::kGiUpdateReceiverComputeGlsl,s);\n        pack_=Pipeline(shaders::kGiPackComputeHlsl,shaders::kGiPackComputeGlsl,b);',
             'sample_=fast_?Pipeline(shaders::kGiFastReceiverComputeHlsl,shaders::kGiFastReceiverComputeGlsl,s):Pipeline(shaders::kGiUpdateReceiverComputeHlsl,shaders::kGiUpdateReceiverComputeGlsl,s);\n        if(fast_)visibility_=Pipeline(shaders::kGiVisibilityComputeHlsl,shaders::kGiVisibilityComputeGlsl,b);else pack_=Pipeline(shaders::kGiPackComputeHlsl,shaders::kGiPackComputeGlsl,b);'),
            ('return scene_&&queries_&&lobes_&&receivers_&&status_&&read_&&slots_[0]&&slots_[1]&&bake_&&sample_&&pack_&&scan_&&Configs();',
             'return scene_&&queries_&&lobes_&&status_&&read_[0]&&read_[1]&&read_[2]&&read_[3]&&slots_[0]&&slots_[1]&&bake_&&sample_&&scan_&&(fast_?(mask_&&visibility_):(receivers_&&pack_))&&Configs();'),
            ('        Words desired=params_;',
             '        Energy desired{};'),
            ('auto& l=lights[lightMap_[i]];unsigned p=desired[6]+i*8;\n            for(unsigned c=0;c<3;++c)desired[p+4+c]',
             'auto& l=lights[lightMap_[i]];\n            for(unsigned c=0;c<3;++c)desired[i*3+c]'),
            ('requested_=std::move(desired);failedParams_.clear();',
             'requested_=desired;failed_=false;'),
            ('        if(pendingFence_&&completed>=pendingFence_){\n            unsigned errors=UINT32_MAX;auto before=Published();\n            if(!dev_->ReadBuffer(read_,0,&errors,4)||!schedule_.Complete(pendingFence_,completed,errors==0))return false;\n            pendingFence_=0;\n            if(errors){failedParams_=job_;std::cout<<"GI_LIVE rejected="<<errors<<std::endl;}\n            if(Published()!=before){publishedParams_=job_;copyNeeded_=true;std::cout<<"GI_LIVE published="<<Published()<<std::endl;}\n        }\n        if(!schedule_.Building()&&requested_!=publishedParams_&&requested_!=failedParams_){',
             '        while(schedule_.PendingCount()&&completed>=schedule_.OldestFence()){\n            unsigned errors=UINT32_MAX;auto before=Published();\n            if(!dev_->ReadBuffer(read_[schedule_.OldestStatusSlot()],0,&errors,4)||!schedule_.Complete(schedule_.OldestFence(),completed,errors==0))return false;\n            if(errors){failedParams_=job_;failed_=true;std::cout<<"GI_LIVE rejected="<<errors<<std::endl;}\n            if(Published()!=before){publishedParams_=job_;copyNeeded_=true;std::cout<<"GI_LIVE published="<<Published()<<std::endl;}\n        }\n        if(!schedule_.Building()&&requested_!=publishedParams_&&(!failed_||requested_!=failedParams_)){'),
            ('rhi::BufferDesc b{};b.sizeBytes=requested_.size()*4ull;b.usage=ro;b.initialData=requested_.data();',
             'auto data=params_;for(unsigned i=0;i<14;++i)for(unsigned c=0;c<3;++c)data[data[6]+i*8+4+c]=requested_[i*3+c];\n            rhi::BufferDesc b{};b.sizeBytes=data.size()*4ull;b.usage=ro;b.initialData=data.data();'),
            ('recorded_={};copyRecorded_=false;',
             'recorded_={};copyRecorded_=false;maskRecorded_=false;'),
            ('        auto range=schedule_.Next(probeBudget,receiverBudget);if(!range.count)return true;',
             '        if(fast_&&!maskBuilt_){\n            if(!transition(scene_,State::StorageRead)||!transition(queries_,State::StorageRead)||!transition(mask_,State::StorageReadWrite)||\n                !dev_->BindComputePipeline(cmd,visibility_)||!bind(0,scene_,sceneBytes_)||!bind(1,queries_,queryBytes_)||!bind(2,mask_,count_*4ull)||\n                !dev_->Dispatch(cmd,(count_+63)/64,1,1))return false;\n            maskRecorded_=true;\n        }\n        if(!fast_&&schedule_.PendingCount())return true;\n        auto range=schedule_.Next(probeBudget,receiverBudget);if(!range.count)return true;\n        auto read=read_[schedule_.NextStatusSlot()];'),
            ('        }else{\n            ok=ok&&transition(queries_,State::StorageRead)&&transition(lobes_,State::StorageRead)&&transition(receivers_,State::StorageReadWrite)',
             '        }else if(fast_){\n            ok=ok&&transition(queries_,State::StorageRead)&&transition(lobes_,State::StorageRead)&&transition(mask_,State::StorageRead)&&transition(dst,State::StorageReadWrite)&&\n                dev_->BindComputePipeline(cmd,sample_)&&bind(0,mask_,count_*4ull)&&bind(1,queries_,queryBytes_)&&bind(2,lobes_,lobeBytes_)&&bind(3,dst,tableBytes_)&&bind(4,cfg.range,16)&&dev_->Dispatch(cmd,(range.count+63)/64,1,1);\n        }else{\n            ok=ok&&transition(queries_,State::StorageRead)&&transition(lobes_,State::StorageRead)&&transition(receivers_,State::StorageReadWrite)'),
            ('transition(read_,State::CopyDestination)&&dev_->CopyBuffer(cmd,status_,0,read_,0,4)&&transition(read_,State::HostRead)',
             'transition(read,State::CopyDestination)&&dev_->CopyBuffer(cmd,status_,0,read,0,4)&&transition(read,State::HostRead)'),
            ('pendingFence_=fence;recorded_={};',
             'recorded_={};'),
            ('        if(copyRecorded_){',
             '        if(maskRecorded_){maskBuilt_=true;maskRecorded_=false;}\n        if(copyRecorded_){'),
        ])
        edit('engine/renderer.h', [
            ('    std::vector<std::uint32_t> nativeGiLiveSnapshotV1;',
             '    std::vector<std::uint32_t> nativeGiLiveSnapshotV1;\n    bool nativeGiLiveOptimizedV1=false;'),
        ])
        edit('engine/renderer.cpp', [
            ('    horizon::GiLiveUpdateV1 giLive_;',
             '    horizon::GiLiveUpdateV1 giLive_;\n    bool giLiveOptimized_=false;'),
            ('giLiveSnapshot_=options.nativeGiLiveSnapshotV1;',
             'giLiveSnapshot_=options.nativeGiLiveSnapshotV1;giLiveOptimized_=options.nativeGiLiveOptimizedV1;'),
            ('giLive_.Init(*device,giLiveSnapshot_,giSurfaceTable_,scene.LocalLightsV1())',
             'giLive_.Init(*device,giLiveSnapshot_,giSurfaceTable_,scene.LocalLightsV1(),giLiveOptimized_)'),
        ])
    edit('tests/project_horizon_manifest_capture.cpp', [
        ('bool giRuntime=false,giHalfControl=false;',
         'bool giRuntime=false,giHalfControl=false,giRapid=false;'),
        ("giRoom[0]!='5')||!pointLen",
         "giRoom[0]!='5'&&giRoom[0]!='6'&&giRoom[0]!='7')||!pointLen"),
        ("(benchmark&&giRoom[0]!='4'&&giRoom[0]!='5')",
         "(benchmark&&giRoom[0]!='4'&&giRoom[0]!='5'&&giRoom[0]!='6'&&giRoom[0]!='7')"),
        ("giRuntime=giRoom[0]=='4';giHalfControl=giRoom[0]=='5';",
         "giRapid=giRoom[0]=='7';giRuntime=giRoom[0]=='4'||giRoom[0]=='6'||giRapid;giHalfControl=giRoom[0]=='5';\n        options.nativeGiLiveOptimizedV1=giRoom[0]=='6'||giRapid;"),
        ('if(giRuntime&&i==warmup){auto next=localLights;for(auto& l:next)l.intensityCandela*=.5f;if(!scene.SetLocalLightsV1(next))return 1;}',
         'if(giRuntime&&(i==warmup||(giRapid&&(i==warmup+4||i==warmup+8)))){auto next=localLights;float factor=giRapid?(i==warmup?.25f:i==warmup+4?.75f:.5f):.5f;for(auto& l:next)l.intensityCandela*=factor;if(!scene.SetLocalLightsV1(next))return 1;}'),
        ('if(giRuntime&&frame==1){auto next=localLights;for(auto& l:next)l.intensityCandela*=.5f;if(!scene.SetLocalLightsV1(next))return 1;}',
         'if(giRuntime&&(frame==1||(giRapid&&(frame==5||frame==9)))){auto next=localLights;float factor=giRapid?(frame==1?.25f:frame==5?.75f:.5f):.5f;for(auto& l:next)l.intensityCandela*=factor;if(!scene.SetLocalLightsV1(next))return 1;}'),
    ])
    return candidates


def main(argv=None, *, finish_only=False):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true", help="Apply only to the original historical snapshot after all anchor checks")
    args = parser.parse_args(argv)
    root = Path(__file__).resolve().parents[1]
    try:
        # Validate all inputs before changing even one file.
        candidates = plan(root, finish_only=finish_only)
    except (OSError, ValueError) as error:
        print(f"Historical migration not applicable: {error}", file=sys.stderr)
        return 1
    if args.apply:
        for path, content in candidates.items():
            path.write_text(content, encoding="utf-8", newline="\n")
        print(f"Applied historical GI migration to {len(candidates)} files.")
    else:
        print(f"Historical anchor checks passed for {len(candidates)} files; no files changed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
