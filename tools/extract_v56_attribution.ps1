$ErrorActionPreference='Stop'
$root=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$a = Get-Content -Raw (Join-Path $root 'artifacts\visual_guardian\v54_chart50_current_attribution.json') | ConvertFrom-Json
$out = @($a.masks.PSObject.Properties | ForEach-Object { [PSCustomObject]@{ id=$_.Name; pixels=$_.Value.pixels; replayed=$_.Value.replayed; direct=$_.Value.counts.direct_dominated; gi=$_.Value.counts.gi_dominated; mixed=$_.Value.counts.mixed; chroma=$_.Value.chroma } })
$out | ConvertTo-Json -Depth 8 | Set-Content -Encoding UTF8 (Join-Path $root 'artifacts\visual_guardian\v56_attribution_summary.json')
