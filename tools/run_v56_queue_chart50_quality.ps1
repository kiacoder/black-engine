$ErrorActionPreference='Stop'
$root=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path;$base=Join-Path $root 'artifacts\visual_guardian';$out=Join-Path $base 'v56_queue_chart50_quality_r3'
$log=Join-Path $base 'v56_queue_chart50_quality_r3.log';$err=Join-Path $base 'v56_queue_chart50_quality_r3.err'
Remove-Item $out -Recurse -Force -ErrorAction SilentlyContinue;Remove-Item $log,$err -Force -ErrorAction SilentlyContinue
$args=@((Join-Path $root 'tools\black_visual_guardian.py'),(Join-Path $base 'v56_perf_v46config_chart50_current\capture'),'--resolution','1080p','--lighting-control',(Join-Path $base 'v54_chart50_current_gi_zero\capture'),'--output',$out)
$p=Start-Process -FilePath 'python' -ArgumentList (($args | ForEach-Object { [char]34 + [string]$_ + [char]34 }) -join " ") -WorkingDirectory $root -RedirectStandardOutput $log -RedirectStandardError $err -WindowStyle Hidden -PassThru
Set-Content -Path (Join-Path $base 'v56_queue_chart50_quality_r3.pid') -Value $p.Id
Write-Output "V56_QUALITY_PID=$($p.Id)"
