# Black Engine — benchmark baseline runner (open tasks §2.4 / §4 gate).
# Builds Release (recording build time), runs the bench across backends and
# GPUs, appends one JSON line per run to docs/benchmarks/<date>.jsonl —
# the committed baseline the measured optimization rewrite measures against.

param(
    [string]$OutDir = "C:\Users\kiacoder\black-engine\docs\benchmarks",
    [string[]]$Backends = @("d3d12", "vulkan", "opengl"),
    [switch]$IgpuOnly
)

$ErrorActionPreference = "Stop"
$root = "C:\Users\kiacoder\black-engine"
$cmake = "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
$date = Get-Date -Format "yyyy-MM-dd"
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$outFile = Join-Path $OutDir "$date.jsonl"

$buildStart = Get-Date
& $cmake --build "$root\build" --config Release | Out-Null
if ($LASTEXITCODE -ne 0) { throw "Release build failed" }
$buildSeconds = [math]::Round(((Get-Date) - $buildStart).TotalSeconds, 1)
$exe = "$root\build\Release\black_bench.exe"
$exeMiB = [math]::Round((Get-Item $exe).Length / 1MB, 2)
Write-Host "Release build: ${buildSeconds}s, black_bench.exe ${exeMiB} MiB"

$runs = @()
foreach ($backend in $Backends) {
    $gpuRuns = if ($IgpuOnly) { @("igpu") } else { @("", "igpu") }
    foreach ($gpu in $gpuRuns) {
        $env:BLACK_ENGINE_BACKEND = $backend
        $env:BLACK_ENGINE_GPU = $gpu
        $raw = & $exe 2>&1
        if ($LASTEXITCODE -ne 0) {
            Write-Host "SKIP: ${backend}${gpu} failed — $raw"
            continue
        }
        $json = ($raw | Where-Object { $_ -like '{"type":"bench"*' } | Select-Object -First 1)
        if ($json) {
            # Annotate the record with build-time and binary size evidence.
            $annotated = $json.TrimEnd('}') + ",`"buildSeconds`":${buildSeconds},`"binaryMiB`":${exeMiB}}"
            $annotated | Out-File $outFile -Append -Encoding utf8
            Write-Host "OK: $annotated"
            $runs += $backend + $(if ($gpu) { "/igpu" } else { "" })
        } else {
            Write-Host "SKIP: ${backend}${gpu} produced no bench record — $raw"
        }
    }
}
if ($runs.Count -eq 0) { Write-Host "No successful runs."; exit 1 }
Write-Host "Baseline appended: $outFile"
