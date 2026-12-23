#pragma once
#include "asset_import_parts.h"
#include <string>
#include <functional>
#include <span>
#include <cstddef>
#include <vector>

namespace black {

// Alembic does not prescribe universal length units or up-axis metadata.
// Native adapter's default declared profile: right-handed Y-up meters,
// Alembic clockwise face order, V-up UVs. These are explicit options.
enum class AlembicSourceUp { y, z };
struct AlembicImportOptions {
    double metersPerUnit = 1.0;
    AlembicSourceUp sourceUp = AlembicSourceUp::y;
    bool clockwiseFaces = true;
};
struct AlembicClipInfo {
    double startSeconds = 0.0;
    double endSeconds = 0.0;
    std::vector<double> sampleTimesSeconds;
};

// Native Ogawa SDK lane, simple planar polygon meshes (convex and concave) + hierarchy transforms,
// authored changing topology (hold samples), scoped/indexed UV and normal samples. Time is authored
// seconds; each property selects SDK floor sample (no interpolation implied).
// Bounded archive-local instance DAGs expand to distinct world-space parts at use sites.
// Native inherited/explicit visibility is sampled on its own timeline. All-hidden
// frames return an empty part vector; specialized geometry/material semantics rejected.
// Calls are transactional; invalid input never replaces previous outputs.
// File and decoded-result limits do not sandbox the third-party parser.
bool InspectAlembicArchive(const std::wstring& path, AlembicClipInfo& output,
                           std::string& error);
bool SampleAlembicArchive(const std::wstring& path, double seconds,
                          std::vector<ImportedStaticPart>& output,
                          std::string& error, const AlembicImportOptions& options = {});
// Sequential, synchronous sample delivery; the span is valid only for the
// duration of the callback. Return false to stop (optionally with an error).
// Callback may stage results but must not publish the clip until success.
using AlembicSampleVisitor=std::function<bool(double,std::span<const ImportedStaticPart>,std::string&)>;
struct AlembicClipReadStats {
    std::size_t archiveOpens=0, scheduleScans=0, validatedSamples=0, deliveredSamples=0;
    std::size_t decodedVertices=0, decodedIndices=0, polygonPredicates=0, objectVisits=0;
    std::size_t peakSampleVertices=0, peakSampleIndices=0;
    std::size_t sourceArrayElements=0;
};
// Bounded one-open/one-schedule-scan sequential delivery. No global cache;
// opens/counters and committed deliveries are reported even on failure.
// Per-sample geometry remains bounded as in SampleAlembicArchive, plus
// aggregate clip work limits. Callback/consumer owns atomic publication.
bool ForEachAlembicSample(const std::wstring& path,const AlembicSampleVisitor& visitor,
                          AlembicClipReadStats& stats,std::string& error,
                          const AlembicImportOptions& options={});

}
