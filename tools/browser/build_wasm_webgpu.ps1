# Black Engine — first-party WASM/WebGPU build (Article Zero: toolchain only).
# Requires emsdk activated (C:\Users\kiacoder\emsdk\emsdk_env.bat in a fresh shell).
# Backend #5: WebGPU via the first-party C ABI + --js-library shim on
# navigator.gpu (docs/RHI_HOSTING_CONTRACT.md §4.2). The emdawnwebgpu port is
# FORBIDDEN (Dawn-derived third-party runtime) and is not used anywhere here.
# Outputs build/wasm-webgpu/black_engine_webgpu.js + .wasm, copies the harness.

param(
    [string]$Emsdk = "C:\Users\kiacoder\emsdk",
    [string]$Out = "C:\Users\kiacoder\black-engine\build\wasm-webgpu"
)

$ErrorActionPreference = "Stop"
$root = "C:\Users\kiacoder\black-engine"
$emcc = Join-Path $Emsdk "upstream\emscripten\em++.bat"
if (-not (Test-Path $emcc)) { $emcc = Join-Path $Emsdk "upstream\emscripten\em++.exe" } # newer emsdk layout
if (-not (Test-Path $emcc)) { throw "emcc not found under: $Emsdk" }
New-Item -ItemType Directory -Force -Path $Out | Out-Null

$sources = @(
    "apps\wasm\wasm_main.cpp",
    "engine\black_math.cpp",
    "engine\camera.cpp",
    "engine\scene.cpp",
    "engine\geometry_validation.cpp",
    "engine\renderer.cpp",
    "engine\frame_graph.cpp",
    "engine\rhi\rhi_capabilities.cpp",
    "engine\rhi\rhi_device.cpp",
    "engine\rhi\rhi_webgpu.cpp"
) | ForEach-Object { Join-Path $root $_ }

$exports = "[_BE_Init,_BE_Frame,_BE_Resize,_BE_Key,_BE_Look,_BE_Status,_BE_LastError,_BE_BackendName,_BE_ReadPixel,_BE_DeviceError,_BE_WGPU_Startup,_BE_WGPU_GetLastError]"
& $emcc -std=c++23 -O2 -DBLACK_PLATFORM_WASM -DBLACK_RHI_WEBGPU_ONLY `
    -I "$root\engine" `
    --js-library (Join-Path $root "tools\browser\webgpu_shim.js") `
    -sWASM=1 -sMODULARIZE=1 -sEXPORT_NAME=createBlackEngine `
    "-sEXPORTED_FUNCTIONS=$exports" "-sEXPORTED_RUNTIME_METHODS=[UTF8ToString]" `
    -sALLOW_MEMORY_GROWTH=1 -sENVIRONMENT=web `
    @sources -o (Join-Path $Out "black_engine_webgpu.js")
if ($LASTEXITCODE -ne 0) { throw "emcc build failed ($LASTEXITCODE)" }

Copy-Item (Join-Path $root "tools\browser\harness_webgpu.html") (Join-Path $Out "index.html") -Force
Write-Host "WebGPU WASM build complete: $Out"
Write-Host "Serve with: python -m http.server 8766 --directory $Out"
Write-Host "Then open http://127.0.0.1:8766/ in a WebGPU-capable browser."
