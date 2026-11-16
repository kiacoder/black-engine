param(
    [string]$DxcPath = "dxc"
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if (Test-Path $DxcPath) {
    $compiler = (Resolve-Path $DxcPath).Path
} else {
    $compiler = (Get-Command $DxcPath -ErrorAction Stop).Source
}

$sourceHeader = Join-Path $repoRoot "engine\shaders\black_mesh_topdown_sources.h"
$sourceText = [System.IO.File]::ReadAllText($sourceHeader)
$shaderJobs = @(
    @{ Name = "kHierarchyCullVulkanHlsl"; Stem = "black_mesh_hierarchy_cull_vulkan_hlsl" },
    @{ Name = "kLeafCullVulkanHlsl"; Stem = "black_mesh_leaf_cull_vulkan_hlsl" },
    @{ Name = "kDispatchArgsVulkanHlsl"; Stem = "black_mesh_dispatch_args_vulkan_hlsl" }
)

$tempRoot = Join-Path $env:TEMP "BlackEngine-FrontierSpirv"
New-Item -ItemType Directory -Force -Path $tempRoot | Out-Null

foreach ($job in $shaderJobs) {
    $match = [regex]::Match(
        $sourceText,
        ('inline constexpr char ' + $job.Name + '\[\] = R"\((.*?)\)";'),
        [System.Text.RegularExpressions.RegexOptions]::Singleline)
    if (-not $match.Success) {
        throw "Could not find $($job.Name) in $sourceHeader"
    }

    $hlsl = Join-Path $tempRoot ($job.Stem + ".hlsl")
    $spirv = Join-Path $tempRoot ($job.Stem + ".spv")
    [System.IO.File]::WriteAllText($hlsl, $match.Groups[1].Value, [System.Text.UTF8Encoding]::new($false))

    & $compiler -spirv -T cs_6_0 -E main "-fspv-target-env=vulkan1.0" -Fo $spirv $hlsl
    if ($LASTEXITCODE -ne 0) {
        throw "DXC failed to compile $($job.Name) to SPIR-V"
    }

    $bytes = [System.IO.File]::ReadAllBytes($spirv)
    if ($bytes.Length -lt 20 -or ($bytes.Length % 4) -ne 0 -or
        [BitConverter]::ToUInt32($bytes, 0) -ne 0x07230203 -or
        [BitConverter]::ToUInt32($bytes, 4) -ne 0x00010000) {
        throw "DXC did not produce a valid SPIR-V 1.0 module for $($job.Name)"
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

    $headerText = "{" + [Environment]::NewLine +
        ($lines -join [Environment]::NewLine) + [Environment]::NewLine + "}"
    $header = Join-Path $repoRoot ("engine\shaders\generated\" + $job.Stem + "_spv.h")
    [System.IO.File]::WriteAllText($header, $headerText, [System.Text.Encoding]::ASCII)
    Write-Output ("Generated {0}: {1} bytes / {2} words" -f
        $header, $bytes.Length, $words.Count)
}