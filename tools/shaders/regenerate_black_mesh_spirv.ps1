param(
    [string]$CompilerPath = "glslangValidator",
    [string]$SourceFilter = ""
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

function Get-NormalizedSourceFnv64([string]$Text) {
    $normalized = $Text.Replace("`r`n", "`n").Replace("`r", "`n").TrimEnd([char]10)
    [uint64]$hash = 14695981039346656037
    [uint64]$prime = 1099511628211
    $modulus = [System.Numerics.BigInteger]::Pow(2, 64)
    foreach ($byte in [System.Text.Encoding]::UTF8.GetBytes($normalized)) {
        $hash = $hash -bxor [uint64]$byte
        $hash = [uint64](([System.Numerics.BigInteger]$hash *
                          [System.Numerics.BigInteger]$prime) % $modulus)
    }
    return ("{0:x16}" -f $hash)
}

$repoRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if (Test-Path $CompilerPath) {
    $compiler = (Resolve-Path $CompilerPath).Path
} else {
    $compiler = (Get-Command $CompilerPath -ErrorAction Stop).Source
}

$shaderJobs = @(
    @{ Source = "black_mesh_cull.comp"; Header = "black_mesh_cull_comp.h" },
    @{ Source = "black_mesh_hierarchy_cull.comp"; Header = "black_mesh_hierarchy_cull_comp.h" },
    @{ Source = "black_mesh_leaf_cull.comp"; Header = "black_mesh_leaf_cull_comp.h" },
    @{ Source = "black_mesh_lod_select.comp"; Header = "black_mesh_lod_select_comp.h" },
    @{ Source = "black_mesh_page_requests.comp"; Header = "black_mesh_page_requests_comp.h" },
    @{ Source = "black_mesh_hzb_reduce.comp"; Header = "black_mesh_hzb_reduce_comp.h" },
    @{ Source = "black_mesh_hzb_query.comp"; Header = "black_mesh_hzb_query_comp.h" }
)
if ($SourceFilter) {
    $shaderJobs = @($shaderJobs | Where-Object { $_.Source -eq $SourceFilter })
    if ($shaderJobs.Count -eq 0) {
        throw "Unknown Black-Mesh shader source filter: $SourceFilter"
    }
}
$compilerLeaf = [System.IO.Path]::GetFileNameWithoutExtension($compiler)

$tempRoot = Join-Path $env:TEMP "BlackEngine-Spirv"
New-Item -ItemType Directory -Force -Path $tempRoot | Out-Null

foreach ($job in $shaderJobs) {
    $source = Join-Path $repoRoot ("engine\shaders\" + $job.Source)
    $output = Join-Path $tempRoot ($job.Source + ".spv")
    $header = Join-Path $repoRoot ("engine\shaders\generated\" + $job.Header)

    if ($compilerLeaf -ieq "glslc") {
        & $compiler -fshader-stage=compute --target-env=vulkan1.0 -o $output $source
    } else {
        & $compiler -V --target-env vulkan1.0 -S comp -o $output $source
    }
    if ($LASTEXITCODE -ne 0) {
        throw "GLSL-to-SPIR-V compilation failed for $($job.Source)"
    }

    $bytes = [System.IO.File]::ReadAllBytes($output)
    if ($bytes.Length -lt 20 -or ($bytes.Length % 4) -ne 0) {
        throw "Invalid SPIR-V byte length for $($job.Source)"
    }
    if ([BitConverter]::ToUInt32($bytes, 0) -ne 0x07230203 -or
        [BitConverter]::ToUInt32($bytes, 4) -ne 0x00010000) {
        throw "Expected SPIR-V 1.0 module for $($job.Source)"
    }

    $words = [System.Collections.Generic.List[string]]::new()
    for ($offset = 0; $offset -lt $bytes.Length; $offset += 4) {
        $words.Add(("0x{0:x8}" -f [BitConverter]::ToUInt32($bytes, $offset)))
    }

    $lines = [System.Collections.Generic.List[string]]::new()
    for ($start = 0; $start -lt $words.Count; $start += 8) {
        $end = [Math]::Min($start + 7, $words.Count - 1)
        $line = ($words.GetRange($start, $end - $start + 1) -join ",")
        if ($end -lt ($words.Count - 1)) { $line += "," }
        $lines.Add($line)
    }

    $sourceHash = Get-NormalizedSourceFnv64(
        [System.IO.File]::ReadAllText($source))
    $headerText = "// BLACK_SHADER_SOURCE_FNV1A64: " + $sourceHash +
        [Environment]::NewLine + "{" + [Environment]::NewLine +
        ($lines -join [Environment]::NewLine) + [Environment]::NewLine + "}"
    [System.IO.File]::WriteAllText($header, $headerText, [System.Text.Encoding]::ASCII)
    Write-Output ("Generated {0}: {1} bytes / {2} words" -f
        $job.Header, $bytes.Length, $words.Count)
}
