#pragma once
#include "imported_motion.h"
#include <cstddef>
#include <functional>
#include <span>
#include <vector>

namespace black {

// Blend local TRS, then compose hierarchy and geometry transforms. Matrix
// convention: row-vector. Reject singular/sheared local bases, incompatible
// skeletons or scale signs crossing zero. Output is transactional.
bool BlendImportedPosesV1(std::span<const ImportedMotionNodeV1> from,
    std::span<const ImportedMotionNodeV1> to,double alpha,
    std::vector<ImportedMotionNodeV1>& output,std::string& error);

using AnimationPoseSamplerV1=std::function<bool(std::size_t clip,double seconds,
    std::vector<ImportedMotionNodeV1>& pose,std::string& error)>;

struct AnimationStateV1 {
    std::string name;
    std::size_t clip=0;
    double rate=1.0; // [.125, 8]
    bool loop=true;
};
struct AnimationTransitionV1 {
    std::size_t from=0,to=0;
    double fadeSeconds=0; // [0, 60]
};
struct AnimationRootMotionV1 {
    std::uint32_t nodeIndex=UINT32_MAX; // disabled by default
    bool x=true,y=false,z=true; // extraction in selected node's parent coordinates
};
struct AnimationFrameV1 {
    std::vector<ImportedMotionNodeV1> pose;
    math::Vec3 rootDelta{}; // incremental parent-space translation, not world-space
    std::size_t state=0; // source state until fade completes
    std::size_t targetState=0;
    double seconds=0;
    double targetSeconds=0;
    double blend=0; // 0 when not fading
    bool transitioning=false;
    bool ended=false; // nonlooping state reached end
};

// Deterministic transport + caller-driven transition graph. Transitions must
// be explicitly allowed; new requests during a fade are rejected except the
// current target. Destination begins at time zero. Frame output is not
// committed on failure. Root motion extracts selected translation axes,
// strips them from the pose to rest values and blends the two clip deltas
// using the mean fade weight over the step (small simulation ticks advised).
// Rotation, synchronization markers, retargeting and IK are separate lanes.
class AnimationRuntimeV1 {
public:
    bool Configure(std::span<const ImportedMotionNodeV1> restPose,
        std::span<const ImportedMotionClipV1> clips,
        std::span<const AnimationStateV1> states,
        std::span<const AnimationTransitionV1> transitions,
        AnimationRootMotionV1 rootMotion,std::size_t initialState,std::string& error);
    bool RequestState(std::size_t state,std::string& error);
    bool Tick(double elapsed,const AnimationPoseSamplerV1& sampler,
        AnimationFrameV1& output,std::string& error);
    bool Valid() const noexcept {return !states_.empty();}
    std::size_t State() const noexcept {return current_;}
    bool Transitioning() const noexcept {return fading_;}
private:
    std::vector<ImportedMotionNodeV1> rest_;
    std::vector<ImportedMotionClipV1> clips_;
    std::vector<AnimationStateV1> states_;
    std::vector<AnimationTransitionV1> transitions_;
    AnimationRootMotionV1 root_;
    std::size_t current_=0,target_=0;
    double seconds_=0,targetSeconds_=0,fadeSeconds_=0,fadeElapsed_=0;
    bool fading_=false;
};
}
