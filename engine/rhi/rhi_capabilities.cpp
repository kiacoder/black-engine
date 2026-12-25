#include "rhi_capabilities.h"

#include <algorithm>

namespace black::rhi {

namespace {

// Tier -> feature bitmask. Normative. Change here = change the contract tests.
FeatureSet TierFeaturesImpl(Tier tier) {
    FeatureSet set = 0;
    // Tier 1 Minimal: indexed triangles and present. Every family, every era.
    set = WithFeature(set, Feature::IndexedTriangles);
    if (tier >= Tier::Classic) {
        set = WithFeature(set, Feature::Instancing);
        set = WithFeature(set, Feature::MultipleRenderTargets);
        set = WithFeature(set, Feature::OffscreenRenderChains);
    }
    if (tier >= Tier::Modern) {
        set = WithFeature(set, Feature::ComputeShaders);
    }
    if (tier >= Tier::Advanced) {
        set = WithFeature(set, Feature::IndirectDraw);
        set = WithFeature(set, Feature::AsyncCompute);
        set = WithFeature(set, Feature::TimelineFences);
    }
    if (tier >= Tier::Crown) {
        set = WithFeature(set, Feature::BindlessResources);
        set = WithFeature(set, Feature::VirtualMemory);
    }
    return set;
}

// The registry. Director directive 2026-11-13: deployment floor is
// "everything"; Metal is dropped. Version ranges are honest snapshots of what
// each era of each family can carry relative to the fixed feature tiers.
const std::vector<BackendInfo>& BackendTable() {
    static const std::vector<BackendInfo> table = {
        {Api::Direct3D,  "Direct3D",  "Windows (founding backend)",              1},
        {Api::Vulkan,    "Vulkan",    "Windows preview; Linux graphics unqualified; Android planned (not implemented)",                 2},
        {Api::OpenGL,    "OpenGL",    "Older desktop hardware",                  3},
        {Api::OpenGL_ES, "OpenGL ES", "Native mobile planned (not implemented; Android/iOS unqualified)",                   4},
        {Api::WebGPU,    "WebGPU",    "Browser deployment",                      5},
        {Api::WebGL,     "WebGL",     "Browser deployment (legacy)",             6},
    };
    return table;
}

const std::vector<BackendTierEntry>& TierTable() {
    static const std::vector<BackendTierEntry> table = {
        // Direct3D — founding backend. 12 is Crown; 11 spans Modern through
        // Advanced (11.1+ has compute; indirect stays out); 10 is Classic;
        // 9 is the ancient Minimal tier.
        {Api::Direct3D,  {12, 0},  kApiVersionMax, Tier::Crown},
        {Api::Direct3D,  {11, 1},  {11, 255},      Tier::Advanced},
        {Api::Direct3D,  {11, 0},  {11, 0},        Tier::Modern},
        {Api::Direct3D,  {10, 0},  {10, 255},      Tier::Classic},
        {Api::Direct3D,  {9, 0},   {9, 255},       Tier::Minimal},

        // Vulkan — the cross-platform Crown path. 1.2 introduced the
        // timeline semaphore + buffer device address era; 1.0/1.1 are
        // Advanced (bindless/sparse need extensions, honored per-device).
        {Api::Vulkan,    {1, 2},   kApiVersionMax, Tier::Crown},
        {Api::Vulkan,    {1, 0},   {1, 1},         Tier::Advanced},

        // OpenGL — desktop long tail. 4.6 is Advanced (compute + indirect;
        // bindless exists only as extensions, not contract-guaranteed);
        // 3.3 Modern; 2.1 Classic-era fixed-ish pipeline.
        {Api::OpenGL,    {4, 3},   {4, 255},       Tier::Advanced},
        {Api::OpenGL,    {3, 1},   {4, 2},         Tier::Modern},
        {Api::OpenGL,    {2, 0},   {3, 0},         Tier::Classic},
        {Api::OpenGL,    {1, 1},   {1, 255},       Tier::Minimal},

        // OpenGL ES — mobile long tail. 3.2 Advanced (compute + indirect
        // primitives), 3.0/3.1 Modern, 2.0 Minimal (the true potato floor).
        {Api::OpenGL_ES, {3, 2},   {3, 255},       Tier::Advanced},
        {Api::OpenGL_ES, {3, 0},   {3, 1},         Tier::Modern},
        {Api::OpenGL_ES, {2, 0},   {2, 255},       Tier::Minimal},

        // WebGPU — browser deployment. Compute + render chains yes;
        // indirect/async-compute/timeline no; sparse no. The browser is the
        // platform boundary (Article Zero compliant).
        {Api::WebGPU,    {1, 0},   kApiVersionMax, Tier::Modern},

        // WebGL — legacy browser deployment. WebGL 2.0 carries GLES 3.0-class
        // features minus compute (no compute shaders in WebGL), capping it at
        // Classic plus offscreen render chains; WebGL 1.0 is the GLES 2.0
        // Minimal tier.
        {Api::WebGL,     {2, 0},   kApiVersionMax, Tier::Classic},
        {Api::WebGL,     {1, 0},   {1, 255},       Tier::Minimal},
    };
    return table;
}

} // namespace

const std::vector<BackendInfo>& AllBackends() { return BackendTable(); }

const std::vector<BackendTierEntry>& AllTierEntries() { return TierTable(); }

Tier HighestTier(Api api) {
    Tier highest = Tier::Minimal;
    for (const auto& entry : TierTable()) {
        if (entry.api == api) {
            highest = static_cast<Tier>(std::max(static_cast<std::uint8_t>(highest),
                                                 static_cast<std::uint8_t>(entry.tier)));
        }
    }
    return highest;
}

Tier TierForVersion(Api api, ApiVersion version) {
    const BackendTierEntry* best = nullptr;
    for (const auto& entry : TierTable()) {
        if (entry.api != api) continue;
        const bool versionAtOrAboveMin = version.major > entry.minVersion.major ||
            (version.major == entry.minVersion.major && version.minor >= entry.minVersion.minor);
        const bool versionAtOrBelowMax = entry.maxVersion.major == kApiVersionMax.major ||
            version.major < entry.maxVersion.major ||
            (version.major == entry.maxVersion.major && version.minor <= entry.maxVersion.minor);
        if (versionAtOrAboveMin && versionAtOrBelowMax) {
            // Later table rows carry higher versions; keep the last match.
            best = &entry;
        }
    }
    if (best) return best->tier;
    // Unknown version: fall back to the closest lower documented version of
    // the same family; if the version predates everything documented, Minimal.
    const BackendTierEntry* closestLower = nullptr;
    for (const auto& entry : TierTable()) {
        if (entry.api != api) continue;
        if (entry.minVersion.major < version.major ||
            (entry.minVersion.major == version.major && entry.minVersion.minor <= version.minor)) {
            if (!closestLower || entry.minVersion.major > closestLower->minVersion.major ||
                (entry.minVersion.major == closestLower->minVersion.major &&
                 entry.minVersion.minor > closestLower->minVersion.minor)) {
                closestLower = &entry;
            }
        }
    }
    return closestLower ? closestLower->tier : Tier::Minimal;
}

FeatureSet FeaturesForTier(Tier tier) noexcept { return TierFeaturesImpl(tier); }
FeatureSet TierFeatures(Tier tier) { return FeaturesForTier(tier); }

bool Supports(Api api, ApiVersion version, Feature feature) {
    return HasFeature(TierFeatures(TierForVersion(api, version)), feature);
}

std::uint8_t Priority(Api api) {
    for (const auto& backend : BackendTable()) {
        if (backend.api == api) return backend.priority;
    }
    return 0;
}

std::string_view NameOf(Api api) {
    for (const auto& backend : BackendTable()) {
        if (backend.api == api) return backend.name;
    }
    return "unknown";
}

} // namespace black::rhi
