#include "fbx_motion_import.h"
#include "ufbx.h"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <utility>
namespace black {
namespace {
constexpr std::size_t MaxFile=128u*1024u*1024u;
constexpr std::size_t MaxMemory=256u*1024u*1024u;
constexpr std::size_t MaxNodes=8192, MaxClips=256, MaxKeys=2'000'000;
constexpr double MaxClipSeconds=3600.0;
using OwnedScene=std::unique_ptr<ufbx_scene,decltype(&ufbx_free_scene)>;
bool ConvertMatrix(const ufbx_matrix& source,math::Mat4& dest) {
    // ufbx columns transform column vectors; transpose to engine row vectors.
    dest.values={};
    for(std::size_t i=0;i<4;++i) {
        const auto col=source.cols[i];
        const double xyz[]{col.x,col.y,col.z};
        for(std::size_t j=0;j<3;++j) {
            if(!std::isfinite(xyz[j])||std::abs(xyz[j])>std::numeric_limits<float>::max()) return false;
            dest.at(static_cast<int>(i),static_cast<int>(j))=static_cast<float>(xyz[j]);
        }
    }
    dest.at(3,3)=1.0f;
    return true;
}
bool ReadPose(const ufbx_scene& scene,std::vector<ImportedMotionNodeV1>& output,std::string& error) {
    if(!scene.nodes.count||scene.nodes.count>MaxNodes) {
        error="FBX pose node limit exceeded"; return false;
    }
    std::vector<ImportedMotionNodeV1> draft;
    draft.reserve(scene.nodes.count);
    std::map<std::uint32_t,std::uint32_t> indices;
    for(std::size_t i=0;i<scene.nodes.count;++i) {
        const auto* node=scene.nodes.data[i];
        if(!node||!indices.emplace(node->typed_id,static_cast<std::uint32_t>(i)).second) {
            error="FBX pose has duplicate or invalid node identity"; return false;
        }
    }
    for(const auto* node:scene.nodes) {
        ImportedMotionNodeV1 dst;
        dst.sourceId=node->typed_id;
        if(node->name.length>4096) {error="FBX node name too long"; return false;}
        if(node->name.length) dst.name.assign(node->name.data,node->name.length);
        if(node->parent) {
            auto parent=indices.find(node->parent->typed_id);
            if(parent==indices.end()||parent->first==dst.sourceId) {
                error="FBX pose parent is invalid"; return false;
            }
            dst.parentIndex=parent->second;
        }
        dst.mesh=node->mesh!=nullptr;
        dst.bone=node->bone!=nullptr;
        dst.camera=node->camera!=nullptr;
        dst.light=node->light!=nullptr;
        if(!ConvertMatrix(node->node_to_parent,dst.local)||
           !ConvertMatrix(node->node_to_world,dst.world)||
           !ConvertMatrix(node->geometry_to_world,dst.geometryWorld)) {
            error="FBX node transform is nonfinite or outside engine numeric range"; return false;
        }
        draft.push_back(std::move(dst));
    }
    output=std::move(draft);
    return true;
}
std::string ParseError(const ufbx_error& e) {
    char message[512]{};
    ufbx_format_error(message,sizeof(message),&e);
    return std::string("FBX motion: ")+message;
}
}
struct FbxMotionSourceV1::Impl {
    OwnedScene scene{nullptr,&ufbx_free_scene};
    std::vector<ImportedMotionNodeV1> rest;
    std::vector<ImportedMotionClipV1> clips;
};
bool FbxMotionSourceV1::Load(const std::wstring& path,std::string& error) {
    try {
        std::ifstream input(std::filesystem::path(path),std::ios::binary|std::ios::ate);
        const auto length=input.tellg();
        if(!input||length<=0||static_cast<std::uint64_t>(length)>MaxFile) {
            error="FBX motion source missing, empty, or too large"; return false;
        }
        std::vector<char> bytes(static_cast<std::size_t>(length));
        input.seekg(0);
        if(!input.read(bytes.data(),static_cast<std::streamsize>(bytes.size()))) {
            error="FBX motion source read failed"; return false;
        }
        ufbx_load_opts opts{};
        opts.file_format=UFBX_FILE_FORMAT_FBX;
        opts.ignore_geometry=true;
        opts.ignore_embedded=true;
        opts.load_external_files=false;
        opts.node_depth_limit=128;
        opts.temp_allocator.memory_limit=MaxMemory;
        opts.result_allocator.memory_limit=MaxMemory;
        opts.index_error_handling=UFBX_INDEX_ERROR_HANDLING_ABORT_LOADING;
        opts.target_axes=ufbx_axes_right_handed_y_up;
        opts.target_unit_meters=1.0;
        ufbx_error e{};
        auto next=std::make_shared<Impl>();
        next->scene.reset(ufbx_load_memory(bytes.data(),bytes.size(),&opts,&e));
        if(!next->scene) { error=ParseError(e); return false; }
        const auto& scene=*next->scene;
        if(scene.metadata.file_format!=UFBX_FILE_FORMAT_FBX||scene.anim_stacks.count>MaxClips) {
            error="FBX motion format or clip count invalid"; return false;
        }
        std::size_t keys=0;
        for(const auto* curve:scene.anim_curves) {
            if(!curve||curve->keyframes.count>MaxKeys-keys) {
                error="FBX animated curve budget exceeded"; return false;
            }
            keys+=curve->keyframes.count;
            double prior=-std::numeric_limits<double>::infinity();
            for(const auto& key:curve->keyframes) {
                if(!std::isfinite(key.time)||key.time<=prior||!std::isfinite(key.value)||
                   !std::isfinite(key.left.dx)||!std::isfinite(key.left.dy)||
                   !std::isfinite(key.right.dx)||!std::isfinite(key.right.dy)||
                   key.interpolation<UFBX_INTERPOLATION_CONSTANT_PREV||
                   key.interpolation>UFBX_INTERPOLATION_CUBIC) {
                    error="FBX invalid animation key or tangent";return false;
                }
                prior=key.time;
            }
        }
        if(!ReadPose(scene,next->rest,error)) return false;
        for(const auto* clip:scene.anim_stacks) {
            if(!clip||!clip->anim||clip->name.length>4096||
               !std::isfinite(clip->time_begin)||!std::isfinite(clip->time_end)) {
                error="FBX animation clip metadata invalid"; return false;
            }
            const double duration=clip->time_end-clip->time_begin;
            if(duration<0||duration>MaxClipSeconds||!std::isfinite(duration)) {
                error="FBX clip duration outside allowed range"; return false;
            }
            ImportedMotionClipV1 info;
            if(clip->name.length) info.name.assign(clip->name.data,clip->name.length);
            info.startSeconds=clip->time_begin;
            info.durationSeconds=duration;
            next->clips.push_back(std::move(info));
        }
        impl_=std::move(next); error.clear(); return true;
    } catch(const std::exception&) {
        error="FBX motion source allocation or file access failed"; return false;
    }
}
const std::vector<ImportedMotionNodeV1>& FbxMotionSourceV1::RestPose() const noexcept {
    static const std::vector<ImportedMotionNodeV1> empty;
    return impl_?impl_->rest:empty;
}
const std::vector<ImportedMotionClipV1>& FbxMotionSourceV1::Clips() const noexcept {
    static const std::vector<ImportedMotionClipV1> empty;
    return impl_?impl_->clips:empty;
}
bool FbxMotionSourceV1::CurveSchedule(std::size_t clip,FbxCurveScheduleV1& output,std::string& error) const {
    try {
        if(!impl_||clip>=impl_->clips.size()) {error="FBX curve schedule clip invalid";return false;}
        const auto& info=impl_->clips[clip];
        const auto* stack=impl_->scene->anim_stacks.data[clip];
        FbxCurveScheduleV1 draft;
        draft.layered=stack->layers.count>1;
        std::set<const ufbx_anim_curve*> curves;
        for(const auto* layer:stack->layers) {
            if(!layer) {error="FBX missing animation layer";return false;}
            for(const auto* value:layer->anim_values) {
                if(!value) {error="FBX missing animation value";return false;}
                for(const auto* curve:value->curves)if(curve)curves.insert(curve);
            }
        }
        // Keep endpoints even when there are no animated properties.
        std::map<double,FbxCurveEventV1> events;
        events.emplace(0.,FbxCurveEventV1{0.,false,false});
        events.emplace(info.durationSeconds,FbxCurveEventV1{info.durationSeconds,false,false});
        auto add=[&](double absolute,bool before,bool after) {
            if(absolute<stack->time_begin||absolute>stack->time_end)return;
            const double seconds=absolute==stack->time_end?info.durationSeconds:absolute-stack->time_begin;
            auto& event=events.try_emplace(seconds,FbxCurveEventV1{seconds,false,false}).first->second;
            event.holdBefore=event.holdBefore||before;
            event.holdAfter=event.holdAfter||after;
        };
        for(const auto* curve:curves) {
            const auto& keys=curve->keyframes;
            if(keys.count) {
                draft.nonConstantExtrapolation|=(stack->time_begin<keys.data[0].time&&
                    curve->pre_extrapolation.mode!=UFBX_EXTRAPOLATION_CONSTANT)||
                    (stack->time_end>keys.data[keys.count-1].time&&
                    curve->post_extrapolation.mode!=UFBX_EXTRAPOLATION_CONSTANT);
            }
            for(std::size_t k=0;k<keys.count;++k) {
                const auto& key=keys.data[k];
                bool before=false,after=false;
                if(k>0)before=keys.data[k-1].interpolation==UFBX_INTERPOLATION_CONSTANT_PREV&&
                    keys.data[k-1].value!=key.value;
                if(k+1<keys.count) {
                    const auto& next=keys.data[k+1];
                    after=key.interpolation==UFBX_INTERPOLATION_CONSTANT_NEXT&&key.value!=next.value;
                    draft.cubic|=key.interpolation==UFBX_INTERPOLATION_CUBIC&&
                        key.time<stack->time_end&&next.time>stack->time_begin;
                }
                add(key.time,before,after);
            }
        }
        draft.events.reserve(events.size());
        for(const auto& [time,event]:events)draft.events.push_back(event);
        output=std::move(draft);error.clear();return true;
    } catch(const std::exception&) {error="FBX curve schedule allocation failed";return false;}
}
bool FbxMotionSourceV1::Sample(std::size_t clip,double seconds,
    std::vector<ImportedMotionNodeV1>& output,std::string& error) const {
    try {
        if(!impl_||clip>=impl_->clips.size()||!std::isfinite(seconds)||
           seconds<0||seconds>impl_->clips[clip].durationSeconds) {
            error="FBX motion sample is outside clip range"; return false;
        }
        const auto& info=impl_->clips[clip];
        const auto* stack=impl_->scene->anim_stacks.data[clip];
        ufbx_evaluate_opts opts{};
        opts.load_external_files=false;
        opts.evaluate_skinning=false;
        opts.evaluate_caches=false;
        opts.temp_allocator.memory_limit=MaxMemory;
        opts.result_allocator.memory_limit=MaxMemory;
        ufbx_error e{};
        OwnedScene evaluated(ufbx_evaluate_scene(impl_->scene.get(),stack->anim,
            info.startSeconds+seconds,&opts,&e),&ufbx_free_scene);
        if(!evaluated) { error=ParseError(e); return false; }
        std::vector<ImportedMotionNodeV1> pose;
        if(!ReadPose(*evaluated,pose,error)) return false;
        if(pose.size()!=impl_->rest.size()) {error="FBX evaluated hierarchy changed"; return false;}
        for(std::size_t i=0;i<pose.size();++i)
            if(pose[i].sourceId!=impl_->rest[i].sourceId||
               pose[i].parentIndex!=impl_->rest[i].parentIndex) {
                error="FBX evaluated hierarchy identity changed"; return false;
            }
        output=std::move(pose); error.clear(); return true;
    } catch(const std::exception&) {
        error="FBX motion sample allocation failed"; return false;
    }
}
}
