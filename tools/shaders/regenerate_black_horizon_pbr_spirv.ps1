param(
    [string]$Glslc = "glslc"
)

$ErrorActionPreference = "Stop"
$shaderRoot = Resolve-Path (Join-Path $PSScriptRoot "..\..\engine\shaders")
$generatedRoot = Join-Path $shaderRoot "generated"

$pairs = @(
    @("black_horizon_uv_textured_pbr.frag", "black_horizon_uv_textured_pbr_frag.spv", "black_horizon_uv_textured_pbr_frag.h"),
    @("black_horizon_normal_mapped_pbr.frag", "black_horizon_normal_mapped_pbr_frag.spv", "black_horizon_normal_mapped_pbr_frag.h"),
    @("black_horizon_uv_emissive_pbr.frag", "black_horizon_uv_emissive_pbr_frag.spv", "black_horizon_uv_emissive_pbr_frag.h"),
    @("black_horizon_normal_emissive_pbr.frag", "black_horizon_normal_emissive_pbr_frag.spv", "black_horizon_normal_emissive_pbr_frag.h")
)

foreach ($pair in $pairs) {
    $source = Join-Path $shaderRoot $pair[0]
    $spv = Join-Path $shaderRoot $pair[1]
    $header = Join-Path $generatedRoot $pair[2]

    & $Glslc -fshader-stage=frag $source -o $spv
    if ($LASTEXITCODE -ne 0) {
        throw "glslc failed for $source with exit code $LASTEXITCODE"
    }

    [byte[]]$bytes = [System.IO.File]::ReadAllBytes($spv)
    if (($bytes.Length % 4) -ne 0) {
        throw "SPIR-V byte length is not uint32 aligned: $spv"
    }

    $words = New-Object System.Collections.Generic.List[string]
    for ($i = 0; $i -lt $bytes.Length; $i += 4) {
        $word = [BitConverter]::ToUInt32($bytes, $i)
        $words.Add(("0x{0:x8}" -f $word))
    }

    $lines = New-Object System.Collections.Generic.List[string]
    $lines.Add("{")
    for ($i = 0; $i -lt $words.Count; $i += 4) {
        $last = [Math]::Min($i + 3, $words.Count - 1)
        $chunk = $words[$i..$last] -join ","
        if ($last -lt ($words.Count - 1)) { $chunk += "," }
        $lines.Add($chunk)
    }
    $lines.Add("}")
    [System.IO.File]::WriteAllLines(
        $header, $lines,
        [System.Text.UTF8Encoding]::new($false))
    Write-Host "Regenerated $($pair[0]) -> $($pair[1]), generated\$($pair[2])"
}
