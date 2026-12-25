$ErrorActionPreference='Stop'
$root=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$q = Get-Content -Raw (Join-Path $root 'artifacts\visual_guardian\v54_chart50_current_candidate_quality\report.json') | ConvertFrom-Json
$out = @($q.checks | Where-Object { $_.status -eq 'FAIL' } | ForEach-Object { [PSCustomObject]@{ id=$_.id; stage=$_.stage; kind=$_.kind; measured=$_.measured; requirement=$_.requirement; affected_pixels=$_.affected_pixels; bbox_xyxy=$_.bbox_xyxy; diagnostic_mask=$_.diagnostic_mask } })
$out | ConvertTo-Json -Depth 8 | Set-Content -Encoding UTF8 (Join-Path $root 'artifacts\visual_guardian\v56_failure_summary.json')
Write-Output "FAIL_COUNT=$($out.Count)"
$out | Format-Table -AutoSize
