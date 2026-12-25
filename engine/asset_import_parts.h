#pragma once
#include "mesh.h"
#include <cstdint>
#include <string>
#include <vector>

namespace black {
// Nonfatal, bounded diagnostics emitted only after a supported fallback import
// succeeds. Extension names retain the original declaration, not a feature claim.
enum class AssetImportWarningCodeV1 : std::uint8_t { IgnoredOptionalGltfExtension };
struct AssetImportWarningV1 {
    AssetImportWarningCodeV1 code = AssetImportWarningCodeV1::IgnoredOptionalGltfExtension;
    std::string extension;
};
// One static, indexed draw-ready material partition. Scene transforms are
// baked to engine world space by adapters that support source hierarchies.
// The CPU representation does not claim to retain editable source hierarchy.
struct ImportedStaticPart {
    std::string name;
    MeshData mesh;
};
}
