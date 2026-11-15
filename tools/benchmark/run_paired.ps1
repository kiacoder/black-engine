param(
    [ValidateSet("d3d12","vulkan")]
    [string]$Backend = "d3d12",
    [int]$WarmupFrames = 120,
    [int]$MeasuredFrames = 600,
    [int]$Pairs = 3,
    [int]$Instances = 20000,
    [string]$OutputPath = "",
    [ValidateSet("Debug","Release")][string]$Configuration = "Debug"
)
$ErrorActionPreference = "Stop"
$exe = Join-Path $PSScriptRoot "..\..\build\$Configuration\black_bench.exe"
if (-not (Test-Path $exe)) { throw "black_bench.exe not found; build the benchmark target first." }
$exe = (Resolve-Path $exe).Path
if (-not $OutputPath) {
    $stamp = Get-Date -Format "yyyy-MM-dd-HHmmss"
    $OutputPath = Join-Path $PSScriptRoot "..\..\docs\benchmarks\paired-$Backend-$stamp.jsonl"
}
$OutputPath = [System.IO.Path]::GetFullPath($OutputPath)
New-Item -ItemType Directory -Force -Path (Split-Path $OutputPath) | Out-Null
if (Test-Path $OutputPath) { Remove-Item $OutputPath -Force }

$records = [System.Collections.Generic.List[object]]::new()
$old = @{
    Backend=$env:BLACK_ENGINE_BACKEND; FrameGraph=$env:BLACK_ENGINE_FRAME_GRAPH
    Warmup=$env:BLACK_ENGINE_BENCH_WARMUP; Frames=$env:BLACK_ENGINE_BENCH_FRAMES
    Label=$env:BLACK_ENGINE_BENCH_LABEL; Workload=$env:BLACK_ENGINE_BENCH_WORKLOAD
    Instances=$env:BLACK_ENGINE_BENCH_INSTANCES
}
try {
    $env:BLACK_ENGINE_BACKEND = $Backend
    $env:BLACK_ENGINE_BENCH_WARMUP = "$WarmupFrames"
    $env:BLACK_ENGINE_BENCH_FRAMES = "$MeasuredFrames"
    $env:BLACK_ENGINE_BENCH_WORKLOAD = "shared-static"
    $env:BLACK_ENGINE_BENCH_INSTANCES = "$Instances"

    for ($pair=1; $pair -le $Pairs; $pair++) {
        $order = if (($pair % 2) -eq 1) { @("direct","graph") } else { @("graph","direct") }
        foreach ($mode in $order) {
            $enabled = if ($mode -eq "graph") { "1" } else { "0" }
            $env:BLACK_ENGINE_FRAME_GRAPH = $enabled
            $env:BLACK_ENGINE_BENCH_LABEL = "paired-$Backend-$mode-$pair-$Instances"
            Write-Host "[$Backend] pair $pair/$Pairs : $mode | $Instances instances (frame graph=$enabled)" -ForegroundColor Cyan
            $lines = & $exe 2>&1
            if ($LASTEXITCODE -ne 0) { throw "Benchmark failed ($Backend/$mode/pair $pair): $($lines -join [Environment]::NewLine)" }
            $line = ($lines | Where-Object { "$_".Trim().StartsWith("{") } | Select-Object -Last 1)
            if (-not $line) { throw "Benchmark emitted no JSON record ($Backend/$mode/pair $pair)." }
            Add-Content -Path $OutputPath -Value $line -Encoding UTF8
            $record = $line | ConvertFrom-Json
            $record | Add-Member -NotePropertyName pair -NotePropertyValue $pair -Force
            $record | Add-Member -NotePropertyName mode -NotePropertyValue $mode -Force
            $records.Add($record)
            Write-Host "  CPU p50=$($record.cpuRenderMs.p50) ms | GPU p50=$($record.gpuFrameMs.p50) ms ($($record.gpuTimestampSamples) samples) | VRAM=$($record.dxgiVramUsageMiB) MiB"
        }
    }
}
finally {
    $env:BLACK_ENGINE_BACKEND = $old.Backend
    $env:BLACK_ENGINE_FRAME_GRAPH = $old.FrameGraph
    $env:BLACK_ENGINE_BENCH_WARMUP = $old.Warmup
    $env:BLACK_ENGINE_BENCH_FRAMES = $old.Frames
    $env:BLACK_ENGINE_BENCH_LABEL = $old.Label
    $env:BLACK_ENGINE_BENCH_WORKLOAD = $old.Workload
    $env:BLACK_ENGINE_BENCH_INSTANCES = $old.Instances
}

$summary = foreach ($mode in @("direct","graph")) {
    $set = @($records | Where-Object mode -eq $mode)
    [pscustomobject]@{
        backend=$Backend; mode=$mode; runs=$set.Count
        cpuRenderP50Ms=[math]::Round((($set | ForEach-Object { [double]$_.cpuRenderMs.p50 } | Measure-Object -Average).Average),4)
        cpuRenderP95Ms=[math]::Round((($set | ForEach-Object { [double]$_.cpuRenderMs.p95 } | Measure-Object -Average).Average),4)
        gpuFrameP50Ms=[math]::Round((($set | ForEach-Object { [double]$_.gpuFrameMs.p50 } | Measure-Object -Average).Average),4)
        gpuFrameP95Ms=[math]::Round((($set | ForEach-Object { [double]$_.gpuFrameMs.p95 } | Measure-Object -Average).Average),4)
        gpuSamples=($set | Measure-Object gpuTimestampSamples -Sum).Sum
        dxgiVramUsageMiB=[math]::Round((($set | Measure-Object dxgiVramUsageMiB -Average).Average),2)
        transientTextureBytes=[math]::Round((($set | Measure-Object transientTextureBytes -Average).Average),0)
    }
}
Write-Host ""
Write-Host "Paired benchmark summary:" -ForegroundColor Green
$summary | Format-Table -AutoSize
Write-Host "Raw JSONL: $OutputPath"
