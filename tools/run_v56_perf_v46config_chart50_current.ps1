$ErrorActionPreference='Stop'
$root=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path;$exe=Join-Path $root 'build\Release\black_scene_pbr_capture.exe';$sceneRoot=Join-Path $root 'artifacts\project-horizon';$manifest=Join-Path $sceneRoot 'scenes\v63_operations_repaired\scene.txt'
$base=Join-Path $root 'artifacts\visual_guardian\v56_perf_v46config_chart50_current';$cap=Join-Path $base 'capture';$log=Join-Path $base 'capture.stdout.log';$err=Join-Path $base 'capture.stderr.log'
$expected='284269290584579357805c2a36b3fe4c7e10de09a732bf4fb965d1e43638b767';$exeHash=(Get-FileHash -Algorithm SHA256 $exe).Hash.ToLower();if($exeHash -ne $expected){throw "Executable hash changed: $exeHash"}
$manifestHash=(Get-FileHash -Algorithm SHA256 $manifest).Hash.ToLower();if($manifestHash -ne '00069ed93183a55a4efad7dfa9e5d2805e12bc23ace47967b87adef1f8b7d339'){throw 'Scene manifest hash changed'}
New-Item -ItemType Directory -Force -Path $base | Out-Null
Remove-Item $cap -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item $log,$err -Force -ErrorAction SilentlyContinue
$flags=@('--mips','--gpu-axis','--repair-winding','--sun-pcf','--receiver-bias','--local-shadows','--emissive','--glass-planar','--gi','--filmic','--bvg-live-queue-vector','--bvg-diagnostic-forward-final','--bvg-fallback-fine-on','--bvg-temporal','--bvg-motion','--bvg-repair','--bvg-fast-planar','--bvg-compact-plane','--bvg-raster-plane','--bvg-far-plane','--bvg-far-sun','--bvg-receiver-repair','--bvg-area-lights','--bvg-warped-triangle','--bvg-triangle-gi','--bvg-oriented-grid-early','--bvg-oriented-grid','--bvg-expanded-oriented','--bvg-oriented-charts','--bvg-refined-charts','--bvg-chart50-refined','--bvg-mesh-charts','--bvg-filtered-probes','--bvg-surface-gi','--bvg-frustum','--bvg-fused','--bvg-lean-readback','--bvg-stage-host')
$args=@($sceneRoot,$manifest,$cap,'1080p')+$flags
$command=@($exe)+$args
$before=@();$nvsmi=Get-Command nvidia-smi.exe -ErrorAction SilentlyContinue;if($nvsmi){try{$before=@(& $nvsmi.Source --query-gpu=temperature.gpu --format=csv,noheader 2>$null)}catch{}}
$proc=Start-Process -FilePath $exe -ArgumentList (($args | ForEach-Object { [char]34 + [string]$_ + [char]34 }) -join " ") -WorkingDirectory $root -RedirectStandardOutput $log -RedirectStandardError $err -WindowStyle Hidden -PassThru -Wait
if($proc.ExitCode -ne 0){throw "Capture failed with exit code $($proc.ExitCode); inspect $err"}
$after=@();if($nvsmi){try{$after=@(& $nvsmi.Source --query-gpu=temperature.gpu --format=csv,noheader 2>$null)}catch{}}
$temps=@();foreach($v in @($before)+@($after)){if("$v" -match '^\s*(\d+)'){ $temps += [int]$Matches[1] }}
$run=[ordered]@{status='CAPTURED_UNGATED';resolution='1080p';temperatures_c=$temps;command=$command;input_sha256=@{executable=$exeHash;manifest=$manifestHash};reason='same-build V46 queue-vector plus chart50 compatibility experiment; authored-camera quality gate not run'}
$run | ConvertTo-Json -Depth 8 | Set-Content -Encoding UTF8 (Join-Path $base 'run.json')
Write-Output "V56_V46CONFIG_CHART50_CAPTURED=$cap";Write-Output "EXIT=$($proc.ExitCode)";Write-Output "EXE_SHA256=$exeHash";Write-Output "TEMPERATURES=$($temps -join ',')"
