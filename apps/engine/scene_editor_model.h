#pragma once
#include "scene.h"
#include "scene_editor_object_tags.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <vector>
#include <type_traits>
#include <string>
#include <string_view>

namespace black::app {
struct MaterialEdit {
    std::array<float,3> color{};
    float metallic=0,roughness=.5f;
    friend bool operator==(const MaterialEdit&,const MaterialEdit&)=default;
};
struct EntityEditSnapshot {
    EntityHandle handle{};
    math::Mat4 world{};
    std::shared_ptr<const MeshData> mesh;
    MaterialEdit material{};
};
struct EntityEdit {
    std::array<float,3> translation{};
    MaterialEdit material{};
};
enum class EditorResult { Applied, Unchanged, Stale, Invalid, Budget };

inline std::optional<EntityEditSnapshot> ReadEntity(const Scene& scene,EntityHandle handle) {
    EntityEditSnapshot result;
    result.handle=handle;
    result.mesh=scene.GetMesh(handle);
    if(!result.mesh||!scene.GetTransform(handle,result.world))return std::nullopt;
    if(const auto& m=result.mesh->material) {
        result.material={{m->baseColorFactor[0],m->baseColorFactor[1],m->baseColorFactor[2]},
                         m->metallicFactor,m->roughnessFactor};
    } else {
        const auto& c=result.mesh->vertices.front().color;
        result.material={{c[0],c[1],c[2]},result.mesh->pbrMetallic,result.mesh->pbrRoughness};
    }
    return result;
}
inline EntityEdit ReadEdit(const EntityEditSnapshot& snapshot) {
    return {{snapshot.world.at(3,0),snapshot.world.at(3,1),snapshot.world.at(3,2)},snapshot.material};
}
inline bool SameOwner(const std::shared_ptr<const MeshData>& a,const std::shared_ptr<const MeshData>& b) {
    return a==b&&!a.owner_before(b)&&!b.owner_before(a);
}
// One validation contract for live edits, hierarchy transactions and documents.
// A determinant normalized by the three axis lengths is scale-independent.
inline bool ValidEditorWorld(const math::Mat4& world)noexcept{
    for(float v:world.values)if(!std::isfinite(v))return false;
    if(world.at(0,3)!=0||world.at(1,3)!=0||world.at(2,3)!=0||world.at(3,3)!=1)return false;
    double lengths[3]{};
    for(int i=0;i<3;++i){
        if(std::abs(world.at(3,i))>1e6f)return false;
        lengths[i]=std::hypot(double(world.at(i,0)),double(world.at(i,1)),double(world.at(i,2)));
        // Float representations of the documented lower scale bound can be
        // marginally below the double literal; compare to the float bound.
        if(lengths[i]<double(1e-6f)||lengths[i]>1e6)return false;
    }
    const double a=world.at(0,0),b=world.at(0,1),c=world.at(0,2),
        d=world.at(1,0),e=world.at(1,1),f=world.at(1,2),g=world.at(2,0),h=world.at(2,1),i=world.at(2,2);
    const double determinant=a*(e*i-f*h)-b*(d*i-f*g)+c*(d*h-e*g);
    return std::abs(determinant)/(lengths[0]*lengths[1]*lengths[2])>1e-8;
}
inline std::optional<std::size_t> MaterialCloneBytes(const MeshData& mesh) {
    // A material edit cannot duplicate an arbitrarily large mesh/texture
    // bundle on the UI thread. Transform-only updates never clone assets.
    constexpr std::size_t max=16u*1024u*1024u;
    std::size_t total=0;
    auto add=[&](const auto& values){
        using Vector=std::decay_t<decltype(values)>;
        constexpr auto bytes=sizeof(typename Vector::value_type);
        if(values.size()>(max-total)/bytes)return false;
        total+=values.size()*bytes;return true;
    };
    if(!add(mesh.vertices)||!add(mesh.indices)||!add(mesh.normals)||!add(mesh.tangents)||
       !add(mesh.texcoords0)||!add(mesh.jointIndices)||!add(mesh.jointWeights)||!add(mesh.jointIndices1)||
       !add(mesh.jointWeights1)||!add(mesh.triangleMaterialIds))return {};
    if(const auto& m=mesh.material)
        if(!add(m->baseColor.rgba)||!add(m->metallicRoughness.rgba)||!add(m->normalMap.rgba)||!add(m->emissive.rgba))return {};
    return total;
}
inline bool MaterialCloneWithinBudget(const MeshData& mesh){return MaterialCloneBytes(mesh).has_value();}
inline EditorResult ApplyEntityEdit(Scene& scene,const EntityEditSnapshot& before,const EntityEdit& edit,const math::Mat4* requestedWorld=nullptr) {
    const auto current=ReadEntity(scene,before.handle);
    if(!current||!SameOwner(current->mesh,before.mesh)||current->world.values!=before.world.values)return EditorResult::Stale;
    const auto previous=ReadEdit(before);
    for(float v:edit.translation)if(!std::isfinite(v)||std::abs(v)>1000000.f)return EditorResult::Invalid;
    const bool materialChanged=edit.material!=previous.material;
    const bool transformChanged=requestedWorld?requestedWorld->values!=before.world.values:edit.translation!=previous.translation;
    if(!materialChanged&&!transformChanged)return EditorResult::Unchanged;
    auto world=requestedWorld?*requestedWorld:before.world;
    for(int i=0;i<3;++i){
        const auto value=edit.translation[static_cast<std::size_t>(i)];
        // Preserve the exact authored component (including signed zero) when
        // a clean inspector representation parses to the same numeric value.
        world.at(3,i)=value==before.world.at(3,i)?before.world.at(3,i):value;
    }
    if(!ValidEditorWorld(world))return EditorResult::Invalid;
    if(!materialChanged)return scene.UpdateTransform(before.handle,world)?EditorResult::Applied:EditorResult::Invalid;
    auto valid=[](float v,float low){return std::isfinite(v)&&v>=low&&v<=1.f;};
    for(float c:edit.material.color)if(!valid(c,0))return EditorResult::Invalid;
    if(!valid(edit.material.metallic,0)||!valid(edit.material.roughness,before.mesh->material?0.f:.045f))return EditorResult::Invalid;
    if(!MaterialCloneWithinBudget(*before.mesh))return EditorResult::Budget;
    try {
        auto mesh=std::make_shared<MeshData>(*before.mesh);
        if(mesh->material){
            auto material=std::make_shared<horizon::MaterialAssetV1>(*mesh->material);
            for(unsigned i=0;i<3;++i)if(edit.material.color[i]!=previous.material.color[i])material->baseColorFactor[i]=edit.material.color[i];
            if(edit.material.metallic!=previous.material.metallic)material->metallicFactor=edit.material.metallic;
            if(edit.material.roughness!=previous.material.roughness)material->roughnessFactor=edit.material.roughness;
            mesh->material=std::move(material);
        } else {
            // Legacy vertex-color material; only an explicit changed RGB edit
            // replaces the vertex palette, preserving it for factor-only edits.
            if(edit.material.color!=previous.material.color)
                for(auto& v:mesh->vertices)std::copy(edit.material.color.begin(),edit.material.color.end(),v.color);
        }
        mesh->pbrMetallic=edit.material.metallic;
        mesh->pbrRoughness=(std::max)(.045f,edit.material.roughness);
        return scene.Update(before.handle,MeshInstance{mesh,world})?EditorResult::Applied:EditorResult::Invalid;
    } catch(const std::bad_alloc&){return EditorResult::Budget;}
}

// A bounded transform batch is preflighted in full, then applied to the
// authoritative Scene on the UI thread. On allocation failure, every already
// modified matrix is restored before returning; successful updates have
// already reserved their dirty-list entries, so rollback needs no allocation.
inline constexpr std::size_t kEditorGroupLimit=128;
inline bool SnapshotMatches(const Scene& scene,const EntityEditSnapshot& expected) {
    math::Mat4 world{};return scene.GetTransform(expected.handle,world)&&
        world.values==expected.world.values&&SameOwner(scene.GetMesh(expected.handle),expected.mesh);
}
inline bool SnapshotFinite(const EntityEditSnapshot& state) {
    return state.handle&&state.mesh&&ValidEditorWorld(state.world);
}
inline EditorResult ApplyTransformBatch(Scene& scene,std::uint64_t identity,
        std::span<const EntityEditSnapshot> before,std::span<const EntityEditSnapshot> after) {
    if(identity!=scene.IdentityV1())return EditorResult::Stale;
    if(before.empty()||before.size()!=after.size()||before.size()>kEditorGroupLimit)return EditorResult::Invalid;
    for(std::size_t i=0;i<before.size();++i){
        if(!SnapshotFinite(before[i])||!SnapshotFinite(after[i])||before[i].handle!=after[i].handle||
           !SameOwner(before[i].mesh,after[i].mesh))return EditorResult::Invalid;
        for(std::size_t j=0;j<i;++j)if(before[i].handle==before[j].handle)return EditorResult::Invalid;
        if(!SnapshotMatches(scene,before[i]))return EditorResult::Stale;
    }
    std::size_t i=0;bool changed=false;
    auto rollback=[&](){
        while(i){--i;if(before[i].world.values!=after[i].world.values)
            if(!scene.UpdateTransform(before[i].handle,before[i].world))return false;}
        return true;
    };
    try {
        for(;i<before.size();++i){
            if(before[i].world.values==after[i].world.values)continue;
            if(!scene.UpdateTransform(before[i].handle,after[i].world))
                return rollback()?EditorResult::Invalid:EditorResult::Stale;
            changed=true;
        }
    } catch(const std::bad_alloc&) {
        return rollback()?EditorResult::Budget:EditorResult::Stale;
    }
    return changed?EditorResult::Applied:EditorResult::Unchanged;
}

// All inspector and group gizmo edits share one chronological undo stack.
// A group entry records only existing immutable mesh owners and exact matrices;
// no geometry copy or parallel editor Scene is created.
struct EntityLifecycleMetadata {
    std::wstring name;
    EntityHandle parent{};
    object_tags::Metadata tags{};
    EntityLifecycleMetadata()=default;
    EntityLifecycleMetadata(std::wstring n,EntityHandle p={},object_tags::Metadata t={})
        :name(std::move(n)),parent(p),tags(std::move(t)){}
};
struct EntityLifecycleCreated {
    EntityHandle handle{},parent{};
    std::wstring_view name; // Valid until the next history mutation.
    const object_tags::Metadata* tags=nullptr; // Same lifetime as name.
};
class EntityEditHistoryV1 {
    struct Entry {
        std::uint64_t identity=0;
        std::vector<EntityEditSnapshot> before,after;
        std::vector<EntityLifecycleMetadata> metadata;
        std::vector<std::uint8_t> lod;
        bool lifecycle=false;
    };
    static constexpr std::size_t kCapacity=128;
    std::vector<Entry> entries_;
    std::size_t cursor_=0;
    std::array<EntityLifecycleCreated,kEditorGroupLimit> created_{};
    std::size_t createdCount_=0;
    void ClearCreated()noexcept{createdCount_=0;}
    void PublishCreated(const Entry& entry,std::span<const EntityEditSnapshot> states)noexcept{
        createdCount_=states.size();
        for(std::size_t i=0;i<states.size();++i)
            created_[i]={states[i].handle,entry.metadata[i].parent,entry.metadata[i].name,&entry.metadata[i].tags};
    }
    static EditorResult ValidateSources(const Scene& scene,std::span<const EntityEditSnapshot> sources){
        if(sources.empty()||sources.size()>kEditorGroupLimit)return EditorResult::Invalid;
        for(std::size_t i=0;i<sources.size();++i){
            if(!SnapshotFinite(sources[i]))return EditorResult::Invalid;
            for(std::size_t j=0;j<i;++j)if(sources[i].handle==sources[j].handle)return EditorResult::Invalid;
            if(!SnapshotMatches(scene,sources[i]))return EditorResult::Stale;
        }
        return EditorResult::Applied;
    }
    static bool ValidLifecycleMetadata(std::span<const EntityLifecycleMetadata> metadata) {
        return std::all_of(metadata.begin(),metadata.end(),[](const auto& m){return object_tags::Valid(m.tags);});
    }
    bool ReserveEntry() {
        try {if(entries_.capacity()<kCapacity)entries_.reserve(kCapacity);return true;}
        catch(const std::bad_alloc&){return false;}
    }
    void Record(Entry&& entry) {
        ClearCreated();
        if(cursor_<entries_.size())entries_.erase(entries_.begin()+static_cast<std::ptrdiff_t>(cursor_),entries_.end());
        if(entries_.size()==kCapacity){entries_.erase(entries_.begin());if(cursor_)--cursor_;}
        entries_.push_back(std::move(entry));cursor_=entries_.size();
    }
    void Remap(std::uint64_t identity,EntityHandle old,EntityHandle now) noexcept {
        for(auto& entry:entries_)if(!entry.identity||entry.identity==identity){
            for(auto* list:{&entry.before,&entry.after})
                for(auto& state:*list)if(state.handle==old)state.handle=now;
            for(auto& metadata:entry.metadata)if(metadata.parent==old)metadata.parent=now;
        }
    }
    bool CommitImpl(std::uint64_t identity,std::span<const EntityEditSnapshot> before,
                    std::span<const EntityEditSnapshot> after) {
        if(before.empty()||before.size()!=after.size()||before.size()>kEditorGroupLimit)return false;
        bool changed=false;
        for(std::size_t i=0;i<before.size();++i){
            if(!SnapshotFinite(before[i])||!SnapshotFinite(after[i])||before[i].handle!=after[i].handle||
               (before.size()>1&&!SameOwner(before[i].mesh,after[i].mesh)))return false;
            for(std::size_t j=0;j<i;++j)if(before[i].handle==before[j].handle)return false;
            changed|=before[i].world.values!=after[i].world.values||!SameOwner(before[i].mesh,after[i].mesh);
        }
        if(!changed)return true;
        Entry entry;entry.identity=identity;
        try {
            entry.before.assign(before.begin(),before.end());entry.after.assign(after.begin(),after.end());
        }catch(const std::bad_alloc&){return false;}
        if(!ReserveEntry())return false;
        Record(std::move(entry));return true;
    }
    EditorResult RestoreEntry(Scene& scene,Entry& entry,bool undo) {
        ClearCreated();
        const auto& from=undo?entry.after:entry.before;
        const auto& to=undo?entry.before:entry.after;
        if(entry.identity&&entry.identity!=scene.IdentityV1())return EditorResult::Stale;
        if(entry.lifecycle) {
            try {
                std::array<EntityHandle,kEditorGroupLimit> handles{};
                if(!from.empty()){
                    // Preflight every generation, matrix, mesh owner and LOD
                    // before removing anything, including an externally edited member.
                    for(std::size_t i=0;i<from.size();++i){
                        if(!SnapshotMatches(scene,from[i])||scene.IsBlackMeshLodEnabled(from[i].handle)!=(entry.lod[i]!=0))
                            return EditorResult::Stale;
                        handles[i]=from[i].handle;
                    }
                    return scene.RemoveBatchV1(std::span{handles}.first(from.size()))?EditorResult::Applied:EditorResult::Stale;
                }
                std::array<MeshInstance,kEditorGroupLimit> instances{};
                std::array<EntityHandle,kEditorGroupLimit> old{};
                for(std::size_t i=0;i<to.size();++i){
                    if(scene.IsAlive(to[i].handle))return EditorResult::Stale;
                    old[i]=to[i].handle;instances[i]={to[i].mesh,to[i].world};
                }
                if(!scene.AddBatchV1(std::span{instances}.first(to.size()),std::span{handles}.first(to.size())))
                    return EditorResult::Invalid;
                // All new generations are allocated together. Remap historical
                // references only after the entire structural batch succeeds.
                for(std::size_t i=0;i<to.size();++i){
                    scene.SetBlackMeshLodEnabled(handles[i],entry.lod[i]!=0);
                    Remap(scene.IdentityV1(),old[i],handles[i]);
                }
                PublishCreated(entry,to);
                return EditorResult::Applied;
            }catch(const std::bad_alloc&){return EditorResult::Budget;}
        }
        if(from.size()==1&&!SameOwner(from[0].mesh,to[0].mesh)){
            if(!SnapshotMatches(scene,from[0]))return EditorResult::Stale;
            try {return scene.Update(to[0].handle,MeshInstance{to[0].mesh,to[0].world})?EditorResult::Applied:EditorResult::Invalid;}
            catch(const std::bad_alloc&){return EditorResult::Budget;}
        }
        return ApplyTransformBatch(scene,scene.IdentityV1(),from,to);
    }
public:
    bool CanUndo()const noexcept{return cursor_>0;}
    bool CanRedo()const noexcept{return cursor_<entries_.size();}
    std::size_t Size()const noexcept{return entries_.size();}
    void Clear()noexcept{ClearCreated();entries_.clear();cursor_=0;}
    std::span<const EntityLifecycleCreated> LastCreatedGroup()const noexcept{return std::span{created_}.first(createdCount_);}
    std::optional<EntityLifecycleCreated> LastCreated()const noexcept{
        return createdCount_?std::optional{created_.front()}:std::nullopt;
    }
    std::span<const EntityEditSnapshot> NextRemovalStates(bool undo)const noexcept {
        if(undo?!CanUndo():!CanRedo())return {};
        const auto& entry=entries_[undo?cursor_-1:cursor_];
        const auto& from=undo?entry.after:entry.before;
        return entry.lifecycle?std::span<const EntityEditSnapshot>{from}:std::span<const EntityEditSnapshot>{};
    }
    EntityHandle NextRemoval(bool undo)const noexcept {
        const auto states=NextRemovalStates(undo);return states.empty()?EntityHandle{}:states.front().handle;
    }
    bool UpdateRemovalMetadataGroup(bool undo,std::vector<EntityLifecycleMetadata> metadata) {
        const auto states=NextRemovalStates(undo);
        if(states.empty()||states.size()!=metadata.size())return false;
        try {
            if(!ValidLifecycleMetadata(metadata))return false;
            ClearCreated();entries_[undo?cursor_-1:cursor_].metadata=std::move(metadata);return true;
        }catch(const std::bad_alloc&){return false;}
    }
    bool UpdateRemovalMetadata(bool undo,EntityLifecycleMetadata metadata) {
        try {
            std::vector<EntityLifecycleMetadata> values;values.push_back(std::move(metadata));
            return UpdateRemovalMetadataGroup(undo,std::move(values));
        }catch(const std::bad_alloc&){return false;}
    }
    // Independent asset insertion uses the same generation-safe lifecycle
    // history as duplication, without borrowing an existing scene entity.
    EditorResult ImportMesh(Scene& scene,const MeshInstance& instance,EntityLifecycleMetadata metadata,EntityHandle& output){
        output={};
        if(!instance.mesh||!ValidEditorWorld(instance.world)||metadata.parent||!object_tags::Valid(metadata.tags))return EditorResult::Invalid;
        try{
            Entry entry;entry.identity=scene.IdentityV1();entry.lifecycle=true;
            entry.metadata.push_back(std::move(metadata));entry.after.push_back({{},instance.world,instance.mesh,{}});entry.lod.push_back(0);
            if(!ReserveEntry())return EditorResult::Budget;
            if(!scene.AddBatchV1(std::span{&instance,1},std::span{&output,1}))return EditorResult::Invalid;
            entry.after.front().handle=output;
            Record(std::move(entry));const auto& stored=entries_.back();PublishCreated(stored,stored.after);
            return EditorResult::Applied;
        }catch(const std::bad_alloc&){return EditorResult::Budget;}
    }
    EditorResult DuplicateGroup(Scene& scene,std::span<const EntityEditSnapshot> sources,
                                std::vector<EntityLifecycleMetadata> metadata,std::span<EntityHandle> output) {
        ClearCreated();
        if(sources.size()!=metadata.size()||sources.size()!=output.size())return EditorResult::Invalid;
        const auto valid=ValidateSources(scene,sources);if(valid!=EditorResult::Applied)return valid;
        Entry entry;entry.identity=scene.IdentityV1();entry.lifecycle=true;entry.metadata=std::move(metadata);
        std::array<MeshInstance,kEditorGroupLimit> instances{};
        try {
            if(!ValidLifecycleMetadata(entry.metadata))return EditorResult::Invalid;
            entry.after.assign(sources.begin(),sources.end());entry.lod.reserve(sources.size());
            for(std::size_t i=0;i<sources.size();++i){
                auto& state=entry.after[i];state.world.at(3,0)+=.5f;
                if(!SnapshotFinite(state)||std::abs(state.world.at(3,0))>1000000.f)return EditorResult::Invalid;
                instances[i]={state.mesh,state.world};
                entry.lod.push_back(scene.IsBlackMeshLodEnabled(state.handle)?1u:0u);
            }
            if(!ReserveEntry())return EditorResult::Budget;
            if(!scene.AddBatchV1(std::span{instances}.first(sources.size()),output))return EditorResult::Invalid;
            for(std::size_t i=0;i<sources.size();++i){
                scene.SetBlackMeshLodEnabled(output[i],entry.lod[i]!=0);
                entry.after[i].handle=output[i];
                // Selected parent and child copies form a new hierarchy.
                for(auto& member:entry.metadata)if(member.parent==sources[i].handle)member.parent=output[i];
            }
            Record(std::move(entry));
            const auto& stored=entries_.back();PublishCreated(stored,stored.after);
            return EditorResult::Applied;
        }catch(const std::bad_alloc&){return EditorResult::Budget;}
    }
    EditorResult DeleteGroup(Scene& scene,std::span<const EntityEditSnapshot> sources,
                             std::vector<EntityLifecycleMetadata> metadata) {
        ClearCreated();
        if(sources.size()!=metadata.size())return EditorResult::Invalid;
        const auto valid=ValidateSources(scene,sources);if(valid!=EditorResult::Applied)return valid;
        Entry entry;entry.identity=scene.IdentityV1();entry.lifecycle=true;entry.metadata=std::move(metadata);
        std::array<EntityHandle,kEditorGroupLimit> handles{};
        try {
            if(!ValidLifecycleMetadata(entry.metadata))return EditorResult::Invalid;
            entry.before.assign(sources.begin(),sources.end());entry.lod.reserve(sources.size());
            for(std::size_t i=0;i<sources.size();++i){
                handles[i]=sources[i].handle;entry.lod.push_back(scene.IsBlackMeshLodEnabled(handles[i])?1u:0u);
            }
            if(!ReserveEntry())return EditorResult::Budget;
            if(!scene.RemoveBatchV1(std::span{handles}.first(sources.size())))return EditorResult::Stale;
            Record(std::move(entry));return EditorResult::Applied;
        }catch(const std::bad_alloc&){return EditorResult::Budget;}
    }
    EditorResult Duplicate(Scene& scene,const EntityEditSnapshot& source,EntityLifecycleMetadata metadata,EntityHandle& output) {
        output={};
        try {
            std::vector<EntityLifecycleMetadata> values;values.push_back(std::move(metadata));
            return DuplicateGroup(scene,std::span{&source,1},std::move(values),std::span{&output,1});
        }catch(const std::bad_alloc&){return EditorResult::Budget;}
    }
    EditorResult Delete(Scene& scene,const EntityEditSnapshot& source,EntityLifecycleMetadata metadata) {
        try {
            std::vector<EntityLifecycleMetadata> values;values.push_back(std::move(metadata));
            return DeleteGroup(scene,std::span{&source,1},std::move(values));
        }catch(const std::bad_alloc&){return EditorResult::Budget;}
    }
    bool Commit(const EntityEditSnapshot& before,const EntityEditSnapshot& after) {
        return CommitImpl(0,std::span{&before,1},std::span{&after,1});
    }
    // A synchronous trusted host command may supply the implementation of an
    // exact single-transform edit. Allocate the undo entry first; no history
    // mutation occurs until the editor's existing snapshot postcondition holds.
    // The callable is local and must not reenter the editor/history or perform
    // unrelated mutations. Never expose this method to external providers.
    template<class Apply>
    EditorResult ApplyPreparedSingleTransform(Scene& scene,const EntityEditSnapshot& before,
                                               const EntityEditSnapshot& after,Apply&& apply) {
        static_assert(std::is_nothrow_invocable_r_v<bool,Apply&>);
        if(!SnapshotFinite(before)||!SnapshotFinite(after)||before.handle!=after.handle||
           !SameOwner(before.mesh,after.mesh)||before.world.values==after.world.values)
            return EditorResult::Invalid;
        if(!SnapshotMatches(scene,before))return EditorResult::Stale;
        Entry entry;entry.identity=scene.IdentityV1();
        try{
            entry.before.push_back(before);entry.after.push_back(after);
        }catch(const std::bad_alloc&){return EditorResult::Budget;}
        if(!ReserveEntry())return EditorResult::Budget;
        if(!apply())return EditorResult::Invalid;
        if(scene.IdentityV1()!=entry.identity||!SnapshotMatches(scene,after))return EditorResult::Stale;
        Record(std::move(entry));return EditorResult::Applied;
    }
    bool CommitGroup(std::uint64_t identity,std::span<const EntityEditSnapshot> before,
                     std::span<const EntityEditSnapshot> after) {
        return identity&&CommitImpl(identity,before,after);
    }
    EditorResult Undo(Scene& scene) {
        ClearCreated();if(!CanUndo())return EditorResult::Unchanged;
        const auto result=RestoreEntry(scene,entries_[cursor_-1],true);
        if(result==EditorResult::Stale)Clear();
        else if(result==EditorResult::Applied)--cursor_;
        return result;
    }
    EditorResult Redo(Scene& scene) {
        ClearCreated();if(!CanRedo())return EditorResult::Unchanged;
        const auto result=RestoreEntry(scene,entries_[cursor_],false);
        if(result==EditorResult::Stale)Clear();
        else if(result==EditorResult::Applied)++cursor_;
        return result;
    }
};
struct SkyEdit {
    bool atmosphereEnabled=false;
    float groundY=0;
    float miePhase=.8f;
    friend bool operator==(const SkyEdit&,const SkyEdit&)=default;
};
inline SkyEdit ReadSky(const Scene& scene) {
    const auto& a=scene.AtmosphereV1();
    return {a.enabled,a.worldGroundY,a.settings.miePhaseG};
}
inline EditorResult ApplySkyEdit(Scene& scene,const SkyEdit& before,const SkyEdit& next) {
    if(ReadSky(scene)!=before)return EditorResult::Stale;
    if(before==next)return EditorResult::Unchanged;
    if(!std::isfinite(next.groundY)||std::abs(next.groundY)>1000000.f||
       !std::isfinite(next.miePhase)||next.miePhase<-.99f||next.miePhase>.99f)return EditorResult::Invalid;
    auto atmosphere=scene.AtmosphereV1();
    atmosphere.enabled=next.atmosphereEnabled;
    atmosphere.worldGroundY=next.groundY;
    atmosphere.settings.miePhaseG=next.miePhase;
    return scene.SetAtmosphereV1(atmosphere)?EditorResult::Applied:EditorResult::Invalid;
}
} // namespace black::app
