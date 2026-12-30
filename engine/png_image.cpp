#include "png_image.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace black {
namespace {

constexpr std::array<std::uint8_t,8> kPngSignature{
    137,80,78,71,13,10,26,10};
constexpr std::size_t kMaxPngBytes=128u*1024u*1024u;
constexpr std::size_t kMaxDecodedBytes=64u*1024u*1024u;

std::uint32_t ReadBe32(const std::uint8_t* p) noexcept {
    return (static_cast<std::uint32_t>(p[0])<<24u) |
           (static_cast<std::uint32_t>(p[1])<<16u) |
           (static_cast<std::uint32_t>(p[2])<<8u) |
           static_cast<std::uint32_t>(p[3]);
}
std::uint16_t ReadBe16(const std::uint8_t* p) noexcept {
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(p[0])<<8u) |
        static_cast<std::uint16_t>(p[1]));
}

bool CheckedAdd(std::size_t a,std::size_t b,std::size_t& out) noexcept {
    if(a>(std::numeric_limits<std::size_t>::max)()-b) return false;
    out=a+b;
    return true;
}
bool CheckedMul(std::size_t a,std::size_t b,std::size_t& out) noexcept {
    if(a && b>(std::numeric_limits<std::size_t>::max)()/a) return false;
    out=a*b;
    return true;
}

std::uint32_t Crc32(std::span<const std::uint8_t> bytes) noexcept {
    std::uint32_t crc=0xffffffffu;
    for(std::uint8_t byte:bytes) {
        crc^=byte;
        for(int bit=0;bit<8;++bit)
            crc=(crc>>1u)^(0xedb88320u & (0u-(crc&1u)));
    }
    return crc^0xffffffffu;
}

std::uint32_t Adler32(std::span<const std::uint8_t> bytes) noexcept {
    constexpr std::uint32_t mod=65521u;
    std::uint32_t a=1u,b=0u;
    std::size_t cursor=0;
    while(cursor<bytes.size()) {
        const std::size_t end=(std::min)(bytes.size(),cursor+5552u);
        for(;cursor<end;++cursor) {
            a+=bytes[cursor];
            b+=a;
        }
        a%=mod;
        b%=mod;
    }
    return (b<<16u)|a;
}

class BitReader {
public:
    explicit BitReader(std::span<const std::uint8_t> bytes):bytes_(bytes){}

    bool ReadBits(unsigned count,std::uint32_t& value) noexcept {
        if(count>24u) return false;
        value=0u;
        for(unsigned i=0;i<count;++i) {
            if(byte_>=bytes_.size()) return false;
            const std::uint32_t bit=(bytes_[byte_]>>bit_)&1u;
            value|=bit<<i;
            if(++bit_==8u){bit_=0u;++byte_;}
        }
        return true;
    }

    bool AlignToByte() noexcept {
        if(bit_){bit_=0u;++byte_;}
        return byte_<=bytes_.size();
    }

    bool ReadAlignedU16(std::uint16_t& value) noexcept {
        if(bit_ || byte_+2u>bytes_.size()) return false;
        value=static_cast<std::uint16_t>(
            static_cast<std::uint16_t>(bytes_[byte_]) |
            (static_cast<std::uint16_t>(bytes_[byte_+1u])<<8u));
        byte_+=2u;
        return true;
    }

    bool CopyAligned(std::size_t count,std::vector<std::uint8_t>& output,
                     std::size_t cap) {
        if(bit_ || byte_>bytes_.size() || count>bytes_.size()-byte_ ||
           output.size()>cap || count>cap-output.size())
            return false;
        output.insert(output.end(),bytes_.begin()+static_cast<std::ptrdiff_t>(byte_),
                     bytes_.begin()+static_cast<std::ptrdiff_t>(byte_+count));
        byte_+=count;
        return true;
    }

    std::size_t ConsumedBytes() const noexcept {
        return byte_+(bit_?1u:0u);
    }

private:
    std::span<const std::uint8_t> bytes_;
    std::size_t byte_=0;
    unsigned bit_=0;
};

std::uint32_t ReverseBits(std::uint32_t code,unsigned length) noexcept {
    std::uint32_t reversed=0;
    for(unsigned i=0;i<length;++i) {
        reversed=(reversed<<1u)|(code&1u);
        code>>=1u;
    }
    return reversed;
}

class Huffman {
public:
    bool Build(std::span<const std::uint8_t> lengths) {
        for(auto& table:tables_) table.clear();
        maxBits_=0u;
        std::array<std::uint32_t,16> count{};
        std::size_t symbols=0;
        for(std::uint8_t length:lengths) {
            if(length>15u) return false;
            if(length){++count[length];++symbols;maxBits_=(std::max)(maxBits_,static_cast<unsigned>(length));}
        }
        if(!symbols) return false;

        // Reject oversubscribed trees. Incomplete trees are legal in DEFLATE
        // for degenerate one-symbol cases and are safe with exact lookups.
        int left=1;
        for(unsigned bits=1;bits<=15u;++bits) {
            left<<=1;
            left-=static_cast<int>(count[bits]);
            if(left<0) return false;
        }

        std::array<std::uint32_t,16> next{};
        std::uint32_t code=0u;
        for(unsigned bits=1;bits<=15u;++bits) {
            code=(code+count[bits-1u])<<1u;
            next[bits]=code;
            if(count[bits]) tables_[bits].assign(1u<<bits,-1);
        }
        for(std::size_t symbol=0;symbol<lengths.size();++symbol) {
            const unsigned length=lengths[symbol];
            if(!length) continue;
            const std::uint32_t canonical=next[length]++;
            if(canonical>=(1u<<length)) return false;
            const std::uint32_t reversed=ReverseBits(canonical,length);
            if(tables_[length][reversed]!=-1) return false;
            tables_[length][reversed]=static_cast<int>(symbol);
        }
        return true;
    }

    bool Decode(BitReader& bits,std::uint32_t& symbol) const noexcept {
        std::uint32_t code=0u;
        for(unsigned length=1;length<=maxBits_;++length) {
            std::uint32_t bit=0;
            if(!bits.ReadBits(1u,bit)) return false;
            code|=bit<<(length-1u);
            if(!tables_[length].empty() && code<tables_[length].size()) {
                const int found=tables_[length][code];
                if(found>=0) {
                    symbol=static_cast<std::uint32_t>(found);
                    return true;
                }
            }
        }
        return false;
    }

private:
    std::array<std::vector<int>,16> tables_{};
    unsigned maxBits_=0u;
};

bool BuildFixedTrees(Huffman& literals,Huffman& distances) {
    std::array<std::uint8_t,288> litLengths{};
    for(std::size_t i=0;i<=143u;++i) litLengths[i]=8u;
    for(std::size_t i=144u;i<=255u;++i) litLengths[i]=9u;
    for(std::size_t i=256u;i<=279u;++i) litLengths[i]=7u;
    for(std::size_t i=280u;i<=287u;++i) litLengths[i]=8u;
    std::array<std::uint8_t,32> distLengths{};
    distLengths.fill(5u);
    return literals.Build(litLengths) && distances.Build(distLengths);
}

bool BuildDynamicTrees(BitReader& bits,Huffman& literals,Huffman& distances) {
    std::uint32_t raw=0;
    if(!bits.ReadBits(5u,raw)) return false;
    const std::uint32_t hlit=raw+257u;
    if(hlit>286u) return false;
    if(!bits.ReadBits(5u,raw)) return false;
    const std::uint32_t hdist=raw+1u;
    if(hdist>32u) return false;
    if(!bits.ReadBits(4u,raw)) return false;
    const std::uint32_t hclen=raw+4u;
    if(hclen>19u) return false;

    constexpr std::array<std::uint8_t,19> order{
        16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    std::array<std::uint8_t,19> codeLengths{};
    for(std::uint32_t i=0;i<hclen;++i) {
        if(!bits.ReadBits(3u,raw)) return false;
        codeLengths[order[i]]=static_cast<std::uint8_t>(raw);
    }
    Huffman codeTree;
    if(!codeTree.Build(codeLengths)) return false;

    std::vector<std::uint8_t> combined;
    combined.reserve(static_cast<std::size_t>(hlit+hdist));
    while(combined.size()<static_cast<std::size_t>(hlit+hdist)) {
        std::uint32_t symbol=0;
        if(!codeTree.Decode(bits,symbol)) return false;
        if(symbol<=15u) {
            combined.push_back(static_cast<std::uint8_t>(symbol));
            continue;
        }
        std::uint32_t repeat=0,extra=0;
        std::uint8_t value=0;
        if(symbol==16u) {
            if(combined.empty() || !bits.ReadBits(2u,extra)) return false;
            repeat=extra+3u;
            value=combined.back();
        } else if(symbol==17u) {
            if(!bits.ReadBits(3u,extra)) return false;
            repeat=extra+3u;
        } else if(symbol==18u) {
            if(!bits.ReadBits(7u,extra)) return false;
            repeat=extra+11u;
        } else return false;
        if(repeat>static_cast<std::size_t>(hlit+hdist)-combined.size())
            return false;
        combined.insert(combined.end(),repeat,value);
    }

    std::array<std::uint8_t,288> litLengths{};
    std::array<std::uint8_t,32> distLengths{};
    for(std::uint32_t i=0;i<hlit;++i) litLengths[i]=combined[i];
    for(std::uint32_t i=0;i<hdist;++i) distLengths[i]=combined[hlit+i];
    if(!litLengths[256u] || !literals.Build(litLengths)) return false;
    // RFC 1951 section 3.2.7 permits a single zero-bit distance code
    // for a literal-only block. Leave the distance decoder empty: any
    // length/distance symbol still fails its exact Decode lookup.
    if(hdist==1u && distLengths[0]==0u) return true;
    return distances.Build(distLengths);
}

bool InflateCompressedBlock(BitReader& bits,const Huffman& literals,
                            const Huffman& distances,
                            std::vector<std::uint8_t>& output,
                            std::size_t cap) {
    constexpr std::array<std::uint16_t,29> lengthBase{
        3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,
        99,115,131,163,195,227,258};
    constexpr std::array<std::uint8_t,29> lengthExtra{
        0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    constexpr std::array<std::uint16_t,30> distanceBase{
        1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,
        1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    constexpr std::array<std::uint8_t,30> distanceExtra{
        0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,
        12,12,13,13};

    for(;;) {
        std::uint32_t symbol=0;
        if(!literals.Decode(bits,symbol)) return false;
        if(symbol<256u) {
            if(output.size()>=cap) return false;
            output.push_back(static_cast<std::uint8_t>(symbol));
            continue;
        }
        if(symbol==256u) return true;
        if(symbol<257u || symbol>285u) return false;

        const std::size_t lengthIndex=symbol-257u;
        std::uint32_t extra=0;
        if(!bits.ReadBits(lengthExtra[lengthIndex],extra)) return false;
        const std::size_t length=
            static_cast<std::size_t>(lengthBase[lengthIndex])+extra;

        std::uint32_t distanceSymbol=0;
        if(!distances.Decode(bits,distanceSymbol) || distanceSymbol>=30u)
            return false;
        if(!bits.ReadBits(distanceExtra[distanceSymbol],extra)) return false;
        const std::size_t distance=
            static_cast<std::size_t>(distanceBase[distanceSymbol])+extra;
        if(!distance || distance>output.size() ||
           output.size()>cap || length>cap-output.size())
            return false;

        const std::size_t start=output.size()-distance;
        for(std::size_t i=0;i<length;++i)
            output.push_back(output[start+(i%distance)]);
    }
}

bool InflateDeflate(std::span<const std::uint8_t> compressed,
                    std::vector<std::uint8_t>& output,
                    std::size_t expectedBytes) {
    BitReader bits(compressed);
    std::vector<std::uint8_t> candidate;
    candidate.reserve(expectedBytes);
    bool final=false;
    while(!final) {
        std::uint32_t raw=0;
        if(!bits.ReadBits(1u,raw)) return false;
        final=raw!=0u;
        if(!bits.ReadBits(2u,raw)) return false;
        const std::uint32_t type=raw;
        if(type==0u) {
            if(!bits.AlignToByte()) return false;
            std::uint16_t length=0,complement=0;
            if(!bits.ReadAlignedU16(length) || !bits.ReadAlignedU16(complement) ||
               static_cast<std::uint16_t>(length^0xffffu)!=complement ||
               !bits.CopyAligned(length,candidate,expectedBytes))
                return false;
            continue;
        }
        if(type==3u) return false;
        Huffman literals,distances;
        if(type==1u) {
            if(!BuildFixedTrees(literals,distances)) return false;
        } else {
            if(!BuildDynamicTrees(bits,literals,distances)) return false;
        }
        if(!InflateCompressedBlock(bits,literals,distances,candidate,expectedBytes))
            return false;
    }
    if(candidate.size()!=expectedBytes ||
       bits.ConsumedBytes()!=compressed.size())
        return false;
    output=std::move(candidate);
    return true;
}

PngDecodeError InflateZlib(std::span<const std::uint8_t> zlib,
                           std::vector<std::uint8_t>& output,
                           std::size_t expectedBytes) {
    if(zlib.size()<6u) return PngDecodeError::malformed;
    const std::uint8_t cmf=zlib[0],flg=zlib[1];
    if((cmf&0x0fu)!=8u || (cmf>>4u)>7u ||
       ((static_cast<std::uint32_t>(cmf)<<8u)|flg)%31u ||
       (flg&0x20u))
        return PngDecodeError::malformed;
    const std::uint32_t expectedAdler=ReadBe32(zlib.data()+zlib.size()-4u);
    std::vector<std::uint8_t> candidate;
    if(!InflateDeflate(zlib.subspan(2u,zlib.size()-6u),candidate,expectedBytes))
        return PngDecodeError::malformed;
    if(Adler32(candidate)!=expectedAdler)
        return PngDecodeError::checksumMismatch;
    output=std::move(candidate);
    return PngDecodeError::none;
}

std::uint8_t Paeth(std::uint8_t a,std::uint8_t b,std::uint8_t c) noexcept {
    const int ai=a,bi=b,ci=c;
    const int p=ai+bi-ci;
    const int pa=std::abs(p-ai),pb=std::abs(p-bi),pc=std::abs(p-ci);
    if(pa<=pb && pa<=pc) return a;
    if(pb<=pc) return b;
    return c;
}

PngDecodeResult Fail(PngDecodeError code,std::size_t offset,
                     std::string_view message,std::string& error) {
    PngDecodeResult result;
    result.error=code;
    result.byteOffset=offset;
    error.assign(message);
    return result;
}

} // namespace

PngDecodeResult DecodePngRgba8V1(
    std::span<const std::uint8_t> png,
    DecodedImageRgba8V1& output,
    std::string& error) {
    try {
        if(png.size()<kPngSignature.size()+12u || png.size()>kMaxPngBytes ||
           !std::equal(kPngSignature.begin(),kPngSignature.end(),png.begin()))
            return Fail(PngDecodeError::malformed,0,"DecodePngRgba8V1: invalid PNG signature/size",error);

        std::uint32_t width=0,height=0;
        std::uint8_t bitDepth=0,colorType=0;
        bool sawIHDR=false,sawPLTE=false,sawTRNS=false,sawIDAT=false,sawIEND=false;
        bool idatEnded=false;
        std::vector<std::uint8_t> palette;
        std::vector<std::uint8_t> transparency;
        std::vector<std::uint8_t> idat;

        std::size_t cursor=8u;
        while(cursor<png.size()) {
            if(png.size()-cursor<12u)
                return Fail(PngDecodeError::malformed,cursor,"DecodePngRgba8V1: truncated chunk",error);
            const std::uint32_t length=ReadBe32(png.data()+cursor);
            const std::size_t typeOffset=cursor+4u;
            const std::size_t dataOffset=cursor+8u;
            std::size_t crcOffset=0,next=0;
            if(!CheckedAdd(dataOffset,length,crcOffset) ||
               !CheckedAdd(crcOffset,4u,next) || next>png.size())
                return Fail(PngDecodeError::malformed,cursor,"DecodePngRgba8V1: chunk exceeds input",error);
            const std::span<const std::uint8_t> typeAndData(
                png.data()+typeOffset,4u+static_cast<std::size_t>(length));
            if(Crc32(typeAndData)!=ReadBe32(png.data()+crcOffset))
                return Fail(PngDecodeError::checksumMismatch,crcOffset,"DecodePngRgba8V1: PNG chunk CRC mismatch",error);

            const char t0=static_cast<char>(png[typeOffset]);
            const char t1=static_cast<char>(png[typeOffset+1u]);
            const char t2=static_cast<char>(png[typeOffset+2u]);
            const char t3=static_cast<char>(png[typeOffset+3u]);
            const auto isType=[&](char a,char b,char c,char d) {
                return t0==a&&t1==b&&t2==c&&t3==d;
            };

            if(!sawIHDR && !isType('I','H','D','R'))
                return Fail(PngDecodeError::malformed,cursor,"DecodePngRgba8V1: IHDR must be first",error);

            if(isType('I','H','D','R')) {
                if(sawIHDR || length!=13u)
                    return Fail(PngDecodeError::malformed,cursor,"DecodePngRgba8V1: invalid duplicate IHDR",error);
                sawIHDR=true;
                width=ReadBe32(png.data()+dataOffset);
                height=ReadBe32(png.data()+dataOffset+4u);
                bitDepth=png[dataOffset+8u];
                colorType=png[dataOffset+9u];
                const std::uint8_t compression=png[dataOffset+10u];
                const std::uint8_t filter=png[dataOffset+11u];
                const std::uint8_t interlace=png[dataOffset+12u];
                if(!width || !height || width>8192u || height>8192u)
                    return Fail(PngDecodeError::malformed,dataOffset,"DecodePngRgba8V1: invalid dimensions",error);
                if(bitDepth!=8u ||
                   (colorType!=0u&&colorType!=2u&&colorType!=3u&&
                    colorType!=4u&&colorType!=6u) ||
                   compression!=0u || filter!=0u || interlace!=0u)
                    return Fail(PngDecodeError::unsupported,dataOffset,"DecodePngRgba8V1: only non-interlaced 8-bit PNG color types 0/2/3/4/6 are supported",error);
            } else if(isType('P','L','T','E')) {
                if(sawPLTE || sawIDAT || !length || length%3u || length>768u ||
                   colorType==0u || colorType==4u)
                    return Fail(PngDecodeError::malformed,cursor,"DecodePngRgba8V1: invalid PLTE",error);
                sawPLTE=true;
                palette.assign(png.begin()+static_cast<std::ptrdiff_t>(dataOffset),
                               png.begin()+static_cast<std::ptrdiff_t>(crcOffset));
            } else if(isType('t','R','N','S')) {
                if(sawTRNS || sawIDAT || colorType==4u || colorType==6u)
                    return Fail(PngDecodeError::malformed,cursor,"DecodePngRgba8V1: invalid tRNS placement/color type",error);
                if((colorType==0u && length!=2u) ||
                   (colorType==2u && length!=6u) ||
                   (colorType==3u && (!sawPLTE || length>palette.size()/3u)))
                    return Fail(PngDecodeError::malformed,cursor,"DecodePngRgba8V1: invalid tRNS payload",error);
                sawTRNS=true;
                transparency.assign(png.begin()+static_cast<std::ptrdiff_t>(dataOffset),
                                    png.begin()+static_cast<std::ptrdiff_t>(crcOffset));
            } else if(isType('I','D','A','T')) {
                if(idatEnded)
                    return Fail(PngDecodeError::malformed,cursor,"DecodePngRgba8V1: IDAT chunks must be consecutive",error);
                if(colorType==3u && !sawPLTE)
                    return Fail(PngDecodeError::malformed,cursor,"DecodePngRgba8V1: indexed PNG requires PLTE before IDAT",error);
                sawIDAT=true;
                if(idat.size()>kMaxPngBytes ||
                   static_cast<std::size_t>(length)>kMaxPngBytes-idat.size())
                    return Fail(PngDecodeError::malformed,cursor,"DecodePngRgba8V1: compressed payload too large",error);
                idat.insert(idat.end(),
                            png.begin()+static_cast<std::ptrdiff_t>(dataOffset),
                            png.begin()+static_cast<std::ptrdiff_t>(crcOffset));
            } else if(isType('I','E','N','D')) {
                if(length || !sawIDAT || sawIEND)
                    return Fail(PngDecodeError::malformed,cursor,"DecodePngRgba8V1: invalid IEND",error);
                sawIEND=true;
                cursor=next;
                if(cursor!=png.size())
                    return Fail(PngDecodeError::malformed,cursor,"DecodePngRgba8V1: trailing bytes after IEND",error);
                break;
            } else {
                if(sawIDAT) idatEnded=true;
                // PNG critical chunks have bit 5 clear in the first type byte.
                if((static_cast<unsigned char>(t0)&0x20u)==0u)
                    return Fail(PngDecodeError::unsupported,cursor,"DecodePngRgba8V1: unknown critical PNG chunk",error);
            }
            if(sawIDAT && !isType('I','D','A','T')) idatEnded=true;
            cursor=next;
        }
        if(!sawIHDR || !sawIDAT || !sawIEND || idat.empty())
            return Fail(PngDecodeError::malformed,cursor,"DecodePngRgba8V1: incomplete PNG",error);

        std::size_t channels=0;
        switch(colorType) {
        case 0: channels=1u; break;
        case 2: channels=3u; break;
        case 3: channels=1u; break;
        case 4: channels=2u; break;
        case 6: channels=4u; break;
        default: return Fail(PngDecodeError::unsupported,0,"DecodePngRgba8V1: unsupported color type",error);
        }
        std::size_t rowBytes=0,scanlineBytes=0,decodedBytes=0,pixelCount=0,rgbaBytes=0;
        if(!CheckedMul(width,channels,rowBytes) ||
           !CheckedAdd(rowBytes,1u,scanlineBytes) ||
           !CheckedMul(scanlineBytes,height,decodedBytes) ||
           !CheckedMul(width,height,pixelCount) ||
           !CheckedMul(pixelCount,4u,rgbaBytes) ||
           decodedBytes>kMaxDecodedBytes || rgbaBytes>kMaxDecodedBytes)
            return Fail(PngDecodeError::malformed,0,"DecodePngRgba8V1: decoded image exceeds bounded size",error);

        std::vector<std::uint8_t> filtered;
        const auto inflateError=InflateZlib(idat,filtered,decodedBytes);
        if(inflateError!=PngDecodeError::none) {
            return Fail(inflateError,0,
                        inflateError==PngDecodeError::checksumMismatch
                            ? "DecodePngRgba8V1: zlib Adler32 mismatch"
                            : "DecodePngRgba8V1: invalid zlib/DEFLATE structure or decoded size",
                        error);
        }

        std::vector<std::uint8_t> raw(rowBytes*height);
        for(std::size_t y=0;y<height;++y) {
            const std::size_t srcRow=y*scanlineBytes;
            const std::uint8_t filter=filtered[srcRow];
            if(filter>4u)
                return Fail(PngDecodeError::malformed,srcRow,"DecodePngRgba8V1: invalid scanline filter",error);
            const std::uint8_t* source=filtered.data()+srcRow+1u;
            std::uint8_t* destination=raw.data()+y*rowBytes;
            const std::uint8_t* previous=y?raw.data()+(y-1u)*rowBytes:nullptr;
            for(std::size_t x=0;x<rowBytes;++x) {
                const std::uint8_t left=x>=channels?destination[x-channels]:0u;
                const std::uint8_t up=previous?previous[x]:0u;
                const std::uint8_t upperLeft=
                    previous&&x>=channels?previous[x-channels]:0u;
                std::uint8_t predictor=0u;
                switch(filter) {
                case 0: predictor=0u; break;
                case 1: predictor=left; break;
                case 2: predictor=up; break;
                case 3: predictor=static_cast<std::uint8_t>(
                            (static_cast<unsigned>(left)+up)/2u); break;
                case 4: predictor=Paeth(left,up,upperLeft); break;
                default: break;
                }
                destination[x]=static_cast<std::uint8_t>(
                    static_cast<unsigned>(source[x])+predictor);
            }
        }

        if(colorType==0u && sawTRNS && ReadBe16(transparency.data())>255u)
            return Fail(PngDecodeError::malformed,0,"DecodePngRgba8V1: grayscale tRNS sample exceeds bit depth",error);
        if(colorType==2u && sawTRNS &&
           (ReadBe16(transparency.data())>255u ||
            ReadBe16(transparency.data()+2u)>255u ||
            ReadBe16(transparency.data()+4u)>255u))
            return Fail(PngDecodeError::malformed,0,"DecodePngRgba8V1: truecolor tRNS sample exceeds bit depth",error);

        DecodedImageRgba8V1 candidate;
        candidate.width=width;
        candidate.height=height;
        candidate.rgba.resize(rgbaBytes);
        for(std::size_t i=0;i<pixelCount;++i) {
            const std::uint8_t* src=raw.data()+i*channels;
            std::uint8_t r=0,g=0,b=0,a=255;
            switch(colorType) {
            case 0:
                r=g=b=src[0];
                if(sawTRNS && src[0]==static_cast<std::uint8_t>(ReadBe16(transparency.data())))
                    a=0;
                break;
            case 2:
                r=src[0];g=src[1];b=src[2];
                if(sawTRNS &&
                   r==static_cast<std::uint8_t>(ReadBe16(transparency.data())) &&
                   g==static_cast<std::uint8_t>(ReadBe16(transparency.data()+2u)) &&
                   b==static_cast<std::uint8_t>(ReadBe16(transparency.data()+4u)))
                    a=0;
                break;
            case 3: {
                const std::size_t index=src[0];
                const std::size_t paletteEntries=palette.size()/3u;
                if(index>=paletteEntries)
                    return Fail(PngDecodeError::malformed,0,"DecodePngRgba8V1: palette index out of range",error);
                r=palette[index*3u];
                g=palette[index*3u+1u];
                b=palette[index*3u+2u];
                if(index<transparency.size()) a=transparency[index];
                break;
            }
            case 4:
                r=g=b=src[0];a=src[1];break;
            case 6:
                r=src[0];g=src[1];b=src[2];a=src[3];break;
            default: break;
            }
            candidate.rgba[i*4u]=r;
            candidate.rgba[i*4u+1u]=g;
            candidate.rgba[i*4u+2u]=b;
            candidate.rgba[i*4u+3u]=a;
        }

        output=std::move(candidate);
        error.clear();
        return {};
    } catch(const std::bad_alloc&) {
        return Fail(PngDecodeError::allocationFailed,0,"DecodePngRgba8V1: allocation failed",error);
    }
}

const char* PngDecodeErrorMessage(PngDecodeError error) noexcept {
    switch(error) {
    case PngDecodeError::none: return "none";
    case PngDecodeError::malformed: return "malformed PNG";
    case PngDecodeError::unsupported: return "unsupported PNG feature";
    case PngDecodeError::checksumMismatch: return "PNG/zlib checksum mismatch";
    case PngDecodeError::allocationFailed: return "allocation failure";
    }
    return "unknown PNG decode error";
}

} // namespace black
