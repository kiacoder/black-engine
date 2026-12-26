#pragma once

// Black Engine RHI — backend capability registry.
//
// The normative mapping of every supported API family and version range to a
// capability tier lives in rhi_capabilities.cpp and is covered by CPU tests.
// This registry describes tier contracts and API-family ambitions. Actual
// instanced-device paths are reported independently by IDevice::RuntimeCapabilities().
// Do not infer implemented backend features from theoretical version tiers.

#include "rhi_types.h"

#include <cstdint>
#include <string_view>
#include <vector>

namespace black::rhi {

struct BackendInfo {
    Api api;
    std::string_view name;     // "Direct3D", "Vulkan", ...
    std::string_view purpose;  // deployment target summary
    std::uint8_t priority;     // deployment ordering, lower = earlier
};

struct BackendTierEntry {
    Api api;
    ApiVersion minVersion; // inclusive
    ApiVersion maxVersion; // inclusive; {255,255} = "and all newer"
    Tier tier;
};

// All backend families, ordered by deployment priority.
const std::vector<BackendInfo>& AllBackends();

// All concrete family/version-range tier entries.
const std::vector<BackendTierEntry>& AllTierEntries();

// Highest tier any version of the family reaches (Tier::Minimal if unknown).
Tier HighestTier(Api api);

// Tier for a concrete family version; unknown versions resolve to the tier of
// the highest documented version at or below them, or Tier::Minimal if none.
Tier TierForVersion(Api api, ApiVersion version);

// Feature set implied by a tier. Normative in rhi_capabilities.cpp.
FeatureSet TierFeatures(Tier tier);

// Convenience: does this family at this version support a contract feature?
bool Supports(Api api, ApiVersion version, Feature feature);


// Deployment priority of a family; 0 if unknown.
std::uint8_t Priority(Api api);

// Display name of a family; "unknown" if not in the registry.
std::string_view NameOf(Api api);

} // namespace black::rhi
