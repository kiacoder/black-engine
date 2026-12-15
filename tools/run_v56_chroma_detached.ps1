$ErrorActionPreference='Stop'
$root='C:\Users\kiacoder\black-engine'
$base=Join-Path $root 'artifacts\visual_guardian'
$log=Join-Path $base 'v56_lfx004_chroma_audit.log';$err=Join-Path $base 'v56_lfx004_chroma_audit.err';$out=Join-Path $base 'v56_lfx004_chroma_audit.json'
Remove-Item $log,$err,$out -Force -ErrorAction SilentlyContinue
$args=@((Join-Path $root 'tools\bvg_lfx004_chroma_audit.py'),'--report',(Join-Path $base 'v54_chart50_current_candidate_quality\report.json'),'--control',(Join-Path $base 'v54_chart50_current_gi_zero\capture'),'--output',$out)
$p=Start-Process -FilePath 'python' -ArgumentList $args -WorkingDirectory $root -RedirectStandardOutput $log -RedirectStandardError $err -WindowStyle Hidden -PassThru
Set-Content -Path (Join-Path $base 'v56_lfx004_chroma_audit.pid') -Value $p.Id
Write-Output "V56_CHROMA_PID=$($p.Id)"
