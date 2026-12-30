#include "gltf_import.h"
#include "gltf_motion_import.h"
#include "gltf_skin_import.h"
#include "skin_deform.h"
#include "asset_import_parts.h"
#include "png_image.h"
#include "jpeg_image.h"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <string_view>
#include <utility>
#include <unordered_map>
#include <vector>

namespace black {
namespace {

constexpr std::uint32_t kGlbMagic = 0x46546c67u; // "glTF"
constexpr std::uint32_t kJsonChunk = 0x4e4f534au; // "JSON"
constexpr std::uint32_t kBinChunk = 0x004e4942u;  // "BIN\0"
constexpr std::size_t kMaxGlbBytes = 128u * 1024u * 1024u;
constexpr std::size_t kMaxJsonBytes = 8u * 1024u * 1024u;
constexpr std::size_t kMaxJsonDepth = 64u;

struct JsonMember;

struct JsonValue {
    enum class Type : std::uint8_t { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolean = false;
    double number = 0.0;
    std::string string;
    std::vector<JsonValue> array;
    // vector supports incomplete element types; pair<string, JsonValue>
    // cannot be instantiated before JsonValue is complete on all compilers.
    std::vector<JsonMember> object;

    JsonValue();
    ~JsonValue();
    JsonValue(JsonValue&&) noexcept;
    JsonValue& operator=(JsonValue&&) noexcept;
    JsonValue(const JsonValue&) = delete;
    JsonValue& operator=(const JsonValue&) = delete;

    const JsonValue* Find(std::string_view key) const noexcept;
};

struct JsonMember {
    std::string name;
    JsonValue value;
};

// Instantiate vector special members only after JsonMember is complete.
JsonValue::JsonValue() = default;
JsonValue::~JsonValue() = default;
JsonValue::JsonValue(JsonValue&&) noexcept = default;
JsonValue& JsonValue::operator=(JsonValue&&) noexcept = default;

const JsonValue* JsonValue::Find(std::string_view key) const noexcept {
    if (type != Type::Object) return nullptr;
    for (const auto& [name,value] : object)
        if (name == key) return &value;
    return nullptr;
}

class JsonParser {
public:
    explicit JsonParser(std::string_view input) : input_(input) {}

    bool Parse(JsonValue& output, std::size_t& errorOffset) {
        SkipWhitespace();
        JsonValue candidate;
        if (!ParseValue(candidate,0u)) {
            errorOffset=position_;
            return false;
        }
        SkipWhitespace();
        if (position_ != input_.size()) {
            errorOffset=position_;
            return false;
        }
        output=std::move(candidate);
        return true;
    }

private:
    void SkipWhitespace() noexcept {
        while (position_ < input_.size()) {
            const char c=input_[position_];
            if (c!=' ' && c!='\t' && c!='\r' && c!='\n') break;
            ++position_;
        }
    }

    bool Consume(char expected) noexcept {
        if (position_>=input_.size() || input_[position_]!=expected) return false;
        ++position_;
        return true;
    }

    bool Match(std::string_view text) noexcept {
        if (position_+text.size()>input_.size() ||
            input_.substr(position_,text.size())!=text) return false;
        position_+=text.size();
        return true;
    }

    static bool Hex(char c,std::uint32_t& value) noexcept {
        if(c>='0'&&c<='9'){value=static_cast<std::uint32_t>(c-'0');return true;}
        if(c>='a'&&c<='f'){value=10u+static_cast<std::uint32_t>(c-'a');return true;}
        if(c>='A'&&c<='F'){value=10u+static_cast<std::uint32_t>(c-'A');return true;}
        return false;
    }

    bool ParseHex4(std::uint32_t& value) noexcept {
        if (position_+4u>input_.size()) return false;
        value=0u;
        for(int i=0;i<4;++i) {
            std::uint32_t nibble=0;
            if(!Hex(input_[position_++],nibble)) return false;
            value=(value<<4u)|nibble;
        }
        return true;
    }

    static bool AppendUtf8(std::uint32_t cp,std::string& out) {
        if (cp<=0x7fu) out.push_back(static_cast<char>(cp));
        else if (cp<=0x7ffu) {
            out.push_back(static_cast<char>(0xc0u|(cp>>6u)));
            out.push_back(static_cast<char>(0x80u|(cp&0x3fu)));
        } else if (cp<=0xffffu) {
            if (cp>=0xd800u && cp<=0xdfffu) return false;
            out.push_back(static_cast<char>(0xe0u|(cp>>12u)));
            out.push_back(static_cast<char>(0x80u|((cp>>6u)&0x3fu)));
            out.push_back(static_cast<char>(0x80u|(cp&0x3fu)));
        } else if (cp<=0x10ffffu) {
            out.push_back(static_cast<char>(0xf0u|(cp>>18u)));
            out.push_back(static_cast<char>(0x80u|((cp>>12u)&0x3fu)));
            out.push_back(static_cast<char>(0x80u|((cp>>6u)&0x3fu)));
            out.push_back(static_cast<char>(0x80u|(cp&0x3fu)));
        } else return false;
        return true;
    }

    // Raw JSON text must encode Unicode scalar values in shortest-form
    // UTF-8, just like the existing escaped-codepoint path.
    bool AppendRawUtf8(unsigned char lead,std::string& out) {
        unsigned trailing=0;
        std::uint32_t cp=0,minimum=0;
        if(lead>=0xc2u&&lead<=0xdfu){trailing=1;cp=lead&0x1fu;minimum=0x80u;}
        else if(lead>=0xe0u&&lead<=0xefu){trailing=2;cp=lead&0x0fu;minimum=0x800u;}
        else if(lead>=0xf0u&&lead<=0xf4u){trailing=3;cp=lead&0x07u;minimum=0x10000u;}
        else return false;
        if(trailing>input_.size()-position_)return false;
        for(unsigned i=0;i<trailing;++i){
            const auto next=static_cast<unsigned char>(input_[position_+i]);
            if((next&0xc0u)!=0x80u)return false;
            cp=(cp<<6u)|(next&0x3fu);
        }
        if(cp<minimum||cp>0x10ffffu||(cp>=0xd800u&&cp<=0xdfffu))return false;
        out.append(input_.data()+position_-1u,trailing+1u);
        position_+=trailing;
        return true;
    }

    bool ParseString(std::string& output) {
        if (!Consume('"')) return false;
        std::string candidate;
        while (position_<input_.size()) {
            const unsigned char c=static_cast<unsigned char>(input_[position_++]);
            if (c=='"') {
                output=std::move(candidate);
                return true;
            }
            if (c<0x20u) return false;
            if (c!='\\') {
                if(c<0x80u)candidate.push_back(static_cast<char>(c));
                else if(!AppendRawUtf8(c,candidate))return false;
                continue;
            }
            if (position_>=input_.size()) return false;
            const char escape=input_[position_++];
            switch(escape) {
            case '"': candidate.push_back('"'); break;
            case '\\': candidate.push_back('\\'); break;
            case '/': candidate.push_back('/'); break;
            case 'b': candidate.push_back('\b'); break;
            case 'f': candidate.push_back('\f'); break;
            case 'n': candidate.push_back('\n'); break;
            case 'r': candidate.push_back('\r'); break;
            case 't': candidate.push_back('\t'); break;
            case 'u': {
                std::uint32_t cp=0;
                if(!ParseHex4(cp)) return false;
                if(cp>=0xd800u && cp<=0xdbffu) {
                    if(position_+2u>input_.size() ||
                       input_[position_]!='\\' || input_[position_+1u]!='u')
                        return false;
                    position_+=2u;
                    std::uint32_t low=0;
                    if(!ParseHex4(low) || low<0xdc00u || low>0xdfffu)
                        return false;
                    cp=0x10000u+((cp-0xd800u)<<10u)+(low-0xdc00u);
                }
                if(!AppendUtf8(cp,candidate)) return false;
                break;
            }
            default: return false;
            }
        }
        return false;
    }

    bool ParseNumber(double& output) {
        const std::size_t start=position_;
        if(position_<input_.size() && input_[position_]=='-') ++position_;
        if(position_>=input_.size()) return false;
        if(input_[position_]=='0') {
            ++position_;
            if(position_<input_.size() && input_[position_]>='0' && input_[position_]<='9')
                return false;
        } else {
            if(input_[position_]<'1' || input_[position_]>'9') return false;
            while(position_<input_.size() && input_[position_]>='0' && input_[position_]<='9')
                ++position_;
        }
        if(position_<input_.size() && input_[position_]=='.') {
            ++position_;
            const std::size_t fraction=position_;
            while(position_<input_.size() && input_[position_]>='0' && input_[position_]<='9')
                ++position_;
            if(position_==fraction) return false;
        }
        if(position_<input_.size() && (input_[position_]=='e'||input_[position_]=='E')) {
            ++position_;
            if(position_<input_.size() && (input_[position_]=='+'||input_[position_]=='-'))
                ++position_;
            const std::size_t exponent=position_;
            while(position_<input_.size() && input_[position_]>='0' && input_[position_]<='9')
                ++position_;
            if(position_==exponent) return false;
        }
        const char* first=input_.data()+start;
        const char* last=input_.data()+position_;
        double value=0.0;
        const auto parsed=std::from_chars(first,last,value,std::chars_format::general);
        if(parsed.ec!=std::errc{} || parsed.ptr!=last || !std::isfinite(value))
            return false;
        output=value;
        return true;
    }

    bool ParseValue(JsonValue& output,std::size_t depth) {
        if(depth>kMaxJsonDepth) return false;
        SkipWhitespace();
        if(position_>=input_.size()) return false;
        const char c=input_[position_];
        if(c=='n') {
            if(!Match("null")) return false;
            output={};
            return true;
        }
        if(c=='t'||c=='f') {
            output={}; output.type=JsonValue::Type::Bool;
            if(c=='t') { if(!Match("true")) return false; output.boolean=true; }
            else { if(!Match("false")) return false; output.boolean=false; }
            return true;
        }
        if(c=='"') {
            output={}; output.type=JsonValue::Type::String;
            return ParseString(output.string);
        }
        if(c=='-'||(c>='0'&&c<='9')) {
            output={}; output.type=JsonValue::Type::Number;
            return ParseNumber(output.number);
        }
        if(c=='[') {
            ++position_;
            output={}; output.type=JsonValue::Type::Array;
            SkipWhitespace();
            if(Consume(']')) return true;
            for(;;) {
                JsonValue element;
                if(!ParseValue(element,depth+1u)) return false;
                output.array.push_back(std::move(element));
                SkipWhitespace();
                if(Consume(']')) return true;
                if(!Consume(',')) return false;
            }
        }
        if(c=='{') {
            ++position_;
            output={}; output.type=JsonValue::Type::Object;
            SkipWhitespace();
            if(Consume('}')) return true;
            for(;;) {
                SkipWhitespace();
                std::string key;
                if(!ParseString(key)) return false;
                SkipWhitespace();
                if(!Consume(':')) return false;
                JsonValue value;
                if(!ParseValue(value,depth+1u)) return false;
                for(const auto& [existing,_] : output.object)
                    if(existing==key) return false; // duplicate keys fail closed
                output.object.push_back(JsonMember{std::move(key),std::move(value)});
                SkipWhitespace();
                if(Consume('}')) return true;
                if(!Consume(',')) return false;
            }
        }
        return false;
    }

    std::string_view input_;
    std::size_t position_=0;
};

bool AsIndex(const JsonValue* value,std::size_t& output) noexcept {
    if(!value || value->type!=JsonValue::Type::Number ||
       value->number<0.0 || std::floor(value->number)!=value->number ||
       value->number>static_cast<double>((std::numeric_limits<std::uint32_t>::max)()))
        return false;
    output=static_cast<std::size_t>(value->number);
    return true;
}

bool AsUnsigned(const JsonValue* value,std::uint32_t& output) noexcept {
    std::size_t index=0;
    if(!AsIndex(value,index) ||
       index>static_cast<std::size_t>((std::numeric_limits<std::uint32_t>::max)()))
        return false;
    output=static_cast<std::uint32_t>(index);
    return true;
}

bool AsFloat(const JsonValue* value,float& output) noexcept {
    if(!value || value->type!=JsonValue::Type::Number ||
       !std::isfinite(value->number) ||
       value->number<-(std::numeric_limits<float>::max)() ||
       value->number>(std::numeric_limits<float>::max)())
        return false;
    output=static_cast<float>(value->number);
    return std::isfinite(output);
}

bool AsBool(const JsonValue* value,bool& output) noexcept {
    if(!value || value->type!=JsonValue::Type::Bool) return false;
    output=value->boolean;
    return true;
}

bool AsString(const JsonValue* value,std::string_view& output) noexcept {
    if(!value || value->type!=JsonValue::Type::String) return false;
    output=value->string;
    return true;
}

const JsonValue* ArrayIndex(const JsonValue* array,std::size_t index) noexcept {
    if(!array || array->type!=JsonValue::Type::Array || index>=array->array.size())
        return nullptr;
    return &array->array[index];
}

std::uint32_t ReadU32(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1])<<8u) |
           (static_cast<std::uint32_t>(p[2])<<16u) |
           (static_cast<std::uint32_t>(p[3])<<24u);
}
std::uint16_t ReadU16(const std::uint8_t* p) noexcept {
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(p[0]) |
        (static_cast<std::uint16_t>(p[1])<<8u));
}
float ReadF32(const std::uint8_t* p) noexcept {
    return std::bit_cast<float>(ReadU32(p));
}

bool CheckedAdd(std::size_t a,std::size_t b,std::size_t& out) noexcept {
    if(a>(std::numeric_limits<std::size_t>::max)()-b) return false;
    out=a+b; return true;
}
bool CheckedMul(std::size_t a,std::size_t b,std::size_t& out) noexcept {
    if(a && b>(std::numeric_limits<std::size_t>::max)()/a) return false;
    out=a*b; return true;
}

using BufferBytes=std::vector<std::vector<std::uint8_t>>;

struct BufferView {
    std::size_t buffer=0;
    std::size_t offset=0;
    std::size_t length=0;
    std::size_t stride=0;
    bool hasTarget=false;
};
struct SparseAccessor {
    std::size_t count=0;
    std::size_t indexView=0,indexOffset=0;
    std::size_t valueView=0,valueOffset=0;
    std::uint32_t indexType=0;
};
struct Accessor {
    std::size_t view=0;
    std::size_t offset=0;
    std::size_t count=0;
    std::uint32_t componentType=0;
    bool normalized=false;
    bool hasView=false;
    std::string type;
    SparseAccessor sparse;
};

bool ParseBufferViews(const JsonValue& root,const BufferBytes& bin,
                      std::vector<BufferView>& output) {
    const auto* views=root.Find("bufferViews");
    if(!views || views->type!=JsonValue::Type::Array) return false;
    std::vector<BufferView> candidate;
    candidate.reserve(views->array.size());
    for(const auto& value:views->array) {
        if(value.type!=JsonValue::Type::Object) return false;
        std::size_t buffer=0,length=0,offset=0,stride=0;
        if(!AsIndex(value.Find("buffer"),buffer) || buffer>=bin.size() ||
           !AsIndex(value.Find("byteLength"),length) || !length)
            return false;
        if(const auto* field=value.Find("byteOffset"))
            if(!AsIndex(field,offset)) return false;
        if(const auto* field=value.Find("byteStride")) {
            if(!AsIndex(field,stride) || stride<4u || stride>252u || stride%4u)
                return false;
        }
        std::size_t end=0;
        if(!CheckedAdd(offset,length,end) || end>bin[buffer].size()) return false;
        candidate.push_back({buffer,offset,length,stride,value.Find("target")!=nullptr});
    }
    output=std::move(candidate);
    return true;
}

bool ParseAccessors(const JsonValue& root,const std::vector<BufferView>& views,
                    std::vector<Accessor>& output) {
    const auto* accessors=root.Find("accessors");
    if(!accessors || accessors->type!=JsonValue::Type::Array) return false;
    std::vector<Accessor> candidate;
    candidate.reserve(accessors->array.size());
    for(const auto& value:accessors->array) {
        if(value.type!=JsonValue::Type::Object) return false;
        Accessor a;
        if(const auto* field=value.Find("normalized"))
            if(!AsBool(field,a.normalized)) return false;
        std::string_view type;
        if(!AsUnsigned(value.Find("componentType"),a.componentType) ||
           !AsIndex(value.Find("count"),a.count) || !a.count ||
           !AsString(value.Find("type"),type))
            return false;
        a.type=type;
        if(const auto* field=value.Find("bufferView")) {
            if(!AsIndex(field,a.view) || a.view>=views.size()) return false;
            a.hasView=true;
        }
        if(const auto* field=value.Find("byteOffset"))
            if(!a.hasView || !AsIndex(field,a.offset)) return false;
        if(const auto* sparse=value.Find("sparse")) {
            auto& sp=a.sparse;
            if(sparse->type!=JsonValue::Type::Object ||
               !AsIndex(sparse->Find("count"),sp.count) || !sp.count || sp.count>a.count)
                return false;
            const auto* indices=sparse->Find("indices");
            const auto* values=sparse->Find("values");
            if(!indices || indices->type!=JsonValue::Type::Object ||
               !values || values->type!=JsonValue::Type::Object ||
               !AsIndex(indices->Find("bufferView"),sp.indexView) || sp.indexView>=views.size() ||
               !AsUnsigned(indices->Find("componentType"),sp.indexType) ||
               (sp.indexType!=5121u && sp.indexType!=5123u && sp.indexType!=5125u) ||
               !AsIndex(values->Find("bufferView"),sp.valueView) || sp.valueView>=views.size())
                return false;
            if(const auto* field=indices->Find("byteOffset"))
                if(!AsIndex(field,sp.indexOffset)) return false;
            if(const auto* field=values->Find("byteOffset"))
                if(!AsIndex(field,sp.valueOffset)) return false;
            for(const auto view:{sp.indexView,sp.valueView})
                if(views[view].stride || views[view].hasTarget) return false;
        }
        candidate.push_back(std::move(a));
    }
    output=std::move(candidate);
    return true;
}

std::size_t ComponentSize(std::uint32_t component) noexcept {
    switch(component) {
    case 5120: return 1u; // BYTE
    case 5121: return 1u; // UNSIGNED_BYTE
    case 5122: return 2u; // SHORT
    case 5123: return 2u; // UNSIGNED_SHORT
    case 5125: return 4u; // UNSIGNED_INT
    case 5126: return 4u; // FLOAT
    default: return 0u;
    }
}
std::size_t TypeComponents(std::string_view type) noexcept {
    if(type=="SCALAR") return 1u;
    if(type=="VEC2") return 2u;
    if(type=="VEC3") return 3u;
    if(type=="VEC4") return 4u;
    if(type=="MAT4") return 16u; // FLOAT matrices only in inverse-bind lane
    return 0u;
}

bool CheckedLayout(const BufferView& view,std::size_t offset,std::size_t count,
                   std::size_t element,std::size_t component,
                   std::size_t& absolute,std::size_t& stride) noexcept {
    stride=view.stride?view.stride:element;
    if(stride<element || offset>view.length || offset%component || !count) return false;
    std::size_t tail=0;
    return CheckedMul(count-1u,stride,tail) && CheckedAdd(tail,element,tail) &&
           tail<=view.length-offset && CheckedAdd(view.offset,offset,absolute) &&
           absolute%component==0;
}

std::uint32_t ReadUnsigned(const std::uint8_t* p,std::size_t size) noexcept {
    if(!p) return 0u;
    if(size==1u) return p[0];
    if(size==2u) return ReadU16(p);
    return ReadU32(p);
}

// Holds read-only pointers into the already validated buffer tables. A missing
// base bufferView represents zero elements until a sparse record overrides it.
struct AccessorSource {
    const std::uint8_t* base=nullptr;
    const std::uint8_t* indices=nullptr;
    const std::uint8_t* values=nullptr;
    std::size_t baseStride=0,element=0,indexSize=0,sparseCount=0,cursor=0;

    const std::uint8_t* Next(std::size_t i) noexcept {
        if(cursor<sparseCount && ReadUnsigned(indices+cursor*indexSize,indexSize)==i)
            return values+(cursor++)*element;
        return base?base+i*baseStride:nullptr;
    }
};

bool MakeAccessorSource(const Accessor& accessor,const std::vector<BufferView>& views,
                        const BufferBytes& bin,AccessorSource& output) noexcept {
    const auto component=ComponentSize(accessor.componentType);
    const auto components=TypeComponents(accessor.type);
    AccessorSource source;
    if(!component || !components || !CheckedMul(component,components,source.element))
        return false;
    if(accessor.hasView) {
        const auto& view=views[accessor.view];
        std::size_t absolute=0;
        if(!CheckedLayout(view,accessor.offset,accessor.count,source.element,component,
                          absolute,source.baseStride))
            return false;
        source.base=bin[view.buffer].data()+absolute;
    } else {
        // A sparse/implicit base can describe many more elements than the input
        // bytes. Bound the reader even when invoked by a legacy mesh caller.
        constexpr std::size_t kMaxImplicitElements=6'000'000u;
        if(accessor.count>kMaxImplicitElements) return false;
    }
    const auto& sparse=accessor.sparse;
    if(sparse.count) {
        source.sparseCount=sparse.count;
        source.indexSize=ComponentSize(sparse.indexType);
        const auto& indexView=views[sparse.indexView];
        const auto& valueView=views[sparse.valueView];
        std::size_t indexOffset=0,valueOffset=0,unusedStride=0;
        if(!source.indexSize ||
           !CheckedLayout(indexView,sparse.indexOffset,sparse.count,
                          source.indexSize,source.indexSize,indexOffset,unusedStride) ||
           !CheckedLayout(valueView,sparse.valueOffset,sparse.count,
                          source.element,component,valueOffset,unusedStride))
            return false;
        source.indices=bin[indexView.buffer].data()+indexOffset;
        source.values=bin[valueView.buffer].data()+valueOffset;
        std::uint32_t previous=0u;
        for(std::size_t i=0;i<sparse.count;++i) {
            const auto index=ReadUnsigned(source.indices+i*source.indexSize,source.indexSize);
            if(index>=accessor.count || (i && index<=previous)) return false;
            previous=index;
        }
    }
    output=source;
    return true;
}

bool ReadFloatAccessor(const Accessor& accessor,
                       const std::vector<BufferView>& views,
                       const BufferBytes& bin,
                       std::string_view expectedType,
                       std::vector<std::array<float,4>>& output,bool allowNormalizedUnsigned=false) {
    const bool normalizedUnsigned=allowNormalizedUnsigned && accessor.normalized &&
        (accessor.componentType==5121 || accessor.componentType==5123);
    if(accessor.type!=expectedType ||
       (!normalizedUnsigned && (accessor.normalized || accessor.componentType!=5126)))
        return false;
    AccessorSource source;
    if(!MakeAccessorSource(accessor,views,bin,source)) return false;
    const std::size_t components=TypeComponents(expectedType);
    if(components>4) return false;
    const auto component=ComponentSize(accessor.componentType);
    std::vector<std::array<float,4>> candidate(accessor.count);
    for(std::size_t i=0;i<accessor.count;++i) {
        const auto* p=source.Next(i);
        if(!p) continue;
        for(std::size_t c=0;c<components;++c) {
            const auto* src=p+c*component;
            const float value=!normalizedUnsigned ? ReadF32(src) :
                component==1u ? static_cast<float>(*src)/255.f :
                                static_cast<float>(ReadU16(src))/65535.f;
            if(!std::isfinite(value)) return false;
            candidate[i][c]=value;
        }
    }
    output=std::move(candidate);
    return true;
}

// KHR_mesh_quantization adds integer component types for specific
// geometry semantics, not for animations, inverse binds or color/skin streams.
// Read normalized signed values by explicit two's-complement conversion, and
// leave unnormalized integer data in authored coordinates. Node/inverse-bind
// transforms are applied downstream; never infer a min/max scale.
bool HasMeshQuantization(const JsonValue& root) {
    const auto* required=root.Find("extensionsRequired");
    if(!required||required->type!=JsonValue::Type::Array) return false;
    return std::any_of(required->array.begin(),required->array.end(),[](const JsonValue& v) {
        std::string_view name;return AsString(&v,name)&&name=="KHR_mesh_quantization";
    });
}
enum class QuantizedAttribute { Position, Normal, Tangent, Texcoord, MorphPosition, MorphNormal, MorphTangent };
bool ReadMeshAttribute(const Accessor& accessor,const std::vector<BufferView>& views,
    const BufferBytes& bin,std::string_view expectedType,std::vector<std::array<float,4>>& output,
    QuantizedAttribute attribute,bool quantization) {
    const bool uv=attribute==QuantizedAttribute::Texcoord;
    // Preserve all legacy accepted float and core normalized unsigned UV lanes.
    if(!quantization||accessor.componentType==5126)
        return ReadFloatAccessor(accessor,views,bin,expectedType,output,uv);
    const auto type=accessor.componentType;
    const bool signedType=type==5120||type==5122;
    const bool integer=signedType||type==5121||type==5123;
    const bool direction=attribute==QuantizedAttribute::Normal||attribute==QuantizedAttribute::Tangent||
                         attribute==QuantizedAttribute::MorphNormal||attribute==QuantizedAttribute::MorphTangent;
    if(!integer||accessor.type!=expectedType||
       (direction&&(!signedType||!accessor.normalized))||
       (attribute==QuantizedAttribute::MorphPosition&&!signedType)) return false;
    const auto components=TypeComponents(expectedType),component=ComponentSize(type);
    if(!components||components>4||!component) return false;
    if(accessor.hasView) {
        const auto& view=views[accessor.view];
        const auto effectiveStride=view.stride?view.stride:components*component;
        // Vertex attribute offsets/stride have the additional 4-byte alignment
        // rule. Sparse overlay values stay tightly packed and component-aligned.
        if(accessor.offset%4u||effectiveStride%4u) return false;
    }
    AccessorSource source;
    if(!MakeAccessorSource(accessor,views,bin,source)) return false;
    std::vector<std::array<float,4>> candidate(accessor.count);
    for(std::size_t i=0;i<accessor.count;++i) {
        const auto* p=source.Next(i);
        if(!p) continue;
        for(std::size_t c=0;c<components;++c) {
            const auto code=ReadUnsigned(p+c*component,component);
            int raw=static_cast<int>(code);
            if(signedType) {
                const int limit=component==1?128:32768;
                if(raw>=limit) raw-=limit*2;
            }
            float value=static_cast<float>(raw);
            if(accessor.normalized) {
                const float divisor=signedType?(component==1?127.f:32767.f):(component==1?255.f:65535.f);
                value/=divisor;
                if(signedType) value=(std::max)(value,-1.f);
            }
            candidate[i][c]=value;
        }
    }
    output=std::move(candidate);return true;
}

bool ReadIndexAccessor(const Accessor& accessor,
                       const std::vector<BufferView>& views,
                       const BufferBytes& bin,
                       std::size_t vertexCount,
                       std::vector<std::uint32_t>& output) {
    if(accessor.type!="SCALAR" || accessor.normalized ||
       (accessor.componentType!=5121 && accessor.componentType!=5123 &&
        accessor.componentType!=5125))
        return false;
    AccessorSource source;
    if(!MakeAccessorSource(accessor,views,bin,source)) return false;
    const auto size=ComponentSize(accessor.componentType);
    std::vector<std::uint32_t> candidate(accessor.count);
    for(std::size_t i=0;i<accessor.count;++i) {
        const auto index=ReadUnsigned(source.Next(i),size);
        if(index>=vertexCount) return false;
        candidate[i]=index;
    }
    output=std::move(candidate);
    return true;
}

bool ReadFloatArray(const JsonValue* value,std::size_t count,float* output) noexcept {
    if(!value || value->type!=JsonValue::Type::Array || value->array.size()!=count)
        return false;
    for(std::size_t i=0;i<count;++i)
        if(!AsFloat(&value->array[i],output[i])) return false;
    return true;
}

bool ParseWrap(const JsonValue* sampler,
               horizon::TextureAddressV1& u,
               horizon::TextureAddressV1& v) noexcept {
    constexpr std::uint32_t repeat=10497u;
    constexpr std::uint32_t clamp=33071u;
    std::uint32_t s=repeat,t=repeat;
    if(sampler) {
        if(sampler->type!=JsonValue::Type::Object || sampler->Find("extensions"))
            return false;
        if(const auto* field=sampler->Find("wrapS"))
            if(!AsUnsigned(field,s)) return false;
        if(const auto* field=sampler->Find("wrapT"))
            if(!AsUnsigned(field,t)) return false;
    }
    const auto convert=[](std::uint32_t mode,horizon::TextureAddressV1& out) {
        if(mode==repeat){out=horizon::TextureAddressV1::Repeat;return true;}
        if(mode==clamp){out=horizon::TextureAddressV1::Clamp;return true;}
        return false; // mirrored repeat not represented by MaterialAssetV1 yet
    };
    return convert(s,u) && convert(t,v);
}

bool HasUnsupportedMaterialFeatures(const JsonValue& material) noexcept {
    return material.Find("occlusionTexture")!=nullptr;
}

GlbImportResult Fail(GlbImportError code,std::size_t offset,
                     std::string_view message,std::string& error) {
    GlbImportResult result;
    result.error=code;
    result.byteOffset=offset;
    error.assign(message);
    return result;
}

// glTF KHR_texture_transform: apply Scale, then Rotation, then Offset
// to the sampled coordinates (glTF's top-left image origin is unchanged).
// The engine stores one UV stream, so all maps on a primitive must agree.
struct TextureUvMappingV1 {
    std::uint32_t set=0, fallbackSet=0;
    std::array<double,2> offset{0.0,0.0},scale{1.0,1.0};
    double rotation=0.0;
    bool extended=false;
    bool SameSampling(const TextureUvMappingV1& other) const noexcept {
        return set==other.set && offset==other.offset &&
               scale==other.scale && rotation==other.rotation;
    }
};
bool DeclaresTextureTransform(const JsonValue& root,const char* declaration) {
    const auto* list=root.Find(declaration);
    if(!list||list->type!=JsonValue::Type::Array)return false;
    return std::any_of(list->array.begin(),list->array.end(),[](const auto& member){
        std::string_view name;return AsString(&member,name)&&name=="KHR_texture_transform";
    });
}
bool FiniteJsonNumber(const JsonValue* v,double& out) noexcept {
    if(!v||v->type!=JsonValue::Type::Number||!std::isfinite(v->number))return false;
    out=v->number;return true;
}
bool ReadUvPair(const JsonValue* v,std::array<double,2>& out) noexcept {
    return v&&v->type==JsonValue::Type::Array&&v->array.size()==2u&&
        FiniteJsonNumber(&v->array[0],out[0])&&FiniteJsonNumber(&v->array[1],out[1]);
}
GlbImportResult ReadTextureMapping(const JsonValue& root,const JsonValue& textureInfo,
                                   TextureUvMappingV1& output,std::string& error) {
    if(textureInfo.type!=JsonValue::Type::Object)
        return Fail(GlbImportError::unsupportedFeature,0,"Texture info must be an object",error);
    TextureUvMappingV1 mapping{};
    if(const auto* fallback=textureInfo.Find("texCoord")) {
        if(!AsUnsigned(fallback,mapping.fallbackSet)||mapping.fallbackSet>1u)
            return Fail(GlbImportError::unsupportedFeature,0,"Only TEXCOORD_0/1 are representable",error);
        mapping.set=mapping.fallbackSet;
    }
    if(const auto* extensions=textureInfo.Find("extensions")) {
        if(extensions->type!=JsonValue::Type::Object)
            return Fail(GlbImportError::malformedJson,0,"Texture extensions must be an object",error);
        for(const auto& [name,_]:extensions->object)
            if(name!="KHR_texture_transform")
                return Fail(GlbImportError::unsupportedFeature,0,"Unsupported textureInfo extension",error);
        if(const auto* transform=extensions->Find("KHR_texture_transform")) {
            if(!DeclaresTextureTransform(root,"extensionsUsed"))
                return Fail(GlbImportError::invalidReference,0,"KHR_texture_transform must be in extensionsUsed",error);
            mapping.extended=true;
            if(transform->type!=JsonValue::Type::Object)
                return Fail(GlbImportError::malformedJson,0,"KHR_texture_transform must be an object",error);
            for(const auto& [key,_]:transform->object)
                if(key!="offset"&&key!="scale"&&key!="rotation"&&key!="texCoord"&&key!="extras")
                    return Fail(GlbImportError::unsupportedFeature,0,"Unsupported texture transform field",error);
            if(const auto* offset=transform->Find("offset"))
                if(!ReadUvPair(offset,mapping.offset))
                    return Fail(GlbImportError::malformedJson,0,"Texture transform offset must be a finite pair",error);
            if(const auto* scale=transform->Find("scale"))
                if(!ReadUvPair(scale,mapping.scale))
                    return Fail(GlbImportError::malformedJson,0,"Texture transform scale must be a finite pair",error);
            if(const auto* rotation=transform->Find("rotation"))
                if(!FiniteJsonNumber(rotation,mapping.rotation))
                    return Fail(GlbImportError::malformedJson,0,"Texture transform rotation must be finite",error);
            if(const auto* texCoord=transform->Find("texCoord"))
                if(!AsUnsigned(texCoord,mapping.set)||mapping.set>1u)
                    return Fail(GlbImportError::unsupportedFeature,0,"Texture transform texCoord requires TEXCOORD_0/1",error);
        }
    }
    output=mapping;
    return {};
}
struct PrimitiveTextureMappingV1 {
    TextureUvMappingV1 sampling{};
    bool textured=false;
    std::array<bool,2> fallback{};
};
GlbImportResult ResolvePrimitiveTextureMapping(const JsonValue& root,const JsonValue& primitive,
    PrimitiveTextureMappingV1& output,std::string& error) {
    PrimitiveTextureMappingV1 resolved;
    if(const auto* value=primitive.Find("material")) {
        std::size_t materialIndex=0;
        const auto* materials=root.Find("materials");
        if(!AsIndex(value,materialIndex)||!materials||
           materials->type!=JsonValue::Type::Array||materialIndex>=materials->array.size()||
           materials->array[materialIndex].type!=JsonValue::Type::Object)
            return Fail(GlbImportError::invalidReference,0,"Primitive material reference invalid",error);
        const auto& material=materials->array[materialIndex];
        const auto* pbr=material.Find("pbrMetallicRoughness");
        const std::array<const JsonValue*,4> maps{
            pbr?pbr->Find("baseColorTexture"):nullptr,
            pbr?pbr->Find("metallicRoughnessTexture"):nullptr,
            material.Find("normalTexture"),material.Find("emissiveTexture")};
        for(const auto* map:maps) {
            if(!map)continue;
            TextureUvMappingV1 mapping;
            const auto parsed=ReadTextureMapping(root,*map,mapping,error);
            if(!parsed)return parsed;
            if(resolved.textured&&!resolved.sampling.SameSampling(mapping))
                return Fail(GlbImportError::unsupportedFeature,0,
                    "Material maps require different UV sets/transforms; engine stores one UV stream",error);
            resolved.sampling=mapping;
            resolved.textured=true;
            if(mapping.extended)resolved.fallback[mapping.fallbackSet]=true;
        }
    }
    output=resolved;return {};
}

struct DecodedEmbeddedTextureV1 {
    horizon::TextureAddressV1 wrapU=horizon::TextureAddressV1::Repeat;
    horizon::TextureAddressV1 wrapV=horizon::TextureAddressV1::Repeat;
    GlbEmbeddedImageV1 encoded;
    horizon::MaterialImageRgba8V1 image;
};


// glTF dependencies are local, relative and contained by the asset folder.
bool ReadGltfUri(const std::filesystem::path& directory,
    std::string_view uri,std::size_t limit,std::vector<std::uint8_t>& output,
    bool image) {
    if(uri.starts_with("data:")) {
        const auto comma=uri.find(',');
        if(comma==std::string_view::npos) return false;
        const auto type=uri.substr(0,comma);
        if(image ? (type!="data:image/png;base64" && type!="data:image/jpeg;base64") :
           (type!="data:application/octet-stream;base64" &&
            type!="data:application/gltf-buffer;base64")) return false;
        uri.remove_prefix(comma+1u);
        if(uri.empty() || (uri.size()&3u) || uri.size()/4u>(limit+2u)/3u)
            return false;
        auto digit=[](char c) {
            if(c>='A'&&c<='Z') return c-'A';
            if(c>='a'&&c<='z') return c-'a'+26;
            if(c>='0'&&c<='9') return c-'0'+52;
            if(c=='+') return 62;
            if(c=='/') return 63;
            return -1;
        };
        for(std::size_t i=0;i<uri.size();i+=4u) {
            const int a=digit(uri[i]),b=digit(uri[i+1]);
            const bool cPad=uri[i+2]=='=',dPad=uri[i+3]=='=';
            const int c=cPad?0:digit(uri[i+2]),d=dPad?0:digit(uri[i+3]);
            if(a<0||b<0||c<0||d<0||(cPad&&!dPad)||
               ((cPad||dPad)&&i+4u!=uri.size())||
               (cPad&&(b&15))||(dPad&&(c&3))) return false;
            const std::size_t count=cPad?1u:dPad?2u:3u;
            if(count>limit-output.size()) return false;
            output.push_back(static_cast<std::uint8_t>((a<<2)|(b>>4)));
            if(count>1u) output.push_back(static_cast<std::uint8_t>((b<<4)|(c>>2)));
            if(count>2u) output.push_back(static_cast<std::uint8_t>((c<<6)|d));
        }
        return true;
    }
    if(uri.empty() || uri.size()>4096u) return false;
    std::u8string name;
    auto hex=[](char c) {
        if(c>='0'&&c<='9') return c-'0';
        if(c>='a'&&c<='f') return c-'a'+10;
        if(c>='A'&&c<='F') return c-'A'+10;
        return -1;
    };
    for(std::size_t i=0;i<uri.size();++i) {
        unsigned char c=static_cast<unsigned char>(uri[i]);
        if(c=='%') {
            if(i+2u>=uri.size()) return false;
            const int hi=hex(uri[i+1]),lo=hex(uri[i+2]);
            if(hi<0||lo<0) return false;
            c=static_cast<unsigned char>((hi<<4)|lo);
            if(c=='/') return false;
            i+=2u;
        }
        if(c<32u||c==127u||c==':'||c=='\\'||c=='?'||c=='#'||c=='<'||
           c=='>'||c=='"'||c=='|'||c=='*') return false;
        name.push_back(static_cast<char8_t>(c));
    }
    const std::filesystem::path path{name};
    if(path.has_root_path()) return false;
    for(const auto& part:path)
        if(part.empty()||part==".."||part==".") return false;
    std::error_code ec;
    const auto full=std::filesystem::canonical(directory/path,ec);
    if(ec || !std::filesystem::is_regular_file(full,ec) || ec) return false;
    const auto inside=full.lexically_relative(directory);
    if(inside.empty() || inside.has_root_path() || *inside.begin()=="..") return false;
    std::ifstream input(full,std::ios::binary|std::ios::ate);
    const auto size=input.tellg();
    if(!input || size<=0 || static_cast<std::uint64_t>(size)>limit) return false;
    output.resize(static_cast<std::size_t>(size));
    input.seekg(0);
    return bool(input.read(reinterpret_cast<char*>(output.data()),
                           static_cast<std::streamsize>(output.size())));
}

GlbImportResult DecodeEmbeddedTextureV1(
    const JsonValue& root,
    const std::vector<BufferView>& views,
    const BufferBytes& bin,
    const std::filesystem::path& directory,
    const JsonValue& textureInfo,
    horizon::ColorEncodingV1 encoding,
    std::string_view label,
    DecodedEmbeddedTextureV1& output,
    std::string& error) {
    TextureUvMappingV1 mapping;
    const auto mappingResult=ReadTextureMapping(root,textureInfo,mapping,error);
    if(!mappingResult)return mappingResult;

    std::size_t textureIndex=0;
    if(!AsIndex(textureInfo.Find("index"),textureIndex))
        return Fail(GlbImportError::invalidReference,0,
            "ImportGlbMeshV1: material texture index invalid",error);
    const auto* textures=root.Find("textures");
    const auto* texture=ArrayIndex(textures,textureIndex);
    if(!texture || texture->type!=JsonValue::Type::Object)
        return Fail(GlbImportError::invalidReference,0,
            "ImportGlbMeshV1: texture reference invalid",error);
    if(texture->Find("extensions"))
        return Fail(GlbImportError::unsupportedFeature,0,
            "ImportGlbMeshV1: texture extensions are not supported",error);

    const JsonValue* sampler=nullptr;
    if(const auto* samplerIndexValue=texture->Find("sampler")) {
        std::size_t samplerIndex=0;
        const auto* samplers=root.Find("samplers");
        if(!AsIndex(samplerIndexValue,samplerIndex) ||
           !(sampler=ArrayIndex(samplers,samplerIndex)))
            return Fail(GlbImportError::invalidReference,0,
                "ImportGlbMeshV1: sampler reference invalid",error);
    }

    DecodedEmbeddedTextureV1 candidate;
    if(!ParseWrap(sampler,candidate.wrapU,candidate.wrapV))
        return Fail(GlbImportError::unsupportedFeature,0,
            "ImportGlbMeshV1: only Repeat/ClampToEdge sampler wrapping is supported",error);

    std::size_t imageIndex=0;
    if(!AsIndex(texture->Find("source"),imageIndex))
        return Fail(GlbImportError::invalidReference,0,
            "ImportGlbMeshV1: texture source missing",error);
    const auto* images=root.Find("images");
    const auto* image=ArrayIndex(images,imageIndex);
    if(!image || image->type!=JsonValue::Type::Object ||
       image->Find("extensions"))
        return Fail(GlbImportError::unsupportedFeature,0,
            "ImportGlbMeshV1: requires an unextended embedded image.bufferView",error);

    if(const auto* uriValue=image->Find("uri")) {
        std::string_view uri;
        std::string_view mime;
        if(directory.empty() || image->Find("bufferView") || !AsString(uriValue,uri) ||
           (image->Find("mimeType") && (!AsString(image->Find("mimeType"),mime) || (mime!="image/png" && mime!="image/jpeg"))) ||
           !ReadGltfUri(directory,uri,16u*1024u*1024u,candidate.encoded.bytes,true))
            return Fail(GlbImportError::invalidReference,0,
                "Invalid or unsupported glTF image URI (local or data PNG/JPEG required)",error);
        const auto detected=AssetImageMime(candidate.encoded.bytes);
        if(detected.empty()||(!mime.empty()&&detected!=mime)||
           (uri.starts_with("data:image/png;")&&detected!="image/png")||
           (uri.starts_with("data:image/jpeg;")&&detected!="image/jpeg"))
            return Fail(GlbImportError::invalidReference,0,"glTF image MIME does not match payload",error);
        candidate.encoded.mimeType.assign(detected);
    } else {
        std::size_t imageView=0;
        std::string_view mime;
        if(!AsIndex(image->Find("bufferView"),imageView) || imageView>=views.size() ||
           !AsString(image->Find("mimeType"),mime) ||
           (mime!="image/png" && mime!="image/jpeg"))
            return Fail(GlbImportError::invalidReference,0,
                "Invalid glTF embedded image view or MIME type",error);
        const auto& view=views[imageView];
        candidate.encoded.mimeType.assign(mime);
        const auto& bytes=bin[view.buffer];
        candidate.encoded.bytes.assign(
            bytes.begin()+static_cast<std::ptrdiff_t>(view.offset),
            bytes.begin()+static_cast<std::ptrdiff_t>(view.offset+view.length));
    }

    if(AssetImageMime(candidate.encoded.bytes)!=candidate.encoded.mimeType)
        return Fail(GlbImportError::invalidReference,0,"glTF image MIME does not match payload",error);
    DecodedImageRgba8V1 decoded{};
    std::string imageError;
    if(candidate.encoded.mimeType=="image/jpeg") {
        if(!DecodeJpegRgba8V1(candidate.encoded.bytes,decoded,imageError))
            return Fail(GlbImportError::malformedContainer,0,"glTF JPEG decode failed: "+imageError,error);
    } else {
    const auto decodedResult=DecodePngRgba8V1(
        candidate.encoded.bytes,decoded,imageError);
    if(!decodedResult) {
        error="ImportGlbMeshV1: embedded "+std::string(label)+
              " PNG decode failed: "+imageError;
        GlbImportResult failed{};
        failed.error=decodedResult.error==PngDecodeError::unsupported
            ? GlbImportError::unsupportedFeature
            : GlbImportError::malformedContainer;
        failed.byteOffset=decodedResult.byteOffset;
        return failed;
    }
    }
    candidate.image.width=decoded.width;
    candidate.image.height=decoded.height;
    candidate.image.encoding=encoding;
    candidate.image.rgba=std::move(decoded.rgba);
    output=std::move(candidate);
    return {};
}


// Column-major affine transform, glTF coordinates. Double precision avoids
// unnecessary rounding through deep hierarchies; final mesh storage is float.
using Affine=std::array<double,16>;
constexpr Affine kIdentity={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};

Affine Compose(const Affine& parent,const Affine& local) {
    Affine world{};
    for(std::size_t c=0;c<4;++c)
        for(std::size_t r=0;r<4;++r)
            for(std::size_t k=0;k<4;++k)
                world[c*4+r]+=parent[k*4+r]*local[c*4+k];
    return world;
}

bool MakeTrs(const std::array<float,3>& t,const std::array<float,4>& q,
             const std::array<float,3>& scale,Affine& out) {
    const double len=std::hypot(std::hypot(double(q[0]),double(q[1])),std::hypot(double(q[2]),double(q[3])));
    if(std::abs(len-1.0)>1.0e-3 || !std::isfinite(len)) return false;
    const double x=q[0]/len,y=q[1]/len,z=q[2]/len,w=q[3]/len;
    out={
        (1-2*(y*y+z*z))*scale[0], 2*(x*y+z*w)*scale[0], 2*(x*z-y*w)*scale[0], 0,
        2*(x*y-z*w)*scale[1], (1-2*(x*x+z*z))*scale[1], 2*(y*z+x*w)*scale[1], 0,
        2*(x*z+y*w)*scale[2], 2*(y*z-x*w)*scale[2], (1-2*(x*x+y*y))*scale[2], 0,
        t[0],t[1],t[2],1};
    return true;
}

bool ReadTransform(const JsonValue& node,Affine& out) {
    const auto* tr=node.Find("translation");
    const auto* rot=node.Find("rotation");
    const auto* sc=node.Find("scale");
    if(const auto* matrix=node.Find("matrix")) {
        std::array<float,16> values{};
        if(tr||rot||sc||!ReadFloatArray(matrix,16,values.data()) ||
           values[3]!=0 || values[7]!=0 || values[11]!=0 || values[15]!=1)
            return false;
        std::copy(values.begin(),values.end(),out.begin());
        return true;
    }
    std::array<float,3> t{},scale={1,1,1};
    std::array<float,4> q={0,0,0,1};
    if((tr&&!ReadFloatArray(tr,3,t.data())) || (rot&&!ReadFloatArray(rot,4,q.data())) ||
       (sc&&!ReadFloatArray(sc,3,scale.data()))) return false;
    return MakeTrs(t,q,scale,out);
}

bool BakeTransform(const Affine& world,MeshData& mesh) {
    if(world==kIdentity) return true;
    const std::array<double,3> a={world[0],world[1],world[2]},
        b={world[4],world[5],world[6]},c={world[8],world[9],world[10]};
    auto cross=[](const auto& x,const auto& y) {
        return std::array<double,3>{
            x[1]*y[2]-x[2]*y[1],x[2]*y[0]-x[0]*y[2],x[0]*y[1]-x[1]*y[0]};
    };
    const auto u=cross(b,c),v=cross(c,a),w=cross(a,b);
    const double det=a[0]*u[0]+a[1]*u[1]+a[2]*u[2];
    if(!std::isfinite(det)||det==0) return false;
    auto direction=[](auto& target,const auto& x,const auto& y,const auto& z,double sign) {
        std::array<double,3> result{};
        for(std::size_t i=0;i<3;++i)
            result[i]=x[i]*target[0]+y[i]*target[1]+z[i]*target[2];
        const double len=std::hypot(result[0],result[1],result[2]);
        if(!std::isfinite(len)||len==0) return false;
        for(std::size_t i=0;i<3;++i) target[i]=static_cast<float>(sign*(result[i]/len));
        return true;
    };
    for(auto& vertex:mesh.vertices) {
        std::array<float,3> result{};
        for(std::size_t i=0;i<3;++i) {
            const double p=a[i]*vertex.position[0]+b[i]*vertex.position[1]+
                c[i]*vertex.position[2]+world[12+i];
            if(!std::isfinite(p)||std::abs(p)>(std::numeric_limits<float>::max)())
                return false;
            result[i]=static_cast<float>(p);
        }
        std::copy(result.begin(),result.end(),vertex.position);
    }
    for(auto& normal:mesh.normals)
        if(!direction(normal,u,v,w,det<0?-1.0:1.0)) return false;
    for(auto& tangent:mesh.tangents) {
        if(!direction(tangent,a,b,c,1.0)) return false;
        if(det<0) tangent[3]=-tangent[3];
    }
    if(det<0)
        for(std::size_t i=0;i<mesh.indices.size();i+=3)
            std::swap(mesh.indices[i+1],mesh.indices[i+2]);
    return true;
}

GlbImportResult DecodePrimitive(const JsonValue& root,const JsonValue& primitive,
    const std::vector<BufferView>& views,const std::vector<Accessor>& accessors,
    const BufferBytes& bin,const std::filesystem::path& directory,
    bool allowNonIndexed,std::size_t vertexLimit,std::size_t indexLimit,
    MeshData& output,std::string& error,std::size_t skinJointCount=0,bool morphLane=false,
    std::shared_ptr<const horizon::MaterialAssetV1> cachedStaticMaterial={}) {
    if(const auto* modeValue=primitive.Find("mode")) {
        std::uint32_t mode=0;
        if(!AsUnsigned(modeValue,mode) || mode!=4u)
            return Fail(GlbImportError::unsupportedFeature,0,"ImportGlbMeshV1: only TRIANGLES primitives are supported",error);
    }
    const auto* attributes=primitive.Find("attributes");
    if(!attributes || attributes->type!=JsonValue::Type::Object)
        return Fail(GlbImportError::malformedJson,0,"ImportGlbMeshV1: primitive.attributes missing",error);
    if((!morphLane&&primitive.Find("targets")) || primitive.Find("extensions"))
        return Fail(GlbImportError::unsupportedFeature,0,"ImportGlbMeshV1: morph targets/primitive extensions are not supported",error);
    PrimitiveTextureMappingV1 textureMapping;
    const auto mappingResult=ResolvePrimitiveTextureMapping(root,primitive,textureMapping,error);
    if(!mappingResult)return mappingResult;
    const bool usesSecondary=textureMapping.textured&&
        (textureMapping.sampling.set==1u||textureMapping.fallback[1]);
    for(const auto& [semantic,_] : attributes->object) {
        if(semantic!="POSITION" && semantic!="NORMAL" &&
           semantic!="TANGENT" && semantic!="TEXCOORD_0" &&
           !(usesSecondary&&semantic=="TEXCOORD_1") &&
           semantic!="COLOR_0" && semantic!="_BLACK_AO" &&
           !(skinJointCount&&(semantic=="JOINTS_0"||semantic=="WEIGHTS_0"||
                              semantic=="JOINTS_1"||semantic=="WEIGHTS_1")))
            return Fail(GlbImportError::unsupportedFeature,0,
                "ImportGlbMeshV1: unsupported vertex attribute semantic",error);
    }

    std::size_t positionAccessor=0,indexAccessor=0;
    const auto* indexValue=primitive.Find("indices");
    if(!AsIndex(attributes->Find("POSITION"),positionAccessor) ||
       positionAccessor>=accessors.size() ||
       (indexValue && (!AsIndex(indexValue,indexAccessor) || indexAccessor>=accessors.size())) ||
       (!indexValue && !allowNonIndexed))
        return Fail(GlbImportError::invalidReference,0,"ImportGlbMeshV1: POSITION/indices accessor invalid",error);
    if(accessors[positionAccessor].count>vertexLimit ||
       (indexValue ? accessors[indexAccessor].count : accessors[positionAccessor].count)>indexLimit)
        return Fail(GlbImportError::unsupportedFeature,0,"glTF static scene geometry budget exceeded",error);

    const bool quantization=HasMeshQuantization(root);
    std::vector<std::array<float,4>> positions,normals,tangents,uvs;
    if(!ReadMeshAttribute(accessors[positionAccessor],views,bin,"VEC3",positions,
                          QuantizedAttribute::Position,quantization) ||
       positions.size()>(std::numeric_limits<std::uint32_t>::max)())
        return Fail(GlbImportError::inconsistentAttributes,0,"ImportGlbMeshV1: POSITION must use a supported finite VEC3 accessor",error);
    if(const auto* normalValue=attributes->Find("NORMAL")) {
        std::size_t normalAccessor=0;
        if(!AsIndex(normalValue,normalAccessor) || normalAccessor>=accessors.size() ||
           !ReadMeshAttribute(accessors[normalAccessor],views,bin,"VEC3",normals,
                              QuantizedAttribute::Normal,quantization) ||
           normals.size()!=positions.size())
            return Fail(GlbImportError::inconsistentAttributes,0,"ImportGlbMeshV1: NORMAL must be vertex-aligned supported VEC3",error);
        if(accessors[normalAccessor].componentType!=5126) for(auto& normal:normals) {
            const float length=std::hypot(normal[0],normal[1],normal[2]);
            if(!std::isfinite(length)||length<=0.f)
                return Fail(GlbImportError::inconsistentAttributes,0,"Quantized normal has no direction",error);
            // Deformation combines raw decoded base plus morph deltas before
            // normalizing. Static meshes have no later morph/skin step.
            if(!skinJointCount&&!primitive.Find("targets"))
                for(std::size_t c=0;c<3;++c) normal[c]/=length;
        }
    }
    if(const auto* tangentValue=attributes->Find("TANGENT")) {
        std::size_t tangentAccessor=0;
        if(!AsIndex(tangentValue,tangentAccessor) ||
           tangentAccessor>=accessors.size() ||
           !ReadMeshAttribute(accessors[tangentAccessor],views,bin,
                              "VEC4",tangents,QuantizedAttribute::Tangent,quantization) ||
           tangents.size()!=positions.size())
            return Fail(GlbImportError::inconsistentAttributes,0,
                "ImportGlbMeshV1: TANGENT must be vertex-aligned supported VEC4",
                error);
        const bool quantized=accessors[tangentAccessor].componentType!=5126;
        for(auto& tangent:tangents) {
            const float length=std::hypot(tangent[0],tangent[1],tangent[2]);
            if(!std::isfinite(length)||length<=0.f||
               (!quantized&&std::abs(length-1.0f)>1.0e-4f) ||
               (tangent[3]!=1.0f && tangent[3]!=-1.0f))
                return Fail(GlbImportError::inconsistentAttributes,0,
                    "ImportGlbMeshV1: invalid TANGENT direction or handedness",
                    error);
            if(quantized&&!skinJointCount&&!primitive.Find("targets"))
                for(std::size_t c=0;c<3;++c) tangent[c]/=length;
        }
    }
    // Bake the one effective UV chart. If an exporter includes a distinct
    // core fallback chart, validate it as well; only the selected chart is
    // retained in the runtime UV stream, by design.
    const std::uint32_t activeSet=textureMapping.textured?textureMapping.sampling.set:0u;
    const auto* activeUv=attributes->Find(activeSet==0u?"TEXCOORD_0":"TEXCOORD_1");
    const auto* fallbackUv=attributes->Find(activeSet==0u?"TEXCOORD_1":"TEXCOORD_0");
    const auto readUv=[&](const JsonValue* value,std::vector<std::array<float,4>>& result) {
        std::size_t accessor=0;
        return AsIndex(value,accessor)&&accessor<accessors.size()&&
               accessors[accessor].count==positions.size()&&
               ReadMeshAttribute(accessors[accessor],views,bin,"VEC2",result,
                                 QuantizedAttribute::Texcoord,quantization);
    };
    if(activeUv&&!readUv(activeUv,uvs))
        return Fail(GlbImportError::inconsistentAttributes,0,
            "Effective texture coordinates must be vertex-aligned supported VEC2",error);
    if(textureMapping.textured&&!activeUv)
        return Fail(GlbImportError::inconsistentAttributes,0,"Selected UV chart is missing",error);
    if(fallbackUv) {
        if(!textureMapping.fallback[1u-activeSet]&&activeSet!=1u)
            return Fail(GlbImportError::unsupportedFeature,0,"Unmapped additional UV chart cannot be retained",error);
        std::vector<std::array<float,4>> checkedFallback;
        if(!readUv(fallbackUv,checkedFallback))
            return Fail(GlbImportError::inconsistentAttributes,0,"Invalid core fallback UV chart",error);
    } else if(textureMapping.fallback[1u-activeSet]&&
              !DeclaresTextureTransform(root,"extensionsRequired")) {
        return Fail(GlbImportError::invalidReference,0,"Optional texture transform lacks its core fallback UV chart",error);
    }
    if(textureMapping.textured) {
        const auto& map=textureMapping.sampling;
        const double cosine=std::cos(map.rotation),sine=std::sin(map.rotation);
        for(auto& uv:uvs) {
            const double x=double(uv[0])*map.scale[0],y=double(uv[1])*map.scale[1];
            const double u=map.offset[0]+cosine*x-sine*y;
            const double v=map.offset[1]+sine*x+cosine*y;
            constexpr double limit=(std::numeric_limits<float>::max)();
            if(!std::isfinite(u)||!std::isfinite(v)||std::abs(u)>limit||std::abs(v)>limit)
                return Fail(GlbImportError::inconsistentAttributes,0,"Texture transform exceeds finite UV range",error);
            uv[0]=static_cast<float>(u);uv[1]=static_cast<float>(v);
        }
    }

    std::vector<std::array<float,4>> colors;
    if(const auto* value=attributes->Find("COLOR_0")) {
        if(attributes->Find("_BLACK_AO"))
            return Fail(GlbImportError::unsupportedFeature,0,
                        "COLOR_0 and _BLACK_AO share the same engine vertex stream",error);
        std::size_t index=0;
        if(!AsIndex(value,index)||index>=accessors.size())
            return Fail(GlbImportError::invalidReference,0,"COLOR_0 accessor invalid",error);
        const auto& color=accessors[index];
        if((color.type!="VEC3"&&color.type!="VEC4")||color.count!=positions.size()||
           !ReadFloatAccessor(color,views,bin,color.type,colors,true))
            return Fail(GlbImportError::inconsistentAttributes,0,
                        "COLOR_0 requires a vertex-aligned FLOAT or normalized unsigned VEC3/VEC4",error);
        for(const auto& rgba:colors) {
            for(std::size_t c=0;c<3u;++c)
                if(rgba[c]<0.f || rgba[c]>1.f)
                    return Fail(GlbImportError::inconsistentAttributes,0,
                                "COLOR_0 RGB values must be in [0,1]",error);
            if(color.type=="VEC4" && rgba[3]!=1.f)
                return Fail(GlbImportError::unsupportedFeature,0,
                            "Nonopaque COLOR_0 alpha is not representable in MeshVertex",error);
        }
    }

    std::vector<std::array<float,4>> bakedAo;
    if(const auto* value=attributes->Find("_BLACK_AO")){
        std::size_t index=0;
        if(!AsIndex(value,index)||index>=accessors.size()||
           !ReadFloatAccessor(accessors[index],views,bin,"VEC3",bakedAo)||bakedAo.size()!=positions.size())
            return Fail(GlbImportError::inconsistentAttributes,0,"_BLACK_AO must be vertex-aligned FLOAT VEC3",error);
        for(const auto& a:bakedAo)
            if(a[0]<0||a[0]>1||a[1]!=a[0]||a[2]!=a[0])
                return Fail(GlbImportError::inconsistentAttributes,0,"_BLACK_AO must be grayscale in [0,1]",error);
    }
    MeshData candidate;
    if(const auto* extras=primitive.Find("extras")) {
        if(const auto* policy=extras->Find("blackJointInverseTransposeNormals")) {
            if(!skinJointCount||normals.empty()||!AsBool(policy,candidate.jointInverseTransposeNormals)||
               !candidate.jointInverseTransposeNormals)
                return Fail(GlbImportError::invalidReference,0,"Invalid Black Engine skin normal policy",error);
        }
        if(const auto* policy=extras->Find("blackDualQuaternionSkinning")) {
            if(!skinJointCount||candidate.jointInverseTransposeNormals||!AsBool(policy,candidate.dualQuaternionSkinning)||
               !candidate.dualQuaternionSkinning)
                return Fail(GlbImportError::invalidReference,0,"Invalid Black Engine DQS policy",error);
        }
    }
    if(skinJointCount) {
        const auto* joints1=attributes->Find("JOINTS_1");
        const auto* weights1=attributes->Find("WEIGHTS_1");
        const bool extra=joints1||weights1;
        if(bool(joints1)!=bool(weights1))
            return Fail(GlbImportError::invalidReference,0,"Missing secondary skin pair",error);
        bool normalized=true;
        const auto readPair=[&](const JsonValue* joints,const JsonValue* weights,
                                std::vector<MeshJointIndices>& outJoints,
                                std::vector<MeshJointWeights>& outWeights) {
            std::size_t j=0,w=0;
            if(!AsIndex(joints,j)||j>=accessors.size()||
               !AsIndex(weights,w)||w>=accessors.size()) return false;
            const auto& ja=accessors[j];
            const auto& wa=accessors[w];
            AccessorSource source;
            if(ja.type!="VEC4"||ja.normalized||(ja.componentType!=5121&&ja.componentType!=5123)||
               ja.count!=positions.size()||wa.count!=positions.size()||
               !MakeAccessorSource(ja,views,bin,source)||!ReadFloatAccessor(wa,views,bin,"VEC4",outWeights,true))
                return false;
            normalized=normalized&&wa.normalized;
            outJoints.resize(positions.size());
            const auto size=ComponentSize(ja.componentType);
            for(std::size_t i=0;i<positions.size();++i) {
                const auto* ptr=source.Next(i);
                for(std::size_t k=0;k<4;++k) {
                    const auto joint=ReadUnsigned(ptr?ptr+k*size:nullptr,size);
                    if(joint>=skinJointCount||outWeights[i][k]<0||outWeights[i][k]>1) return false;
                    outJoints[i][k]=static_cast<std::uint16_t>(joint);
                }
            }
            return true;
        };
        if(!readPair(attributes->Find("JOINTS_0"),attributes->Find("WEIGHTS_0"),
                     candidate.jointIndices,candidate.jointWeights)||
           (extra&&!readPair(joints1,weights1,candidate.jointIndices1,candidate.jointWeights1)))
            return Fail(GlbImportError::inconsistentAttributes,0,"Invalid skin vertex-aligned JOINTS/WEIGHTS",error);
        for(std::size_t i=0;i<positions.size();++i) {
            std::array<std::uint16_t,8> used{};
            std::size_t count=0;
            double sum=0;
            const auto validate=[&](const MeshJointIndices& joints,const MeshJointWeights& weights) {
                for(std::size_t k=0;k<4;++k) {
                    if(weights[k]>0) {
                        if(std::find(used.begin(),used.begin()+count,joints[k])!=used.begin()+count) return false;
                        used[count++]=joints[k];
                    }
                    sum+=weights[k];
                }
                return true;
            };
            if(!validate(candidate.jointIndices[i],candidate.jointWeights[i])||
               (extra&&!validate(candidate.jointIndices1[i],candidate.jointWeights1[i])))
                return Fail(GlbImportError::inconsistentAttributes,0,"Duplicate nonzero skin influence",error);
            const double tolerance=normalized?1e-6:1e-3;
            if(std::abs(sum-1)>tolerance)
                return Fail(GlbImportError::inconsistentAttributes,0,"Skin weights do not sum to one across all sets",error);
            for(auto& weight:candidate.jointWeights[i]) weight=static_cast<float>(weight/sum);
            if(extra) for(auto& weight:candidate.jointWeights1[i]) weight=static_cast<float>(weight/sum);
        }
    }
    candidate.vertices.resize(positions.size());
    for(std::size_t i=0;i<positions.size();++i) {
        for(int c=0;c<3;++c) candidate.vertices[i].position[c]=positions[i][c];
        candidate.vertices[i].color[0]=1.0f;
        candidate.vertices[i].color[1]=1.0f;
        candidate.vertices[i].color[2]=1.0f;
        if(!bakedAo.empty())
            for(unsigned c=0;c<3;++c) candidate.vertices[i].color[c]=bakedAo[i][c];
        if(!colors.empty())
            for(unsigned c=0;c<3;++c) candidate.vertices[i].color[c]=colors[i][c];
    }
    if(!normals.empty()) {
        candidate.normals.resize(normals.size());
        for(std::size_t i=0;i<normals.size();++i)
            candidate.normals[i]={normals[i][0],normals[i][1],normals[i][2]};
    }
    if(!tangents.empty()) {
        candidate.tangents.resize(tangents.size());
        for(std::size_t i=0;i<tangents.size();++i)
            candidate.tangents[i]={
                tangents[i][0],tangents[i][1],tangents[i][2],tangents[i][3]};
    }
    if(!uvs.empty()) {
        candidate.texcoords0.resize(uvs.size());
        for(std::size_t i=0;i<uvs.size();++i)
            candidate.texcoords0[i]={uvs[i][0],uvs[i][1]};
    }
    if(indexValue) {
        if(!ReadIndexAccessor(accessors[indexAccessor],views,bin,positions.size(),candidate.indices) ||
           candidate.indices.size()%3u)
            return Fail(GlbImportError::inconsistentAttributes,0,"ImportGlbMeshV1: indexed triangle list is invalid",error);
    } else {
        if(positions.empty() || positions.size()%3u)
            return Fail(GlbImportError::inconsistentAttributes,0,"glTF non-indexed triangle list is invalid",error);
        candidate.indices.resize(positions.size());
        for(std::size_t i=0;i<positions.size();++i)
            candidate.indices[i]=static_cast<std::uint32_t>(i);
    }

    // Static scene instances of the exact same source primitive can reuse
    // immutable material data. Geometry and UV validation above still runs
    // for every instance, as does the caller's logical texture-byte budget.
    const auto publish=[&](const std::shared_ptr<const horizon::MaterialAssetV1>& asset,
                           GlbImportResult result) {
        candidate.material=asset;
        candidate.pbrMetallic=asset->metallicFactor;
        candidate.pbrRoughness=(std::max)(asset->roughnessFactor,0.045f);
        if(!ValidateMeshAttributeStreams(candidate))
            return Fail(GlbImportError::inconsistentAttributes,0,
                        "ImportGlbMeshV1: imported MeshData failed validation",error);
        output=std::move(candidate);
        error.clear();
        return result;
    };
    if(cachedStaticMaterial) {
        // Only the static-parts caller supplies this after a successful decode
        // of this exact primitive; its return type does not expose encoded images.
        if(primitive.Find("material"))
            candidate.triangleMaterialIds.assign(candidate.indices.size()/3u,0u);
        return publish(cachedStaticMaterial,{});
    }

    GlbImportResult success;
    auto material=std::make_shared<horizon::MaterialAssetV1>();
    material->bakedVertexOcclusionV1=!bakedAo.empty();
    material->baseColorFactor={1,1,1,1};
    material->metallicFactor=1.0f;
    material->roughnessFactor=1.0f;
    material->wrapU=horizon::TextureAddressV1::Repeat;
    material->wrapV=horizon::TextureAddressV1::Repeat;

    if(const auto* materialValue=primitive.Find("material")) {
        std::size_t materialIndex=0;
        const auto* materials=root.Find("materials");
        if(!AsIndex(materialValue,materialIndex) ||
           !materials || materials->type!=JsonValue::Type::Array ||
           materialIndex>=materials->array.size() ||
           materials->array[materialIndex].type!=JsonValue::Type::Object)
            return Fail(GlbImportError::invalidReference,0,"ImportGlbMeshV1: material reference invalid",error);
        const auto& sourceMaterial=materials->array[materialIndex];
        if(sourceMaterial.Find("extensions"))
            return Fail(GlbImportError::unsupportedFeature,0,"ImportGlbMeshV1: material extensions are not supported",error);
        if(HasUnsupportedMaterialFeatures(sourceMaterial))
            return Fail(GlbImportError::unsupportedFeature,0,
                "ImportGlbMeshV1: material uses unsupported AO/occlusion feature",
                error);

        if(const auto* alphaMode=sourceMaterial.Find("alphaMode")) {
            std::string_view mode;
            if(!AsString(alphaMode,mode))
                return Fail(GlbImportError::malformedJson,0,
                    "ImportGlbMeshV1: alphaMode must be a string",error);
            if(mode=="OPAQUE")
                material->alphaMode=horizon::AlphaModeV1::Opaque;
            else if(mode=="MASK")
                material->alphaMode=horizon::AlphaModeV1::Mask;
            else if(mode=="BLEND")
                material->alphaMode=horizon::AlphaModeV1::Blend;
            else
                return Fail(GlbImportError::malformedJson,0,
                    "ImportGlbMeshV1: invalid core glTF alphaMode",error);
        }
        if(const auto* alphaCutoff=sourceMaterial.Find("alphaCutoff"))
            if(!AsFloat(alphaCutoff,material->alphaCutoff))
                return Fail(GlbImportError::malformedJson,0,
                    "ImportGlbMeshV1: alphaCutoff must be finite",error);
        if(const auto* doubleSided=sourceMaterial.Find("doubleSided"))
            if(!AsBool(doubleSided,material->doubleSided))
                return Fail(GlbImportError::malformedJson,0,
                    "ImportGlbMeshV1: doubleSided must be boolean",error);

        if(const auto* pbr=sourceMaterial.Find("pbrMetallicRoughness")) {
            if(pbr->type!=JsonValue::Type::Object)
                return Fail(GlbImportError::malformedJson,0,"ImportGlbMeshV1: pbrMetallicRoughness must be an object",error);
            if(const auto* factor=pbr->Find("baseColorFactor")) {
                if(!ReadFloatArray(factor,4,material->baseColorFactor.data()))
                    return Fail(GlbImportError::malformedJson,0,"ImportGlbMeshV1: invalid baseColorFactor",error);
            }
            if(const auto* factor=pbr->Find("metallicFactor"))
                if(!AsFloat(factor,material->metallicFactor))
                    return Fail(GlbImportError::malformedJson,0,"ImportGlbMeshV1: invalid metallicFactor",error);
            if(const auto* factor=pbr->Find("roughnessFactor"))
                if(!AsFloat(factor,material->roughnessFactor))
                    return Fail(GlbImportError::malformedJson,0,"ImportGlbMeshV1: invalid roughnessFactor",error);
            if(const auto* baseTexture=pbr->Find("baseColorTexture")) {
                if(candidate.texcoords0.empty())
                    return Fail(GlbImportError::inconsistentAttributes,0,
                        "ImportGlbMeshV1: textured material requires TEXCOORD_0",error);
                DecodedEmbeddedTextureV1 decodedTexture;
                const auto decodedResult=DecodeEmbeddedTextureV1(
                    root,views,bin,directory,*baseTexture,horizon::ColorEncodingV1::SRGB,
                    "base-color",decodedTexture,error);
                if(!decodedResult) return decodedResult;
                material->wrapU=decodedTexture.wrapU;
                material->wrapV=decodedTexture.wrapV;
                material->baseColor=std::move(decodedTexture.image);
                success.baseColorImage=std::move(decodedTexture.encoded);
            }
            if(const auto* mrTexture=pbr->Find("metallicRoughnessTexture")) {
                if(candidate.texcoords0.empty())
                    return Fail(GlbImportError::inconsistentAttributes,0,
                        "ImportGlbMeshV1: textured material requires TEXCOORD_0",error);
                DecodedEmbeddedTextureV1 decodedTexture;
                const auto decodedResult=DecodeEmbeddedTextureV1(
                    root,views,bin,directory,*mrTexture,horizon::ColorEncodingV1::Linear,
                    "metallic-roughness",decodedTexture,error);
                if(!decodedResult) return decodedResult;
                material->metallicRoughnessWrapU=decodedTexture.wrapU;
                material->metallicRoughnessWrapV=decodedTexture.wrapV;
                material->metallicRoughness=std::move(decodedTexture.image);
                success.metallicRoughnessImage=std::move(decodedTexture.encoded);
            }
        }
        if(const auto* normalTexture=sourceMaterial.Find("normalTexture")) {
            if(candidate.normals.empty() || candidate.tangents.empty() ||
               candidate.texcoords0.empty())
                return Fail(GlbImportError::unsupportedFeature,0,
                    "ImportGlbMeshV1: normalTexture currently requires authored NORMAL, TANGENT and TEXCOORD_0",
                    error);
            if(const auto* scale=normalTexture->Find("scale"))
                if(!AsFloat(scale,material->normalScale))
                    return Fail(GlbImportError::malformedJson,0,
                        "ImportGlbMeshV1: normalTexture.scale must be finite",
                        error);
            DecodedEmbeddedTextureV1 decodedTexture;
            const auto decodedResult=DecodeEmbeddedTextureV1(
                root,views,bin,directory,*normalTexture,horizon::ColorEncodingV1::Linear,
                "normal",decodedTexture,error);
            if(!decodedResult) return decodedResult;
            material->normalWrapU=decodedTexture.wrapU;
            material->normalWrapV=decodedTexture.wrapV;
            material->normalMap=std::move(decodedTexture.image);
            success.normalImage=std::move(decodedTexture.encoded);
        }
        if(const auto* emissiveFactor=sourceMaterial.Find("emissiveFactor")) {
            if(!ReadFloatArray(
                   emissiveFactor,3,material->emissiveFactor.data()))
                return Fail(GlbImportError::malformedJson,0,
                    "ImportGlbMeshV1: invalid emissiveFactor",error);
        }
        if(const auto* emissiveTexture=sourceMaterial.Find("emissiveTexture")) {
            if(candidate.texcoords0.empty())
                return Fail(GlbImportError::inconsistentAttributes,0,
                    "ImportGlbMeshV1: emissiveTexture requires TEXCOORD_0",
                    error);
            DecodedEmbeddedTextureV1 decodedTexture;
            const auto decodedResult=DecodeEmbeddedTextureV1(
                root,views,bin,directory,*emissiveTexture,
                horizon::ColorEncodingV1::SRGB,
                "emissive",decodedTexture,error);
            if(!decodedResult) return decodedResult;
            material->emissiveWrapU=decodedTexture.wrapU;
            material->emissiveWrapV=decodedTexture.wrapV;
            material->emissive=std::move(decodedTexture.image);
            success.emissiveImage=std::move(decodedTexture.encoded);
        }
        candidate.triangleMaterialIds.assign(candidate.indices.size()/3u,0u);
    }

    if(!horizon::ValidateMaterialAssetV1(*material))
        return Fail(GlbImportError::malformedJson,0,"ImportGlbMeshV1: authored PBR factors are outside glTF ranges",error);
    return publish(material,std::move(success));
}

GlbImportResult DecodeStaticScene(const JsonValue& root,const JsonValue& meshes,
    const std::vector<BufferView>& views,const std::vector<Accessor>& accessors,
    const BufferBytes& bin,const std::filesystem::path& directory,
    std::vector<ImportedStaticPart>& output,std::string& error) {
    constexpr std::size_t kMaxNodes=8192u,kMaxParts=4096u;
    std::size_t verticesLeft=2'000'000u,indicesLeft=6'000'000u,
        textureBytesLeft=128u*1024u*1024u;
    if(const auto* animations=root.Find("animations");
       animations && (animations->type!=JsonValue::Type::Array||!animations->array.empty()))
        return Fail(GlbImportError::unsupportedFeature,0,
                    "Static glTF import does not support animations",error);
    std::vector<ImportedStaticPart> candidate;
    // Local to this import; at most one entry per decoded source primitive,
    // bounded by kMaxParts. No cross-file or mutable material cache.
    std::unordered_map<const JsonValue*,std::shared_ptr<const horizon::MaterialAssetV1>> materialsByPrimitive;
    auto addMesh=[&](std::size_t meshIndex,const Affine& world,std::string prefix) {
        const auto fail=[&](GlbImportError code,const char* message) {
            return Fail(code,0,message,error);
        };
        const auto& mesh=meshes.array[meshIndex];
        const auto* primitives=mesh.Find("primitives");
        if(mesh.type!=JsonValue::Type::Object || !primitives ||
           primitives->type!=JsonValue::Type::Array || primitives->array.empty())
            return fail(GlbImportError::invalidReference,"glTF mesh has no valid primitives");
        if(primitives->array.size()>kMaxParts-candidate.size())
            return fail(GlbImportError::unsupportedFeature,"glTF static scene part budget exceeded");
        if(prefix.empty()) {
            std::string_view name;
            prefix="mesh_"+std::to_string(meshIndex);
            if(AsString(mesh.Find("name"),name)&&!name.empty())
                prefix+=":"+std::string(name.substr(0,128u));
        }
        for(std::size_t i=0;i<primitives->array.size();++i) {
            const auto& primitive=primitives->array[i];
            if(primitive.type!=JsonValue::Type::Object)
                return fail(GlbImportError::invalidReference,"Invalid glTF primitive");
            ImportedStaticPart part;
            part.name=prefix+"/prim_"+std::to_string(i);
            const auto cached=materialsByPrimitive.find(&primitive);
            const auto decoded=DecodePrimitive(root,primitive,views,accessors,bin,directory,
                true,verticesLeft,indicesLeft,part.mesh,error,0,false,
                cached==materialsByPrimitive.end()?nullptr:cached->second);
            if(!decoded) return decoded;
            if(part.mesh.material) {
                const auto& m=*part.mesh.material;
                const auto bytes=m.baseColor.rgba.size()+m.metallicRoughness.rgba.size()+
                    m.normalMap.rgba.size()+m.emissive.rgba.size();
                if(bytes>textureBytesLeft)
                    return fail(GlbImportError::unsupportedFeature,"glTF static scene texture budget exceeded");
                textureBytesLeft-=bytes;
            }
            if(!BakeTransform(world,part.mesh))
                return fail(GlbImportError::inconsistentAttributes,"Singular or unrepresentable glTF world transform");
            verticesLeft-=part.mesh.vertices.size();
            indicesLeft-=part.mesh.indices.size();
            materialsByPrimitive.try_emplace(&primitive,part.mesh.material);
            candidate.push_back(std::move(part));
        }
        return GlbImportResult{};
    };
    const auto failGraph=[&]() {
        return Fail(GlbImportError::invalidReference,0,"Invalid glTF scene/node graph",error);
    };
    const auto* nodeValues=root.Find("nodes");
    const auto* scenes=root.Find("scenes");
    if(!nodeValues && !scenes && !root.Find("scene")) {
        for(std::size_t i=0;i<meshes.array.size();++i) {
            const auto added=addMesh(i,kIdentity,{});
            if(!added) return added;
        }
    } else {
        struct Node {
            Affine local=kIdentity;
            std::vector<std::size_t> children;
            const JsonValue* source=nullptr;
        };
        if(!nodeValues||nodeValues->type!=JsonValue::Type::Array||
           nodeValues->array.empty()||nodeValues->array.size()>kMaxNodes)
            return failGraph();
        std::vector<Node> nodes(nodeValues->array.size());
        std::vector<bool> hasParent(nodes.size(),false);
        for(std::size_t i=0;i<nodes.size();++i) {
            auto& node=nodes[i];
            node.source=&nodeValues->array[i];
            if(node.source->type!=JsonValue::Type::Object) return failGraph();
            if(const auto* children=node.source->Find("children")) {
                if(children->type!=JsonValue::Type::Array||children->array.size()>nodes.size())
                    return failGraph();
                for(const auto& childValue:children->array) {
                    std::size_t child=0;
                    if(!AsIndex(&childValue,child)||child>=nodes.size()||hasParent[child])
                        return failGraph();
                    hasParent[child]=true;
                    node.children.push_back(child);
                }
            }
        }
        std::vector<std::size_t> roots;
        for(std::size_t i=0;i<nodes.size();++i)
            if(!hasParent[i]) roots.push_back(i);
        // Verify the whole hierarchy is acyclic before composing transforms.
        auto ordered=roots;
        for(std::size_t i=0;i<ordered.size();++i)
            for(const auto child:nodes[ordered[i]].children) ordered.push_back(child);
        if(ordered.size()!=nodes.size()) return failGraph();
        if(scenes) {
            if(scenes->type!=JsonValue::Type::Array||scenes->array.empty()) return failGraph();
            std::size_t selected=0;
            if(const auto* scene=root.Find("scene");scene&&!AsIndex(scene,selected))
                return failGraph();
            if(selected>=scenes->array.size()||scenes->array[selected].type!=JsonValue::Type::Object)
                return failGraph();
            const auto* sceneRoots=scenes->array[selected].Find("nodes");
            if(!sceneRoots||sceneRoots->type!=JsonValue::Type::Array||
               sceneRoots->array.size()>nodes.size()) return failGraph();
            roots.clear();
            std::vector<bool> selectedRoots(nodes.size(),false);
            for(const auto& value:sceneRoots->array) {
                std::size_t index=0;
                if(!AsIndex(&value,index)||index>=nodes.size()||hasParent[index]||selectedRoots[index])
                    return failGraph();
                roots.push_back(index);
                selectedRoots[index]=true;
            }
        } else if(root.Find("scene")) return failGraph();

        std::vector<std::pair<std::size_t,Affine>> pending;
        for(auto it=roots.rbegin();it!=roots.rend();++it) pending.emplace_back(*it,kIdentity);
        while(!pending.empty()) {
            auto [index,parent]=pending.back();
            pending.pop_back();
            auto& node=nodes[index];
            if(node.source->Find("skin")||node.source->Find("weights")||node.source->Find("extensions"))
                return Fail(GlbImportError::unsupportedFeature,0,"Static glTF import cannot use skin, weights, or node extensions",error);
            if(!ReadTransform(*node.source,node.local)) return failGraph();
            const auto world=Compose(parent,node.local);
            if(!std::all_of(world.begin(),world.end(),[](double x){return std::isfinite(x);}))
                return failGraph();
            if(const auto* meshValue=node.source->Find("mesh")) {
                std::size_t meshIndex=0;
                if(!AsIndex(meshValue,meshIndex)||meshIndex>=meshes.array.size()) return failGraph();
                std::string prefix="node_"+std::to_string(index);
                std::string_view name;
                if(AsString(node.source->Find("name"),name)&&!name.empty())
                    prefix+=":"+std::string(name.substr(0,128u));
                const auto added=addMesh(meshIndex,world,std::move(prefix));
                if(!added) return added;
            }
            for(auto it=node.children.rbegin();it!=node.children.rend();++it)
                pending.emplace_back(*it,world);
        }
    }
    if(candidate.empty())
        return Fail(GlbImportError::invalidReference,0,"glTF scene contains no static mesh parts",error);
    output=std::move(candidate);
    error.clear();
    return {};
}

// Pose-only lane deliberately shares the static importer's parser and resource
// confinement. It never uses the static-bake path to discard animation.
enum class MotionPath { Translation, Rotation, Scale, Weights };
enum class MotionInterpolation { Linear, Step, Cubic, UsdHalfScale };
using MotionValue=std::array<float,4>;
struct MotionTrs {
    std::array<float,3> translation{},scale{1,1,1};
    MotionValue rotation{0,0,0,1};
    bool matrix=false;
    Affine fixed=kIdentity;
};
struct MotionTrack {
    std::size_t node=0;
    MotionPath path=MotionPath::Translation;
    MotionInterpolation interpolation=MotionInterpolation::Linear;
    std::vector<MotionValue> times,values;
    std::size_t weightCount=0; // output SCALAR count per key (or cubic key element)

};
struct MotionData {
    std::vector<ImportedMotionNodeV1> rest;
    std::vector<ImportedMotionClipV1> clips;
    std::vector<std::vector<MotionTrack>> tracks;
    std::vector<MotionTrs> transforms;
    MorphWeightsV1 restMorph;
    std::vector<std::size_t> order;
};
constexpr std::size_t kMaxMorphTargets=64,kMaxMorphDeltaVectors=8'000'000;
constexpr std::size_t kMaxMotionNodes=8192,kMaxMotionClips=256,
    kMaxMotionChannels=24576,kMaxMotionKeys=2'000'000;

bool ConvertPoseMatrix(const Affine& matrix,math::Mat4& dest) {
    for(std::size_t i=0;i<matrix.size();++i) {
        if(!std::isfinite(matrix[i]) || std::abs(matrix[i])>std::numeric_limits<float>::max()) return false;
        dest.values[i]=static_cast<float>(matrix[i]);
    }
    return true;
}
bool BuildMotionPose(const MotionData& data,const std::vector<MotionTrs>& trs,
                     std::vector<ImportedMotionNodeV1>& result) {
    auto draft=data.rest;
    std::vector<Affine> world(trs.size());
    for(const auto i:data.order) {
        const auto& t=trs[i];
        Affine local=t.fixed;
        if(!t.matrix&&!MakeTrs(t.translation,t.rotation,t.scale,local)) return false;
        const auto parent=draft[i].parentIndex;
        world[i]=parent==UINT32_MAX?local:Compose(world[parent],local);
        if(!ConvertPoseMatrix(local,draft[i].local)||!ConvertPoseMatrix(world[i],draft[i].world)) return false;
        draft[i].geometryWorld=draft[i].world;
    }
    result=std::move(draft);
    return true;
}
bool ValidUnitQuaternion(const MotionValue& q) {
    const double n=std::hypot(std::hypot(double(q[0]),double(q[1])),std::hypot(double(q[2]),double(q[3])));
    return std::isfinite(n)&&std::abs(n-1.0)<=1e-3;
}
bool NormalizeMotionQuaternion(MotionValue& q) {
    const double n=std::hypot(std::hypot(double(q[0]),double(q[1])),std::hypot(double(q[2]),double(q[3])));
    if(!std::isfinite(n)||n<1e-12) return false;
    for(auto& x:q) x=static_cast<float>(x/n);
    return true;
}
// OpenUSD's GfVec3h linear interpolation rounds each weighted product and
// the final addition to binary16 (ties to even). This positive-scale-only
// path is explicitly selected by the USD bridge; ordinary glTF is unchanged.
float RoundPositiveHalf(float x) noexcept {
    if(!std::isfinite(x)||x<0.f||x>65504.f)return std::numeric_limits<float>::quiet_NaN();
    if(x==0.f)return 0.f;
    int exponent=0;
    std::frexp(x,&exponent);
    const double step=std::ldexp(1.0,(std::max)(-24,exponent-11));
    const double scaled=double(x)/step,lower=std::floor(scaled),fraction=scaled-lower;
    const auto odd=static_cast<unsigned>(lower)&1u;
    return static_cast<float>((lower+(fraction>.5||(fraction==.5&&odd)?1.:0.))*step);
}
bool ValidUsdHalfScale(const MotionValue& value) noexcept {
    for(unsigned i=0;i<3;++i)
        if(!(value[i]>=1.e-5f&&value[i]<=65504.f)||RoundPositiveHalf(value[i])!=value[i])return false;
    return true;
}
bool MotionSampleValue(const MotionTrack& track,double seconds,MotionValue& result) {
    const auto& times=track.times;
    const auto& values=track.values;
    const bool cubic=track.interpolation==MotionInterpolation::Cubic;
    const auto upper=std::upper_bound(times.begin(),times.end(),seconds,
        [](double time,const MotionValue& key){return time<key[0];});
    const auto right=static_cast<std::size_t>(upper-times.begin());
    const auto val=[&](std::size_t k)->const MotionValue& {return values[cubic?3*k+1:k];};
    if(right==0) result=val(0);
    else if(right==times.size()||track.interpolation==MotionInterpolation::Step) result=val(right-1);
    else {
        const auto left=right-1;
        const double dt=double(times[right][0])-times[left][0];
        const double u=(seconds-times[left][0])/dt;
        const auto& a=val(left);
        auto b=val(right);
        const bool rotation=track.path==MotionPath::Rotation;
        double wa=1-u,wb=u;
        if(!cubic&&rotation) {
            double dot=0;
            for(std::size_t k=0;k<4;++k) dot+=double(a[k])*b[k];
            if(dot<0) {dot=-dot; for(auto& x:b) x=-x;}
            dot=std::clamp(dot,0.0,1.0);
            if(dot<0.9995) {
                const double angle=std::acos(dot),denom=std::sin(angle);
                wa=std::sin((1-u)*angle)/denom; wb=std::sin(u*angle)/denom;
            }
        }
        for(std::size_t k=0;k<(rotation?4u:3u);++k) {
            double x=wa*a[k]+wb*b[k];
            if(track.interpolation==MotionInterpolation::UsdHalfScale) {
                const float leftProduct=RoundPositiveHalf(static_cast<float>(wa)*a[k]);
                const float rightProduct=RoundPositiveHalf(static_cast<float>(wb)*b[k]);
                x=RoundPositiveHalf(leftProduct+rightProduct);
            }
            if(cubic) {
                const double u2=u*u,u3=u2*u;
                x=(2*u3-3*u2+1)*a[k]+(u3-2*u2+u)*dt*values[3*left+2][k]
                  +(-2*u3+3*u2)*b[k]+(u3-u2)*dt*values[3*right][k];
            }
            if(!std::isfinite(x)||std::abs(x)>std::numeric_limits<float>::max()) return false;
            result[k]=static_cast<float>(x);
        }
    }
    return track.path!=MotionPath::Rotation||NormalizeMotionQuaternion(result);
}
// Count and validate common primitive target count, read mesh/node defaults.
bool DecodeMorphDefaults(const JsonValue& mesh,const JsonValue& node,
                         std::vector<float>& weights) {
    const auto* primitives=mesh.Find("primitives");
    if(mesh.type!=JsonValue::Type::Object||!primitives||
       primitives->type!=JsonValue::Type::Array||primitives->array.empty()) return false;
    std::size_t count=0;
    for(std::size_t i=0;i<primitives->array.size();++i) {
        const auto& primitive=primitives->array[i];
        const auto* targets=primitive.Find("targets");
        if(primitive.type!=JsonValue::Type::Object||
           (targets&&(targets->type!=JsonValue::Type::Array||targets->array.empty()||
                     targets->array.size()>kMaxMorphTargets))) return false;
        const auto n=targets?targets->array.size():0;
        if(i==0) count=n;
        else if(n!=count) return false;
    }
    weights.assign(count,0);
    for(const auto* values:{mesh.Find("weights"),node.Find("weights")})
        if(values&&(!count||!ReadFloatArray(values,count,weights.data()))) return false;
    return true;
}

GlbImportResult DecodeMotion(const JsonValue& root,const std::vector<BufferView>& views,
    const std::vector<Accessor>& accessors,const BufferBytes& bin,MotionData& data,std::string& error,bool skinLane=false) {
    const auto fail=[&](const char* m){return Fail(GlbImportError::invalidReference,0,m,error);};
    const auto unsupported=[&](const char* m){return Fail(GlbImportError::unsupportedFeature,0,m,error);};
    const auto* nodes=root.Find("nodes");
    const auto* animations=root.Find("animations");
    if(!nodes||nodes->type!=JsonValue::Type::Array||nodes->array.empty()||nodes->array.size()>kMaxMotionNodes||
       (!animations&&!skinLane)||(animations&&(animations->type!=JsonValue::Type::Array||animations->array.empty()||animations->array.size()>kMaxMotionClips)))
        return fail("glTF motion requires bounded nodes and animation tables");
    if(!skinLane&&root.Find("skins")) return unsupported("Use glTF skin lane for skinned assets");
    MotionData draft;
    const auto count=nodes->array.size();
    draft.rest.resize(count);
    draft.transforms.resize(count);
    draft.restMorph.resize(count);
    std::vector<std::vector<std::size_t>> children(count);
    for(std::size_t i=0;i<count;++i) {
        const auto& node=nodes->array[i];
        auto& dst=draft.rest[i];
        auto& tr=draft.transforms[i];
        dst.sourceId=static_cast<std::uint32_t>(i);
        if(node.type!=JsonValue::Type::Object) return fail("Invalid glTF motion node");
        if((!skinLane&&(node.Find("skin")||node.Find("weights")))||node.Find("extensions"))
            return unsupported("glTF motion node skin, weights, or extensions unsupported");
        if(const auto* name=node.Find("name")) {
            std::string_view n;
            if(!AsString(name,n)||n.size()>4096) return fail("Invalid glTF motion node name");
            dst.name=n;
        }
        if(!ReadTransform(node,tr.fixed)) return fail("Invalid glTF motion rest transform");
        tr.matrix=node.Find("matrix")!=nullptr;
        if(!tr.matrix) {
            if(const auto* v=node.Find("translation");v&&!ReadFloatArray(v,3,tr.translation.data())) return fail("Invalid translation");
            if(const auto* v=node.Find("rotation");v&&!ReadFloatArray(v,4,tr.rotation.data())) return fail("Invalid rotation");
            if(const auto* v=node.Find("scale");v&&!ReadFloatArray(v,3,tr.scale.data())) return fail("Invalid scale");
        }
        for(const auto key:{"mesh","camera"}) {
            if(const auto* field=node.Find(key)) {
                std::size_t index=0;
                const auto* table=root.Find(std::string_view(key)=="mesh"?"meshes":"cameras");
                if(!table||table->type!=JsonValue::Type::Array||!AsIndex(field,index)||index>=table->array.size())
                    return fail("Invalid glTF motion node mesh/camera reference");
                if(std::string_view(key)=="mesh") {
                    dst.mesh=true;
                    if(skinLane&&!DecodeMorphDefaults(table->array[index],node,draft.restMorph[i]))
                        return fail("Invalid or inconsistent glTF morph weights/target counts");
                } else dst.camera=true;
            }
        }
        if(skinLane&&node.Find("weights")&&!dst.mesh)
            return fail("Morph weights require a mesh node");
        if(const auto* c=node.Find("children")) {
            if(c->type!=JsonValue::Type::Array||c->array.empty()||c->array.size()>count) return fail("Invalid children array");
            for(const auto& child:c->array) {
                std::size_t j=0;
                if(!AsIndex(&child,j)||j>=count||j==i||draft.rest[j].parentIndex!=UINT32_MAX)
                    return fail("glTF motion node has invalid or multiple parents");
                draft.rest[j].parentIndex=static_cast<std::uint32_t>(i);
                children[i].push_back(j);
            }
        }
    }
    for(std::size_t i=0;i<count;++i)
        if(draft.rest[i].parentIndex==UINT32_MAX) draft.order.push_back(i);
    std::vector<std::size_t> depth(count,0);
    for(std::size_t cursor=0;cursor<draft.order.size();++cursor) {
        const auto i=draft.order[cursor];
        for(auto j:children[i]) {
            if((depth[j]=depth[i]+1)>128) return fail("glTF motion hierarchy depth exceeds 128");
            draft.order.push_back(j);
        }
    }
    if(draft.order.size()!=count) return fail("Cyclic glTF motion hierarchy");
    // All nodes are retained, irrespective of active scene; validate scene roots.
    if(const auto* scenes=root.Find("scenes")) {
        if(scenes->type!=JsonValue::Type::Array||scenes->array.empty()||scenes->array.size()>256) return fail("Invalid glTF motion scenes");
        std::size_t active=0;
        if(const auto* v=root.Find("scene");v&&(!AsIndex(v,active)||active>=scenes->array.size())) return fail("Invalid active scene");
        for(const auto& scene:scenes->array) {
            if(scene.type!=JsonValue::Type::Object) return fail("Invalid scene");
            if(const auto* roots=scene.Find("nodes")) {
                if(roots->type!=JsonValue::Type::Array||roots->array.size()>count) return fail("Invalid scene roots");
                std::vector<bool> seen(count);
                for(const auto& v:roots->array) {
                    std::size_t i=0;
                    if(!AsIndex(&v,i)||i>=count||seen[i]||draft.rest[i].parentIndex!=UINT32_MAX) return fail("Invalid scene root");
                    seen[i]=true;
                }
            }
        }
    } else if(root.Find("scene")) return fail("Missing scenes for active scene");
    std::size_t budget=kMaxMotionKeys;
    if(animations) for(const auto& clip:animations->array) {
        const auto* channels=clip.Find("channels");
        const auto* samplers=clip.Find("samplers");
        if(clip.type!=JsonValue::Type::Object||!channels||channels->type!=JsonValue::Type::Array||
           channels->array.empty()||channels->array.size()>kMaxMotionChannels||
           !samplers||samplers->type!=JsonValue::Type::Array||samplers->array.empty()||samplers->array.size()>kMaxMotionChannels)
            return fail("Invalid glTF motion channel/sampler table");
        ImportedMotionClipV1 info;
        if(const auto* name=clip.Find("name")) {
            std::string_view n;
            if(!AsString(name,n)||n.size()>4096) return fail("Invalid motion clip name");
            info.name=n;
        }
        std::vector<MotionTrack> tracks;
        std::vector<std::array<bool,4>> targets(count);
        for(const auto& channel:channels->array) {
            std::size_t samplerIndex=0;
            const auto* target=channel.Find("target");
            MotionTrack track;
            std::string_view path;
            if(channel.type!=JsonValue::Type::Object||!AsIndex(channel.Find("sampler"),samplerIndex)||
               samplerIndex>=samplers->array.size()||!target||target->type!=JsonValue::Type::Object||
               !AsIndex(target->Find("node"),track.node)||track.node>=count||!AsString(target->Find("path"),path))
                return fail("Invalid glTF motion channel target");
            if(channel.Find("extensions")||target->Find("extensions"))
                return unsupported("Extended glTF animation channel unsupported");
            if(path=="translation") track.path=MotionPath::Translation;
            else if(path=="rotation") track.path=MotionPath::Rotation;
            else if(path=="scale") track.path=MotionPath::Scale;
            else if(path=="weights"&&skinLane) {
                track.path=MotionPath::Weights;track.weightCount=draft.restMorph[track.node].size();
                if(!track.weightCount) return fail("Weight animation targets node without morphs");
            } else return unsupported("glTF morph weights or extended animation paths unsupported");
            const auto field=static_cast<std::size_t>(track.path);
            if(targets[track.node][field]||(track.path!=MotionPath::Weights&&draft.transforms[track.node].matrix))
                return fail("Duplicate animation channel or animated matrix node");
            targets[track.node][field]=true;
            const auto& sampler=samplers->array[samplerIndex];
            std::size_t input=0,output=0;
            if(sampler.type!=JsonValue::Type::Object||!AsIndex(sampler.Find("input"),input)||input>=accessors.size()||
               !AsIndex(sampler.Find("output"),output)||output>=accessors.size()) return fail("Invalid animation sampler accessor");
            if(const auto* interp=sampler.Find("interpolation")) {
                std::string_view mode;
                if(!AsString(interp,mode)) return fail("Invalid animation interpolation");
                if(mode=="STEP") track.interpolation=MotionInterpolation::Step;
                else if(mode=="CUBICSPLINE") track.interpolation=MotionInterpolation::Cubic;
                else if(mode!="LINEAR") return unsupported("Unsupported animation interpolation");
            }
            if(sampler.Find("extensions")) return unsupported("Extended glTF animation sampler unsupported");
            if(const auto* extras=sampler.Find("extras")) {
                if(const auto* policy=extras->Find("blackUsdHalfScale")) {
                    bool enabled=false;
                    if(track.path!=MotionPath::Scale||track.interpolation!=MotionInterpolation::Linear||
                       !AsBool(policy,enabled)||!enabled)return fail("Invalid USD half-scale interpolation policy");
                    track.interpolation=MotionInterpolation::UsdHalfScale;
                }
            }
            const auto& in=accessors[input];
            const auto& out=accessors[output];
            const bool cubic=track.interpolation==MotionInterpolation::Cubic;
            const auto group=(cubic?3u:1u)*(track.weightCount?track.weightCount:1u);
            if(!in.count||in.count>budget||(cubic&&in.count<2)||in.count>budget/group||
               out.count!=in.count*group||out.count>budget-in.count)
                return fail("Animation keyframe count or aggregate budget invalid");
            budget-=in.count+out.count;
            for(const auto* a:{&in,&out})
                if(a->hasView&&(views[a->view].stride||views[a->view].hasTarget)) return fail("Invalid animation accessor layout");
            if(!ReadFloatAccessor(in,views,bin,"SCALAR",track.times)||
               !ReadFloatAccessor(out,views,bin,track.path==MotionPath::Weights?"SCALAR":
                                  track.path==MotionPath::Rotation?"VEC4":"VEC3",track.values))
                return fail("Invalid glTF animation accessor values");
            for(std::size_t k=0;k<track.times.size();++k) {
                const auto t=track.times[k][0];
                if(t<0||t>3600||(k&&t<=track.times[k-1][0])) return fail("Invalid animation timestamps");
                if(track.interpolation==MotionInterpolation::UsdHalfScale&&!ValidUsdHalfScale(track.values[k]))return fail("Invalid binary16 scale key");
                if(track.path==MotionPath::Rotation&&!ValidUnitQuaternion(track.values[cubic?3*k+1:k]))
                    return fail("Animation rotation key is not a unit quaternion");
            }
            info.durationSeconds=std::max(info.durationSeconds,double(track.times.back()[0]));
            tracks.push_back(std::move(track));
        }
        draft.clips.push_back(std::move(info));
        draft.tracks.push_back(std::move(tracks));
    }
    if(!BuildMotionPose(draft,draft.transforms,draft.rest)) return fail("glTF rest pose exceeds engine numeric range");
    data=std::move(draft);
    error.clear();
    return {};
}


bool SampleMotion(const MotionData& data,std::size_t clip,double seconds,
                  std::vector<ImportedMotionNodeV1>& output,std::string& error) {
        if(clip>=data.clips.size()||!std::isfinite(seconds)||seconds<0||
           seconds>data.clips[clip].durationSeconds) {
            error="glTF sample outside clip range";return false;
        }
        auto trs=data.transforms;
        for(const auto& track:data.tracks[clip]) {
            if(track.path==MotionPath::Weights) continue;
            MotionValue value{};
            if(!MotionSampleValue(track,seconds,value)) {error="Invalid interpolated motion value";return false;}
            auto& t=trs[track.node];
            if(track.path==MotionPath::Rotation) t.rotation=value;
            else if(track.path==MotionPath::Translation) std::copy_n(value.begin(),3,t.translation.begin());
            else std::copy_n(value.begin(),3,t.scale.begin());
        }
        if(!BuildMotionPose(data,trs,output)) {error="Interpolated pose exceeds numeric range";return false;}
        error.clear();return true;
}
bool SampleWeights(const MotionData& data,std::size_t clip,double seconds,
                   MorphWeightsV1& output,std::string& error) {
    if(clip>=data.clips.size()||!std::isfinite(seconds)||seconds<0||
       seconds>data.clips[clip].durationSeconds) {
        error="glTF sample outside clip range";return false;
    }
    auto draft=data.restMorph;
    for(const auto& track:data.tracks[clip]) {
        if(track.path!=MotionPath::Weights) continue;
        const auto& times=track.times;
        const bool cubic=track.interpolation==MotionInterpolation::Cubic;
        const auto right=static_cast<std::size_t>(std::upper_bound(times.begin(),times.end(),seconds,
            [](double t,const MotionValue& value){return t<value[0];})-times.begin());
        const auto n=track.weightCount;
        const auto value=[&](std::size_t key,std::size_t index,std::size_t kind=1) {
            return double(track.values[(cubic?3*key+kind:key)*n+index][0]);
        };
        for(std::size_t i=0;i<n;++i) {
            double x=0;
            if(right==0) x=value(0,i);
            else if(right==times.size()||track.interpolation==MotionInterpolation::Step) x=value(right-1,i);
            else {
                const auto left=right-1;
                const double dt=double(times[right][0])-times[left][0],u=(seconds-times[left][0])/dt;
                const double a=value(left,i),b=value(right,i);
                if(cubic) {
                    const double u2=u*u,u3=u2*u;
                    x=(2*u3-3*u2+1)*a+(u3-2*u2+u)*dt*value(left,i,2)
                      +(-2*u3+3*u2)*b+(u3-u2)*dt*value(right,i,0);
                } else x=(1-u)*a+u*b;
            }
            if(!std::isfinite(x)||std::abs(x)>std::numeric_limits<float>::max()) {
                error="Invalid interpolated morph weight";return false;
            }
            draft[track.node][i]=static_cast<float>(x);
        }
    }
    output=std::move(draft);error.clear();return true;
}
struct SkinData : MotionData {
    std::vector<ImportedSkinV1> skins;
    std::vector<ImportedSkinnedPartV1> parts;
};
bool Ancestor(const MotionData& data,std::uint32_t ancestor,std::uint32_t node) {
    while(node!=UINT32_MAX) {
        if(node==ancestor) return true;
        node=data.rest[node].parentIndex;
    }
    return false;
}
bool DeformSkinParts(const SkinData& data,const std::vector<ImportedMotionNodeV1>& pose,
                     const MorphWeightsV1& weights,std::vector<DeformedSkinPartV1>& output,std::string& error) {
    if(pose.size()!=data.rest.size()||weights.size()!=data.restMorph.size()) {
        error="Invalid pose/morph node count";return false;
    }
    for(std::size_t i=0;i<pose.size();++i) {
        if(pose[i].sourceId!=data.rest[i].sourceId||pose[i].parentIndex!=data.rest[i].parentIndex||
           weights[i].size()!=data.restMorph[i].size()||
           !std::all_of(weights[i].begin(),weights[i].end(),[](float v){return std::isfinite(v);})) {
            error="Invalid pose identity or morph weights";return false;
        }
    }
    std::vector<std::vector<math::Mat4>> palettes(data.skins.size());
    for(std::size_t i=0;i<data.skins.size();++i) {
        const auto& skin=data.skins[i];
        if(!BuildSkinPaletteWorldV1(pose,skin.joints,skin.inverseBind,palettes[i],error)) return false;
    }
    std::vector<DeformedSkinPartV1> result;
    result.reserve(data.parts.size());
    for(const auto& part:data.parts) {
        DeformedSkinPartV1 dst;
        dst.nodeIndex=part.nodeIndex;dst.meshIndex=part.meshIndex;
        dst.primitiveIndex=part.primitiveIndex;dst.skinIndex=part.skinIndex;
        MeshData morphed;
        const auto* bind=&part.bindMesh;
        if(!part.morphTargets.empty()) {
            if(!MorphBindMeshV1(part,weights[part.nodeIndex],morphed,error)) return false;
            bind=&morphed;
        }
        if(part.skinIndex==UINT32_MAX) {
            if(part.morphTargets.empty()) {
                if(!detail::BakeGltfRigidMeshWorldV1(*bind,pose[part.nodeIndex].world,dst.worldMesh,error))
                    return false;
                result.push_back(std::move(dst));continue;
            }
            dst.worldMesh=std::move(morphed);
            Affine world{};
            const auto& m=pose[part.nodeIndex].world;
            if(m.at(0,3)!=0||m.at(1,3)!=0||m.at(2,3)!=0||m.at(3,3)!=1||
               !std::all_of(m.values.begin(),m.values.end(),[](float v){return std::isfinite(v);})) {
                error="Invalid morph node world matrix";return false;
            }
            std::copy(m.values.begin(),m.values.end(),world.begin());
            if(!BakeTransform(world,dst.worldMesh)) {error="Invalid morph world transform";return false;}
        } else if(!DeformSkinMeshWorldV1(*bind,palettes[part.skinIndex],dst.worldMesh,error)) return false;
        result.push_back(std::move(dst));
    }
    output=std::move(result);error.clear();return true;
}
bool DecodeMorphTargets(const JsonValue& root,const JsonValue& mesh,const JsonValue& primitive,
    const std::vector<BufferView>& views,const std::vector<Accessor>& accessors,const BufferBytes& bin,
    ImportedSkinnedPartV1& part,std::size_t& budget) {
    const auto* targets=primitive.Find("targets");
    if(!targets){
        const auto* ex=mesh.Find("extras");
        return !ex||!ex->Find("blackUsdMorphDrivers");
    }
    const auto n=part.bindMesh.vertices.size();
    const auto* extras=mesh.Find("extras");
    const auto* names=extras?extras->Find("targetNames"):nullptr;
    const auto* drivers=extras?extras->Find("blackUsdMorphDrivers"):nullptr;
    if(names&&(names->type!=JsonValue::Type::Array||names->array.size()!=targets->array.size())) return false;
    if(drivers&&(!names||drivers->type!=JsonValue::Type::Array||drivers->array.size()!=targets->array.size()))return false;
    for(std::size_t i=0;i<targets->array.size();++i) {
        const auto& entry=targets->array[i];
        if(entry.type!=JsonValue::Type::Object||entry.object.empty()) return false;
        ImportedMorphTargetV1 target;
        if(names) {
            std::string_view name;
            if(!AsString(&names->array[i],name)||name.size()>4096) return false;
            target.name=name;
        }
        if(drivers){
            const auto& d=drivers->array[i];std::string_view name;
            if(d.type!=JsonValue::Type::Object||d.object.size()!=2||
               !AsString(d.Find("name"),name)||name.empty()||name.size()>4096||
               !AsFloat(d.Find("knot"),target.usdKnot))return false;
            target.usdDriver=name;
        }
        for(const auto& field:entry.object) {
            const auto& [semantic,value]=field;
            std::vector<MeshNormal>* dest=nullptr;
            if(semantic=="POSITION") dest=&target.position;
            else if(semantic=="NORMAL"&&!part.bindMesh.normals.empty()) dest=&target.normal;
            else if(semantic=="TANGENT"&&!part.bindMesh.tangents.empty()) dest=&target.tangent;
            else return false;
            std::size_t a=0;
            if(!AsIndex(&value,a)||a>=accessors.size()||accessors[a].count!=n||n>budget) return false;
            std::vector<MotionValue> decoded;
            const auto attr=semantic=="POSITION"?QuantizedAttribute::MorphPosition:
                            semantic=="NORMAL"?QuantizedAttribute::MorphNormal:QuantizedAttribute::MorphTangent;
            if(!ReadMeshAttribute(accessors[a],views,bin,"VEC3",decoded,attr,HasMeshQuantization(root))) return false;
            budget-=n;dest->resize(n);
            for(std::size_t v=0;v<n;++v)
                (*dest)[v]={decoded[v][0],decoded[v][1],decoded[v][2]};
        }
        part.morphTargets.push_back(std::move(target));
    }
    return ValidateUsdMorphDriversV1(part.morphTargets);
}
GlbImportResult DecodeSkin(const JsonValue& root,const std::vector<BufferView>& views,
    const std::vector<Accessor>& accessors,const BufferBytes& bin,const std::filesystem::path& directory,
    SkinData& data,std::string& error) {
    const auto fail=[&](const char* m){return Fail(GlbImportError::invalidReference,0,m,error);};
    SkinData draft;
    auto motion=DecodeMotion(root,views,accessors,bin,draft,error,true);
    if(!motion) return motion;
    const auto* skins=root.Find("skins");
    const auto* nodes=root.Find("nodes");
    const auto* meshes=root.Find("meshes");
    if((skins&&(skins->type!=JsonValue::Type::Array||skins->array.empty()||skins->array.size()>256))||
       !meshes||meshes->type!=JsonValue::Type::Array||meshes->array.empty())
        return fail("Missing or oversized skin/mesh tables");
    std::size_t jointBudget=32768;
    if(skins) for(const auto& value:skins->array) {
        const auto* joints=value.Find("joints");
        if(value.type!=JsonValue::Type::Object||value.Find("extensions")||
           !joints||joints->type!=JsonValue::Type::Array||joints->array.empty()||
           joints->array.size()>draft.rest.size()||joints->array.size()>jointBudget)
            return fail("Invalid skin joint table");
        jointBudget-=joints->array.size();
        ImportedSkinV1 skin;
        if(const auto* name=value.Find("name")) {
            std::string_view n;
            if(!AsString(name,n)||n.size()>4096) return fail("Invalid skin name");
            skin.name=n;
        }
        std::vector<bool> used(draft.rest.size());
        for(const auto& entry:joints->array) {
            std::size_t index=0;
            if(!AsIndex(&entry,index)||index>=draft.rest.size()||used[index]) return fail("Invalid or duplicate skin joint");
            used[index]=true;
            skin.joints.push_back(static_cast<std::uint32_t>(index));
            draft.rest[index].bone=true;
        }
        // The glTF skin joints must share a common hierarchy root. An explicit
        // skeleton is permitted to identify that root or an ancestor of it.
        auto common=skin.joints.front();
        while(common!=UINT32_MAX&&!std::all_of(skin.joints.begin(),skin.joints.end(),
            [&](std::uint32_t node){return Ancestor(draft,common,node);}))
            common=draft.rest[common].parentIndex;
        if(common==UINT32_MAX) return fail("Skin joints do not share a root");
        skin.skeletonNode=common;
        if(const auto* field=value.Find("skeleton")) {
            std::size_t index=0;
            if(!AsIndex(field,index)||index>=draft.rest.size()||!Ancestor(draft,static_cast<std::uint32_t>(index),common))
                return fail("Skin skeleton is not a common ancestor");
            skin.skeletonNode=static_cast<std::uint32_t>(index);
        }
        math::Mat4 identity;identity.values={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
        skin.inverseBind.assign(skin.joints.size(),identity);
        if(const auto* field=value.Find("inverseBindMatrices")) {
            std::size_t index=0;
            if(!AsIndex(field,index)||index>=accessors.size()) return fail("Invalid inverse bind accessor");
            const auto& a=accessors[index];
            AccessorSource source;
            if(a.type!="MAT4"||a.componentType!=5126||a.normalized||a.count<skin.joints.size()||
               a.count>8192||(a.hasView&&(views[a.view].stride||views[a.view].hasTarget))||
               !MakeAccessorSource(a,views,bin,source)) return fail("Invalid inverse bind matrix stream");
            for(std::size_t j=0;j<a.count;++j) {
                const auto* bytes=source.Next(j);
                math::Mat4 m;
                for(std::size_t k=0;k<16;++k) {
                    const float x=bytes?ReadF32(bytes+4*k):0.f;
                    if(!std::isfinite(x)) return fail("Nonfinite inverse bind matrix");
                    m.values[k]=x;
                }
                if(m.at(0,3)!=0||m.at(1,3)!=0||m.at(2,3)!=0||m.at(3,3)!=1)
                    return fail("Inverse bind must be affine");
                if(j<skin.inverseBind.size()) skin.inverseBind[j]=m;
            }
        }
        draft.skins.push_back(std::move(skin));
    }
    if(const auto* scenes=root.Find("scenes")) {
        std::vector<std::uint32_t> roots(draft.rest.size());
        for(auto index:draft.order) {
            const auto parent=draft.rest[index].parentIndex;
            roots[index]=parent==UINT32_MAX?static_cast<std::uint32_t>(index):roots[parent];
        }
        // Every scene which instantiates a skinned mesh must also include
        // its joint hierarchy. Scene roots were validated by DecodeMotion.
        std::vector<std::vector<std::uint32_t>> sceneRoots;
        for(const auto& scene:scenes->array) {
            std::vector<std::uint32_t> items;
            if(const auto* n=scene.Find("nodes")) for(const auto& v:n->array) {
                std::size_t index=0;
                if(!AsIndex(&v,index)) return fail("Invalid skin scene root");
                items.push_back(static_cast<std::uint32_t>(index));
            }
            std::sort(items.begin(),items.end());
            sceneRoots.push_back(std::move(items));
        }
        for(std::size_t i=0;i<nodes->array.size();++i) if(const auto* field=nodes->array[i].Find("skin")) {
            std::size_t index=0;
            if(!AsIndex(field,index)||index>=draft.skins.size()) return fail("Invalid skin scene reference");
            const auto jointRoot=roots[draft.skins[index].joints.front()];
            for(const auto& items:sceneRoots)
                if(std::binary_search(items.begin(),items.end(),roots[i])&&
                   !std::binary_search(items.begin(),items.end(),jointRoot))
                    return fail("Skinned mesh and joints must belong to the same scene");
        }
    }
    std::size_t morphLeft=kMaxMorphDeltaVectors;
    std::size_t verticesLeft=2'000'000,indicesLeft=6'000'000,textureBytesLeft=128u*1024u*1024u;
    bool hasDeformer=false;
    for(std::size_t i=0;i<nodes->array.size();++i) {
        const auto& node=nodes->array[i];
        const auto* s=node.Find("skin");
        // A character scene can contain both skin/morph meshes and ordinary
        // rigid props. Retain every mesh instance, including animated rigid
        // nodes, or fail the whole import if one part is unsupported.
        if(!s&&!node.Find("mesh")) continue;
        hasDeformer=hasDeformer||s||!draft.restMorph[i].empty();
        std::size_t skinIndex=UINT32_MAX,meshIndex=0;
        if((s&&(!AsIndex(s,skinIndex)||skinIndex>=draft.skins.size()))||
           !AsIndex(node.Find("mesh"),meshIndex)||meshIndex>=meshes->array.size())
            return fail("Invalid skin/mesh node binding");
        const auto& mesh=meshes->array[meshIndex];
        const auto* primitives=mesh.Find("primitives");
        if(mesh.type!=JsonValue::Type::Object||
           !primitives||primitives->type!=JsonValue::Type::Array||primitives->array.empty()||
           primitives->array.size()>4096-draft.parts.size()) return fail("Invalid skinned primitives");
        for(std::size_t j=0;j<primitives->array.size();++j) {
            const auto& primitive=primitives->array[j];
            if(primitive.type!=JsonValue::Type::Object) return fail("Invalid skin primitive");
            ImportedSkinnedPartV1 part;
            part.nodeIndex=static_cast<std::uint32_t>(i);
            part.meshIndex=static_cast<std::uint32_t>(meshIndex);
            part.primitiveIndex=static_cast<std::uint32_t>(j);
            part.skinIndex=static_cast<std::uint32_t>(skinIndex);
            auto decoded=DecodePrimitive(root,primitive,views,accessors,bin,directory,true,verticesLeft,indicesLeft,
                part.bindMesh,error,s?draft.skins[skinIndex].joints.size():0,true);
            if(!decoded) return decoded;
            if(!DecodeMorphTargets(root,mesh,primitive,views,accessors,bin,part,morphLeft))
                return fail("Invalid morph target streams or budget exceeded");
            verticesLeft-=part.bindMesh.vertices.size();indicesLeft-=part.bindMesh.indices.size();
            if(const auto& material=part.bindMesh.material) {
                for(const auto* image:{&material->baseColor,&material->metallicRoughness,&material->normalMap,&material->emissive}) {
                    if(image->rgba.size()>textureBytesLeft) return fail("Skin material texture budget exceeded");
                    textureBytesLeft-=image->rgba.size();
                }
            }
            draft.parts.push_back(std::move(part));
        }
    }
    if(draft.parts.empty()||!hasDeformer) return fail("No skinned or morph mesh nodes");
    std::vector<DeformedSkinPartV1> rest;
    if(!DeformSkinParts(draft,draft.rest,draft.restMorph,rest,error))
        return Fail(GlbImportError::inconsistentAttributes,0,"Invalid skin rest deformation",error);
    data=std::move(draft);error.clear();return {};
}

} // namespace

bool detail::BakeGltfRigidMeshWorldV1(const MeshData& bind,const math::Mat4& matrix,
    MeshData& output,std::string& error) {
    try {
        if(matrix.at(0,3)!=0||matrix.at(1,3)!=0||matrix.at(2,3)!=0||matrix.at(3,3)!=1||
           !std::all_of(matrix.values.begin(),matrix.values.end(),[](float v){return std::isfinite(v);})) {
            error="Invalid rigid glTF node world matrix";return false;
        }
        Affine world{};std::copy(matrix.values.begin(),matrix.values.end(),world.begin());
        MeshData draft=bind;
        if(!BakeTransform(world,draft)) {error="Invalid rigid glTF world transform";return false;}
        output=std::move(draft);error.clear();return true;
    } catch(const std::exception&) {error="Rigid glTF world bake failed";return false;}
}

bool MorphBindMeshV1(const ImportedSkinnedPartV1& part,std::span<const float> weights,
                    MeshData& output,std::string& error) {
    const auto fail=[&](const char* m){error=m;return false;};
    try {
        const auto& base=part.bindMesh;
        const auto n=base.vertices.size();
        if(!n||n>2'000'000||base.indices.empty()||base.indices.size()>6'000'000||
           base.indices.size()%3||part.morphTargets.size()!=weights.size()||
           part.morphTargets.size()>kMaxMorphTargets||!ValidateMeshAttributeStreams(base)||
           (!base.tangents.empty()&&base.normals.empty()))
            return fail("Invalid or oversized morph bind geometry");
        for(auto index:base.indices) if(index>=n) return fail("Invalid morph index");
        std::size_t budget=kMaxMorphDeltaVectors;
        for(std::size_t t=0;t<weights.size();++t) {
            if(!std::isfinite(weights[t])) return fail("Nonfinite morph weight");
            const auto& target=part.morphTargets[t];
            if(target.position.empty()&&target.normal.empty()&&target.tangent.empty())
                return fail("Empty morph target");
            if((!target.normal.empty()&&base.normals.empty())||
               (!target.tangent.empty()&&base.tangents.empty())) return fail("Morph stream missing base attribute");
            for(const auto* values:{&target.position,&target.normal,&target.tangent}) {
                if(values->empty()) continue;
                if(values->size()!=n||n>budget) return fail("Morph stream alignment/budget invalid");
                budget-=n;
                for(const auto& v:*values) for(auto x:v)
                    if(!std::isfinite(x)) return fail("Nonfinite morph delta");
            }
        }
        MeshData result=base;
        using D3=std::array<double,3>;
        const auto normalise=[](D3& v) {
            const double nrm=std::hypot(v[0],v[1],v[2]);
            if(!std::isfinite(nrm)||nrm==0) return false;
            for(auto& x:v) x/=nrm;
            return true;
        };
        const auto dot=[](const D3& a,const D3& b) {
            return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
        };
        const auto d3=[](const auto& v) {return D3{v[0],v[1],v[2]};};
        const auto accumulate=[](D3& v,const std::vector<MeshNormal>& delta,
                                 std::size_t index,float weight) {
            if(!delta.empty()&&weight!=0.f)
                for(std::size_t c=0;c<3;++c) v[c]+=double(weight)*delta[index][c];
        };
        for(std::size_t i=0;i<n;++i) {
            D3 pos=d3(base.vertices[i].position), normal{}, tangent{};
            if(!base.normals.empty()) normal=d3(base.normals[i]);
            if(!base.tangents.empty()) tangent=d3(base.tangents[i]);
            for(std::size_t t=0;t<weights.size();++t) {
                const auto& target=part.morphTargets[t];
                accumulate(pos,target.position,i,weights[t]);
                accumulate(normal,target.normal,i,weights[t]);
                accumulate(tangent,target.tangent,i,weights[t]);
            }
            for(std::size_t c=0;c<3;++c) {
                if(!std::isfinite(pos[c])||std::abs(pos[c])>std::numeric_limits<float>::max())
                    return fail("Morph position outside numeric range");
                result.vertices[i].position[c]=static_cast<float>(pos[c]);
            }
            for(float c:base.vertices[i].color)
                if(!std::isfinite(c)) return fail("Invalid morph vertex color");
            if(!base.normals.empty()) {
                if(!normalise(normal)) return fail("Invalid morphed normal");
                for(std::size_t c=0;c<3;++c) result.normals[i][c]=static_cast<float>(normal[c]);
            }
            if(!base.tangents.empty()) {
                const double projection=dot(tangent,normal);
                for(std::size_t c=0;c<3;++c) tangent[c]-=projection*normal[c];
                if(!normalise(tangent)) return fail("Invalid morphed tangent");
                for(std::size_t c=0;c<3;++c) result.tangents[i][c]=static_cast<float>(tangent[c]);
                if(base.tangents[i][3]!=1.f&&base.tangents[i][3]!=-1.f)
                    return fail("Invalid morph tangent handedness");
            }
        }
        output=std::move(result);error.clear();return true;
    } catch(const std::exception&) {return fail("Morph bind mesh allocation failed");}
}
bool BlendMorphWeightsV1(const MorphWeightsV1& a,const MorphWeightsV1& b,float alpha,
                        MorphWeightsV1& output,std::string& error) {
    const auto fail=[&](const char* m){error=m;return false;};
    try {
        if(a.size()!=b.size()||a.size()>kMaxMotionNodes||
           !std::isfinite(alpha)||alpha<0||alpha>1) return fail("Invalid morph blend");
        auto result=a;
        for(std::size_t n=0;n<a.size();++n) {
            if(a[n].size()!=b[n].size()||a[n].size()>kMaxMorphTargets)
                return fail("Morph blend weight shape mismatch");
            for(std::size_t t=0;t<a[n].size();++t) {
                if(!std::isfinite(a[n][t])||!std::isfinite(b[n][t])) return fail("Nonfinite blend weight");
                const double x=(1-double(alpha))*a[n][t]+double(alpha)*b[n][t];
                if(!std::isfinite(x)||std::abs(x)>std::numeric_limits<float>::max())
                    return fail("Invalid morph blend result");
                result[n][t]=static_cast<float>(x);
            }
        }
        output=std::move(result);error.clear();return true;
    } catch(const std::exception&) {return fail("Morph blend allocation failed");}
}

struct GltfSkinSourceV1::Impl : SkinData { std::vector<AssetImportWarningV1> warnings; };
struct GltfCurveSamplerV1::Impl : MotionData {};
struct GltfMotionSourceV1::Impl : MotionData { std::vector<AssetImportWarningV1> warnings; };

static GlbImportResult ImportGltfInternal(
    const std::wstring& path,
    bool textual,
    MeshData* single,
    std::vector<ImportedStaticPart>* parts,
    std::string& error, MotionData* motion=nullptr,SkinData* skin=nullptr) {
    try {
        const auto source=std::filesystem::path(path);
        std::ifstream input(source,std::ios::binary|std::ios::ate);
        if(!input) return Fail(GlbImportError::ioFailed,0,"ImportGlbMeshV1: cannot open GLB file",error);
        const auto end=input.tellg();
        if(end<0 || static_cast<std::uint64_t>(end)>(textual?kMaxJsonBytes:kMaxGlbBytes))
            return Fail(GlbImportError::malformedContainer,0,"ImportGlbMeshV1: GLB size invalid or exceeds 128 MiB",error);
        std::vector<std::uint8_t> file(static_cast<std::size_t>(end));
        input.seekg(0,std::ios::beg);
        if(!file.empty() && !input.read(reinterpret_cast<char*>(file.data()),
                                       static_cast<std::streamsize>(file.size())))
            return Fail(GlbImportError::ioFailed,0,"ImportGlbMeshV1: GLB read failed",error);
        std::string_view jsonText;
        std::vector<std::uint8_t> embeddedBin;
        std::filesystem::path directory;
        bool sawBin=false;
        if(textual) {
            if(file.empty()) return Fail(GlbImportError::malformedJson,0,"Empty glTF JSON",error);
            jsonText={reinterpret_cast<const char*>(file.data()),file.size()};
            directory=std::filesystem::canonical(std::filesystem::absolute(source).parent_path());
        } else {
        if(file.size()<20u || ReadU32(file.data())!=kGlbMagic ||
           ReadU32(file.data()+4u)!=2u || ReadU32(file.data()+8u)!=file.size())
            return Fail(GlbImportError::malformedContainer,0,"ImportGlbMeshV1: invalid GLB 2.0 header",error);

        std::size_t cursor=12u;
        bool sawJson=false;
        while(cursor<file.size()) {
            if(file.size()-cursor<8u)
                return Fail(GlbImportError::malformedContainer,cursor,"ImportGlbMeshV1: truncated chunk header",error);
            const std::uint32_t length=ReadU32(file.data()+cursor);
            const std::uint32_t type=ReadU32(file.data()+cursor+4u);
            if(length&3u)
                return Fail(GlbImportError::malformedContainer,cursor,"ImportGlbMeshV1: GLB chunk length must be 4-byte aligned",error);
            const std::size_t payload=cursor+8u;
            std::size_t next=0;
            if(!CheckedAdd(payload,length,next) || next>file.size())
                return Fail(GlbImportError::malformedContainer,cursor,"ImportGlbMeshV1: chunk exceeds file",error);
            if(type==kJsonChunk) {
                if(sawJson || cursor!=12u || length>kMaxJsonBytes)
                    return Fail(GlbImportError::malformedContainer,cursor,"ImportGlbMeshV1: invalid JSON chunk placement/size",error);
                sawJson=true;
                jsonText=std::string_view(
                    reinterpret_cast<const char*>(file.data()+payload),length);
            } else if(type==kBinChunk) {
                if(!sawJson || sawBin)
                    return Fail(GlbImportError::malformedContainer,cursor,"ImportGlbMeshV1: invalid duplicate/early BIN chunk",error);
                sawBin=true;
                embeddedBin.assign(file.begin()+static_cast<std::ptrdiff_t>(payload),
                                   file.begin()+static_cast<std::ptrdiff_t>(next));
            }
            cursor=next;
        }
        if(!sawJson)
            return Fail(GlbImportError::malformedContainer,12u,"ImportGlbMeshV1: missing JSON chunk",error);

        }

        JsonValue root;
        std::size_t jsonError=0;
        JsonParser parser(jsonText);
        if(!parser.Parse(root,jsonError) || root.type!=JsonValue::Type::Object)
            return Fail(GlbImportError::malformedJson,(textual?0u:20u)+jsonError,"ImportGlbMeshV1: malformed JSON",error);

        // Required extension declarations must be listed in extensionsUsed,
        // which also may list optional extensions with valid core fallbacks.
        std::vector<std::string_view> used,required;
        const auto extensions=[&](const JsonValue* field,std::vector<std::string_view>& names) {
            if(!field) return true;
            if(field->type!=JsonValue::Type::Array||field->array.size()>256) return false;
            for(const auto& value:field->array) {
                std::string_view name;
                if(!AsString(&value,name)||name.empty()||name.size()>256||
                   std::find(names.begin(),names.end(),name)!=names.end()) return false;
                names.push_back(name);
            }
            return true;
        };
        if(!extensions(root.Find("extensionsUsed"),used)||!extensions(root.Find("extensionsRequired"),required))
            return Fail(GlbImportError::malformedJson,0,"Invalid glTF extension declarations",error);
        for(const auto name:required) {
            if(std::find(used.begin(),used.end(),name)==used.end())
                return Fail(GlbImportError::invalidReference,0,"Required extension missing from extensionsUsed",error);
            if(name!="KHR_mesh_quantization"&&name!="KHR_texture_transform")
                return Fail(GlbImportError::unsupportedFeature,0,"Required glTF extension unsupported",error);
        }
        if(std::find(used.begin(),used.end(),"KHR_mesh_quantization")!=used.end()&&
           std::find(required.begin(),required.end(),"KHR_mesh_quantization")==required.end())
            return Fail(GlbImportError::invalidReference,0,"KHR_mesh_quantization must be required",error);

        // Only publish warnings after a lane successfully validates its core
        // representation. Existing feature checks still reject incompatible
        // payloads. Declaration count/name length are bounded above.
        std::vector<AssetImportWarningV1> warnings;
        for(const auto name:used) {
            if(name!="KHR_mesh_quantization"&&name!="KHR_texture_transform"&&
               std::find(required.begin(),required.end(),name)==required.end())
                warnings.push_back({AssetImportWarningCodeV1::IgnoredOptionalGltfExtension,std::string(name)});
        }
        auto withWarnings=[&](GlbImportResult result) {
            if(result) result.warnings=std::move(warnings);
            return result;
        };

        const auto* asset=root.Find("asset");
        std::string_view version;
        if(!asset || asset->type!=JsonValue::Type::Object ||
           !AsString(asset->Find("version"),version) || version!="2.0")
            return Fail(GlbImportError::malformedJson,0,"ImportGlbMeshV1: asset.version must be 2.0",error);

        constexpr std::size_t kMaxBuffers=256u;
        const auto* buffers=root.Find("buffers");
        if(!buffers || buffers->type!=JsonValue::Type::Array || buffers->array.empty() ||
           buffers->array.size()>kMaxBuffers)
            return Fail(GlbImportError::invalidReference,0,"Missing glTF buffers or buffer count exceeds 256",error);
        BufferBytes bin;
        bin.reserve(buffers->array.size());
        std::size_t bytesLeft=kMaxGlbBytes;
        bool usedEmbeddedBin=false;
        std::filesystem::path dependencyDirectory=directory;
        for(std::size_t i=0;i<buffers->array.size();++i) {
            const auto& buffer=buffers->array[i];
            std::size_t declaredBytes=0;
            if(buffer.type!=JsonValue::Type::Object ||
               !AsIndex(buffer.Find("byteLength"),declaredBytes) ||
               !declaredBytes || declaredBytes>bytesLeft)
                return Fail(GlbImportError::invalidReference,0,"Invalid glTF buffer byteLength or aggregate limit exceeded",error);
            bytesLeft-=declaredBytes;
            const auto* uriValue=buffer.Find("uri");
            if(!uriValue) {
                if(textual || i!=0u || !sawBin || declaredBytes>embeddedBin.size() ||
                   embeddedBin.size()-declaredBytes>3u)
                    return Fail(GlbImportError::invalidReference,0,"Missing URI or invalid embedded GLB BIN length",error);
                for(std::size_t j=declaredBytes;j<embeddedBin.size();++j)
                    if(embeddedBin[j]!=0u)
                        return Fail(GlbImportError::malformedContainer,j,"Nonzero GLB BIN padding",error);
                embeddedBin.resize(declaredBytes);
                bin.push_back(std::move(embeddedBin));
                usedEmbeddedBin=true;
            } else {
                if(i==0u && sawBin)
                    return Fail(GlbImportError::invalidReference,0,"GLB BIN requires the first buffer to omit URI",error);
                if(dependencyDirectory.empty())
                    dependencyDirectory=std::filesystem::canonical(std::filesystem::absolute(source).parent_path());
                std::string_view uri;
                std::vector<std::uint8_t> bytes;
                if(!AsString(uriValue,uri) ||
                   !ReadGltfUri(dependencyDirectory,uri,declaredBytes,bytes,false) ||
                   bytes.size()!=declaredBytes)
                    return Fail(GlbImportError::invalidReference,0,"Missing or invalid local glTF buffer",error);
                bin.push_back(std::move(bytes));
            }
        }
        if(sawBin && !usedEmbeddedBin)
            return Fail(GlbImportError::invalidReference,0,"GLB BIN is not referenced",error);
        // GLB may reference external or data-URI images as well as local
        // buffers. Resolve the common dependency root only if necessary.
        if(dependencyDirectory.empty()) {
            const auto* images=root.Find("images");
            if(images&&images->type==JsonValue::Type::Array &&
               std::any_of(images->array.begin(),images->array.end(),
                   [](const JsonValue& image){return image.Find("uri")!=nullptr;}))
                dependencyDirectory=std::filesystem::canonical(std::filesystem::absolute(source).parent_path());
        }
        directory=std::move(dependencyDirectory);

        std::vector<BufferView> views;
        std::vector<Accessor> accessors;
        if(!ParseBufferViews(root,bin,views) ||
           !ParseAccessors(root,views,accessors))
            return Fail(GlbImportError::invalidReference,0,"ImportGlbMeshV1: invalid bufferView/accessor table",error);

        if(skin) return withWarnings(DecodeSkin(root,views,accessors,bin,directory,*skin,error));
        if(motion) return withWarnings(DecodeMotion(root,views,accessors,bin,*motion,error));
        const auto* meshes=root.Find("meshes");
        if(!meshes || meshes->type!=JsonValue::Type::Array || meshes->array.empty())
            return Fail(GlbImportError::invalidReference,0,"glTF mesh table is missing",error);
        if(parts) return withWarnings(DecodeStaticScene(root,*meshes,views,accessors,bin,directory,*parts,error));
        if(meshes->array.size()!=1u || meshes->array[0].type!=JsonValue::Type::Object)
            return Fail(GlbImportError::unsupportedFeature,0,"ImportGlbMeshV1: H1.0C.1 requires exactly one mesh",error);
        const auto* primitives=meshes->array[0].Find("primitives");
        if(!primitives || primitives->type!=JsonValue::Type::Array ||
           primitives->array.size()!=1u || primitives->array[0].type!=JsonValue::Type::Object)
            return Fail(GlbImportError::unsupportedFeature,0,"ImportGlbMeshV1: H1.0C.1 requires exactly one mesh primitive",error);
        const auto& primitive=primitives->array[0];
        if(HasMeshQuantization(root)) {
            if(root.Find("skins")||root.Find("animations"))
                return Fail(GlbImportError::unsupportedFeature,0,
                    "Use animated import for quantized skin or animation",error);
            // The raw single-mesh interface does not bake node transforms.
            // Quantized assets with a dequantization transform must use the
            // scene-parts API (or the animated skin API), never lose scale.
            if(const auto* nodes=root.Find("nodes")) {
                if(nodes->type!=JsonValue::Type::Array)
                    return Fail(GlbImportError::invalidReference,0,"Invalid quantized mesh nodes",error);
                for(const auto& node:nodes->array) {
                    Affine local;
                    if(node.type!=JsonValue::Type::Object||!ReadTransform(node,local)||
                       local!=kIdentity||node.Find("skin")||node.Find("weights")||node.Find("extensions"))
                        return Fail(GlbImportError::unsupportedFeature,0,
                            "Use scene-parts or skin import for transformed quantized geometry",error);
                }
            }
        }
        return withWarnings(DecodePrimitive(root,primitive,views,accessors,bin,directory,false,
                               (std::numeric_limits<std::size_t>::max)(),
                               (std::numeric_limits<std::size_t>::max)(),*single,error));
    } catch(const std::filesystem::filesystem_error&) {
        return Fail(GlbImportError::ioFailed,0,"Invalid glTF/GLB filesystem path",error);
    } catch(const std::bad_alloc&) {
        return Fail(GlbImportError::allocationFailed,0,"ImportGlbMeshV1: allocation failed",error);
    }
}

GlbImportResult ImportGlbMeshV1(const std::wstring& path,MeshData& output,std::string& error) {
    return ImportGltfInternal(path,false,&output,nullptr,error);
}

GlbImportResult ImportGltfMeshV1(const std::wstring& path,MeshData& output,std::string& error) {
    return ImportGltfInternal(path,true,&output,nullptr,error);
}

bool ImportGltfStaticParts(const std::wstring& path,std::vector<ImportedStaticPart>& output,
                           std::string& error,std::vector<AssetImportWarningV1>* warnings) {
    try {
        auto ext=std::filesystem::path(path).extension().wstring();
        for(auto& c:ext) if(c>=L'A'&&c<=L'Z') c=static_cast<wchar_t>(c-L'A'+L'a');
        if(ext!=L".gltf" && ext!=L".glb") {
            error="Static glTF import requires .glb or .gltf";
            return false;
        }
        auto result=ImportGltfInternal(path,ext==L".gltf",nullptr,&output,error);
        if(result && warnings) *warnings=std::move(result.warnings);
        return bool(result);
    } catch(const std::filesystem::filesystem_error&) {
        error="Invalid glTF/GLB filesystem path";
        return false;
    } catch(const std::bad_alloc&) {
        error="Static glTF allocation failed";
        return false;
    }
}

bool GltfMotionSourceV1::Load(const std::wstring& path,std::string& error) {
    try {
        auto ext=std::filesystem::path(path).extension().wstring();
        for(auto& c:ext) if(c>=L'A'&&c<=L'Z') c=static_cast<wchar_t>(c-L'A'+L'a');
        if(ext!=L".gltf"&&ext!=L".glb") {error="Motion requires .gltf or .glb";return false;}
        auto next=std::make_shared<Impl>();
        auto imported=ImportGltfInternal(path,ext==L".gltf",nullptr,nullptr,error,next.get());
        if(!imported) return false;
        next->warnings=std::move(imported.warnings);
        impl_=std::move(next); error.clear(); return true;
    } catch(const std::exception&) {error="glTF motion load failed";return false;}
}
const std::vector<AssetImportWarningV1>& GltfMotionSourceV1::Warnings() const noexcept {
    static const std::vector<AssetImportWarningV1> empty;
    return impl_?impl_->warnings:empty;
}
const std::vector<ImportedMotionNodeV1>& GltfMotionSourceV1::RestPose() const noexcept {
    static const std::vector<ImportedMotionNodeV1> empty;
    return impl_?impl_->rest:empty;
}
const std::vector<ImportedMotionClipV1>& GltfMotionSourceV1::Clips() const noexcept {
    static const std::vector<ImportedMotionClipV1> empty;
    return impl_?impl_->clips:empty;
}
bool GltfMotionSourceV1::Sample(std::size_t clip,double seconds,
    std::vector<ImportedMotionNodeV1>& output,std::string& error) const {
    try {
        if(!impl_) {error="No glTF motion source loaded";return false;}
        return SampleMotion(*impl_,clip,seconds,output,error);
    } catch(const std::exception&) {error="glTF motion sample failed";return false;}
}

bool GltfSkinSourceV1::Load(const std::wstring& path,std::string& error) {
    try {
        auto ext=std::filesystem::path(path).extension().wstring();
        for(auto& c:ext) if(c>=L'A'&&c<=L'Z') c=static_cast<wchar_t>(c-L'A'+L'a');
        if(ext!=L".gltf"&&ext!=L".glb") {error="Skin requires .gltf or .glb";return false;}
        auto next=std::make_shared<Impl>();
        auto imported=ImportGltfInternal(path,ext==L".gltf",nullptr,nullptr,error,nullptr,next.get());
        if(!imported) return false;
        next->warnings=std::move(imported.warnings);
        impl_=std::move(next);error.clear();return true;
    } catch(const std::exception&) {error="glTF skin load failed";return false;}
}
const std::vector<AssetImportWarningV1>& GltfSkinSourceV1::Warnings() const noexcept {
    static const std::vector<AssetImportWarningV1> empty;
    return impl_?impl_->warnings:empty;
}
const std::vector<ImportedMotionNodeV1>& GltfSkinSourceV1::RestPose() const noexcept {
    static const std::vector<ImportedMotionNodeV1> empty;
    return impl_?impl_->rest:empty;
}
const std::vector<ImportedMotionClipV1>& GltfSkinSourceV1::Clips() const noexcept {
    static const std::vector<ImportedMotionClipV1> empty;
    return impl_?impl_->clips:empty;
}
const std::vector<ImportedSkinV1>& GltfSkinSourceV1::Skins() const noexcept {
    static const std::vector<ImportedSkinV1> empty;
    return impl_?impl_->skins:empty;
}
const std::vector<ImportedSkinnedPartV1>& GltfSkinSourceV1::Parts() const noexcept {
    static const std::vector<ImportedSkinnedPartV1> empty;
    return impl_?impl_->parts:empty;
}
const MorphWeightsV1& GltfSkinSourceV1::RestMorphWeights() const noexcept {
    static const MorphWeightsV1 empty;
    return impl_?impl_->restMorph:empty;
}
bool GltfSkinSourceV1::SampleMorphWeights(std::size_t clip,double seconds,
    MorphWeightsV1& output,std::string& error) const {
    try {
        if(!impl_) {error="No morph source loaded";return false;}
        return SampleWeights(*impl_,clip,seconds,output,error);
    } catch(const std::exception&) {error="glTF morph sample failed";return false;}
}
bool GltfSkinSourceV1::DeformPose(const std::vector<ImportedMotionNodeV1>& pose,const MorphWeightsV1& weights,
    std::vector<DeformedSkinPartV1>& output,std::string& error) const {
    try {
        if(!impl_) {error="No skin source loaded";return false;}
        return DeformSkinParts(*impl_,pose,weights,output,error);
    } catch(const std::exception&) {error="glTF pose deformation failed";return false;}
}
bool GltfSkinSourceV1::SamplePose(std::size_t clip,double seconds,
    std::vector<ImportedMotionNodeV1>& output,std::string& error) const {
    try {
        if(!impl_) {error="No skin source loaded";return false;}
        return SampleMotion(*impl_,clip,seconds,output,error);
    } catch(const std::exception&) {error="glTF skin pose sample failed";return false;}
}
bool GltfSkinSourceV1::DeformRest(std::vector<DeformedSkinPartV1>& output,std::string& error) const {
    try {
        if(!impl_) {error="No skin source loaded";return false;}
        return DeformSkinParts(*impl_,impl_->rest,impl_->restMorph,output,error);
    } catch(const std::exception&) {error="glTF skin rest sample failed";return false;}
}
bool GltfSkinSourceV1::SampleDeformed(std::size_t clip,double seconds,
    std::vector<DeformedSkinPartV1>& output,std::string& error) const {
    try {
        if(!impl_) {error="No skin source loaded";return false;}
        std::vector<ImportedMotionNodeV1> pose;
        if(!SampleMotion(*impl_,clip,seconds,pose,error)) return false;
        MorphWeightsV1 weights;
        if(!SampleWeights(*impl_,clip,seconds,weights,error)) return false;
        return DeformSkinParts(*impl_,pose,weights,output,error);
    } catch(const std::exception&) {error="glTF skin sample failed";return false;}
}

bool GltfSkinSourceV1::ExportCurves(GltfCurveDataV1& output,std::string& error) const {
    try {
        if(!impl_) {error="No glTF curve source loaded";return false;}
        GltfCurveDataV1 draft;
        draft.nodes.reserve(impl_->transforms.size());
        for(const auto& n:impl_->transforms)
            draft.nodes.push_back({n.translation,n.scale,n.rotation,n.matrix});
        draft.clips.resize(impl_->tracks.size());
        for(std::size_t c=0;c<impl_->tracks.size();++c)for(const auto& t:impl_->tracks[c]) {
            GltfCurveTrackV1 track;
            track.node=static_cast<std::uint32_t>(t.node);
            track.weightCount=static_cast<std::uint32_t>(t.weightCount);
            track.path=static_cast<GltfCurvePathV1>(t.path);
            track.interpolation=static_cast<GltfCurveInterpolationV1>(t.interpolation);
            track.values=t.values;track.times.reserve(t.times.size());
            for(const auto& k:t.times)track.times.push_back(k[0]);
            draft.clips[c].push_back(std::move(track));
        }
        output=std::move(draft);error.clear();return true;
    } catch(const std::exception&) {error="glTF curve export allocation failed";return false;}
}
bool GltfCurveSamplerV1::Load(const GltfCurveDataV1& curves,const std::vector<ImportedMotionNodeV1>& rest,
    const std::vector<ImportedMotionClipV1>& clips,const MorphWeightsV1& weights,std::string& error) {
    const auto fail=[&](const char* reason){error=reason;return false;};
    try {
        const auto count=rest.size();
        if(!count||count>kMaxMotionNodes||curves.nodes.size()!=count||weights.size()!=count||
           clips.size()>kMaxMotionClips||curves.clips.size()!=clips.size())
            return fail("Invalid glTF cooked curve table counts");
        auto draft=std::make_shared<Impl>();draft->rest=rest;draft->clips=clips;draft->restMorph=weights;
        draft->transforms.resize(count);
        std::vector<std::vector<std::size_t>> children(count);
        std::vector<bool> used(count);
        for(std::size_t i=0;i<count;++i) {
            const auto& node=curves.nodes[i];const auto& pose=rest[i];
            if(pose.sourceId>=count||used[pose.sourceId]||pose.name.size()>4096||
               weights[i].size()>64||!std::all_of(weights[i].begin(),weights[i].end(),[](float v){return std::isfinite(v);}))
                return fail("Invalid glTF cooked node identity/weights");
            used[pose.sourceId]=true;
            const auto parent=pose.parentIndex;
            if(parent==UINT32_MAX)draft->order.push_back(i);
            else {if(parent>=count||parent==i)return fail("Invalid glTF cooked parent");children[parent].push_back(i);}
            auto& dst=draft->transforms[i];dst.translation=node.translation;dst.scale=node.scale;
            dst.rotation=node.rotation;dst.matrix=node.matrix;
            if(!std::all_of(dst.translation.begin(),dst.translation.end(),[](float v){return std::isfinite(v);})||
               !std::all_of(dst.scale.begin(),dst.scale.end(),[](float v){return std::isfinite(v);})||
               !ValidUnitQuaternion(dst.rotation))return fail("Invalid glTF cooked node TRS");
            if(node.matrix) {
                if(!std::all_of(pose.local.values.begin(),pose.local.values.end(),[](float v){return std::isfinite(v);})||
                   pose.local.at(0,3)!=0||pose.local.at(1,3)!=0||pose.local.at(2,3)!=0||pose.local.at(3,3)!=1)
                    return fail("Invalid glTF cooked fixed matrix");
                std::copy(pose.local.values.begin(),pose.local.values.end(),dst.fixed.begin());
            }
        }
        std::vector<std::size_t> depth(count,0);
        for(std::size_t cursor=0;cursor<draft->order.size();++cursor)
            for(auto i:children[draft->order[cursor]]) {
                if((depth[i]=depth[draft->order[cursor]]+1)>128)return fail("Cooked glTF hierarchy depth exceeded");
                draft->order.push_back(i);
            }
        if(draft->order.size()!=count)return fail("Cyclic cooked glTF hierarchy");
        std::vector<ImportedMotionNodeV1> reconstructed;
        if(!BuildMotionPose(*draft,draft->transforms,reconstructed))return fail("Invalid cooked glTF rest pose");
        for(std::size_t i=0;i<count;++i) {
            const auto& a=rest[i];const auto& b=reconstructed[i];
            if(a.local.values!=b.local.values||a.world.values!=b.world.values||a.geometryWorld.values!=b.geometryWorld.values)
                return fail("Cooked glTF rest matrix disagrees with authored TRS");
        }
        std::size_t budget=kMaxMotionKeys;
        for(std::size_t c=0;c<clips.size();++c) {
            const auto& metadata=clips[c];const auto& tracks=curves.clips[c];
            if(metadata.name.size()>4096||metadata.startSeconds!=0||!std::isfinite(metadata.durationSeconds)||
               metadata.durationSeconds<0||metadata.durationSeconds>3600||tracks.empty()||tracks.size()>kMaxMotionChannels)
                return fail("Invalid glTF cooked clip metadata");
            std::vector<std::array<bool,4>> seen(count);
            std::vector<MotionTrack> decoded;decoded.reserve(tracks.size());
            double duration=0;
            for(const auto& t:tracks) {
                const auto p=static_cast<std::size_t>(t.path),interpolation=static_cast<std::size_t>(t.interpolation);
                if(p>=4||interpolation>=4||(interpolation==3&&p!=2)||t.node>=count||seen[t.node][p]||
                   (p!=3&&draft->transforms[t.node].matrix))return fail("Invalid glTF cooked channel");
                seen[t.node][p]=true;
                const auto expectedWeights=p==3?weights[t.node].size():0;
                if(t.weightCount!=expectedWeights||(p==3&&!expectedWeights))
                    return fail("Invalid glTF cooked morph track width");
                const bool cubic=interpolation==2;
                const auto group=(cubic?3u:1u)*(expectedWeights?expectedWeights:1u);
                if(t.times.empty()||t.times.size()>budget||(cubic&&t.times.size()<2)||
                   t.times.size()>budget/group||t.values.size()!=t.times.size()*group||
                   t.values.size()>budget-t.times.size())return fail("Invalid glTF cooked key count");
                budget-=t.times.size()+t.values.size();
                MotionTrack out;
                out.node=t.node;out.weightCount=t.weightCount;
                out.path=static_cast<MotionPath>(t.path);out.interpolation=static_cast<MotionInterpolation>(t.interpolation);
                for(std::size_t k=0;k<t.times.size();++k) {
                    const auto time=t.times[k];
                    if(!std::isfinite(time)||time<0||time>3600||(k&&time<=t.times[k-1]))
                        return fail("Invalid glTF cooked key time");
                    if(interpolation==3&&!ValidUsdHalfScale(t.values[k]))return fail("Invalid cooked binary16 scale key");
                    if(p==1&&!ValidUnitQuaternion(t.values[cubic?3*k+1:k]))
                        return fail("Invalid glTF cooked rotation key");
                    out.times.push_back({time,0,0,0});
                }
                for(const auto& v:t.values)
                    if(!std::all_of(v.begin(),v.end(),[](float x){return std::isfinite(x);}))
                        return fail("Nonfinite glTF cooked key value");
                out.values=t.values;duration=std::max(duration,double(t.times.back()));
                decoded.push_back(std::move(out));
            }
            if(duration!=metadata.durationSeconds)return fail("Cooked glTF clip duration disagrees with tracks");
            draft->tracks.push_back(std::move(decoded));
        }
        impl_=std::move(draft);error.clear();return true;
    } catch(const std::exception&) {return fail("Cooked glTF curve allocation failed");}
}
bool GltfCurveSamplerV1::SamplePose(std::size_t clip,double seconds,
    std::vector<ImportedMotionNodeV1>& output,std::string& error) const {
    try {
        if(!impl_) {error="No cooked glTF curves loaded";return false;}
        return SampleMotion(*impl_,clip,seconds,output,error);
    } catch(const std::exception&) {error="Cooked glTF pose sample failed";return false;}
}
bool GltfCurveSamplerV1::SampleMorphWeights(std::size_t clip,double seconds,
    MorphWeightsV1& output,std::string& error) const {
    try {
        if(!impl_) {error="No cooked glTF curves loaded";return false;}
        return SampleWeights(*impl_,clip,seconds,output,error);
    } catch(const std::exception&) {error="Cooked glTF morph sample failed";return false;}
}

const char* GlbImportErrorMessage(GlbImportError error) noexcept {
    switch(error) {
    case GlbImportError::none: return "none";
    case GlbImportError::ioFailed: return "I/O failure";
    case GlbImportError::malformedContainer: return "malformed GLB container";
    case GlbImportError::malformedJson: return "malformed glTF JSON";
    case GlbImportError::unsupportedFeature: return "unsupported glTF feature";
    case GlbImportError::invalidReference: return "invalid glTF reference";
    case GlbImportError::inconsistentAttributes: return "inconsistent glTF attributes";
    case GlbImportError::allocationFailed: return "allocation failure";
    }
    return "unknown GLB import error";
}

} // namespace black
