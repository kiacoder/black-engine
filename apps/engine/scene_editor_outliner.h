#pragma once
#include "scene_editor_model.h"
#include <cwctype>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace black::app {
// Editor metadata contains names, parent relationships, expansion and optional
// user tags/icons. Matrices and meshes stay in Scene; generation/lifetime changes prune
// stale metadata. Reparenting preserves actual world transforms.
class EditorOutlinerV1 {
    struct Node {EntityHandle handle{},parent{};std::wstring name;bool expanded=true;object_tags::Metadata tags{};};
public:
    struct Row {EntityHandle handle{};std::wstring label;unsigned depth=0;bool hasChildren=false,expanded=true;};
    static constexpr std::size_t kMaxNodes=4096;
    bool Sync(const Scene& scene) {
        try {
            std::vector<Node> next;next.reserve((std::min)(scene.Size(),kMaxNodes));
            const bool completed=scene.VisitEntitiesV1([&](EntityHandle handle,const auto&,const auto&){
                const auto* old=identity_==scene.IdentityV1()?Find(handle):nullptr;
                if(old)next.push_back(*old);
                else next.push_back({handle,{},L"Entity "+std::to_wstring(handle.index),true});
                return next.size()<kMaxNodes;
            });
            if(!completed&&next.size()!=kMaxNodes)return false;
            std::unordered_map<std::uint32_t,std::size_t> index;index.reserve(next.size());
            for(std::size_t i=0;i<next.size();++i)index.emplace(next[i].handle.index,i);
            for(auto& n:next)if(n.parent){
                const auto it=index.find(n.parent.index);
                if(it==index.end()||next[it->second].handle!=n.parent)n.parent={};
            }
            nodes_.swap(next);indices_.swap(index);identity_=scene.IdentityV1();return true;
        }catch(const std::bad_alloc&){return false;}
    }
    bool Expanded(EntityHandle h)const noexcept {const auto* n=Find(h);return n&&n->expanded;}
    bool SetExpanded(const Scene& scene,EntityHandle h,bool expanded)noexcept{
        if(scene.IdentityV1()!=identity_||!scene.IsAlive(h))return false;
        auto* n=Find(h);if(!n)return false;n->expanded=expanded;return true;
    }
    // A validated staging Scene is moved into the existing authoritative
    // Scene object. Its handles survive, but the revision-domain identity changes.
    void AdoptValidatedMove(const Scene& scene)noexcept{identity_=scene.IdentityV1();}
    std::uint64_t MetadataRevision()const noexcept{return metadataRevision_;}
    std::wstring_view Name(EntityHandle h)const {const auto* n=Find(h);return n?n->name:std::wstring_view{};}
    // Generation/identity-checked authored tag data, independent of the current
    // feature toggle. Disabling tags never deletes existing authored metadata.
    const object_tags::Metadata& Tags(EntityHandle h)const noexcept{
        static const object_tags::Metadata empty;
        const auto* n=Find(h);return n?n->tags:empty;
    }
    bool SetTags(const Scene& scene,EntityHandle h,const object_tags::Metadata& data){
        if(scene.IdentityV1()!=identity_||!scene.IsAlive(h))return false;
        auto* n=Find(h);if(!n)return false;
        try {
            if(!object_tags::Valid(data))return false;
            if(n->tags==data)return true;
            auto next=data;n->tags=std::move(next);++metadataRevision_;return true;
        }catch(const std::bad_alloc&){return false;}
    }
    // A view filter returns exact live handle generations, never mutates Scene
    // or assumes all entities sharing a geometry owner share tag membership.
    std::optional<std::vector<EntityHandle>> HiddenHandles(const Scene& scene,
                        const object_tags::Visibility& visibility,bool enabled)const{
        if(!enabled)return std::vector<EntityHandle>{};
        if(scene.IdentityV1()!=identity_)return {};
        try {
            std::vector<EntityHandle> result;
            if(visibility.HiddenTags().empty())return result;
            result.reserve(nodes_.size());
            for(const auto& n:nodes_)if(scene.IsAlive(n.handle)&&!visibility.Visible(n.tags,true))
                result.push_back(n.handle);
            return result;
        }catch(const std::bad_alloc&){return {};}
    }
    std::optional<std::vector<std::wstring>> TagsInUse(const Scene& scene)const{
        if(scene.IdentityV1()!=identity_)return {};
        try {
            std::vector<std::wstring> result;
            for(const auto& n:nodes_)if(scene.IsAlive(n.handle))
                result.insert(result.end(),n.tags.tags.begin(),n.tags.tags.end());
            std::sort(result.begin(),result.end(),object_tags::ScalarLess);
            result.erase(std::unique(result.begin(),result.end()),result.end());
            return result;
        }catch(const std::bad_alloc&){return {};}
    }
    bool Rename(const Scene& scene,EntityHandle h,std::wstring_view text) {
        if(scene.IdentityV1()!=identity_||!scene.IsAlive(h))return false;
        auto* n=Find(h);if(!n)return false;
        while(!text.empty()&&std::iswspace(text.front()))text.remove_prefix(1);
        while(!text.empty()&&std::iswspace(text.back()))text.remove_suffix(1);
        if(text.empty()||text.size()>96)return false;
        for(wchar_t c:text)if(std::iswcntrl(c))return false;
        // Reject malformed Unicode before it can make a scene unsaveable.
        for(std::size_t i=0;i<text.size();++i){
            auto cp=static_cast<std::uint32_t>(text[i]);
            if constexpr(sizeof(wchar_t)==2)if(cp>=0xd800&&cp<=0xdbff){
                if(++i==text.size())return false;
                const auto low=static_cast<std::uint32_t>(text[i]);
                if(low<0xdc00||low>0xdfff)return false;
                cp=0x10000+((cp-0xd800)<<10)+(low-0xdc00);
            }
            if(cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff)||cp<32||(cp>=127&&cp<=159))return false;
        }
        if(n->name==text)return true;
        try {n->name.assign(text);++metadataRevision_;return true;}catch(const std::bad_alloc&){return false;}
    }
    bool HasChildren(EntityHandle h)const noexcept {
        return h&&std::any_of(nodes_.begin(),nodes_.end(),[&](const auto& n){return n.parent==h;});
    }
    // Structural removal must never implicitly orphan an unselected node.
    bool CanRemoveGroup(const Scene& scene,std::span<const EntityHandle> group)const noexcept {
        if(scene.IdentityV1()!=identity_||group.empty()||group.size()>kEditorGroupLimit)return false;
        for(std::size_t i=0;i<group.size();++i){
            if(!Find(group[i])||!scene.IsAlive(group[i]))return false;
            for(std::size_t j=0;j<i;++j)if(group[i]==group[j])return false;
        }
        const auto contains=[&](EntityHandle h){return std::find(group.begin(),group.end(),h)!=group.end();};
        for(const auto& n:nodes_)if(contains(n.parent)&&!contains(n.handle))return false;
        return true;
    }
    EntityHandle Parent(EntityHandle child)const noexcept {const auto* n=Find(child);return n?n->parent:EntityHandle{};}
    bool SetParents(const Scene& scene,std::span<const EntityHandle> children,EntityHandle parent) {
        if(scene.IdentityV1()!=identity_||children.empty()||children.size()>kEditorGroupLimit)return false;
        if(parent&&(!Find(parent)||!scene.IsAlive(parent)))return false;
        for(std::size_t i=0;i<children.size();++i){
            const auto child=children[i];
            if(!Find(child)||!scene.IsAlive(child)||child==parent)return false;
            for(std::size_t j=0;j<i;++j)if(children[j]==child)return false;
            auto current=parent;
            for(std::size_t step=0;current&&step<=nodes_.size();++step){
                if(current==child||step==nodes_.size())return false;
                current=Parent(current);
            }
        }
        bool changed=false;
        for(auto child:children){auto* n=Find(child);if(n->parent!=parent){n->parent=parent;changed=true;}}
        if(changed)++metadataRevision_;
        if(parent)Find(parent)->expanded=true;
        return true;
    }
    bool ToggleExpanded(const Scene& scene,EntityHandle h){
        if(scene.IdentityV1()!=identity_||!scene.IsAlive(h))return false;
        auto* n=Find(h);if(!n)return false;
        if(std::none_of(nodes_.begin(),nodes_.end(),[&](const auto& c){return c.parent==h;}))return false;
        n->expanded=!n->expanded;return true;
    }
    void ExpandAncestors(const Scene& scene,EntityHandle h){
        if(scene.IdentityV1()!=identity_||!scene.IsAlive(h))return;
        auto current=Parent(h);
        for(std::size_t step=0;current&&step<nodes_.size();++step){
            auto* p=Find(current);if(!p)break;p->expanded=true;current=p->parent;
        }
    }
    std::optional<math::Mat4> ParentWorld(const Scene& scene,EntityHandle h)const {
        if(scene.IdentityV1()!=identity_)return {};
        const auto parent=Parent(h);math::Mat4 m{};
        if(!parent||!scene.GetTransform(parent,m))return {};
        return m;
    }
    // A selected parent moves its descendants exactly once, even if they are
    // collapsed or selected explicitly. Overflow refuses the entire drag.
    std::optional<std::vector<EntityHandle>> TransformGroup(const Scene& scene,
                                      std::span<const EntityHandle> selected)const {
        if(scene.IdentityV1()!=identity_||selected.empty()||selected.size()>kEditorGroupLimit)return {};
        try {
            std::vector<EntityHandle> result;result.reserve(kEditorGroupLimit);
            for(auto h:selected){
                if(!Find(h)||!scene.IsAlive(h))return {};
                if(std::find(result.begin(),result.end(),h)==result.end())result.push_back(h);
            }
            for(std::size_t i=0;i<result.size();++i)
                for(const auto& n:nodes_)if(n.parent==result[i]){
                    if(!scene.IsAlive(n.handle))return {};
                    if(std::find(result.begin(),result.end(),n.handle)==result.end()){
                        if(result.size()==kEditorGroupLimit)return {};
                        result.push_back(n.handle);
                    }
                }
            return result;
        }catch(const std::bad_alloc&){return {};}
    }
    std::vector<Row> Rows(std::wstring_view filter={},bool tagsEnabled=false,bool sortTags=false)const {
        std::vector<Row> result;
        const auto needle=Fold(filter);
        std::vector<std::vector<std::size_t>> children(nodes_.size());
        std::vector<std::size_t> roots;
        std::vector<bool> show(nodes_.size(),needle.empty());
        for(std::size_t i=0;i<nodes_.size();++i){
            const auto* p=Find(nodes_[i].parent);
            if(p)children[static_cast<std::size_t>(p-nodes_.data())].push_back(i);else roots.push_back(i);
            if(!needle.empty()&&(Fold(nodes_[i].name).find(needle)!=std::wstring::npos||
                (tagsEnabled&&object_tags::Matches(nodes_[i].tags,{},filter,true)))){
                show[i]=true;auto parent=nodes_[i].parent;
                for(std::size_t step=0;parent&&step<nodes_.size();++step){
                    const auto* par=Find(parent);if(!par)break;show[static_cast<std::size_t>(par-nodes_.data())]=true;parent=par->parent;
                }
            }
        }
        if(tagsEnabled&&sortTags){
            auto less=[&](std::size_t a,std::size_t b){return object_tags::Less(nodes_[a].tags,nodes_[b].tags,nodes_[a].name,nodes_[b].name);};
            std::stable_sort(roots.begin(),roots.end(),less);
            for(auto& list:children)std::stable_sort(list.begin(),list.end(),less);
        }
        std::vector<std::pair<std::size_t,unsigned>> pending;
        for(auto it=roots.rbegin();it!=roots.rend();++it)pending.push_back({*it,0});
        result.reserve(nodes_.size());
        while(!pending.empty()){
            const auto [i,depth]=pending.back();pending.pop_back();
            if(!show[i])continue;
            const auto& n=nodes_[i];const bool branch=!children[i].empty();
            std::wstring label((std::min)(depth,24u)*2,L' ');
            label+=branch?(n.expanded||!needle.empty()?L"- ":L"+ "):L"  ";
            label+=n.name+L" ["+std::to_wstring(n.handle.index)+L"]";
            result.push_back({n.handle,std::move(label),depth,branch,n.expanded});
            if(n.expanded||!needle.empty())for(auto it=children[i].rbegin();it!=children[i].rend();++it)
                pending.push_back({*it,depth+1});
        }
        return result;
    }
private:
    static std::wstring Fold(std::wstring_view v) {
        std::wstring r(v);for(auto& c:r)c=static_cast<wchar_t>(std::towlower(c));return r;
    }
    const Node* Find(EntityHandle h)const noexcept {
        if(!h)return nullptr;
        const auto it=indices_.find(h.index);
        return it!=indices_.end()&&nodes_[it->second].handle==h?&nodes_[it->second]:nullptr;
    }
    Node* Find(EntityHandle h)noexcept{return const_cast<Node*>(std::as_const(*this).Find(h));}
    std::uint64_t identity_=0,metadataRevision_=0;std::vector<Node> nodes_;std::unordered_map<std::uint32_t,std::size_t> indices_;
};
} // namespace black::app
