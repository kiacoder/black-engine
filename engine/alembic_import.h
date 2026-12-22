#pragma once
#include "asset_import_parts.h"
#include <string>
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

// Native Ogawa SDK lane, convex planar polygon meshes + hierarchy transforms,
// authored changing topology (hold samples), scoped/indexed UV and normal samples. Time is authored
// seconds; each property selects SDK floor sample (no interpolation implied).
// Unknown/specialized geometry/deformer/visibility/material semantics rejected.
// Calls are transactional; invalid input never replaces previous outputs.
// File and decoded-result limits do not sandbox the third-party parser.
bool InspectAlembicArchive(const std::wstring& path, AlembicClipInfo& output,
                           std::string& error);
bool SampleAlembicArchive(const std::wstring& path, double seconds,
                          std::vector<ImportedStaticPart>& output,
                          std::string& error, const AlembicImportOptions& options = {});
}
