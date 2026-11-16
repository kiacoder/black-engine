# Black Engine — Foundation Contract

> **Scope/date:** This is the Windows/D3D12 foundation contract, not a current inventory of all RHI backends. For current implementation and verification status, see [`CURRENT_STATUS.md`](../../CURRENT_STATUS.md) and [`BACKEND_OPEN_TASKS.md`](../../BACKEND_OPEN_TASKS.md).

## Scope

This contract describes the native Windows foundation: a windowed Direct3D 12 demo renders indexed cube instances through the renderer/RHI, with scene-owned CPU mesh data and cached GPU buffers. It is a foundation prototype, not a general-purpose engine or editor. Current backend inventory and verification status live in [`CURRENT_STATUS.md`](../../CURRENT_STATUS.md); do not infer all-platform verification from this Windows-specific description.

The CPU scene validates add/update/remove operations and uses generation-checked handles. M moves the left cube; N adds/removes a third cube. Transform-only changes refresh cached transforms; structural and mesh changes reconcile GPU resources. GPU lifetime behavior is backend-specific and documented in the RHI/status ledger. `BlackMath` provides row-major matrices, row-vector multiplication, right-handed view space, and D3D [0,1] perspective depth. The free-fly camera uses aspect-correct projection and D32_FLOAT depth testing with LESS. W/A/S/D moves horizontally, Space/Control vertically, right mouse looks; T toggles look and L selects raw/cursor compatibility input. Device-specific touchpad behavior still needs testing.

A shared validator checks vertex data, triangle-list counts, buffer sizes and indices. The app is dirty-gated while idle. Process diagnostics report per-process RAM and supported GPU counters; the formal benchmark measures CPU wall time for active workloads, not GPU execution time. There is no general scene graph, asset import, material system, continuous animation framework, or shipped Black-Mesh/Black-Horizon system. Asset formats, advanced rendering, and the final public ABI remain open research.

## Lifecycle and ownership

- The application owns the window and graphics context. Startup either completes successfully or reports an error and exits; partial initialization must release what it acquired.
- The graphics context is an RHI backend (`engine/rhi/`): native implementations currently include Direct3D 12/11/9, Vulkan, and OpenGL; browser/WASM implementations include WebGL 2/1 and WebGPU. OpenGL ES remains unmigrated. See the current status page for verification scope; each backend owns its native resources. Resize drains outstanding GPU work before replacing swap-chain buffers. Shutdown releases GPU work and resources before the window and process exit.
- Window events and graphics work remain separate responsibilities. Zero-sized or minimized windows do not issue normal rendering work; inactive operation must not spin unnecessarily.
- Only Windows, Direct3D, DXGI and other platform-provided runtime APIs are permitted; no third-party runtime code is bundled. The triangle shader is compiled at startup with the Windows-provided `D3DCompile` API. Build tools are development prerequisites, not engine runtime dependencies.

## Failure and diagnostics

- Failed initialization, resource creation, resizing or presentation must be reported with actionable context and must not be represented as success. Unsupported diagnostic queries are identified as unavailable.
- Diagnostics identify the selected backend/adapter, current window size, and available per-process RAM/GPU usage counters where supported. The renderer is dirty-gated while idle. The formal benchmark reports CPU wall time for active workloads; it does not claim GPU execution time. Continuous performance work must distinguish CPU frame interval from GPU time and report the latter only when measured with GPU timestamps.
- A GPU time measurement must not be inferred from a CPU frame timer. Memory budget is supplied by the operating system and can change; it is not the amount free for exclusive engine use.

## Verification

Run CTest and backend-specific suites, then build and launch on the target machine. Check perspective output, depth-tested overlap, resize, minimize/restore, exit, and relevant failures. CPU-only tests do not prove GPU output or performance. Dated user-visual verification and per-backend automated pixel verification are recorded in the current status/handoff. Record toolchain and GPU details; distinguish build success, functional pixel verification, user visual verification, and performance measurement. Measure CPU/RAM separately, and GPU time only with supported GPU timing.
