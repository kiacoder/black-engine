#pragma once
#include "asset_import_parts.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>
namespace black {
// Provenance category, not authorization or an assertion about a source file.
enum class GeometryCacheOriginV1 : std::uint32_t { ExplicitSamples=0, OpenUsdSdkBridge=1, AlembicNative=2, AlembicBridge=3 };
struct GeometryCacheFrameV1 {
    double seconds=0; // absolute authored time; strictly increasing
    std::vector<ImportedStaticPart> parts; // world-space draw-ready parts; topology may vary
};
struct GeometryCacheSampleV1 { double seconds=0;std::size_t partCount=0,vertexCount=0,triangleCount=0; std::array<float,3> low{},high{}; };
constexpr std::size_t kGeometryCacheMaxFramesV1=4096;
constexpr std::size_t kGeometryCacheMaxBytesV1=256u*1024u*1024u;
// Explicit opt-in; zero-part visibility frames select BLACKGEO wire v2.
enum class GeometryCacheEmptyPolicyV1 { Reject, AllowVisibilityV2 };
class GeometryCacheBuilderV1 {
public:
    explicit GeometryCacheBuilderV1(GeometryCacheOriginV1 origin=GeometryCacheOriginV1::ExplicitSamples,
        GeometryCacheEmptyPolicyV1 emptyPolicy=GeometryCacheEmptyPolicyV1::Reject):origin_(origin),emptyPolicy_(emptyPolicy){}
    bool Append(double seconds,std::span<const ImportedStaticPart> parts,std::string& error);
    bool Save(const std::filesystem::path&,std::string& error) const; // valid output atomically replaces file
    std::size_t Count() const noexcept {return frames_.size();}
private:
    struct Encoded {double seconds=0;std::vector<std::uint8_t> bytes;};
    GeometryCacheOriginV1 origin_;
    GeometryCacheEmptyPolicyV1 emptyPolicy_;
    std::size_t emptyCount_=0;
    std::vector<Encoded> frames_;
    std::size_t byteCount_=0;
};
bool SaveGeometryCacheV1(const std::filesystem::path& path,std::span<const GeometryCacheFrameV1> frames,
    std::string& error,GeometryCacheOriginV1 origin=GeometryCacheOriginV1::ExplicitSamples);
// Opt-in index-correspondence interpolation, never inferred source identity.
// For any incompatible adjacent frames the entire previous frame is held.
// Exact authored boundaries are always returned unchanged.
enum class GeometryCacheInterpolationV1 { ExactAuthored, Linear, IncompatibleHold };
const char* GeometryCacheInterpolationNameV1(GeometryCacheInterpolationV1) noexcept;
constexpr std::size_t kGeometryCacheStreamFrameDefaultV1=32u*1024u*1024u;
constexpr std::size_t kGeometryCacheStreamFrameHardLimitV1=64u*1024u*1024u;
struct GeometryCacheStreamingOptionsV1 {
    std::size_t maxFrameBytes=kGeometryCacheStreamFrameDefaultV1;
};
struct GeometryCacheStreamingStatsV1 {
    std::size_t fileBytes=0,maxFrameBytes=0,largestFrameBytes=0;
    std::size_t peakFrameBufferBytes=0,retainedFrameBufferBytes=0,peakCodecInputCopyBytes=0;
    std::uint64_t validationBytesRead=0,rangeReads=0,rangeBytesRead=0,encodedFrameCacheHits=0;
};
// Self-contained sampled geometry archive; no original GLB/ABC/USD or external
// file dependency after Load. Every frame validated before publishing the new
// source. Default Sample chooses the previous authored frame, not interpolation.
class GeometryCacheSourceV1 {
public:
    bool Load(const std::filesystem::path&,std::string& error);
    // Validate the entire archive in one frame at a time, retain an open file
    // and bounded index; range reads CRC-check against the validated frame.
    // Requires the cooked cache to remain available/unchanged, not raw sources.
    // Stats measure encoded buffers, excluding decoded output and OS file cache.
    bool LoadStreaming(const std::filesystem::path&,std::string& error,
        GeometryCacheStreamingOptionsV1 options={});
    bool IsStreaming() const noexcept;
    GeometryCacheStreamingStatsV1 StreamingStats() const;
    std::uint32_t WireVersion() const noexcept;
    const std::vector<GeometryCacheSampleV1>& Samples()const noexcept;
    GeometryCacheOriginV1 Origin()const noexcept;
    bool Sample(double seconds,std::vector<ImportedStaticPart>& output,std::string& error) const;
    // Caller explicitly asserts that corresponding authored vertex slots denote
    // the same points. Equal indices/attributes alone cannot prove this.
    // Error leaves both output and result unchanged. No wire format changes.
    bool SampleInterpolated(double seconds,std::vector<ImportedStaticPart>& output,
        GeometryCacheInterpolationV1& result,std::string& error) const;
    bool SampleFrame(std::size_t frame,std::vector<ImportedStaticPart>& output,std::string& error) const;
    bool Valid()const noexcept {return bool(impl_);}
private:
    struct Impl;
    std::shared_ptr<const Impl> impl_;
};
const char* GeometryCacheOriginNameV1(GeometryCacheOriginV1) noexcept;
}
