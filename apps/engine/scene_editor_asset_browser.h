#pragma once
#include "scene_editor_document.h"
#include "scene_editor_selection_outline.h"
#include <cwctype>
#include <fstream>
#include <filesystem>

namespace black::app::asset_browser {
struct Row {
    std::size_t source=0,instances=0;
    EntityHandle representative{};
    std::shared_ptr<const MeshData> mesh;
    std::wstring name,path;
};
struct Inventory {
    std::vector<Row> rows;
    std::size_t knownInstances=0,unknownInstances=0;
    bool truncated=false;
};
inline std::wstring NameFromPath(std::wstring_view path){
    const auto part=path.find_last_of(L'#');
    if(part!=std::wstring_view::npos){
        auto name=path.substr(part+1);
        const auto group=name.find(L'|');if(group!=std::wstring_view::npos)name=name.substr(0,group);
        return std::wstring(name);
    }
    const auto slash=path.find_last_of(L"/\\");
    if(slash!=std::wstring_view::npos)path.remove_prefix(slash+1);
    const auto dot=path.find_last_of(L'.');
    if(dot!=std::wstring_view::npos&&dot>0)path=path.substr(0,dot);
    return std::wstring(path);
}
// The authored assembly is a real hierarchy of independently selectable
// material parts. Clicking in the viewport selects its root, while child rows
// remain separately editable in the outliner.
inline bool SeedMetadata(const Scene& scene,EditorOutlinerV1& tree,
    std::span<const std::pair<EntityHandle,std::string>> names){
    if(!tree.Sync(scene))return false;
    try{
        std::map<std::wstring,std::vector<EntityHandle>> assemblies;
        for(const auto& [handle,path]:names){
            const auto wide=std::filesystem::path(path).wstring();
            const auto leaf=NameFromPath(wide);
            if(!leaf.empty()&&!tree.Rename(scene,handle,leaf))return false;
            const auto separator=wide.find(L'|');
            if(separator!=std::wstring::npos)assemblies[wide.substr(separator+1)].push_back(handle);
        }
        for(const auto& [name,parts]:assemblies){
            if(parts.empty()||parts.size()>kEditorGroupLimit)return false;
            if(parts.size()==1){if(!tree.Rename(scene,parts[0],name))return false;continue;}
            if(!tree.Rename(scene,parts.front(),L"Assembly: "+name)||
               !tree.SetParents(scene,std::span<const EntityHandle>(parts).subspan(1),parts.front())||
               !tree.SetExpanded(scene,parts.front(),false))return false;
        }
        return true;
    }catch(const std::bad_alloc&){return false;}
}
inline EntityHandle PickObject(const EditorOutlinerV1& tree,EntityHandle entity)noexcept{
    auto parent=tree.Parent(entity);
    // Deliberately only authored assemblies, not arbitrary user hierarchy.
    if(parent&&tree.Name(parent).starts_with(L"Assembly: "))return parent;
    return entity;
}
inline Inventory BuildInventory(const Scene& scene,const document::SourceCatalog& catalog,
                                std::span<const std::wstring> paths={}){
    Inventory out;
    out.rows.reserve(catalog.Size());
    for(std::size_t i=0;i<catalog.Size();++i){
        std::wstring path=i<paths.size()?paths[i]:std::wstring{};
        auto name=NameFromPath(path);
        if(name.empty())name=L"Generated mesh "+std::to_wstring(i);
        out.rows.push_back({i,0,{},catalog.Base(i),std::move(name),std::move(path)});
    }
    const auto entities=scene.Enumerate();
    std::size_t visited=0;
    for(const auto& item:entities){
        if(++visited>EditorOutlinerV1::kMaxNodes){out.truncated=true;break;}
        const auto id=catalog.Resolve(item.instance.mesh);
        if(!id||*id>=out.rows.size()){++out.unknownInstances;continue;}
        auto& row=out.rows[*id];if(!row.representative)row.representative=item.handle;
        ++row.instances;++out.knownInstances;
    }
    return out;
}
inline bool ContainsFolded(std::wstring_view value,std::wstring_view query) noexcept{
    if(query.empty())return true;
    if(query.size()>value.size())return false;
    for(std::size_t i=0;i<=value.size()-query.size();++i){
        bool match=true;
        for(std::size_t j=0;j<query.size();++j)if(std::towlower(value[i+j])!=std::towlower(query[j])){match=false;break;}
        if(match)return true;
    }
    return false;
}
inline bool Matches(const Row& row,std::wstring_view query)noexcept{
    return ContainsFolded(row.name,query)||ContainsFolded(row.path,query);
}
inline std::wstring AccessibleLabel(const Row& row){
    return row.name+L", "+std::to_wstring(row.instances)+L" instances, "+
        std::to_wstring(row.mesh?row.mesh->vertices.size():0)+L" vertices, "+
        std::to_wstring(row.mesh?row.mesh->indices.size()/3:0)+L" triangles";
}
// A tiny, bounded CPU geometry preview, NOT a material-rendered thumbnail.
// Normalize actual root mesh coordinates, even when authored far from origin.
inline editor::viewport::selection_outline::Mask Thumbnail(const Row& row,editor::viewport::PickBoundsCache& cache){
    namespace ev=editor::viewport;
    namespace eo=ev::selection_outline;
    if(!row.mesh)return {};
    ev::PickStats stats{};
    const auto bounds=cache.Get(row.mesh,ev::PickBudget{},stats);
    if(!bounds||!eo::ValidBounds(*bounds))return {};
    const auto center=ev::detail::Mul(ev::detail::Add(bounds->lo,bounds->hi),.5);
    const double radius=ev::detail::Length(ev::detail::Sub(bounds->hi,bounds->lo))*.5;
    if(!std::isfinite(radius)||radius<1e-8||radius>1e8)return {};
    const double inverse=1/radius;
    auto world=math::Identity();
    const double origins[]{center.x,center.y,center.z};
    for(int i=0;i<3;++i){
        const double translation=-origins[i]*inverse;
        if(!std::isfinite(translation)||std::abs(translation)>1e8)return {};
        world.at(i,i)=float(inverse);world.at(3,i)=float(translation);
    }
    const ev::GizmoFrame frame{math::LookAtRH({2.4f,1.9f,3.2f},{0,0,0},{0,1,0}),
        math::PerspectiveFovRH(.78539816f,1.f,.05f,20.f),{0,0,80,80}};
    eo::Budget budget{30000,40000,500000,80};
    const eo::Source source{row.mesh,world,bounds};
    return eo::Build(std::span{&source,1},frame,budget);
}
// Read only the bounded tail of the engine's own startup log. Do not copy
// arbitrary files, logs of other apps, or entire multi-megabyte logs.
inline std::vector<std::string> TailLines(const std::filesystem::path& path,
    std::size_t maxBytes=49152,std::size_t maxLines=100){
    std::vector<std::string> lines;
    if(path.empty()||maxBytes==0||maxBytes>65536||maxLines==0||maxLines>256)return lines;
    std::ifstream input(path,std::ios::binary);
    if(!input)return lines;
    input.seekg(0,std::ios::end);const auto end=input.tellg();
    if(end<0)return lines;
    const auto count=(std::min)(std::uint64_t(end),std::uint64_t(maxBytes));
    input.seekg(end-std::streamoff(count));std::string block(static_cast<std::size_t>(count),'\0');
    input.read(block.data(),static_cast<std::streamsize>(count));block.resize(static_cast<std::size_t>(input.gcount()));
    std::size_t start=0;
    if(std::uint64_t(end)>count){const auto nl=block.find('\n');if(nl==std::string::npos)return lines;start=nl+1;}
    while(start<block.size()){
        const auto nl=block.find('\n',start);
        if(nl==std::string::npos)break; // last line may still be written
        auto line=block.substr(start,nl-start);if(!line.empty()&&line.back()=='\r')line.pop_back();
        if(line.size()>2048)line.resize(2048);
        if(!line.empty()){if(lines.size()==maxLines)lines.erase(lines.begin());lines.push_back(std::move(line));}
        start=nl+1;
    }
    return lines;
}
}
