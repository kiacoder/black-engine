# Black Engine — first-party WASM/WebGL2 build (Article Zero: toolchain only).
# Requires emsdk activated (C:\Users\kiacoder\emsdk\emsdk_env.bat in a fresh shell).
# Outputs build/wasm/black_engine.js + .wasm, copies the harness, then serves it.

param(
    [string]$Emsdk = "C:\Users\kiacoder\emsdk",
    [string]$Out = "C:\Users\kiacoder\black-engine\build\wasm"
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
    "engine\rhi\rhi_webgl.cpp"
) | ForEach-Object { Join-Path $root $_ }

$exports = "[_BE_Init,_BE_Frame,_BE_Resize,_BE_Key,_BE_Look,_BE_Status,_BE_BackendName,_BE_ReadPixel,_BE_GlError]"
& $emcc -std=c++23 -O2 -DBLACK_PLATFORM_WASM -DBLACK_RHI_WEBGL_ONLY `
    -I "$root\engine" `
    -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sWASM=1 -sMODULARIZE=1 -sEXPORT_NAME=createBlackEngine `
    "-sEXPORTED_FUNCTIONS=$exports" "-sEXPORTED_RUNTIME_METHODS=[UTF8ToString]" `
    -sALLOW_MEMORY_GROWTH=1 -sENVIRONMENT=web `
    @sources -o (Join-Path $Out "black_engine.js")
if ($LASTEXITCODE -ne 0) { throw "emcc build failed ($LASTEXITCODE)" }

Copy-Item (Join-Path $root "tools\browser\harness.html") (Join-Path $Out "index.html") -Force
Write-Host "WASM build complete: $Out"
Write-Host "Serve with: python -m http.server 8765 --directory $Out"
Write-Host "Then open http://127.0.0.1:8765/ in a WebGL2-capable browser."
