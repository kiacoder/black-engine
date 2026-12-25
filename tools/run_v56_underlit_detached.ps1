$ErrorActionPreference='Stop'
$root=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path;$base=Join-Path $root 'artifacts\visual_guardian';$data=Join-Path $root 'artifacts\project-horizon\analysis\gi_quality_v31_operations_repaired'
$log=Join-Path $base 'v56_lfx008_underlit_audit.log';$err=Join-Path $base 'v56_lfx008_underlit_audit.err';$out=Join-Path $base 'v56_lfx008_underlit_audit.json'
Remove-Item $log,$err,$out -Force -ErrorAction SilentlyContinue
$args=@((Join-Path $root 'tools\bvg_lfx008_underlit_audit.py'),'--report',(Join-Path $base 'v54_chart50_current_candidate_quality\report.json'),'--control',(Join-Path $base 'v54_chart50_current_gi_zero\capture'),'--field',(Join-Path $data 'tight.field'),'--charts',(Join-Path $data 'surface_mesh_refined_v54_chart50.field'),'--oriented',(Join-Path $data 'surface_oriented_expanded_v54_chart50_runtime.field'),'--triangle',(Join-Path $data 'surface_triangle_warped_v54_chart50_runtime.field'),'--output',$out)
$p=Start-Process -FilePath 'python' -ArgumentList (($args | ForEach-Object { [char]34 + [string]$_ + [char]34 }) -join " ") -WorkingDirectory $root -RedirectStandardOutput $log -RedirectStandardError $err -WindowStyle Hidden -PassThru
Set-Content -Path (Join-Path $base 'v56_lfx008_underlit_audit.pid') -Value $p.Id
Write-Output "V56_UNDERLIT_PID=$($p.Id)"
