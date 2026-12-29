#pragma once
#include "scene_editor_outliner.h"
#include "baked_sky_editor.h"
#include <bit>
#include <iomanip>
#include <locale>
#include <map>
#include <limits>
#include <iterator>
#include <unordered_map>
#include <sstream>
#include <type_traits>

namespace black::app {
namespace document {
// Bound V2 documents with all 4096 objects using maximum-length names and
// four maximum-length tags, plus matrices and variants, while retaining a
// small fixed input cap. V1 and V2 share the same bounded decoder.
inline constexpr std::size_t kMaxDocumentBytes=8u*1024u*1024u;
inline constexpr std::size_t kMaxVariants=EditorOutlinerV1::kMaxNodes;
inline constexpr std::size_t kMaxRestoredMaterialBytes=256u*1024u*1024u;

// A compatibility fingerprint, NOT authentication. Hash the immutable
// baseline's actual data, not paths or process-dependent pointers.
class Fingerprint {
    std::uint64_t value_=14695981039346656037ull;
public:
    void Bytes(const void* ptr,std::size_t n)noexcept{
        const auto* p=static_cast<const unsigned char*>(ptr);
        for(std::size_t i=0;i<n;++i){value_^=p[i];value_*=1099511628211ull;}
    }
    void Number(std::uint64_t n)noexcept{
        for(unsigned i=0;i<8;++i){const auto b=static_cast<unsigned char>(n>>(i*8));Bytes(&b,1);}
    }
    void Float(float v)noexcept{Number(std::bit_cast<std::uint32_t>(v));}
    template<class T> void Stream(const std::vector<T>& v)noexcept{
        static_assert(std::is_trivially_copyable_v<T>);
        Number(v.size());if(!v.empty())Bytes(v.data(),v.size()*sizeof(T));
    }
    void Image(const horizon::MaterialImageRgba8V1& im)noexcept{
        Number(im.width);Number(im.height);Number(static_cast<unsigned>(im.encoding));Stream(im.rgba);
    }
    void Mesh(const MeshData& m,std::optional<std::uint64_t> materialDigest={})noexcept{
        static_assert(sizeof(MeshVertex)==6*sizeof(float));
        Stream(m.vertices);Stream(m.indices);Stream(m.normals);Stream(m.tangents);Stream(m.texcoords0);
        Stream(m.jointIndices);Stream(m.jointWeights);Stream(m.jointIndices1);Stream(m.jointWeights1);
        Stream(m.triangleMaterialIds);Float(m.pbrMetallic);Float(m.pbrRoughness);
        Number(m.jointInverseTransposeNormals);Number(m.dualQuaternionSkinning);Number(bool(m.material));
        if(m.material){if(materialDigest)Number(*materialDigest);else Material(*m.material);}
    }
    void Material(const horizon::MaterialAssetV1& a)noexcept{
            for(float v:a.baseColorFactor)Float(v);
            Float(a.metallicFactor);Float(a.roughnessFactor);Float(a.normalScale);
            for(float v:a.emissiveFactor)Float(v);
            for(auto mode:{a.wrapU,a.wrapV,a.metallicRoughnessWrapU,a.metallicRoughnessWrapV,a.normalWrapU,a.normalWrapV,a.emissiveWrapU,a.emissiveWrapV})
                Number(static_cast<unsigned>(mode));
            Image(a.baseColor);Image(a.metallicRoughness);Image(a.normalMap);Image(a.emissive);
            Number(static_cast<unsigned>(a.alphaMode));Float(a.alphaCutoff);
            Number(a.doubleSided);Number(a.bakedVertexOcclusionV1);Number(a.nativeThinGlassV1);
            Number(a.nativePackedTerrainDetailV1);Number(a.nativePackedTerrainNormalV1);
            Number(a.nativePackedTerrainPortableFilterV1);Number(a.nativePackedTerrainAdaptiveFilterV1);
    }
    std::uint64_t Value()const noexcept{return value_;}
};
// Scene revisions and metadata edits are independent of redraws and input.
class EditCheckpoint {
    std::uint64_t identity_=0,sceneRevision_=0,metadataRevision_=0;
public:
    bool Ready()const noexcept{return identity_!=0;}
    void Mark(const Scene& scene,const EditorOutlinerV1& tree)noexcept{
        identity_=scene.IdentityV1();sceneRevision_=scene.Revision();metadataRevision_=tree.MetadataRevision();
    }
    bool Dirty(const Scene& scene,const EditorOutlinerV1& tree)const noexcept{
        return Ready()&&(identity_!=scene.IdentityV1()||sceneRevision_!=scene.Revision()||metadataRevision_!=tree.MetadataRevision());
    }
};
using MeshOwner=std::shared_ptr<const MeshData>;
using WeakOwner=std::weak_ptr<const MeshData>;
using OwnerMap=std::map<WeakOwner,std::size_t,std::owner_less<WeakOwner>>;
class SourceCatalog {
    std::vector<MeshOwner> base_;
    OwnerMap owners_;
    std::shared_ptr<const horizon::MaterialImageRgba8V1> atlas_;
    std::optional<std::uint64_t> fingerprint_;
    bool valid_=false;
public:
    bool Capture(const Scene& scene){
        if(valid_)return false;
        try {
            if(scene.Size()>kMaxVariants)return false;
            for(const auto& e:scene.Enumerate()){
                const auto& mesh=e.instance.mesh;
                if(!mesh)return false;
                if(!owners_.contains(mesh)){owners_.emplace(mesh,base_.size());base_.push_back(mesh);}
            }
            atlas_=scene.BakedSkyLayerV1().atlas;valid_=true;return true;
        }catch(const std::bad_alloc&){base_.clear();owners_.clear();return false;}
    }
    bool Valid()const noexcept{return valid_;}
    std::size_t Size()const noexcept{return base_.size();}
    const auto& Atlas()const noexcept{return atlas_;}
    const MeshOwner& Base(std::size_t i)const{return base_.at(i);}
    std::optional<std::size_t> Resolve(const MeshOwner& mesh)const{
        if(!valid_||!mesh)return {};
        const auto found=owners_.find(mesh);
        return found==owners_.end()?std::nullopt:std::optional{found->second};
    }
    // Append-only base IDs keep earlier reference/history mappings stable.
    std::optional<std::size_t> AppendBase(const MeshOwner& mesh){
        if(!valid_||!mesh||!Scene::ValidateMeshData(*mesh))return {};
        if(auto existing=Resolve(mesh))return SameOwner(base_[*existing],mesh)?existing:std::nullopt;
        if(base_.size()>=kMaxVariants)return {};
        try{
            const auto id=base_.size();base_.reserve(id+1);
            if(!owners_.emplace(mesh,id).second)return {};
            base_.push_back(mesh);fingerprint_.reset();return id;
        }catch(const std::bad_alloc&){return {};}
    }
    bool TrackDerived(const MeshOwner& source,const MeshOwner& next){
        const auto id=Resolve(source);if(!id||!next)return false;
        if(auto existing=Resolve(next))return *existing==*id;
        try {
            for(auto it=owners_.begin();it!=owners_.end();)
                if(it->first.expired())it=owners_.erase(it);else ++it;
            if(owners_.size()>=2*kMaxVariants)return false;
            owners_.emplace(next,*id);return true;
        }catch(const std::bad_alloc&){return false;}
    }
    std::uint64_t Token()noexcept{
        if(!fingerprint_){
            Fingerprint hash;hash.Number(base_.size());
            // Preserve the established token for the original/batch-v1 scene.
            // Large editor catalogs share materials among thousands of small props.
            // Cache the content digest (never address identity in the final hash).
            if(base_.size()>512){
                hash.Number(0x4245534341545632ull);
                std::map<const horizon::MaterialAssetV1*,std::uint64_t> cache;
                for(const auto& mesh:base_){
                    std::optional<std::uint64_t> digest;
                    if(mesh->material){
                        auto at=cache.find(mesh->material.get());
                        if(at!=cache.end())digest=at->second;
                        else{
                            Fingerprint material;material.Material(*mesh->material);digest=material.Value();
                            try{cache.emplace(mesh->material.get(),*digest);}catch(const std::bad_alloc&){}
                        }
                    }
                    hash.Mesh(*mesh,digest);
                }
            }else for(const auto& mesh:base_)hash.Mesh(*mesh);
            hash.Number(bool(atlas_));if(atlas_)hash.Image(*atlas_);
            fingerprint_=hash.Value();
        }
        return *fingerprint_;
    }
};
struct Variant {
    std::size_t source=0;
    bool modified=false,recolor=false;
    MaterialEdit material{};
    float pbrMetallic=0,pbrRoughness=.78f;
};
struct Object {
    std::size_t variant=0;
    int parent=-1;
    bool expanded=true,lod=false;
    std::wstring name;
    math::Mat4 world{};
    object_tags::Metadata tags{};
};
struct Document {
    std::uint64_t catalog=0;
    SkyEdit sky{};
    editor::BakedSkyControlsV1 baked{};
    std::vector<Variant> variants;
    std::vector<Object> objects;
};
inline MaterialEdit ReadMaterial(const MeshData& mesh){
    if(mesh.material){const auto& m=*mesh.material;return {{m.baseColorFactor[0],m.baseColorFactor[1],m.baseColorFactor[2]},m.metallicFactor,m.roughnessFactor};}
    const auto& c=mesh.vertices.front().color;
    return {{c[0],c[1],c[2]},mesh.pbrMetallic,mesh.pbrRoughness};
}
inline bool DescribeVariant(SourceCatalog& catalog,const MeshOwner& mesh,Variant& v){
    const auto id=catalog.Resolve(mesh);if(!id)return false;
    const auto& base=catalog.Base(*id);v.source=*id;v.modified=!SameOwner(mesh,base);
    v.material=ReadMaterial(*mesh);v.pbrMetallic=mesh->pbrMetallic;v.pbrRoughness=mesh->pbrRoughness;
    if(v.modified){
        if(!MaterialCloneWithinBudget(*base)||bool(base->material)!=bool(mesh->material)||mesh->vertices.size()!=base->vertices.size())return false;
        if(!mesh->material){
            for(std::size_t i=0;i<mesh->vertices.size();++i)
                if(!std::equal(std::begin(mesh->vertices[i].color),std::end(mesh->vertices[i].color),std::begin(base->vertices[i].color)))v.recolor=true;
            if(v.recolor)for(const auto& vertex:mesh->vertices)
                if(!std::equal(v.material.color.begin(),v.material.color.end(),std::begin(vertex.color)))return false;
        }
    }
    return true;
}
inline bool ValidVariant(const Variant& v,const SourceCatalog& catalog){
    if(v.source>=catalog.Size()||(!v.modified&&v.recolor))return false;
    const auto& base=catalog.Base(v.source);
    if(v.recolor&&base->material)return false;
    if(!v.modified)return v.material==ReadMaterial(*base)&&v.pbrMetallic==base->pbrMetallic&&v.pbrRoughness==base->pbrRoughness;
    const auto range=[](float x,float lo){return std::isfinite(x)&&x>=lo&&x<=1.f;};
    for(float x:v.material.color)if(!range(x,0))return false;
    if(!range(v.material.metallic,0)||!range(v.material.roughness,base->material?0.f:.045f)||
       !range(v.pbrMetallic,0)||!range(v.pbrRoughness,.045f))return false;
    if(!base->material&&v.material.color!=ReadMaterial(*base).color&&!v.recolor)return false;
    if(!base->material&&(v.material.metallic!=v.pbrMetallic||v.material.roughness!=v.pbrRoughness))return false;
    return MaterialCloneWithinBudget(*base);
}
inline MeshOwner RestoreVariant(SourceCatalog& catalog,const Variant& v){
    if(!ValidVariant(v,catalog))return {};
    const auto& base=catalog.Base(v.source);
    if(!v.modified)return base;
    auto mesh=std::make_shared<MeshData>(*base);
    mesh->pbrMetallic=v.pbrMetallic;mesh->pbrRoughness=v.pbrRoughness;
    if(mesh->material){
        auto mat=std::make_shared<horizon::MaterialAssetV1>(*mesh->material);
        std::copy(v.material.color.begin(),v.material.color.end(),mat->baseColorFactor.begin());
        mat->metallicFactor=v.material.metallic;mat->roughnessFactor=v.material.roughness;mesh->material=std::move(mat);
    }else if(v.recolor)for(auto& x:mesh->vertices)std::copy(v.material.color.begin(),v.material.color.end(),std::begin(x.color));
    if(!Scene::ValidateMeshData(*mesh)||!catalog.TrackDerived(base,mesh))return {};
    return mesh;
}
inline bool ValidWorld(const math::Mat4& world){return ValidEditorWorld(world);}
// Charge each distinct modified variant for the actual geometry and texture
// bytes it will materialize, rather than assuming every edit costs 16 MiB.
inline bool ValidVariantBudget(const Document& doc,const SourceCatalog& catalog){
    std::size_t total=0;
    for(const auto& variant:doc.variants){
        if(!ValidVariant(variant,catalog))return false;
        if(!variant.modified)continue;
        const auto bytes=MaterialCloneBytes(*catalog.Base(variant.source));
        if(!bytes||*bytes>kMaxRestoredMaterialBytes-total)return false;
        total+=*bytes;
    }
    return true;
}
// Preflight a new material clone against the same budget used by save/load.
// Exclude the replaced instance but still charge any other live owner of its
// old variant. Undo-retained variants are not serialized into the document.
inline bool MaterialEditFitsDocument(const Scene& scene,const SourceCatalog& catalog,EntityHandle target){
    try{
        const auto source=catalog.Resolve(scene.GetMesh(target));
        if(!source)return false;
        const auto proposed=MaterialCloneBytes(*catalog.Base(*source));
        if(!proposed||*proposed>kMaxRestoredMaterialBytes)return false;
        std::size_t total=*proposed;OwnerMap tracked;
        for(const auto& item:scene.Enumerate()){
            if(item.handle==target)continue;
            const auto& mesh=item.instance.mesh;const auto id=catalog.Resolve(mesh);
            if(!id)return false;
            const auto& base=catalog.Base(*id);
            if(SameOwner(mesh,base)||!tracked.emplace(mesh,*id).second)continue;
            const auto bytes=MaterialCloneBytes(*base);
            if(!bytes||*bytes>kMaxRestoredMaterialBytes-total)return false;
            total+=*bytes;
        }
        return true;
    }catch(const std::bad_alloc&){return false;}
}
// Names are encoded as six hex digits per Unicode scalar, independent of
// locale and wchar_t width. Invalid surrogate pairs are rejected.
inline std::optional<std::string> EncodeName(std::wstring_view value){
    if(value.empty()||value.size()>96)return {};
    constexpr char digits[]="0123456789abcdef";std::string result;result.reserve(value.size()*6);
    for(std::size_t i=0;i<value.size();++i){
        std::uint32_t cp=static_cast<std::uint32_t>(value[i]);
        if constexpr(sizeof(wchar_t)==2)if(cp>=0xd800&&cp<=0xdbff){
            if(++i==value.size())return {};
            auto low=static_cast<std::uint32_t>(value[i]);if(low<0xdc00||low>0xdfff)return {};
            cp=0x10000+((cp-0xd800)<<10)+(low-0xdc00);
        }
        if(cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff)||cp<32||(cp>=127&&cp<=159))return {};
        for(int shift=20;shift>=0;shift-=4)result.push_back(digits[(cp>>shift)&15]);
    }
    return result;
}
inline std::optional<std::wstring> DecodeName(std::string_view hex){
    if(hex.empty()||hex.size()%6||hex.size()>96*6)return {};
    std::wstring value;
    for(std::size_t i=0;i<hex.size();i+=6){
        std::uint32_t cp=0;
        for(std::size_t j=0;j<6;++j){const auto c=hex[i+j];
            unsigned v=c>='0'&&c<='9'?unsigned(c-'0'):c>='a'&&c<='f'?unsigned(c-'a'+10):16u;
            if(v>15)return {};
            cp=(cp<<4)|v;
        }
        if(cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff)||cp<32||(cp>=127&&cp<=159))return {};
        if constexpr(sizeof(wchar_t)==2){if(cp>=0x10000){cp-=0x10000;value.push_back(wchar_t(0xd800+(cp>>10)));value.push_back(wchar_t(0xdc00+(cp&1023)));}else value.push_back(wchar_t(cp));}
        else value.push_back(wchar_t(cp));
    }
    if(value.size()>96)return {};
    return value;
}
inline bool ValidateGraph(const Document& doc){
    if(doc.objects.size()>EditorOutlinerV1::kMaxNodes||doc.variants.size()>kMaxVariants)return false;
    for(std::size_t i=0;i<doc.objects.size();++i){
        const auto& x=doc.objects[i];if(x.variant>=doc.variants.size()||x.parent<-1||x.parent>=static_cast<int>(doc.objects.size())||
            !ValidWorld(x.world)||!EncodeName(x.name)||!object_tags::Valid(x.tags))return false;
    }
    for(std::size_t i=0;i<doc.objects.size();++i){
        int next=doc.objects[i].parent;
        for(std::size_t step=0;next>=0;++step){
            if(next==static_cast<int>(i)||step>=doc.objects.size())return false;
            next=doc.objects[std::size_t(next)].parent;
        }
    }
    return true;
}
inline std::optional<Document> Capture(const Scene& scene,EditorOutlinerV1& tree,SourceCatalog& catalog){
    if(!catalog.Valid()||scene.Size()>EditorOutlinerV1::kMaxNodes||!tree.Sync(scene)||scene.BakedSkyLayerV1().atlas!=catalog.Atlas())return {};
    Document doc;doc.catalog=catalog.Token();doc.sky=ReadSky(scene);doc.baked=editor::ReadBakedSkyControlsV1(scene);
    try {
        const auto items=scene.Enumerate();doc.objects.reserve(items.size());OwnerMap variants;
        std::unordered_map<std::uint32_t,std::size_t> indices;indices.reserve(items.size());
        for(std::size_t i=0;i<items.size();++i)indices.emplace(items[i].handle.index,i);
        for(const auto& e:items){
            auto [it,inserted]=variants.emplace(e.instance.mesh,doc.variants.size());
            if(inserted){Variant v;if(!DescribeVariant(catalog,e.instance.mesh,v)||!ValidVariant(v,catalog))return {};doc.variants.push_back(v);}
            int parent=-1;
            if(auto h=tree.Parent(e.handle);h){const auto p=indices.find(h.index);if(p==indices.end()||items[p->second].handle!=h)return {};parent=static_cast<int>(p->second);}
            doc.objects.push_back({it->second,parent,tree.Expanded(e.handle),scene.IsBlackMeshLodEnabled(e.handle),
                                  std::wstring(tree.Name(e.handle)),e.instance.world,tree.Tags(e.handle)});
        }
        return ValidateGraph(doc)&&ValidVariantBudget(doc,catalog)?std::optional{std::move(doc)}:std::nullopt;
    }catch(const std::bad_alloc&){return {};}
}
inline std::optional<std::string> Encode(const Document& doc){
    try {
        if(!ValidateGraph(doc))return {};
        std::ostringstream s;s.imbue(std::locale::classic());s<<std::setprecision(std::numeric_limits<float>::max_digits10);
        const bool v2=std::any_of(doc.objects.begin(),doc.objects.end(),[](const auto& e){return !e.tags.Empty();});
        s<<(v2?"BLACK_EDITOR_SCENE_V2 ":"BLACK_EDITOR_SCENE_V1 ")<<doc.catalog<<' '<<doc.variants.size()<<' '<<doc.objects.size()<<'\n';
        s<<"SKY "<<doc.sky.atmosphereEnabled<<' '<<doc.sky.groundY<<' '<<doc.sky.miePhase<<'\n';
        s<<"BAKED "<<doc.baked.enabled<<' '<<doc.baked.cloudYawRadians<<' '<<doc.baked.windRadiansPerSecond<<' '<<doc.baked.cloudContrast<<' '<<doc.baked.shapeStrength<<'\n';
        for(const auto& v:doc.variants){
            s<<"MESH "<<v.source<<' '<<v.modified<<' '<<v.recolor;
            for(float c:v.material.color)s<<' '<<c;
            s<<' '<<v.material.metallic<<' '<<v.material.roughness<<' '<<v.pbrMetallic<<' '<<v.pbrRoughness<<'\n';
        }
        for(const auto& e:doc.objects){
            s<<"ENTITY "<<e.variant<<' '<<e.parent<<' '<<e.expanded<<' '<<e.lod<<' '<<*EncodeName(e.name);
            for(float v:e.world.values)s<<' '<<v;
            if(v2){const auto encoded=object_tags::Encode(e.tags);if(!encoded)return {};s<<' '<<*encoded;}
            s<<'\n';
        }
        s<<"END\n";auto bytes=s.str();
        return bytes.size()<=kMaxDocumentBytes?std::optional{std::move(bytes)}:std::nullopt;
    }catch(const std::bad_alloc&){return {};}
}
inline std::optional<Document> Decode(std::string_view bytes,SourceCatalog& catalog){
    if(!catalog.Valid()||bytes.empty()||bytes.size()>kMaxDocumentBytes)return {};
    try {
        std::istringstream s{std::string(bytes)};s.imbue(std::locale::classic());
        Document doc;std::string key,name;std::size_t meshes=0,count=0;
        if(!(s>>key>>doc.catalog>>meshes>>count)||(key!="BLACK_EDITOR_SCENE_V1"&&key!="BLACK_EDITOR_SCENE_V2")||doc.catalog!=catalog.Token()||
           meshes>kMaxVariants||count>EditorOutlinerV1::kMaxNodes)return {};
        const bool v2=key=="BLACK_EDITOR_SCENE_V2";
        auto boolean=[&](bool& value){unsigned n=0;if(!(s>>n)||n>1)return false;value=n!=0;return true;};
        if(!(s>>key)||key!="SKY"||!boolean(doc.sky.atmosphereEnabled)||!(s>>doc.sky.groundY>>doc.sky.miePhase))return {};
        if(!(s>>key)||key!="BAKED"||!boolean(doc.baked.enabled)||!(s>>doc.baked.cloudYawRadians>>doc.baked.windRadiansPerSecond>>doc.baked.cloudContrast>>doc.baked.shapeStrength))return {};
        doc.variants.resize(meshes);doc.objects.resize(count);
        for(auto& v:doc.variants){
            if(!(s>>key>>v.source)||key!="MESH"||!boolean(v.modified)||!boolean(v.recolor))return {};
            for(float& c:v.material.color)if(!(s>>c))return {};
            if(!(s>>v.material.metallic>>v.material.roughness>>v.pbrMetallic>>v.pbrRoughness)||!ValidVariant(v,catalog))return {};
        }
        for(auto& e:doc.objects){
            if(!(s>>key>>e.variant>>e.parent)||key!="ENTITY"||!boolean(e.expanded)||!boolean(e.lod)||!(s>>name))return {};
            auto decoded=DecodeName(name);if(!decoded)return {};e.name=std::move(*decoded);
            for(float& v:e.world.values)if(!(s>>v))return {};
            if(v2){std::string token;if(!(s>>token))return {};auto tags=object_tags::Decode(token);if(!tags)return {};e.tags=std::move(*tags);}
        }
        if(!(s>>key)||key!="END"||(s>>key)||!s.eof()||!ValidateGraph(doc)||!ValidVariantBudget(doc,catalog))return {};
        return doc;
    }catch(const std::bad_alloc&){return {};}
}
// A complete staged Scene and hierarchy are validated before replacing the
// existing preview. The copy shares immutable meshes, not geometry buffers.
inline bool Load(Scene& scene,EditorOutlinerV1& tree,SourceCatalog& catalog,const Document& doc){
    try {
        if(!catalog.Valid()||doc.catalog!=catalog.Token()||!ValidateGraph(doc)||!ValidVariantBudget(doc,catalog))return false;
        Scene staged=scene;EditorOutlinerV1 nextTree;
        auto atmosphere=staged.AtmosphereV1();atmosphere.enabled=doc.sky.atmosphereEnabled;
        atmosphere.worldGroundY=doc.sky.groundY;atmosphere.settings.miePhaseG=doc.sky.miePhase;
        auto baked=staged.BakedSkyLayerV1();baked.atlas=catalog.Atlas();baked.enabled=doc.baked.enabled;baked.cloudYawRadians=doc.baked.cloudYawRadians;
        baked.windRadiansPerSecond=doc.baked.windRadiansPerSecond;baked.cloudContrast=doc.baked.cloudContrast;baked.shapeStrength=doc.baked.shapeStrength;
        if(!std::isfinite(doc.sky.groundY)||std::abs(doc.sky.groundY)>1e6f||!std::isfinite(doc.sky.miePhase)||doc.sky.miePhase<-.99f||doc.sky.miePhase>.99f||!staged.SetAtmosphereV1(atmosphere)||!staged.SetBakedSkyLayerV1(baked))return false;
        std::vector<MeshOwner> meshes;meshes.reserve(doc.variants.size());
        for(const auto& v:doc.variants){auto mesh=RestoreVariant(catalog,v);if(!mesh)return false;meshes.push_back(std::move(mesh));}
        const auto old=staged.Enumerate();std::array<EntityHandle,kEditorGroupLimit> removing{};
        for(std::size_t start=0;start<old.size();start+=kEditorGroupLimit){
            const auto n=(std::min)(kEditorGroupLimit,old.size()-start);
            for(std::size_t i=0;i<n;++i)removing[i]=old[start+i].handle;
            if(!staged.RemoveBatchV1(std::span{removing}.first(n)))return false;
        }
        std::vector<EntityHandle> handles(doc.objects.size());std::array<MeshInstance,kEditorGroupLimit> instances{};
        for(std::size_t start=0;start<doc.objects.size();start+=kEditorGroupLimit){
            const auto n=(std::min)(kEditorGroupLimit,doc.objects.size()-start);
            for(std::size_t i=0;i<n;++i){const auto& e=doc.objects[start+i];instances[i]={meshes[e.variant],e.world};}
            if(!staged.AddBatchV1(std::span{instances}.first(n),std::span{handles}.subspan(start,n)))return false;
        }
        // Free-list reuse may assign handles in reverse/arbitrary slot order.
        // Preserve serialized ordering, including equal-depth draw ordering,
        // while keeping the old scene's generations invalidated.
        std::sort(handles.begin(),handles.end(),[](auto a,auto b){return a.index<b.index;});
        for(std::size_t i=0;i<handles.size();++i){
            const auto& e=doc.objects[i];math::Mat4 current{};
            if(!staged.GetTransform(handles[i],current))return false;
            if((!SameOwner(staged.GetMesh(handles[i]),meshes[e.variant])||current.values!=e.world.values)&&
                !staged.Update(handles[i],{meshes[e.variant],e.world}))return false;
            if(!staged.SetBlackMeshLodEnabled(handles[i],e.lod))return false;
        }
        if(!nextTree.Sync(staged))return false;
        for(std::size_t i=0;i<handles.size();++i){
            const auto& e=doc.objects[i];
            if(!nextTree.Rename(staged,handles[i],e.name)||nextTree.Name(handles[i])!=e.name||!nextTree.SetTags(staged,handles[i],e.tags))return false;
            if(e.parent>=0&&!nextTree.SetParents(staged,std::span{&handles[i],1},handles[std::size_t(e.parent)]))return false;
        }
        for(std::size_t i=0;i<handles.size();++i)if(!nextTree.SetExpanded(staged,handles[i],doc.objects[i].expanded))return false;
        static_assert(std::is_nothrow_move_assignable_v<Scene>&&std::is_nothrow_move_assignable_v<EditorOutlinerV1>);
        scene=std::move(staged);nextTree.AdoptValidatedMove(scene);tree=std::move(nextTree);return true;
    }catch(const std::bad_alloc&){return false;}
}
} // namespace document
} // namespace black::app
