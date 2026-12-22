#pragma once
#include "mesh.h"
#include <string>
#include <vector>

namespace black {
// One static, indexed draw-ready material partition. Scene transforms are
// baked to engine world space by adapters that support source hierarchies.
// The CPU representation does not claim to retain editable source hierarchy.
struct ImportedStaticPart {
    std::string name;
    MeshData mesh;
};
}
