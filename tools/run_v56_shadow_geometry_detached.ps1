$ErrorActionPreference='Stop'
$root=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$base=Join-Path $root 'artifacts\visual_guardian'
$log=Join-Path $base 'v56_lfx_shadow_geometry_12_current.log';$err=Join-Path $base 'v56_lfx_shadow_geometry_12_current.err';$out=Join-Path $base 'v56_lfx_shadow_geometry_12_current.json'
Remove-Item $log,$err,$out -Force -ErrorAction SilentlyContinue
$args=@((Join-Path $root 'tools\run_v56_shadow_geometry.py'),'--report',(Join-Path $base 'v54_chart50_current_candidate_quality\report.json'),'--root',(Join-Path $root 'artifacts\project-horizon'),'--manifest',(Join-Path $root 'artifacts\project-horizon\scenes\v63_operations_repaired\scene.txt'),'--samples','12','--output',$out)
$p=Start-Process -FilePath 'python' -ArgumentList (($args | ForEach-Object { [char]34 + [string]$_ + [char]34 }) -join " ") -WorkingDirectory $root -RedirectStandardOutput $log -RedirectStandardError $err -WindowStyle Hidden -PassThru
Set-Content -Path (Join-Path $base 'v56_lfx_shadow_geometry_12_current.pid') -Value $p.Id
Write-Output "V56_SHADOW_PID=$($p.Id)"
