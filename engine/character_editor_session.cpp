#include "character_editor_session.h"
#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <tuple>
#include <utility>

namespace black {
namespace {
constexpr std::size_t MaxNodes=65536,MaxClips=4096,MaxParts=4096,MaxMorphs=16384,
    MaxOverrides=4096,MaxBoneKeys=2048,MaxVertexOverrides=2048,MaxHistory=128,MaxFileBytes=512*1024;
constexpr std::uint32_t Invalid=UINT32_MAX;
constexpr float MaxOverrideWeight=16;
constexpr double MaxMatrix=1e8;
constexpr char Magic[8]={'B','E','C','H','E','D','1','\0'};
using Bytes=std::vector<std::uint8_t>;
bool Fail(std::string& error,const char* text){error=text;return false;}
bool Fingerprint(const std::string& s){
    return s.size()==64&&std::all_of(s.begin(),s.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});
}
bool Name(const std::string& s){return s.size()<=4096&&s.find('\0')==std::string::npos;}
auto Order(CharacterEditorMorphKeyV1 k){return std::pair{k.nodeSourceId,k.targetIndex};}
auto Order(CharacterEditorPartKeyV1 k){return std::tuple{k.nodeSourceId,k.meshIndex,k.primitiveIndex};}
auto Order(const CharacterEditorBoneKeyV1& k){return std::tuple{k.clipIndex,k.nodeSourceId,k.seconds};}
auto Order(const CharacterEditorVertexWeightsV1& w){return std::tuple{w.partKey.nodeSourceId,w.partKey.meshIndex,w.partKey.primitiveIndex,w.vertexIndex};}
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

using Quaternion=std::array<double,4>;
math::Mat4 Identity(){math::Mat4 m{};for(int i=0;i<4;++i)m.at(i,i)=1;return m;}
bool Finite(double x){return std::isfinite(x)&&std::abs(x)<=MaxMatrix;}
bool Affine(const math::Mat4& a){
    for(float x:a.values)if(!Finite(x))return false;
    return std::abs(a.at(0,3))<1e-5&&std::abs(a.at(1,3))<1e-5&&std::abs(a.at(2,3))<1e-5&&std::abs(a.at(3,3)-1)<1e-5;
}
bool Multiply(const math::Mat4& a,const math::Mat4& b,math::Mat4& out){
    math::Mat4 m{};
    for(int r=0;r<4;++r)for(int c=0;c<4;++c){double x=0;for(int k=0;k<4;++k)x+=double(a.at(r,k))*b.at(k,c);if(!Finite(x))return false;m.at(r,c)=static_cast<float>(x);}
    out=m;return true;
}
bool Invert(const math::Mat4& a,math::Mat4& out){
    if(!Affine(a))return false;
    double m[3][6]{};
    for(int r=0;r<3;++r){for(int c=0;c<3;++c)m[r][c]=a.at(r,c);m[r][r+3]=1;}
    for(int c=0;c<3;++c){
        int p=c;for(int r=c+1;r<3;++r)if(std::abs(m[r][c])>std::abs(m[p][c]))p=r;
        if(std::abs(m[p][c])<1e-10)return false;
        for(int k=0;k<6;++k)std::swap(m[c][k],m[p][k]);
        const double div=m[c][c];for(double& n:m[c])n/=div;
        for(int r=0;r<3;++r)if(r!=c){const double f=m[r][c];for(int k=0;k<6;++k)m[r][k]-=f*m[c][k];}
    }
    math::Mat4 v=Identity();
    for(int r=0;r<3;++r)for(int c=0;c<3;++c){if(!Finite(m[r][c+3]))return false;v.at(r,c)=static_cast<float>(m[r][c+3]);}
    for(int c=0;c<3;++c){double n=0;for(int k=0;k<3;++k)n-=double(a.at(3,k))*v.at(k,c);if(!Finite(n))return false;v.at(3,c)=static_cast<float>(n);}
    out=v;return true;
}
Quaternion QMultiply(Quaternion a,Quaternion b){
    return {a[3]*b[0]+a[0]*b[3]+a[1]*b[2]-a[2]*b[1],
        a[3]*b[1]-a[0]*b[2]+a[1]*b[3]+a[2]*b[0],
        a[3]*b[2]+a[0]*b[1]-a[1]*b[0]+a[2]*b[3],
        a[3]*b[3]-a[0]*b[0]-a[1]*b[1]-a[2]*b[2]};
}
Quaternion Euler(std::array<float,3> degrees){
    constexpr double rad=3.14159265358979323846/360.;
    const double x=degrees[0]*rad,y=degrees[1]*rad,z=degrees[2]*rad;
    return QMultiply(QMultiply({0,0,std::sin(z),std::cos(z)},{0,std::sin(y),0,std::cos(y)}),{std::sin(x),0,0,std::cos(x)});
}
Quaternion Slerp(Quaternion a,Quaternion b,double alpha){
    double dot=0;for(int i=0;i<4;++i)dot+=a[i]*b[i];
    if(dot<0){for(double& x:b)x=-x;dot=-dot;}
    dot=std::clamp(dot,0.,1.);double l=1-alpha,r=alpha;
    if(dot<.9995){const double theta=std::acos(dot);l=std::sin((1-alpha)*theta)/std::sin(theta);r=std::sin(alpha*theta)/std::sin(theta);}
    Quaternion q{};double sum=0;
    for(int i=0;i<4;++i){q[i]=l*a[i]+r*b[i];sum+=q[i]*q[i];}
    for(double& x:q)x/=std::sqrt(sum);
    return q;
}
bool ApplyOffset(const CharacterEditorBoneKeyV1& a,const CharacterEditorBoneKeyV1& b,double alpha,math::Mat4& local){
    const auto [x,y,z,w]=Slerp(Euler(a.rotationDegrees),Euler(b.rotationDegrees),alpha);
    const double r[3][3]={{1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)},
        {2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)},
        {2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)}};
    // Parent-space rotation after source basis; scale row length in local axes.
    auto m=Identity();
    for(int i=0;i<3;++i){
        const double t=double(local.at(3,i))+std::lerp(double(a.translation[i]),double(b.translation[i]),alpha);
        if(!Finite(t))return false;
        m.at(3,i)=static_cast<float>(t);
        for(int j=0;j<3;++j){
            double v=0;for(int k=0;k<3;++k)v+=double(local.at(i,k))*r[j][k];
            v*=std::lerp(double(a.scale[i]),double(b.scale[i]),alpha);if(!Finite(v))return false;
            m.at(i,j)=static_cast<float>(v);
        }
    }
    math::Mat4 inv{};if(!Invert(m,inv))return false;
    local=m;return true;
}
bool SourcePose(std::span<const ImportedMotionNodeV1> expected,std::span<const ImportedMotionNodeV1> pose,
    std::vector<std::size_t>& order,std::vector<math::Mat4>& offsets,std::string& e){
    if(expected.size()!=pose.size())return Fail(e,"Character authoring source pose count changed");
    std::vector<unsigned char> mark(pose.size());std::vector<std::size_t> path;
    offsets.resize(pose.size());
    for(std::size_t i=0;i<pose.size();++i){
        const auto& n=pose[i];if(n.sourceId!=expected[i].sourceId||n.parentIndex!=expected[i].parentIndex||
            n.name!=expected[i].name||n.bone!=expected[i].bone||n.mesh!=expected[i].mesh||
            n.camera!=expected[i].camera||n.light!=expected[i].light||!Affine(n.local)||!Affine(n.world)||!Affine(n.geometryWorld))
            return Fail(e,"Character authoring source pose mismatch or nonaffine node");
        math::Mat4 recomposed{};
        if(n.parentIndex==Invalid)recomposed=n.local;
        else if(!Multiply(n.local,pose[n.parentIndex].world,recomposed))return Fail(e,"Character source hierarchy overflow");
        for(std::size_t k=0;k<recomposed.values.size();++k)if(std::abs(double(recomposed.values[k])-n.world.values[k])>
            2e-4*(1+std::max(std::abs(recomposed.values[k]),std::abs(n.world.values[k]))))
            return Fail(e,"Character source hierarchy inconsistent");
        if(n.geometryWorld.values==n.world.values)offsets[i]=Identity();
        else {math::Mat4 inv{};if(!Invert(n.world,inv)||!Multiply(n.geometryWorld,inv,offsets[i]))
            return Fail(e,"Character geometry offset is singular");}
    }
    for(std::size_t i=0;i<pose.size();++i){
        std::size_t j=i;path.clear();
        while(j!=Invalid&&mark[j]!=2){if(mark[j]==1)return Fail(e,"Character authoring hierarchy cycle");mark[j]=1;path.push_back(j);j=pose[j].parentIndex;}
        for(auto it=path.rbegin();it!=path.rend();++it){mark[*it]=2;order.push_back(*it);}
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
    Bytes b(Magic,Magic+8);U32(b,2);b.insert(b.end(),fingerprint.begin(),fingerprint.end());
    U32(b,s.clipIndex);Double(b,s.seconds);Double(b,s.rate);Double(b,s.crossfadeSeconds);b.push_back(s.loop?1u:0u);
    U32(b,s.selectedNodeId);Part(b,s.selectedPart);Morph(b,s.selectedMorph);
    U32(b,s.rootMotionNodeId);U32(b,s.rootMotionAxes);U32(b,static_cast<std::uint32_t>(s.overrides.size()));
    for(const auto& o:s.overrides){Morph(b,o.key);Float(b,o.weight);}
    U32(b,static_cast<std::uint32_t>(s.boneKeys.size()));
    for(const auto& k:s.boneKeys){U32(b,k.nodeSourceId);U32(b,k.clipIndex);Double(b,k.seconds);
        for(const auto& values:{k.translation,k.rotationDegrees,k.scale})for(float v:values)Float(b,v);}
    U32(b,static_cast<std::uint32_t>(s.vertexWeights.size()));
    for(const auto& w:s.vertexWeights){Part(b,w.partKey);U32(b,w.vertexIndex);U32(b,static_cast<std::uint32_t>(w.influences.size()));
        for(const auto& i:w.influences){U32(b,i.jointSourceId);Float(b,i.weight);}}
    U32(b,Crc(b));return b;
}
bool Decode(const Bytes& b,const std::string& fingerprint,CharacterEditorStateV1& s,std::string& e){
    if(b.size()<76+4||b.size()>MaxFileBytes)return Fail(e,"Invalid character editor file length");
    Reader tail{std::span<const std::uint8_t>(b).last(4)};std::uint32_t saved=0;
    const auto body=std::span<const std::uint8_t>(b).first(b.size()-4);
    if(!tail.U32(saved)||saved!=Crc(body))return Fail(e,"Character editor file checksum mismatch");
    Reader r{body};std::uint8_t magic[8]{},finger[64]{};std::uint32_t version=0,count=0;
    if(!r.Read(magic)||!std::equal(std::begin(magic),std::end(magic),Magic)||!r.U32(version)||(version!=1&&version!=2))
        return Fail(e,"Character editor file format/version unsupported");
    if(!r.Read(finger)||!std::equal(std::begin(finger),std::end(finger),fingerprint.begin(),fingerprint.end()))
        return Fail(e,"Character editor source fingerprint mismatch");
    if(!r.U32(s.clipIndex)||!r.Double(s.seconds)||!r.Double(s.rate)||!r.Double(s.crossfadeSeconds)||
       !r.Bool(s.loop)||!r.U32(s.selectedNodeId)||!r.Part(s.selectedPart)||!r.Morph(s.selectedMorph)||
       !r.U32(s.rootMotionNodeId)||!r.U32(s.rootMotionAxes)||!r.U32(count)||count>MaxOverrides)
        return Fail(e,"Malformed character editor state");
    if(r.i>r.b.size()||r.b.size()-r.i<std::size_t(count)*12)return Fail(e,"Character editor override length mismatch");
    s.overrides.resize(count);
    for(auto& o:s.overrides)if(!r.Morph(o.key)||!r.Float(o.weight))return Fail(e,"Truncated character morph override");
    if(version==2){
        if(!r.U32(count)||count>MaxBoneKeys)return Fail(e,"Invalid character bone key count");
        s.boneKeys.resize(count);
        for(auto& k:s.boneKeys){
            if(!r.U32(k.nodeSourceId)||!r.U32(k.clipIndex)||!r.Double(k.seconds))return Fail(e,"Truncated character bone key");
            for(auto* values:{&k.translation,&k.rotationDegrees,&k.scale})for(float& v:*values)if(!r.Float(v))return Fail(e,"Truncated character bone transform");
        }
        if(!r.U32(count)||count>MaxVertexOverrides)return Fail(e,"Invalid character weight override count");
        s.vertexWeights.resize(count);
        for(auto& w:s.vertexWeights){
            std::uint32_t n=0;if(!r.Part(w.partKey)||!r.U32(w.vertexIndex)||!r.U32(n)||n==0||n>8)
                return Fail(e,"Invalid character vertex influence count");
            w.influences.resize(n);
            for(auto& i:w.influences)if(!r.U32(i.jointSourceId)||!r.Float(i.weight))return Fail(e,"Truncated character influence");
        }
    }
    if(r.i!=r.b.size())return Fail(e,"Character editor unexpected trailing data");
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
    std::string& error,std::span<const std::vector<std::uint32_t>> paletteIds){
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
            if(part.bindMesh.vertices.size()>2'000'000)return Fail(error,"Character vertex count exceeds editor bounds");
            CharacterEditorPartV1 metadata{key,node.name,static_cast<std::uint32_t>(part.bindMesh.vertices.size()),{}};
            if(!paletteIds.empty()&&part.skinIndex!=Invalid){
                if(part.skinIndex>=paletteIds.size()||paletteIds[part.skinIndex].empty())return Fail(error,"Missing character skin palette identity");
                metadata.jointSourceIds=paletteIds[part.skinIndex];
            }
            p.push_back(std::move(metadata));
            auto& count=counts[part.nodeIndex];
            if(count!=SIZE_MAX&&count!=part.morphTargets.size())return Fail(error,"Character node primitive target count differs");
            count=part.morphTargets.size();
            if((weights.empty()?0:weights[part.nodeIndex].size())!=count)return Fail(error,"Character morph defaults do not match targets");
            if(!ValidateUsdMorphDriversV1(part.morphTargets))return Fail(error,"Invalid USD morph driver mapping");
            std::vector<CharacterEditorMorphV1> logical;
            std::map<std::string,std::size_t> driverIndex;
            for(std::size_t t=0;t<count;++t){
                const auto& target=part.morphTargets[t];const float weight=weights[part.nodeIndex][t];
                if(!Name(target.name)||!std::isfinite(weight))return Fail(error,"Invalid character morph metadata");
                if(target.usdDriver.empty()){
                    logical.push_back({{node.sourceId,static_cast<std::uint32_t>(logical.size())},target.name,weight,{}});
                }else{
                    const auto [it,inserted]=driverIndex.emplace(target.usdDriver,logical.size());
                    if(inserted)logical.push_back({{node.sourceId,static_cast<std::uint32_t>(logical.size())},target.usdDriver,0.f,{}});
                    auto& driver=logical[it->second];
                    driver.usdTargets.emplace_back(static_cast<std::uint32_t>(t),target.usdKnot);
                    driver.defaultWeight+=target.usdKnot*weight;
                }
            }
            for(const auto& driver:logical){
                if(!std::isfinite(driver.defaultWeight))return Fail(error,"Invalid logical morph default");
                const auto [it,inserted]=m.emplace(Order(driver.key),driver);
                if(!inserted&&(it->second.name!=driver.name||it->second.defaultWeight!=driver.defaultWeight||
                               it->second.usdTargets!=driver.usdTargets))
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
        for(const auto& p:parts){
            if(!Name(p.name)||!nodeIds.contains(p.key.nodeSourceId)||p.key.meshIndex==Invalid||
               p.key.primitiveIndex==Invalid||!partKeys.insert(Order(p.key)).second||p.vertexCount>2'000'000||
               p.jointSourceIds.size()>8192||(!p.jointSourceIds.empty()&&p.vertexCount==0))
                return Fail(error,"Invalid character part metadata");
            std::set<std::uint32_t> joints;
            for(auto id:p.jointSourceIds)if(!nodeIds.contains(id)||!joints.insert(id).second)return Fail(error,"Invalid character joint palette identity");
        }
        std::map<std::uint32_t,std::set<std::uint32_t>> morphKeys,expandedKeys;
        for(const auto& m:morphs){
            if(!Name(m.name)||!std::isfinite(m.defaultWeight)||!nodeIds.contains(m.key.nodeSourceId)||
               m.key.targetIndex>=64||!morphKeys[m.key.nodeSourceId].insert(m.key.targetIndex).second)
                return Fail(error,"Invalid character morph identity");
            auto& expanded=expandedKeys[m.key.nodeSourceId];
            if(m.usdTargets.empty()){
                if(!expanded.insert(m.key.targetIndex).second)return Fail(error,"Overlapping direct morph lane");
            }else{
                std::set<float> knots;
                if(m.usdTargets.size()>64||m.name.empty())return Fail(error,"Invalid logical morph metadata");
                for(const auto& [target,knot]:m.usdTargets)
                    if(target>=64||!std::isfinite(knot)||knot==0.f||std::abs(knot)>100.f||
                       !knots.insert(knot).second||!expanded.insert(target).second)
                        return Fail(error,"Invalid or overlapping USD morph knot");
                if(!knots.contains(1.f))return Fail(error,"Missing USD primary shape");
            }
            const auto hasPart=partKeys.lower_bound(std::tuple{m.key.nodeSourceId,0u,0u});
            if(hasPart==partKeys.end()||std::get<0>(*hasPart)!=m.key.nodeSourceId)
                return Fail(error,"Character morph node has no part");
        }
        for(const auto& [id,indices]:morphKeys){
            static_cast<void>(id);std::uint32_t next=0;
            for(const auto i:indices)if(i!=next++)return Fail(error,"Character morph indices not contiguous");
        }
        for(const auto& [id,indices]:expandedKeys){
            static_cast<void>(id);std::uint32_t next=0;
            for(auto i:indices)if(i!=next++)return Fail(error,"Character expanded morph indices not contiguous");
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
namespace { bool ResolveEditorMorph(const CharacterEditorMorphV1&,float,std::vector<std::pair<std::uint32_t,float>>&); }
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
        const auto morph=std::find_if(morphs_.begin(),morphs_.end(),[&](const auto& m){return m.key==o.key;});
        std::vector<std::pair<std::uint32_t,float>> expanded;
        if(!ResolveEditorMorph(*morph,o.weight,expanded))return Fail(e,"USD logical morph override exceeds coefficient budget");
    }
    if(s.boneKeys.size()>MaxBoneKeys||s.vertexWeights.size()>MaxVertexOverrides)
        return Fail(e,"Character authored key/vertex override budget exceeded");
    for(const auto& k:s.boneKeys){
        const auto node=std::find_if(nodes_.begin(),nodes_.end(),[&](const auto& n){return n.sourceId==k.nodeSourceId;});
        if(node==nodes_.end()||!node->bone||!std::isfinite(k.seconds)||k.seconds<0||
           (k.clipIndex==Invalid?k.seconds!=0:(k.clipIndex>=clips_.size()||k.seconds>clips_[k.clipIndex].durationSeconds)))
            return Fail(e,"Invalid character bone key identity or time");
        for(int i=0;i<3;++i)if(!std::isfinite(k.translation[i])||std::abs(k.translation[i])>1e4f||
            !std::isfinite(k.rotationDegrees[i])||std::abs(k.rotationDegrees[i])>360000.f||
            !std::isfinite(k.scale[i])||k.scale[i]<.01f||k.scale[i]>100.f)
            return Fail(e,"Character bone transform outside authoring bounds");
    }
    std::sort(s.boneKeys.begin(),s.boneKeys.end(),[](const auto& a,const auto& b){return Order(a)<Order(b);});
    for(std::size_t i=1;i<s.boneKeys.size();++i)if(Order(s.boneKeys[i-1])==Order(s.boneKeys[i]))
        return Fail(e,"Duplicate character bone key");
    for(auto& w:s.vertexWeights){
        const auto part=std::find_if(parts_.begin(),parts_.end(),[&](const auto& p){return p.key==w.partKey;});
        if(part==parts_.end()||part->jointSourceIds.empty()||w.vertexIndex>=part->vertexCount||
           w.influences.empty()||w.influences.size()>8)return Fail(e,"Invalid character vertex influence identity/count");
        std::sort(w.influences.begin(),w.influences.end(),[](const auto& a,const auto& b){return a.jointSourceId<b.jointSourceId;});
        double sum=0;
        for(std::size_t i=0;i<w.influences.size();++i){
            const auto& inf=w.influences[i];
            if(!std::isfinite(inf.weight)||inf.weight<=0||inf.weight>1e8f||
               std::find(part->jointSourceIds.begin(),part->jointSourceIds.end(),inf.jointSourceId)==part->jointSourceIds.end()||
               (i!=0&&w.influences[i-1].jointSourceId==inf.jointSourceId))return Fail(e,"Invalid character weight or joint ID");
            sum+=inf.weight;
        }
        if(!std::isfinite(sum)||sum<=0)return Fail(e,"Character weight sum invalid");
        // Preserve canonical already-normalized float values on save/open.
        if(std::abs(sum-1)>1e-6)for(auto& i:w.influences){i.weight=static_cast<float>(i.weight/sum);if(i.weight<=0)return Fail(e,"Character weight underflow");}
    }
    std::sort(s.vertexWeights.begin(),s.vertexWeights.end(),[](const auto& a,const auto& b){return Order(a)<Order(b);});
    for(std::size_t i=1;i<s.vertexWeights.size();++i)if(Order(s.vertexWeights[i-1])==Order(s.vertexWeights[i]))
        return Fail(e,"Duplicate character vertex weight override");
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

bool CharacterEditorSessionV1::SetBoneKey(CharacterEditorBoneKeyV1 key,std::string& error){
    try{
        auto next=state_;const auto it=std::find_if(next.boneKeys.begin(),next.boneKeys.end(),[&](const auto& v){return Order(v)==Order(key);});
        if(it==next.boneKeys.end())next.boneKeys.push_back(std::move(key));else *it=std::move(key);
        return Edit(std::move(next),error);
    }catch(...){return Fail(error,"Character bone key edit failed");}
}
bool CharacterEditorSessionV1::RemoveBoneKey(std::uint32_t node,std::uint32_t clip,double seconds,std::string& error){
    try{
        if(!std::isfinite(seconds)||seconds<0||(clip==Invalid&&seconds!=0))
            return Fail(error,"Invalid character bone key removal time");
        const auto sameTrack=[&](const auto& v){return v.nodeSourceId==node&&v.clipIndex==clip;};
        const auto& keys=state_.boneKeys;
        // Exact authored identity always wins. A computed time (e.g. .1+.2)
        // can differ from the stored decimal by a few floating-point steps.
        auto it=std::find_if(keys.begin(),keys.end(),[&](const auto& v){
            return sameTrack(v)&&v.seconds==seconds;});
        if(it==keys.end()&&clip!=Invalid){
            constexpr double maxTolerance=1e-9; // seconds; never frame snapping
            const double tolerance=(std::min)(maxTolerance,
                8*std::numeric_limits<double>::epsilon()*(std::max)(1.0,std::abs(seconds)));
            for(auto candidate=keys.begin();candidate!=keys.end();++candidate){
                if(!sameTrack(*candidate)||std::abs(candidate->seconds-seconds)>tolerance)continue;
                if(it!=keys.end())return Fail(error,"Ambiguous character bone key time; select an exact key");
                it=candidate;
            }
        }
        if(it==keys.end())return Fail(error,"No character bone key at that time");
        auto next=state_;
        next.boneKeys.erase(next.boneKeys.begin()+(it-keys.begin()));
        return Edit(std::move(next),error);
    }catch(...){return Fail(error,"Character bone key removal failed");}
}
bool CharacterEditorSessionV1::SetVertexWeights(CharacterEditorVertexWeightsV1 w,std::string& error){
    try{
        auto next=state_;const auto it=std::find_if(next.vertexWeights.begin(),next.vertexWeights.end(),[&](const auto& v){return Order(v)==Order(w);});
        if(it==next.vertexWeights.end())next.vertexWeights.push_back(std::move(w));else *it=std::move(w);
        return Edit(std::move(next),error);
    }catch(...){return Fail(error,"Character vertex weight edit failed");}
}
bool CharacterEditorSessionV1::ClearVertexWeights(CharacterEditorPartKeyV1 key,std::uint32_t vertex,std::string& error){
    try{
        auto next=state_;const auto it=std::find_if(next.vertexWeights.begin(),next.vertexWeights.end(),[&](const auto& v){return v.partKey==key&&v.vertexIndex==vertex;});
        if(it==next.vertexWeights.end())return Fail(error,"No character vertex weight override");
        next.vertexWeights.erase(it);return Edit(std::move(next),error);
    }catch(...){return Fail(error,"Character vertex weight clear failed");}
}
bool CharacterEditorSessionV1::ApplyAuthoredPose(std::uint32_t clip,double seconds,std::vector<ImportedMotionNodeV1>& pose,std::string& error) const{
    try{
        if(!Valid()||!std::isfinite(seconds)||seconds<0||
           (clip==Invalid?seconds!=0:(clip>=clips_.size()||seconds>clips_[clip].durationSeconds)))
            return Fail(error,"Invalid character authored pose time");
        const auto begin=std::lower_bound(state_.boneKeys.begin(),state_.boneKeys.end(),clip,
            [](const auto& k,std::uint32_t c){return k.clipIndex<c;});
        if(begin==state_.boneKeys.end()||begin->clipIndex!=clip){error.clear();return true;}
        std::vector<std::size_t> order;std::vector<math::Mat4> offsets;
        if(!SourcePose(nodes_,pose,order,offsets,error))return false;
        auto next=pose;
        std::map<std::uint32_t,std::size_t> ids;
        for(std::size_t i=0;i<next.size();++i)ids.emplace(next[i].sourceId,i);
        for(auto it=begin;it!=state_.boneKeys.end()&&it->clipIndex==clip;){
            const auto node=it->nodeSourceId;
            const auto end=std::find_if(it,state_.boneKeys.end(),[&](const auto& k){return k.clipIndex!=clip||k.nodeSourceId!=node;});
            const auto upper=std::upper_bound(it,end,seconds,[](double t,const auto& k){return t<k.seconds;});
            auto a=it,b=it;double alpha=0;
            if(upper==end)a=b=end-1;
            else if(upper!=it){a=upper-1;b=upper;alpha=(seconds-a->seconds)/(b->seconds-a->seconds);}
            if(!ApplyOffset(*a,*b,alpha,next[ids.at(node)].local))return Fail(error,"Character authored bone transform singular or overflowed");
            it=end;
        }
        for(const auto i:order){
            auto& n=next[i];if(n.parentIndex==Invalid)n.world=n.local;
            else if(!Multiply(n.local,next[n.parentIndex].world,n.world))return Fail(error,"Character edited hierarchy overflow");
            if(!Multiply(offsets[i],n.world,n.geometryWorld))return Fail(error,"Character edited geometry overflow");
        }
        pose=std::move(next);error.clear();return true;
    }catch(...){return Fail(error,"Character authored pose evaluation failed");}
}
bool CharacterEditorSessionV1::ApplyVertexWeights(CharacterEditorPartKeyV1 key,MeshData& mesh,std::string& error) const{
    try{
        if(!Valid())return Fail(error,"Character editor has no source");
        const auto first=std::find_if(state_.vertexWeights.begin(),state_.vertexWeights.end(),[&](const auto& w){return w.partKey==key;});
        if(first==state_.vertexWeights.end()){error.clear();return true;}
        const auto part=std::find_if(parts_.begin(),parts_.end(),[&](const auto& p){return p.key==key;});
        if(part==parts_.end()||part->jointSourceIds.empty()||mesh.vertices.size()!=part->vertexCount||
           mesh.jointIndices.size()!=mesh.vertices.size()||!ValidateMeshAttributeStreams(mesh))
            return Fail(error,"Character weight bind snapshot does not match authored part");
        const auto last=std::find_if(first,state_.vertexWeights.end(),[&](const auto& w){return w.partKey!=key;});
        auto joints=mesh.jointIndices;auto weights=mesh.jointWeights;
        auto joints1=mesh.jointIndices1;auto weights1=mesh.jointWeights1;
        if(joints1.empty()&&std::any_of(first,last,[](const auto& w){return w.influences.size()>4;})){
            joints1.resize(mesh.vertices.size());weights1.resize(mesh.vertices.size());
        }
        for(const auto* values:{&joints,&joints1})for(const auto& slots:*values)for(auto j:slots)
            if(j>=part->jointSourceIds.size())return Fail(error,"Character bind palette index invalid");
        for(auto it=first;it!=last;++it){
            const auto v=it->vertexIndex;joints[v]={};weights[v]={};
            if(!joints1.empty()){joints1[v]={};weights1[v]={};}
            for(std::size_t i=0;i<it->influences.size();++i){
                const auto& inf=it->influences[i];
                const auto j=std::find(part->jointSourceIds.begin(),part->jointSourceIds.end(),inf.jointSourceId);
                if(j==part->jointSourceIds.end())return Fail(error,"Character influence joint no longer exists");
                const auto index=static_cast<std::uint16_t>(j-part->jointSourceIds.begin());
                if(i<4){joints[v][i]=index;weights[v][i]=inf.weight;}
                else {joints1[v][i-4]=index;weights1[v][i-4]=inf.weight;}
            }
        }
        mesh.jointIndices=std::move(joints);mesh.jointWeights=std::move(weights);
        mesh.jointIndices1=std::move(joints1);mesh.jointWeights1=std::move(weights1);
        error.clear();return true;
    }catch(...){return Fail(error,"Character vertex weight evaluation failed");}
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
namespace {
bool ResolveEditorMorph(const CharacterEditorMorphV1& m,float w,std::vector<std::pair<std::uint32_t,float>>& out){
    if(m.usdTargets.empty()){out={{m.key.targetIndex,w}};return true;}
    auto knots=m.usdTargets;
    knots.emplace_back(UINT32_MAX,0.f);
    std::sort(knots.begin(),knots.end(),[](const auto& a,const auto& b){return a.second<b.second;});
    auto hi=std::lower_bound(knots.begin()+1,knots.end(),w,[](const auto& k,float x){return k.second<x;});
    if(hi==knots.end())--hi;
    const auto lo=hi-1;
    const double t=(double(w)-lo->second)/(double(hi->second)-lo->second);
    if(!std::isfinite(t)||std::abs(t)>1e4||std::abs(1.-t)>1e4)return false;
    out.clear();
    for(const auto& k:m.usdTargets)out.emplace_back(k.first,0.f);
    for(auto& k:out){
        if(k.first==lo->first)k.second=static_cast<float>(1.-t);
        if(k.first==hi->first)k.second=static_cast<float>(t);
    }
    return true;
}
}
bool CharacterEditorSessionV1::ApplyMorphOverrides(MorphWeightsV1& weights,std::string& error) const{
    try{
        if(!Valid())return Fail(error,"Character editor has no source");
        if(weights.empty()&&morphs_.empty()){error.clear();return true;}
        if(weights.size()!=nodes_.size())return Fail(error,"Character sampled weights node count mismatch");
        std::vector<std::size_t> counts(nodes_.size());
        std::map<std::uint32_t,std::size_t> nodeIndex;
        for(std::size_t i=0;i<nodes_.size();++i)nodeIndex.emplace(nodes_[i].sourceId,i);
        for(const auto& m:morphs_)counts[nodeIndex.at(m.key.nodeSourceId)]+=m.usdTargets.empty()?1:m.usdTargets.size();
        for(std::size_t i=0;i<weights.size();++i){
            if(weights[i].size()!=counts[i])return Fail(error,"Character sampled morph lane count mismatch");
            for(float v:weights[i])if(!std::isfinite(v))return Fail(error,"Character sampled morph weight nonfinite");
        }
        // Work in a draft so validation/allocation failures leave caller weights untouched.
        auto draft=weights;
        for(const auto& o:state_.overrides){
            const auto morph=std::find_if(morphs_.begin(),morphs_.end(),[&](const auto& m){return m.key==o.key;});
            if(morph==morphs_.end())return Fail(error,"Unknown logical morph override");
            std::vector<std::pair<std::uint32_t,float>> expanded;
            if(!ResolveEditorMorph(*morph,o.weight,expanded))return Fail(error,"USD logical morph override exceeds coefficient budget");
            auto& row=draft[nodeIndex.at(o.key.nodeSourceId)];
            for(const auto& [target,value]:expanded){
                if(target>=row.size())return Fail(error,"Invalid expanded morph target");
                row[target]=value;
            }
        }
        weights=std::move(draft);error.clear();return true;
    }catch(...){return Fail(error,"Character morph override application failed");}
}
}
