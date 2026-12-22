#include "character_editor_session.h"
#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <fstream>
#include <map>
#include <set>
#include <tuple>
#include <utility>

namespace black {
namespace {
constexpr std::size_t MaxNodes=65536,MaxClips=4096,MaxParts=4096,MaxMorphs=16384,
    MaxOverrides=4096,MaxHistory=128,MaxFileBytes=256*1024;
constexpr std::uint32_t Invalid=UINT32_MAX;
constexpr float MaxOverrideWeight=16;
constexpr char Magic[8]={'B','E','C','H','E','D','1','\0'};
using Bytes=std::vector<std::uint8_t>;
bool Fail(std::string& error,const char* text){error=text;return false;}
bool Fingerprint(const std::string& s){
    return s.size()==64&&std::all_of(s.begin(),s.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});
}
bool Name(const std::string& s){return s.size()<=4096&&s.find('\0')==std::string::npos;}
auto Order(CharacterEditorMorphKeyV1 k){return std::pair{k.nodeSourceId,k.targetIndex};}
auto Order(CharacterEditorPartKeyV1 k){return std::tuple{k.nodeSourceId,k.meshIndex,k.primitiveIndex};}
bool Empty(CharacterEditorMorphKeyV1 k){return k==CharacterEditorMorphKeyV1{};}
bool Empty(CharacterEditorPartKeyV1 k){return k==CharacterEditorPartKeyV1{};}
bool ContainsNode(std::span<const ImportedMotionNodeV1> nodes,std::uint32_t id){
    return std::any_of(nodes.begin(),nodes.end(),[&](const auto& n){return n.sourceId==id;});
}
bool NodeMetadata(std::span<const ImportedMotionNodeV1> nodes,std::string& e){
    if(nodes.empty()||nodes.size()>MaxNodes)return Fail(e,"Character editor node count outside bounds");
    std::set<std::uint32_t> ids;
    for(const auto& n:nodes){
        if(n.sourceId==Invalid||!ids.insert(n.sourceId).second||!Name(n.name)||
           (n.parentIndex!=Invalid&&n.parentIndex>=nodes.size()))
            return Fail(e,"Invalid/duplicate character node identity");
        for(const auto* m:{&n.local,&n.world,&n.geometryWorld})
            for(float v:m->values)if(!std::isfinite(v))return Fail(e,"Nonfinite character transform");
    }
    std::vector<unsigned char> mark(nodes.size());
    std::vector<std::size_t> path;
    for(std::size_t i=0;i<nodes.size();++i){
        std::size_t j=i;path.clear();
        while(j!=Invalid&&mark[j]!=2){
            if(mark[j]==1)return Fail(e,"Character hierarchy cycle");
            mark[j]=1;path.push_back(j);j=nodes[j].parentIndex;
        }
        for(const auto k:path)mark[k]=2;
    }
    return true;
}
void U32(Bytes& b,std::uint32_t n){for(unsigned i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(n>>(i*8)));}
void U64(Bytes& b,std::uint64_t n){for(unsigned i=0;i<8;++i)b.push_back(static_cast<std::uint8_t>(n>>(i*8)));}
void Double(Bytes& b,double v){U64(b,std::bit_cast<std::uint64_t>(v));}
void Float(Bytes& b,float v){U32(b,std::bit_cast<std::uint32_t>(v));}
void Part(Bytes& b,CharacterEditorPartKeyV1 k){U32(b,k.nodeSourceId);U32(b,k.meshIndex);U32(b,k.primitiveIndex);}
void Morph(Bytes& b,CharacterEditorMorphKeyV1 k){U32(b,k.nodeSourceId);U32(b,k.targetIndex);}
std::uint32_t Crc(std::span<const std::uint8_t> bytes){
    std::uint32_t c=0xffffffffu;
    for(auto byte:bytes){c^=byte;for(unsigned bit=0;bit<8;++bit)c=(c>>1)^((c&1u)?0xedb88320u:0u);}
    return c^0xffffffffu;
}
struct Reader {
    std::span<const std::uint8_t> b;std::size_t i=0;
    bool Read(std::span<std::uint8_t> out){
        if(i>b.size()||out.size()>b.size()-i)return false;
        std::copy_n(b.begin()+static_cast<std::ptrdiff_t>(i),out.size(),out.begin());i+=out.size();return true;
    }
    bool U32(std::uint32_t& v){
        std::uint8_t x[4]{};if(!Read(x))return false;
        v=0;for(unsigned j=0;j<4;++j)v|=std::uint32_t(x[j])<<(j*8);return true;
    }
    bool U64(std::uint64_t& v){
        std::uint8_t x[8]{};if(!Read(x))return false;
        v=0;for(unsigned j=0;j<8;++j)v|=std::uint64_t(x[j])<<(j*8);return true;
    }
    bool Double(double& v){std::uint64_t x=0;if(!U64(x))return false;v=std::bit_cast<double>(x);return true;}
    bool Float(float& v){std::uint32_t x=0;if(!U32(x))return false;v=std::bit_cast<float>(x);return true;}
    bool Bool(bool& v){std::uint8_t x=0;if(!Read({&x,1})||x>1)return false;v=x!=0;return true;}
    bool Part(CharacterEditorPartKeyV1& k){return U32(k.nodeSourceId)&&U32(k.meshIndex)&&U32(k.primitiveIndex);}
    bool Morph(CharacterEditorMorphKeyV1& k){return U32(k.nodeSourceId)&&U32(k.targetIndex);}
};
Bytes Encode(const std::string& fingerprint,const CharacterEditorStateV1& s){
    Bytes b(Magic,Magic+8);U32(b,1);b.insert(b.end(),fingerprint.begin(),fingerprint.end());
    U32(b,s.clipIndex);Double(b,s.seconds);Double(b,s.rate);Double(b,s.crossfadeSeconds);b.push_back(s.loop?1u:0u);
    U32(b,s.selectedNodeId);Part(b,s.selectedPart);Morph(b,s.selectedMorph);
    U32(b,s.rootMotionNodeId);U32(b,s.rootMotionAxes);U32(b,static_cast<std::uint32_t>(s.overrides.size()));
    for(const auto& o:s.overrides){Morph(b,o.key);Float(b,o.weight);}
    U32(b,Crc(b));return b;
}
bool Decode(const Bytes& b,const std::string& fingerprint,CharacterEditorStateV1& s,std::string& e){
    if(b.size()<76+4||b.size()>MaxFileBytes)return Fail(e,"Invalid character editor file length");
    Reader tail{std::span<const std::uint8_t>(b).last(4)};std::uint32_t saved=0;
    const auto body=std::span<const std::uint8_t>(b).first(b.size()-4);
    if(!tail.U32(saved)||saved!=Crc(body))return Fail(e,"Character editor file checksum mismatch");
    Reader r{body};std::uint8_t magic[8]{},finger[64]{};std::uint32_t version=0,count=0;
    if(!r.Read(magic)||!std::equal(std::begin(magic),std::end(magic),Magic)||!r.U32(version)||version!=1)
        return Fail(e,"Character editor file format/version unsupported");
    if(!r.Read(finger)||!std::equal(std::begin(finger),std::end(finger),fingerprint.begin(),fingerprint.end()))
        return Fail(e,"Character editor source fingerprint mismatch");
    if(!r.U32(s.clipIndex)||!r.Double(s.seconds)||!r.Double(s.rate)||!r.Double(s.crossfadeSeconds)||
       !r.Bool(s.loop)||!r.U32(s.selectedNodeId)||!r.Part(s.selectedPart)||!r.Morph(s.selectedMorph)||
       !r.U32(s.rootMotionNodeId)||!r.U32(s.rootMotionAxes)||!r.U32(count)||count>MaxOverrides)
        return Fail(e,"Malformed character editor state");
    if(r.i>r.b.size()||r.b.size()-r.i!=std::size_t(count)*12)return Fail(e,"Character editor override length mismatch");
    s.overrides.resize(count);
    for(auto& o:s.overrides)if(!r.Morph(o.key)||!r.Float(o.weight))return Fail(e,"Truncated character morph override");
    return true;
}
bool WriteFile(const std::filesystem::path& path,const Bytes& bytes,std::string& e){
    if(path.empty()||path.filename().empty())return Fail(e,"Invalid character editor output path");
    static std::atomic_uint64_t serial{0};
    const auto parent=path.has_parent_path()?path.parent_path():std::filesystem::path(".");
    std::filesystem::path directory;
    std::error_code ec;
    for(int attempt=0;attempt<16;++attempt){
        const auto token=std::chrono::steady_clock::now().time_since_epoch().count();
        directory=parent/(".black-character-editor-"+std::to_string(token)+"-"+std::to_string(serial.fetch_add(1)));
        ec.clear();if(std::filesystem::create_directory(directory,ec))break;
        directory.clear();if(ec)return Fail(e,"Cannot create character editor temporary directory");
    }
    if(directory.empty())return Fail(e,"Cannot allocate character editor temporary file");
    struct Cleanup{
        std::filesystem::path file,folder;
        ~Cleanup(){std::error_code ignored;std::filesystem::remove(file,ignored);std::filesystem::remove(folder,ignored);}
    } cleanup{directory/"session.tmp",directory};
    {
        std::ofstream out(cleanup.file,std::ios::binary|std::ios::trunc);
        if(!out)return Fail(e,"Cannot open character editor temporary file");
        out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
        out.flush();if(!out)return Fail(e,"Cannot write character editor temporary file");
        out.close();if(!out)return Fail(e,"Cannot close character editor temporary file");
    }
    // Same filesystem, atomic replacement where filesystem supports rename;
    // on failure preserve the original, never delete it first.
    std::filesystem::rename(cleanup.file,path,ec);
    if(ec)return Fail(e,"Cannot replace character editor file; original unchanged");
    return true;
}
}
bool BuildCharacterEditorMetadataV1(std::span<const ImportedMotionNodeV1> nodes,
    std::span<const ImportedSkinnedPartV1> parts,const MorphWeightsV1& weights,
    std::vector<CharacterEditorPartV1>& partMetadata,std::vector<CharacterEditorMorphV1>& morphMetadata,
    std::string& error){
    try{
        if(!NodeMetadata(nodes,error))return false;
        if(parts.size()>MaxParts||(!weights.empty()&&weights.size()!=nodes.size()))
            return Fail(error,"Invalid character part/morph source shape");
        std::vector<CharacterEditorPartV1> p;
        std::map<std::pair<std::uint32_t,std::uint32_t>,CharacterEditorMorphV1> m;
        std::set<std::tuple<std::uint32_t,std::uint32_t,std::uint32_t>> keys;
        std::vector<std::size_t> counts(nodes.size(),SIZE_MAX);
        for(const auto& part:parts){
            if(part.nodeIndex>=nodes.size()||part.meshIndex==Invalid||part.primitiveIndex==Invalid||
               part.morphTargets.size()>64)return Fail(error,"Invalid character part identity");
            const auto& node=nodes[part.nodeIndex];
            const CharacterEditorPartKeyV1 key{node.sourceId,part.meshIndex,part.primitiveIndex};
            if(!keys.insert(Order(key)).second)return Fail(error,"Duplicate character part identity");
            p.push_back({key,node.name});
            auto& count=counts[part.nodeIndex];
            if(count!=SIZE_MAX&&count!=part.morphTargets.size())return Fail(error,"Character node primitive target count differs");
            count=part.morphTargets.size();
            if((weights.empty()?0:weights[part.nodeIndex].size())!=count)return Fail(error,"Character morph defaults do not match targets");
            for(std::size_t t=0;t<count;++t){
                const auto& target=part.morphTargets[t];const float weight=weights[part.nodeIndex][t];
                if(!Name(target.name)||!std::isfinite(weight))return Fail(error,"Invalid character morph metadata");
                const CharacterEditorMorphKeyV1 mk{node.sourceId,static_cast<std::uint32_t>(t)};
                const auto [it,inserted]=m.emplace(Order(mk),CharacterEditorMorphV1{mk,target.name,weight});
                if(!inserted&&(it->second.name!=target.name||it->second.defaultWeight!=weight))
                    return Fail(error,"Character node primitive morph identity differs");
                if(m.size()>MaxMorphs)return Fail(error,"Character morph metadata exceeds bounds");
            }
        }
        for(std::size_t i=0;i<counts.size();++i)if(counts[i]==SIZE_MAX&&!weights.empty()&&!weights[i].empty())
            return Fail(error,"Character morph lane has no associated part");
        std::vector<CharacterEditorMorphV1> targets;targets.reserve(m.size());
        for(auto& [key,target]:m){static_cast<void>(key);targets.push_back(std::move(target));}
        partMetadata=std::move(p);morphMetadata=std::move(targets);error.clear();return true;
    }catch(...){return Fail(error,"Character metadata construction failed");}
}
bool CharacterEditorSessionV1::Configure(std::string fingerprint,std::span<const ImportedMotionNodeV1> nodes,
    std::span<const ImportedMotionClipV1> clips,std::span<const CharacterEditorPartV1> parts,
    std::span<const CharacterEditorMorphV1> morphs,std::string& error){
    try{
        if(!Fingerprint(fingerprint))return Fail(error,"Character source fingerprint must be lowercase SHA-256");
        if(!NodeMetadata(nodes,error))return false;
        if(clips.size()>MaxClips||parts.size()>MaxParts||morphs.size()>MaxMorphs)
            return Fail(error,"Character editor metadata exceeds bounds");
        for(const auto& c:clips)if(!Name(c.name)||!std::isfinite(c.startSeconds)||!std::isfinite(c.durationSeconds)||
            c.durationSeconds<0||c.durationSeconds>3600)return Fail(error,"Invalid character clip metadata");
        std::set<std::uint32_t> nodeIds;for(const auto& n:nodes)nodeIds.insert(n.sourceId);
        std::set<std::tuple<std::uint32_t,std::uint32_t,std::uint32_t>> partKeys;
        for(const auto& p:parts)if(!Name(p.name)||!nodeIds.contains(p.key.nodeSourceId)||p.key.meshIndex==Invalid||
            p.key.primitiveIndex==Invalid||!partKeys.insert(Order(p.key)).second)return Fail(error,"Invalid character part metadata");
        std::map<std::uint32_t,std::set<std::uint32_t>> morphKeys;
        for(const auto& m:morphs){
            if(!Name(m.name)||!std::isfinite(m.defaultWeight)||!nodeIds.contains(m.key.nodeSourceId)||
               m.key.targetIndex>=64||!morphKeys[m.key.nodeSourceId].insert(m.key.targetIndex).second)
                return Fail(error,"Invalid character morph identity");
            const auto hasPart=partKeys.lower_bound(std::tuple{m.key.nodeSourceId,0u,0u});
            if(hasPart==partKeys.end()||std::get<0>(*hasPart)!=m.key.nodeSourceId)
                return Fail(error,"Character morph node has no part");
        }
        for(const auto& [id,indices]:morphKeys){
            static_cast<void>(id);std::uint32_t next=0;
            for(const auto i:indices)if(i!=next++)return Fail(error,"Character morph indices not contiguous");
        }
        CharacterEditorSessionV1 next;
        next.fingerprint_=std::move(fingerprint);next.nodes_.assign(nodes.begin(),nodes.end());
        next.clips_.assign(clips.begin(),clips.end());next.parts_.assign(parts.begin(),parts.end());
        next.morphs_.assign(morphs.begin(),morphs.end());
        std::sort(next.morphs_.begin(),next.morphs_.end(),[](const auto& a,const auto& b){return Order(a.key)<Order(b.key);});
        next.state_.selectedNodeId=nodes.front().sourceId;
        if(!clips.empty())next.state_.clipIndex=0;
        if(!parts.empty())next.state_.selectedPart=parts.front().key;
        if(!morphs.empty())next.state_.selectedMorph=morphs.front().key;
        if(!next.Validate(next.state_,error))return false;
        *this=std::move(next);error.clear();return true;
    }catch(...){return Fail(error,"Character editor configuration failed");}
}
bool CharacterEditorSessionV1::Validate(CharacterEditorStateV1& s,std::string& e) const{
    if(!Valid())return Fail(e,"Character editor has no source");
    if(!std::isfinite(s.rate)||s.rate<.125||s.rate>8||
       !std::isfinite(s.crossfadeSeconds)||s.crossfadeSeconds<0||s.crossfadeSeconds>60||
       !std::isfinite(s.seconds)||s.seconds<0)return Fail(e,"Invalid character animation settings");
    if((s.clipIndex==Invalid&&s.seconds!=0)||(s.clipIndex!=Invalid&&
        (s.clipIndex>=clips_.size()||s.seconds>clips_[s.clipIndex].durationSeconds)))
        return Fail(e,"Character clip or scrub time outside range");
    if(s.selectedNodeId!=Invalid&&!ContainsNode(nodes_,s.selectedNodeId))return Fail(e,"Unknown selected character node");
    if(!Empty(s.selectedPart)&&std::none_of(parts_.begin(),parts_.end(),[&](const auto& p){return p.key==s.selectedPart;}))
        return Fail(e,"Unknown selected character part");
    const auto hasMorph=[&](auto key){const auto it=std::lower_bound(morphs_.begin(),morphs_.end(),key,[](const auto& m,auto k){return Order(m.key)<Order(k);});return it!=morphs_.end()&&it->key==key;};
    if(!Empty(s.selectedMorph)&&!hasMorph(s.selectedMorph))return Fail(e,"Unknown selected character morph");
    if((s.rootMotionNodeId==Invalid&&s.rootMotionAxes!=0)||(s.rootMotionNodeId!=Invalid&&
        (!ContainsNode(nodes_,s.rootMotionNodeId)||s.rootMotionAxes==0||s.rootMotionAxes>7)))
        return Fail(e,"Invalid character root motion selection");
    if(s.overrides.size()>MaxOverrides)return Fail(e,"Too many character morph overrides");
    std::sort(s.overrides.begin(),s.overrides.end(),[](const auto& a,const auto& b){return Order(a.key)<Order(b.key);});
    for(std::size_t i=0;i<s.overrides.size();++i){
        const auto& o=s.overrides[i];
        if(!std::isfinite(o.weight)||std::abs(o.weight)>MaxOverrideWeight||!hasMorph(o.key)||
           (i!=0&&s.overrides[i-1].key==o.key))return Fail(e,"Invalid, duplicate or out-of-range morph override");
    }
    return true;
}
bool CharacterEditorSessionV1::Edit(CharacterEditorStateV1 next,std::string& error){
    try{
        if(!Validate(next,error))return false;
        if(next==state_){error.clear();return true;}
        undo_.push_back(state_);
        if(undo_.size()>MaxHistory)undo_.erase(undo_.begin());
        state_=std::move(next);redo_.clear();error.clear();return true;
    }catch(...){return Fail(error,"Character editor edit failed");}
}
bool CharacterEditorSessionV1::SelectClip(std::uint32_t clip,std::string& error){
    try{auto next=state_;next.clipIndex=clip;next.seconds=0;return Edit(std::move(next),error);}
    catch(...){return Fail(error,"Character clip selection failed");}
}
bool CharacterEditorSessionV1::Scrub(double seconds,std::string& error){
    try{auto next=state_;next.seconds=seconds;return Edit(std::move(next),error);}
    catch(...){return Fail(error,"Character scrub edit failed");}
}
bool CharacterEditorSessionV1::SetMorphOverride(CharacterEditorMorphKeyV1 key,std::optional<float> weight,std::string& error){
    try{
        if(std::none_of(morphs_.begin(),morphs_.end(),[&](const auto& m){return m.key==key;}))
            return Fail(error,"Unknown character morph override key");
        auto next=state_;auto it=std::find_if(next.overrides.begin(),next.overrides.end(),[&](const auto& o){return o.key==key;});
        if(weight){if(it==next.overrides.end())next.overrides.push_back({key,*weight});else it->weight=*weight;}
        else if(it!=next.overrides.end())next.overrides.erase(it);
        return Edit(std::move(next),error);
    }catch(...){return Fail(error,"Character morph edit failed");}
}
bool CharacterEditorSessionV1::Undo(std::string& error){
    try{
        if(undo_.empty())return Fail(error,"No character editor action to undo");
        redo_.push_back(state_);state_=std::move(undo_.back());undo_.pop_back();error.clear();return true;
    }catch(...){return Fail(error,"Character editor undo failed");}
}
bool CharacterEditorSessionV1::Redo(std::string& error){
    try{
        if(redo_.empty())return Fail(error,"No character editor action to redo");
        undo_.push_back(state_);state_=std::move(redo_.back());redo_.pop_back();error.clear();return true;
    }catch(...){return Fail(error,"Character editor redo failed");}
}
bool CharacterEditorSessionV1::Save(const std::filesystem::path& path,std::string& error) const{
    try{
        auto copy=state_;if(!Validate(copy,error))return false;
        const auto bytes=Encode(fingerprint_,copy);if(!WriteFile(path,bytes,error))return false;
        error.clear();return true;
    }catch(...){return Fail(error,"Character editor save failed");}
}
bool CharacterEditorSessionV1::Open(const std::filesystem::path& path,std::string& error){
    try{
        if(!Valid())return Fail(error,"Configure matching character source before opening project");
        std::ifstream in(path,std::ios::binary|std::ios::ate);if(!in)return Fail(error,"Cannot open character editor file");
        const auto size=in.tellg();if(size<0||size>static_cast<std::streamoff>(MaxFileBytes))
            return Fail(error,"Character editor file exceeds bounds");
        Bytes b(static_cast<std::size_t>(size));in.seekg(0);
        if(!in.read(reinterpret_cast<char*>(b.data()),static_cast<std::streamsize>(b.size()))||
            in.peek()!=std::char_traits<char>::eof())return Fail(error,"Character editor file changed or is truncated");
        CharacterEditorStateV1 next;
        if(!Decode(b,fingerprint_,next,error)||!Validate(next,error))return false;
        state_=std::move(next);undo_.clear();redo_.clear();error.clear();return true;
    }catch(...){return Fail(error,"Character editor open failed");}
}
bool CharacterEditorSessionV1::ApplyMorphOverrides(MorphWeightsV1& weights,std::string& error) const{
    try{
        if(!Valid())return Fail(error,"Character editor has no source");
        if(weights.empty()&&morphs_.empty()){error.clear();return true;}
        if(weights.size()!=nodes_.size())return Fail(error,"Character sampled weights node count mismatch");
        std::vector<std::size_t> counts(nodes_.size());
        std::map<std::uint32_t,std::size_t> nodeIndex;
        for(std::size_t i=0;i<nodes_.size();++i)nodeIndex.emplace(nodes_[i].sourceId,i);
        for(const auto& m:morphs_)++counts[nodeIndex.at(m.key.nodeSourceId)];
        for(std::size_t i=0;i<weights.size();++i){
            if(weights[i].size()!=counts[i])return Fail(error,"Character sampled morph lane count mismatch");
            for(float v:weights[i])if(!std::isfinite(v))return Fail(error,"Character sampled morph weight nonfinite");
        }
        // Every possible write validated first; no allocation after this point.
        for(const auto& o:state_.overrides)weights[nodeIndex.at(o.key.nodeSourceId)][o.key.targetIndex]=o.weight;
        error.clear();return true;
    }catch(...){return Fail(error,"Character morph override application failed");}
}
}
