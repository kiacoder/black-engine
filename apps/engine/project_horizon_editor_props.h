#pragma once
#include "mesh.h"
#include "scene.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <map>
#include <numeric>
#include <optional>
#include <array>
#include <cmath>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The v63 showcase shipped material-batched geometry. These reviewed ranges
// recover whole props from exact exports; no loose-part or face guessing.
// Original local coordinates and every triangle corner/attribute are retained.
namespace black::horizon_editor_props {
struct Range { std::size_t first,count; };
struct Group { std::string label; std::vector<Range> ranges; };
struct Layout { std::size_t vertices{},indices{}; std::vector<Group> groups; };
struct Part { std::string label; std::shared_ptr<const MeshData> mesh; };
inline Layout ReviewedLayout(std::string_view path) {
    Layout p;
    auto add=[&](std::string name,std::size_t first,std::size_t count) {
        p.groups.push_back({std::move(name),{{first,count}}});
    };
    auto repeat=[&](std::string_view name,std::size_t first,std::size_t n,std::size_t stride) {
        for(std::size_t i=0;i<n;++i)
            add(std::string(name)+" "+std::to_string(i+1),first+i*stride,stride);
    };
    if(path=="architecture/v52_material_polish/crates.glb"){
        p.vertices=840;p.indices=1260;
        repeat("Crate",0,35,24);
    }else if(path=="architecture/v49_exterior_supply_final/exterior_supplies.glb"){
        p.vertices=984;p.indices=1872;
        std::size_t start=0;
        for(std::size_t side=0;side<2;++side){
            const auto prefix=side?"East ":"West ";
            for(std::size_t i=0;i<8;++i){
                const bool box=i==3||i==4;
                const auto n=box?24u:74u;
                add(std::string(prefix)+(box?"Supply crate ":"Supply drum ")+std::to_string(i+1),start,n);
                start+=n;
            }
        }
    }else if(path=="architecture/v53_generator_final/industrial.glb"){
        p.vertices=2160;p.indices=3288;
        repeat("Industrial fitting",0,14,24);
        for(std::size_t i=0;i<4;++i){
            // Pipe body plus its two matching end mounts, written in separate
            // runs by the exporter. Keep the entire assembly together.
            p.groups.push_back({"Pipe assembly "+std::to_string(i+1),
                {{336+i*128,128},{1136+i*48,48}}});
        }
        repeat("Industrial bracket",848,12,24);
        // Each generator consists of feet, body and handles (208 vertices).
        repeat("Generator",1328,4,208);
    }else if(path=="architecture/v49_service_detail/service_accessories.glb"){
        p.vertices=2424;p.indices=3636;
        add("Installed service fittings",0,1824);
        // Five complete toolboxes: shell, lid, handle and both latches.
        repeat("Toolbox",1824,5,120);
    }
    return p;
}
// Reconstruct each disconnected solid from index connectivity and welded
// position seams (only the identity map is quantized; geometry is untouched).
// This is an explicit geometry-component fallback, not a semantic inference.
inline std::optional<Layout> ConnectedLayout(const MeshData& source,std::string_view label) {
    if(source.vertices.empty()||source.vertices.size()>500000||source.indices.empty()||
       source.indices.size()%3||source.indices.size()>3000000)return {};
    try{
        const auto count=source.vertices.size();
        std::vector<std::size_t> links(count);std::iota(links.begin(),links.end(),0);
        auto root=[&](std::size_t i){while(links[i]!=i){links[i]=links[links[i]];i=links[i];}return i;};
        auto join=[&](std::size_t a,std::size_t b){a=root(a);b=root(b);if(a!=b)links[(std::max)(a,b)]=(std::min)(a,b);};
        std::map<std::array<std::int64_t,3>,std::size_t> welded;
        for(std::size_t i=0;i<count;++i){
            std::array<std::int64_t,3> key{};
            for(std::size_t k=0;k<3;++k){
                const double x=source.vertices[i].position[k];
                if(!std::isfinite(x)||std::abs(x)>1e6)return {};
                key[k]=std::llround(x*100000.);
            }
            const auto [it,inserted]=welded.emplace(key,i);
            if(!inserted)join(i,it->second);
        }
        for(std::size_t t=0;t<source.indices.size();t+=3){
            const auto a=source.indices[t],b=source.indices[t+1],c=source.indices[t+2];
            if(a>=count||b>=count||c>=count)return {};
            join(a,b);join(a,c);
        }
        Layout out{count,source.indices.size(),{}};
        std::vector<std::size_t> group(count,SIZE_MAX);
        for(std::size_t i=0;i<count;++i){
            const auto id=root(i);
            if(group[id]==SIZE_MAX){
                if(out.groups.size()>=4096)return {};
                group[id]=out.groups.size();
                out.groups.push_back({std::string(label)+" "+std::to_string(out.groups.size()+1),{}});
            }
            auto& ranges=out.groups[group[id]].ranges;
            if(!ranges.empty()&&ranges.back().first+ranges.back().count==i)++ranges.back().count;
            else ranges.push_back({i,1});
        }
        return out;
    }catch(const std::bad_alloc&){return {};}
}
inline std::string Stem(std::string_view p){
    const auto slash=p.find_last_of('/');if(slash!=std::string_view::npos)p.remove_prefix(slash+1);
    if(p.ends_with(".glb"))p.remove_suffix(4);
    return std::string(p);
}
inline std::optional<Layout> FullLayout(std::string_view path,const MeshData& source){
    auto p=ReviewedLayout(path);
    auto run=[&](std::string_view label,std::size_t first,std::size_t n,std::size_t stride){
        for(std::size_t i=0;i<n;++i)p.groups.push_back({std::string(label)+" "+std::to_string(i+1),{{first+i*stride,stride}}});
    };
    auto exact=[&](std::size_t vertices,std::size_t indices){
        p={vertices,indices,{}};
    };
    if(path=="architecture/v49_service_detail/service_accessories.glb"){
        exact(2424,3636);run("Service fixture",0,76,24);run("Toolbox",1824,5,120);
    }else if(!p.groups.empty())return p;
    else if(path.starts_with("external/v20_forest_batches/")){
        const auto n=source.vertices.size()/18846;
        if(!n||n>32||source.vertices.size()!=n*18846||source.indices.size()!=n*18846)return {};
        exact(n*18846,n*18846);run(Stem(path)+" tree",0,n,18846);
    }else if(path=="external/v25_shrubs/asset.glb"){
        exact(20160,20160);run("Shrub",0,120,168);
    }else if(path=="external/v16_grass/asset.glb"){
        exact(106218,106218);run("Grass tuft",0,1967,54);
    }else if(path=="textured/v32_high_density/rocks.glb"){
        auto connected=ConnectedLayout(source,"Rock");
        if(!connected||connected->groups.size()!=225||connected->vertices!=122490||connected->indices!=391968)return {};
        return connected;
    }else if(path=="architecture/v47_solar_modules/solar_modules.glb"){
        exact(576,864);run("Solar frame",0,8,72);
    }else if(path=="architecture/v58_furniture_quality/fabric.glb"){
        exact(4632,18432);run("Bunk cushions",0,3,264);run("Chair cushions",792,5,768);
    }else if(path=="architecture/v58_furniture_quality/caster_tires.glb"){
        exact(8000,36000);run("Chair tires",0,5,1600);
    }else if(path=="architecture/v58_furniture_quality/caster_forks.glb"){
        exact(9600,44100);run("Chair casters",0,5,1920);
    }else if(path=="architecture/v63_operations_repaired/leaf.glb"){
        exact(4800,7200);run("Plant leaves",0,2,2400);
    }else if(path=="architecture/v63_operations_repaired/leaf_light.glb"){
        exact(1920,2880);run("Plant pale leaves",0,2,960);
    }else if(path=="architecture/v63_operations_repaired/soil.glb"){
        exact(200,576);run("Plant soil",0,2,100);
    }else if(path=="architecture/v63_operations_repaired/ceramic.glb"){
        exact(594,2688);run("Plant pot",0,2,297);
    }else if(path.starts_with("architecture/")&&!path.starts_with("architecture/v44_detail_polished/")){
        auto connected=ConnectedLayout(source,Stem(path)+" part");
        if(!connected)return {};
        if(connected->groups.size()>1)return connected;
        return Layout{};
    }else return Layout{}; // single authored asset / continuous terrain
    if(p.vertices!=source.vertices.size()||p.indices!=source.indices.size())return {};
    return p;
}
// Assembly keys attach disjoint material pieces to the same *authored*
// object. We only assign keys in reviewed regions, never by global proximity.
inline std::string AssemblyKey(std::string_view path,std::string_view label,const MeshData& mesh){
    auto numbered=[&](std::string_view prefix,std::string_view key)->std::string{
        if(!label.starts_with(prefix))return {};
        const auto n=label.substr(prefix.size());if(n.empty()||n.size()>3||
            std::any_of(n.begin(),n.end(),[](char c){return c<'0'||c>'9';}))return {};
        return std::string(key)+std::string(n);
    };
    if(path.starts_with("architecture/v44_detail_polished/")){
        auto stem=Stem(path);
        if(stem.starts_with("bench_"))return "Workshop bench";
        if(stem.starts_with("cabinet_"))return "Workshop cabinet";
        if(stem.starts_with("cargo_"))return "Workshop cargo box";
    }
    for(auto prefix:{"Chair cushions ","Chair tires ","Chair casters "})
        if(auto key=numbered(prefix,"Chair ");!key.empty())return key;
    if(auto key=numbered("Bunk cushions ","Bunk bed ");!key.empty())return key;
    if(auto key=numbered("Solar frame ","Solar panel ");!key.empty())return key;
    for(auto prefix:{"Plant leaves ","Plant pale leaves ","Plant soil ","Plant pot "})
        if(auto key=numbered(prefix,"Potted plant ");!key.empty())return key;
    if(path.starts_with("architecture/v47_solar_glass/")){
        auto s=Stem(path);
        if(s.size()==9&&s.starts_with("solar_")&&s[6]>='0'&&s[6]<='1'&&s[7]=='_'&&s[8]>='0'&&s[8]<='3')
            return "Solar panel "+std::to_string((s[6]-'0')*4+(s[8]-'0')+1);
    }
    if(mesh.vertices.empty()||!path.starts_with("architecture/"))return {};
    std::array<double,3> lo{},hi{};
    for(std::size_t k=0;k<3;++k)lo[k]=hi[k]=mesh.vertices.front().position[k];
    for(const auto& v:mesh.vertices)for(std::size_t k=0;k<3;++k){
        lo[k]=(std::min)(lo[k],double(v.position[k]));hi[k]=(std::max)(hi[k],double(v.position[k]));
    }
    auto inside=[&](double x0,double x1,double y0,double y1,double z0,double z1){
        constexpr double eps=.003;
        return lo[0]>=x0-eps&&hi[0]<=x1+eps&&lo[1]>=y0-eps&&hi[1]<=y1+eps&&lo[2]>=z0-eps&&hi[2]<=z1+eps;
    };
    if(path.starts_with("architecture/v63_operations_repaired/")){
        // Exact arrangement in tools/prepare_horizon_operations_repaired.py.
        const std::array<std::array<double,2>,4> cases{{{.955,-.51},{.955,-.02},{1.385,-.49},{1.385,.03}}};
        if(path.ends_with("equipment_labels.glb")){
            if(auto n=numbered("equipment_labels part ","Instrument case ");!n.empty()&&n.back()<='4')return n;
        }
        for(std::size_t i=0;i<cases.size();++i){
            const auto y=cases[i][0],z=cases[i][1];
            if(inside(8.852,9.23,y,y+.25,z,z+.395))return "Instrument case "+std::to_string(i+1);
        }
        if(inside(8.83,9.31,1.81,2.01,-.47,-.09))return "Rack test meter";
        if(inside(6.99,7.48,1.56,1.77,-.64,-.21))return "Diagnostic meter";
        if(inside(7.10,7.48,1.06,1.33,-.64,-.18))return "Trolley storage case";
        if(inside(6.92,7.60,.75,1.58,-.79,.03))return "Diagnostic trolley";
        if(inside(8.83,9.31,.75,1.95,-.61,.56))return "Instrument rack";
        if(inside(9.33,9.41,2.37,3.55,-1.72,.49))return "Mission board";
        const std::array<std::array<double,2>,3> bottles{{{7.85,3.58},{5.16,3.58},{7.85,-3.83}}};
        for(std::size_t i=0;i<bottles.size();++i){
            const auto x=bottles[i][0],z=bottles[i][1];
            if(inside(x-.05,x+.05,1.61,1.87,z-.05,z+.05))return "Bottle "+std::to_string(i+1);
        }
        const std::array<std::array<double,2>,3> books{{{8.02,3.49},{5.34,3.49},{8.03,-3.96}}};
        for(std::size_t i=0;i<books.size();++i){
            const auto x=books[i][0],z=books[i][1];
            if(inside(x,x+.21,1.61,1.67,z,z+.16))return "Notebook "+std::to_string(i+1);
        }
        if(inside(8.29,8.53,1.73,2.1,1.09,1.37))return "Portable radio";
        return {};
    }
    const bool furniture=path.starts_with("architecture/v45_equipment_polished/")||
        path.starts_with("architecture/v47_solar_modules/equipment")||path.starts_with("architecture/v58_furniture_quality/")||
        path.starts_with("architecture/v51_uv_quality/display")||path.starts_with("architecture/v46_glass_covers/");
    if(!furniture)return {};
    const std::array<std::array<double,2>,5> chairs{{{3.10,10.95},{7.80,2.85},{5.20,2.85},{7.80,-4.55},{3.12,-10.95}}};
    if(path.ends_with("/steel.glb")||path.ends_with("/white.glb")||path.ends_with("/fabric.glb")){
        for(std::size_t i=0;i<chairs.size();++i){
            const auto x=chairs[i][0],z=chairs[i][1];
            if(inside(x-.41,x+.41,.74,1.82,z-.41,z+.41))return "Chair "+std::to_string(i+1);
        }
        for(std::size_t i=0;i<3;++i){
            const double z=std::array<double,3>{3.8,.1,-3.5}[i];
            if(inside(-8.55,-7.29,.74,2.92,z-1.10,z+1.10))return "Bunk bed "+std::to_string(i+1);
        }
    }
    const std::array<std::array<double,2>,10> displays{{{2.55,11.971},{3.65,11.971},{7.25,3.921},{8.35,3.921},{4.65,3.921},{5.75,3.921},{7.25,-3.479},{8.35,-3.479},{2.57,-11.729},{3.67,-11.729}}};
    for(std::size_t i=0;i<displays.size();++i){
        const auto x=displays[i][0],z=displays[i][1];
        if(inside(x-.46,x+.46,1.65,2.34,z-.18,z+.18))return "Monitor "+std::to_string(i+1);
    }
    return {};
}
inline std::string SourceLabel(std::string_view path,std::string_view label,const MeshData& mesh,bool assembly){
    std::string result(path);
    if(!label.empty())result+="#"+std::string(label);
    if(assembly){
        auto key=AssemblyKey(path,label,mesh);
        if(!key.empty()){
            if(label.empty())result+="#"+Stem(path);
            result+="|"+key;
        }
    }
    return result;
}
inline bool Split(const MeshData& source,const Layout& plan,std::vector<Part>& output) {
    if(plan.groups.empty()||plan.groups.size()>4096||
       source.vertices.size()!=plan.vertices||source.indices.size()!=plan.indices||
       !source.jointIndices.empty()||!source.jointWeights.empty()||
       !source.jointIndices1.empty()||!source.jointWeights1.empty()||
       source.jointInverseTransposeNormals||source.dualQuaternionSkinning||
       !Scene::ValidateMeshData(source))return false;
    try{
        std::vector<Part> staged;
        std::vector<std::shared_ptr<MeshData>> meshes;
        std::vector<std::size_t> owners(plan.vertices,SIZE_MAX),indices(plan.vertices,SIZE_MAX);
        staged.reserve(plan.groups.size());meshes.reserve(plan.groups.size());
        for(std::size_t i=0;i<plan.groups.size();++i){
            const auto& g=plan.groups[i];if(g.label.empty()||g.ranges.empty())return false;
            auto dst=std::make_shared<MeshData>();
            dst->pbrMetallic=source.pbrMetallic;dst->pbrRoughness=source.pbrRoughness;dst->material=source.material;
            for(const auto range:g.ranges){
                if(!range.count||range.first>=plan.vertices||range.count>plan.vertices-range.first)return false;
                for(auto v=range.first;v<range.first+range.count;++v){
                    if(owners[v]!=SIZE_MAX)return false;
                    owners[v]=i;indices[v]=dst->vertices.size();
                    dst->vertices.push_back(source.vertices[v]);
                    if(!source.normals.empty())dst->normals.push_back(source.normals[v]);
                    if(!source.tangents.empty())dst->tangents.push_back(source.tangents[v]);
                    if(!source.texcoords0.empty())dst->texcoords0.push_back(source.texcoords0[v]);
                }
            }
            staged.push_back({g.label,dst});meshes.push_back(std::move(dst));
        }
        if(std::find(owners.begin(),owners.end(),SIZE_MAX)!=owners.end())return false;
        for(std::size_t t=0;t<source.indices.size();t+=3){
            const auto a=source.indices[t],b=source.indices[t+1],c=source.indices[t+2];
            const auto group=owners[a];
            if(owners[b]!=group||owners[c]!=group)return false; // never slice a face
            auto& m=*meshes[group];
            for(auto v:{a,b,c})m.indices.push_back(static_cast<std::uint32_t>(indices[v]));
            if(!source.triangleMaterialIds.empty())m.triangleMaterialIds.push_back(source.triangleMaterialIds[t/3]);
        }
        for(const auto& part:staged)if(!Scene::ValidateMeshData(*part.mesh))return false;
        output=std::move(staged);return true;
    }catch(const std::bad_alloc&){return false;}
}
} // namespace black::horizon_editor_props
