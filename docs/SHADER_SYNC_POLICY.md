# Shader synchronization and qualification

The canonical offline Vulkan inputs are tracked binary modules, matching
shader source, and the remaining source-only generated headers. Native
CMake builds materialize the duplicate C++ word arrays from those binaries;
they do not require a shader compiler or Python.

## One inventory and check

Run the [shader synchronization checker](../tools/shaders/check_shader_sync.py)
from the repository root:

    python tools/shaders/check_shader_sync.py
    python tests/shader_sync_inventory_tests.py

The [checked inventory](../tools/shaders/shader_sync_manifest.json) binds
SHA-256 fingerprints of all tracked shader source, binary, retained-header,
generation, and materialization files. Text fingerprints normalize CRLF/LF.
The source-to-binary mapping includes the legacy lit filename and the derived
FP32 producer. A changed, new, or deleted shader input fails the offline gate
even when the binary has not changed. The inventory never chooses a
compiler based on a network download and cannot silently regenerate source.

For actual requalification, install the recorded local shader compiler and
validator toolchain; the checker compares their reported versions with the
inventory. Run:

    python tools/shaders/check_shader_sync.py --compile-check

This invokes only the enumerated existing shader generators in their
read-only check mode, records exactly which tracked candidates they compare,
and independently recompiles uncovered standalone GLSL. It also checks the
source receipts for historic header-only modules and the D3D12 archive.

The first qualification used the Android NDK shaderc/glslc and SPIRV-Tools
versions recorded in the manifest. All 85 registered checks passed (84 actual
compiler checks, one D3D12 archive integrity check). The generator output
comparison covered 207 standalone Vulkan modules, and direct independent
compilation covered the other 19, for **226/226 exact binary equality**.

Seven retained source-only GLSL word arrays also recompiled exactly. Four
older glslang-generated Black-Mesh arrays did not reproduce byte-for-byte
under the available glslc; their original SPIR-V validates and their embedded
source FNV receipts match. The two retained DXC/HLSL frontier modules also
validate and match their source receipts, but no fresh DXC compilation is
claimed. The three historical PowerShell-generation entry points are
fingerprinted; the PBR wrapper is covered by the exact independent PBR
compiler check. A source receipt is not a compiler-equality claim.

D3D12 has 110 published archive entries, 106 of which exactly match the
125 current source tuples. The 19 names without exact archived entries
are listed explicitly in the inventory and still take the existing runtime
compiler fallback. The archive is verified without claiming a fresh D3D12
compiler run or current full native/backend parity.

## Reviewed changes

Keep the existing per-generator write/check commands for source maintenance.
After a deliberate shader change, review the actual generated input changes,
then run the exact-compiler suite with the pinned tools. For changes covered
by passing compiler checks the explicit reviewed refresh command is:

    python tools/shaders/check_shader_sync.py --verify-and-refresh

This reruns the compiler checks before updating the tracked manifest. It
refuses changes outside compiler-qualified coverage, lost existing compiler
coverage, and new or changed D3D12 archive fallbacks. Receipt-only generation or unavailable original compiler
toolchains require separate qualification and explicit inventory review;
never substitute a checksum update for a failed or unavailable compiler.

The offline CI gate checks the fingerprints and coverage without requiring
a heavyweight GPU or SDK. Compiler requalification on the pinned shader
toolchain host supplies additional source/binary proof; shader runtime
rendering and cross-backend visual equivalence remain separate tests.
