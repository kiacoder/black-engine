#include "png_image.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

void AppendBe32(std::vector<std::uint8_t>& out,std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>(value>>24u));
    out.push_back(static_cast<std::uint8_t>(value>>16u));
    out.push_back(static_cast<std::uint8_t>(value>>8u));
    out.push_back(static_cast<std::uint8_t>(value));
}
std::uint32_t Crc32(std::span<const std::uint8_t> bytes) {
    std::uint32_t crc=0xffffffffu;
    for(std::uint8_t byte:bytes) {
        crc^=byte;
        for(int bit=0;bit<8;++bit)
            crc=(crc>>1u)^(0xedb88320u & (0u-(crc&1u)));
    }
    return crc^0xffffffffu;
}
std::uint32_t Adler32(std::span<const std::uint8_t> bytes) {
    constexpr std::uint32_t mod=65521u;
    std::uint32_t a=1,b=0;
    for(std::uint8_t byte:bytes){a=(a+byte)%mod;b=(b+a)%mod;}
    return (b<<16u)|a;
}
void AppendChunk(std::vector<std::uint8_t>& png,std::string_view type,
                 std::span<const std::uint8_t> data) {
    AppendBe32(png,static_cast<std::uint32_t>(data.size()));
    const std::size_t start=png.size();
    for(char c:type) png.push_back(static_cast<std::uint8_t>(c));
    png.insert(png.end(),data.begin(),data.end());
    AppendBe32(png,Crc32(std::span<const std::uint8_t>(
        png.data()+start,4u+data.size())));
}
std::vector<std::uint8_t> ZlibStored(std::span<const std::uint8_t> raw) {
    std::vector<std::uint8_t> z{0x78u,0x01u};
    std::size_t cursor=0;
    do {
        const std::size_t remain=raw.size()-cursor;
        const std::uint16_t length=static_cast<std::uint16_t>(
            (std::min)(remain,static_cast<std::size_t>(65535u)));
        const bool final=cursor+length==raw.size();
        z.push_back(final?0x01u:0x00u); // byte-aligned BFINAL + stored BTYPE
        z.push_back(static_cast<std::uint8_t>(length));
        z.push_back(static_cast<std::uint8_t>(length>>8u));
        const std::uint16_t inv=static_cast<std::uint16_t>(~length);
        z.push_back(static_cast<std::uint8_t>(inv));
        z.push_back(static_cast<std::uint8_t>(inv>>8u));
        z.insert(z.end(),raw.begin()+static_cast<std::ptrdiff_t>(cursor),
                 raw.begin()+static_cast<std::ptrdiff_t>(cursor+length));
        cursor+=length;
    } while(cursor<raw.size());
    AppendBe32(z,Adler32(raw));
    return z;
}
std::vector<std::uint8_t> MakePng(
    std::uint32_t width,std::uint32_t height,std::uint8_t colorType,
    std::span<const std::uint8_t> zlib,
    std::span<const std::uint8_t> palette={},
    std::span<const std::uint8_t> transparency={},
    std::uint8_t interlace=0u) {
    std::vector<std::uint8_t> png{137,80,78,71,13,10,26,10};
    std::array<std::uint8_t,13> ihdr{
        static_cast<std::uint8_t>(width>>24u),
        static_cast<std::uint8_t>(width>>16u),
        static_cast<std::uint8_t>(width>>8u),
        static_cast<std::uint8_t>(width),
        static_cast<std::uint8_t>(height>>24u),
        static_cast<std::uint8_t>(height>>16u),
        static_cast<std::uint8_t>(height>>8u),
        static_cast<std::uint8_t>(height),
        8u,colorType,0u,0u,interlace};
    AppendChunk(png,"IHDR",ihdr);
    if(!palette.empty()) AppendChunk(png,"PLTE",palette);
    if(!transparency.empty()) AppendChunk(png,"tRNS",transparency);
    AppendChunk(png,"IDAT",zlib);
    AppendChunk(png,"IEND",{});
    return png;
}
std::uint8_t Paeth(std::uint8_t a,std::uint8_t b,std::uint8_t c) {
    const int p=int(a)+int(b)-int(c);
    const int pa=std::abs(p-int(a)),pb=std::abs(p-int(b)),pc=std::abs(p-int(c));
    return pa<=pb&&pa<=pc?a:(pb<=pc?b:c);
}
std::vector<std::uint8_t> FilteredRgbaFixture(
    std::uint32_t width,std::uint32_t height,
    std::vector<std::uint8_t>& expected) {
    constexpr std::size_t bpp=4u;
    std::vector<std::uint8_t> filtered;
    expected.resize(static_cast<std::size_t>(width)*height*bpp);
    std::vector<std::uint8_t> previous(width*bpp,0u),row(width*bpp);
    for(std::uint32_t y=0;y<height;++y) {
        for(std::uint32_t x=0;x<width;++x) {
            const std::size_t at=x*bpp;
            row[at]=static_cast<std::uint8_t>(x*31u+y*17u);
            row[at+1u]=static_cast<std::uint8_t>(x*7u+y*59u);
            row[at+2u]=static_cast<std::uint8_t>(x*83u+y*13u);
            row[at+3u]=static_cast<std::uint8_t>(255u-(x*9u+y*5u));
        }
        std::copy(row.begin(),row.end(),
                  expected.begin()+static_cast<std::ptrdiff_t>(y*width*bpp));
        const std::uint8_t filter=static_cast<std::uint8_t>(y%5u);
        filtered.push_back(filter);
        for(std::size_t x=0;x<row.size();++x) {
            const std::uint8_t left=x>=bpp?row[x-bpp]:0u;
            const std::uint8_t up=previous[x];
            const std::uint8_t upperLeft=x>=bpp?previous[x-bpp]:0u;
            std::uint8_t predictor=0u;
            if(filter==1u) predictor=left;
            else if(filter==2u) predictor=up;
            else if(filter==3u) predictor=static_cast<std::uint8_t>(
                (static_cast<unsigned>(left)+up)/2u);
            else if(filter==4u) predictor=Paeth(left,up,upperLeft);
            filtered.push_back(static_cast<std::uint8_t>(
                static_cast<unsigned>(row[x])-predictor));
        }
        previous=row;
    }
    return filtered;
}
std::vector<std::uint8_t> Hex(std::string_view hex) {
    const auto nibble=[](char c)->int {
        if(c>='0'&&c<='9')return c-'0';
        if(c>='a'&&c<='f')return 10+c-'a';
        if(c>='A'&&c<='F')return 10+c-'A';
        return -1;
    };
    std::vector<std::uint8_t> bytes;
    int high=-1;
    for(char c:hex) {
        const int n=nibble(c);
        if(n<0) continue;
        if(high<0) high=n;
        else {bytes.push_back(static_cast<std::uint8_t>((high<<4)|n));high=-1;}
    }
    return bytes;
}
std::vector<std::uint8_t> ExpectedPattern(std::uint32_t width,std::uint32_t height) {
    std::vector<std::uint8_t> out;
    out.reserve(static_cast<std::size_t>(width)*height*4u);
    for(std::uint32_t y=0;y<height;++y)
        for(std::uint32_t x=0;x<width;++x) {
            out.push_back(static_cast<std::uint8_t>(x*37u+y*11u));
            out.push_back(static_cast<std::uint8_t>(x*13u+y*53u));
            out.push_back(static_cast<std::uint8_t>(x*97u+y*7u));
            out.push_back((x+y)%3u?255u:128u);
        }
    return out;
}

} // namespace

int main() {
    int failures=0;
    const auto check=[&](bool condition,const char* label) {
        if(!condition){++failures;std::cerr<<"FAIL: "<<label<<"\n";}
    };
    std::string error;
    black::DecodedImageRgba8V1 decoded;

    // Stored DEFLATE plus every PNG scanline filter.
    std::vector<std::uint8_t> expected;
    const auto filtered=FilteredRgbaFixture(5u,5u,expected);
    const auto stored=ZlibStored(filtered);
    const auto filteredPng=MakePng(5u,5u,6u,stored);
    auto result=black::DecodePngRgba8V1(filteredPng,decoded,error);
    check(result && error.empty() && decoded.width==5u && decoded.height==5u &&
          decoded.rgba==expected,
          "stored DEFLATE and PNG filters 0/1/2/3/4 decode exactly");

    // Fixed-Huffman zlib stream generated from a 2x2 RGBA filter-0 image.
    const auto fixed=Hex("7801636060606850e54dfccfc06dcafedfc029e33f0021f50532");
    const auto fixedPng=MakePng(2u,2u,6u,fixed);
    const std::vector<std::uint8_t> fixedExpected{
        0,0,0,128, 37,13,97,255, 11,53,7,255, 48,66,104,255};
    result=black::DecodePngRgba8V1(fixedPng,decoded,error);
    check(result && decoded.rgba==fixedExpected,
          "fixed-Huffman DEFLATE block decodes exactly");

    // Dynamic-Huffman zlib stream generated from a 16x16 RGBA filter-0 image.
    const auto dynamic=Hex(R"HEX(
78 9c 05 c1 0d 38 d4 07 1c 07 f0 bf b3 c9 29 61
f3 56 d1 cb 90 e6 4c 39 91 ab e4 e5 29 f4 72 67
cd eb d3 dd a3 dc ad e5 34 c2 f2 56 e1 b7 bc 64
61 cc 29 73 45 d8 e4 a5 42 9b b7 d6 99 c6 55 eb
2c 75 b7 55 b4 bc 3d f3 d6 42 2d 64 63 f3 dd e7
c3 30 0c 43 36 fa 61 d8 b3 b2 03 c7 6c ad a8 70
73 3a 6e 78 8e a0 5f e0 4d da c2 2a 6c 08 d7 05
3f 4e 4a b1 a7 55 28 ca e3 40 71 31 87 86 6a 26
a1 d3 2c 00 a7 b3 9e 98 a5 ce 4b b0 c9 2b 1c 81
7e f7 e8 84 c8 0e 97 a4 d9 50 c6 4f d0 f3 34 3e
96 e7 d7 c1 a9 c4 80 42 6a a3 91 dc a2 46 85 92
4b 77 d5 32 4c f4 cf c0 e8 45 20 b9 fc dd 0c c6
34 62 39 b6 25 1c a3 43 e9 0f 91 f1 95 23 6a 4b
0b e8 c1 95 69 cc b4 06 60 c5 ed 26 da a1 31 85
64 20 01 59 13 3d 74 ed 1f 1e 34 3a 72 cc bd bb
40 16 6b 45 f0 fc a0 0d cc ba 4b 26 e4 7d 35 1e
47 6f 3c 41 fe 1d 57 6a fa b5 18 4f 07 e7 81 49
21 59 cf 2b b0 7b 89 25 a2 8c 53 48 b6 6e 00 ad
0e 1e e8 db 56 4e 2c 5f 16 6c 03 25 d8 27 56 12
63 ff 9b 05 f6 0f 25 23 7e aa 9f 2e 2c b8 e3 96
6e 19 46 4c b4 48 ef 3d 31 36 6e ec 44 c0 76 6b
4a da 9d 81 d2 a0 51 74 4a 7c 68 3c ba 1a fa c9
6c 70 cf 46 50 70 51 17 98 2d 6c 2b 88 4c d3 e9
73 ab 11 5c de e4 8d 2e b7 2a 7a b5 47 17 26 c1
52 6c fd 58 45 07 63 38 48 4f c9 41 4d f6 24 75
7f 2d c0 74 65 3d cc bf 33 24 b7 f6 18 88 7f d1
80 f1 da 61 47 47 f6 66 23 27 64 02 d7 0f f3 e9
71 6c 1d 16 52 0d b0 36 27 9a 76 15 ab 11 71 99
8b bc ef 65 d4 78 6b 06 bd f7 03 b1 f8 b4 99 ac
c6 cc e0 3b 93 88 48 ad 5e 62 f8 9f 39 22 96 0a
50 94 3b 4d 0a 79 00 86 aa 9a a0 d3 68 4a 9c 9f
12 f0 61 77 0f e2 7e e7 91 7c 5c 8e f6 d9 05 0c
b3 44 c4 36 68 83 83 c5 6a f8 bf 9f 4a 89 2e 83
60 42 aa 5d 91 dc 54 4c 15 1d f3 b8 fb 40 88 89
67 0a 32 7a 6e 09 97 37 29 10 6a 0f 10 19 7a a0
d2 b2 1c 2a 3b 16 bd dc 22 81 f1 4e 25 78 fb 6d
28 34 34 13 69 47 c7 c0 48 fa dc 29 eb cf 32 5c
9b d3 82 e6 2d 31 cd 19 75 c2 62 b5 35 3c 39 19
f4 89 eb 28 b2 77 f9 a0 e1 a3 6a 7a 74 90 8d f9
4f 23 b0 26 a9 8b 76 66 da 43 2a cb c5 97 65 53
c4 44 bd e3 0d d9 9a 2a b4 da eb 52 1f 4f 0a 96
b7 0a b6 fe 1c da 77 28 07 31 91 93 38 7f 42 40
37 cf d4 63 b0 d0 10 6f 97 c7 90 5d 9d 06 7e 37
9d 70 fc e7 42 2a 7e 34 0b 26 c9 87 8f d2 80 3a
ea 0c 33 c0 78 54 34 f4 4f aa 89 9b c5 45 f0 39
19 4e 55 cc 50 79 7d 20 ee 28 9a f1 e2 9e 19 19
3e 4e 84 f3 1f bd 38 f0 6a 2b a5 fe 77 01 df ea
fd 0b 26 fd 54 00 d5 7c d1 84 ee f3 a6 98 fe 26
81 cc 1b 7a e0 d6 c6 83 58 25 a7 33 4f 16 70 75
58 04 f5 5f 6d f4 66 71 35 56 2d 4d 85 87 f9 20
1d b6 f1 c4 59 6e 05 ea dd b5 89 c9 bb 2e 44 e3
8f 0a f4 76 59 d2 62 4f 0a ac 46 06 e0 fb da 83
22 51 8e 82 65 2c b4 ac 90 d0 b3 f5 4a 68 39 d9
60 bd 47 26 ed e5 8f 21 fa 80 2f ce 1d a9 a1 1f
8e eb 81 91 8f 8a d1 3e dd 49 c3 8c 35 d8 fa 19
70 58 39 4a fe b6 3e 48 dc 5c 8d 12 4f 36 75 08
22 30 26 ec c2 b2 70 7b 72 8c cb 45 d0 e9 29 9c
cc f3 a3 b2 8b 0d b8 5d 63 04 a6 72 95 94 54 1b
54 78 e9 cc 81 b1 57 0e f1 fc 26 11 2a 12 20 4d
5a 4f d5 f1 86 b8 9f 16 83 d7 f9 1a 32 2b 71 c2
f6 da 42 84 b5 cc 52 a6 32 08 57 d4 2d 78 d8 6f
4e ff 03 cd 50 4b 75
)HEX");
    const auto dynamicPng=MakePng(16u,16u,6u,dynamic);
    result=black::DecodePngRgba8V1(dynamicPng,decoded,error);
    const auto dynamicExpected=ExpectedPattern(16u,16u);
    if(!result) {
        std::cerr<<"dynamic decode error="<<black::PngDecodeErrorMessage(result.error)
                 <<" detail=\""<<error<<"\" offset="<<result.byteOffset<<"\n";
    } else if(decoded.rgba!=dynamicExpected) {
        std::size_t mismatch=0;
        while(mismatch<decoded.rgba.size() && mismatch<dynamicExpected.size() &&
              decoded.rgba[mismatch]==dynamicExpected[mismatch]) ++mismatch;
        std::cerr<<"dynamic pixel mismatch at byte "<<mismatch
                 <<" decodedBytes="<<decoded.rgba.size()
                 <<" expectedBytes="<<dynamicExpected.size();
        if(mismatch<decoded.rgba.size() && mismatch<dynamicExpected.size())
            std::cerr<<" actual="<<int(decoded.rgba[mismatch])
                     <<" expected="<<int(dynamicExpected[mismatch]);
        std::cerr<<"\n";
    }
    check(result && decoded.rgba==dynamicExpected,
          "dynamic-Huffman DEFLATE block decodes exactly");

    // RFC 1951 literal-only dynamic block with a single zero-bit distance
    // code. Independent zlib decoding yields filter 0 followed by 1,2.
    const auto literalOnly=Hex("780105800104000000400e00000000000000000000000000000000000000000000000000000000000000c20600070004");
    const auto literalPng=MakePng(2u,1u,0u,literalOnly);
    result=black::DecodePngRgba8V1(literalPng,decoded,error);
    check(result && error.empty() && decoded.width==2u && decoded.height==1u &&
          decoded.rgba==std::vector<std::uint8_t>({1,1,1,255,2,2,2,255}),
          "literal-only dynamic block without distance symbols decodes exactly");

    // Indexed color + tRNS alpha.
    const std::vector<std::uint8_t> indexedRaw{0u,0u,1u}; // filter0, indexes
    const auto indexedZlib=ZlibStored(indexedRaw);
    const std::vector<std::uint8_t> palette{255,0,0, 0,255,0};
    const std::vector<std::uint8_t> alpha{255,64};
    const auto indexedPng=MakePng(2u,1u,3u,indexedZlib,palette,alpha);
    result=black::DecodePngRgba8V1(indexedPng,decoded,error);
    check(result && decoded.rgba==
          std::vector<std::uint8_t>({255,0,0,255, 0,255,0,64}),
          "indexed PLTE/tRNS expands to RGBA8");

    // Failures are transactional.
    black::DecodedImageRgba8V1 sentinel;
    sentinel.width=7;sentinel.height=9;sentinel.rgba={1,2,3,4};
    auto corrupt=filteredPng;
    corrupt[corrupt.size()-1u]^=0x01u; // break IEND CRC
    result=black::DecodePngRgba8V1(corrupt,sentinel,error);
    check(!result && result.error==black::PngDecodeError::checksumMismatch &&
          sentinel.width==7 && sentinel.height==9 &&
          sentinel.rgba==std::vector<std::uint8_t>({1,2,3,4}),
          "CRC failure preserves destination transactionally");

    // Rebuild chunk CRCs so failures are specifically in the zlib structure
    // or its Adler trailer rather than in the PNG container.
    auto badAdler=stored;
    badAdler.back()^=1u;
    result=black::DecodePngRgba8V1(MakePng(5u,5u,6u,badAdler),sentinel,error);
    check(!result && result.error==black::PngDecodeError::checksumMismatch &&
          sentinel.width==7 && sentinel.height==9 &&
          sentinel.rgba==std::vector<std::uint8_t>({1,2,3,4}),
          "Adler failure remains checksumMismatch and preserves destination");
    const auto expectMalformed=[&](const std::vector<std::uint8_t>& stream,const char* label) {
        result=black::DecodePngRgba8V1(MakePng(5u,5u,6u,stream),sentinel,error);
        check(!result && result.error==black::PngDecodeError::malformed &&
              sentinel.width==7 && sentinel.height==9 &&
              sentinel.rgba==std::vector<std::uint8_t>({1,2,3,4}),label);
    };
    auto badHeader=stored;
    badHeader[1]^=1u;
    expectMalformed(badHeader,"invalid zlib header is malformed, not checksumMismatch");
    auto badBlock=stored;
    badBlock[2]=7u; // reserved DEFLATE block type
    expectMalformed(badBlock,"invalid block type is malformed, not checksumMismatch");
    auto truncated=stored;
    truncated.pop_back();
    expectMalformed(truncated,"truncated zlib stream is malformed, not checksumMismatch");
    auto wrongLength=ZlibStored(std::span<const std::uint8_t>(filtered).first(filtered.size()-1u));
    expectMalformed(wrongLength,"wrong decoded length is malformed, not checksumMismatch");

    const auto interlaced=MakePng(5u,5u,6u,stored,{}, {},1u);
    result=black::DecodePngRgba8V1(interlaced,sentinel,error);
    check(!result && result.error==black::PngDecodeError::unsupported &&
          sentinel.width==7,
          "Adam7 fails closed until explicitly implemented");

    if(failures) {
        std::cerr<<"H1.0C.2 PNG decoder: "<<failures<<" failure(s)\n";
        return EXIT_FAILURE;
    }
    std::cout<<"H1.0C.2 PNG: CRC+Adler, stored/fixed/dynamic DEFLATE, "
                "filters and palette transparency PASS\n";
    return EXIT_SUCCESS;
}
