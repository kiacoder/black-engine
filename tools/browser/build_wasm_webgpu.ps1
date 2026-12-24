# Black Engine first-party WASM build. The shared driver also runs on Linux.
param(
    [string]$Emsdk = $(if ($env:EMSDK) { $env:EMSDK } else { Join-Path $env:USERPROFILE "emsdk" }),
    [string]$Out
)
$ErrorActionPreference = "Stop"
$arguments = @((Join-Path $PSScriptRoot "build_wasm.py"), "webgpu", "--emsdk", $Emsdk)
if ($Out) { $arguments += @("--out", $Out) }
& python @arguments
if ($LASTEXITCODE -ne 0) { throw "WASM build failed ($LASTEXITCODE)" }
