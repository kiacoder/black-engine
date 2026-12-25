[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$Executable,
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [Parameter(Mandatory=$true)][ValidatePattern('^[0-9a-f]{40}$')][string]$Commit
)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$exe=Get-Item -LiteralPath $Executable
if($exe.PSIsContainer -or $exe.Name -ne 'black_engine_mountain.exe'){throw 'Choose the Black Engine mountain executable.'}
$out=Get-Item -LiteralPath $OutputDirectory
if(!$out.PSIsContainer){throw 'Choose an existing, empty output directory.'}
if(@(Get-ChildItem -LiteralPath $out.FullName -Force).Count){throw 'Package output directory must be empty.'}
$bundle=Join-Path $out.FullName 'Black-Engine-Alpine-Pass'
New-Item -ItemType Directory -Path $bundle | Out-Null
Copy-Item -LiteralPath $exe.FullName -Destination (Join-Path $bundle 'Black-Engine-Alpine-Pass.exe')
Copy-Item -LiteralPath (Join-Path $root 'LICENSE') -Destination $bundle
Copy-Item -LiteralPath (Join-Path $root 'THIRD_PARTY_NOTICES.md') -Destination $bundle
Copy-Item -LiteralPath (Join-Path $root 'third-party-native.cdx.json') -Destination $bundle
Copy-Item -LiteralPath (Join-Path $root 'engine/third_party/ufbx/LICENSE') -Destination (Join-Path $bundle 'ufbx-LICENSE.txt')
Copy-Item -LiteralPath (Join-Path $root 'engine/third_party/libjpeg-turbo/LICENSE.md') -Destination (Join-Path $bundle 'libjpeg-turbo-LICENSE.md')
Copy-Item -LiteralPath (Join-Path $root 'engine/third_party/libjpeg-turbo/README.ijg') -Destination $bundle
Copy-Item -LiteralPath (Join-Path $root 'engine/alembic_vendor/ALEMBIC-LICENSE.txt') -Destination $bundle
Copy-Item -LiteralPath (Join-Path $root 'engine/alembic_vendor/IMATH-LICENSE.md') -Destination $bundle
$readme=@'
Black Engine: Alpine Pass | Windows x64 development preview

1. Extract the whole ZIP to a normal folder.
2. Open Black-Engine-Alpine-Pass.exe. The camera moves automatically.
3. Space pauses or resumes the camera. Esc closes the window.

Requires Windows 10 or 11 x64 and a Direct3D 12-capable GPU and driver.
No installation, SDK, asset download or network connection is required by the demo.
Verify SHA-256 before extraction and a GitHub build attestation when supplied.
The binary is not code-signed. Organizational policies may prevent launch.

Alpine Pass is a small procedural scene with a fixed camera tour. It is not
a game, editor, benchmark, or the full gallery scene. The ZIP contains only
the executable, this readme, build provenance, licenses and native source inventory.
The inventory is not a comprehensive resolved binary dependency list.

Source and issues: https://github.com/kiacoder/black-engine
'@
Set-Content -LiteralPath (Join-Path $bundle 'START-HERE.txt') -Value $readme -Encoding Ascii
Set-Content -LiteralPath (Join-Path $bundle 'BUILD-INFO.txt') -Value "Source: https://github.com/kiacoder/black-engine/tree/$Commit" -Encoding Ascii
$zip=Join-Path $out.FullName 'black-engine-alpine-pass-windows-x64.zip'
Compress-Archive -LiteralPath $bundle -DestinationPath $zip -CompressionLevel Optimal
$hash=(Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
Set-Content -LiteralPath (Join-Path $out.FullName 'SHA256SUMS.txt') -Value "$hash  $([IO.Path]::GetFileName($zip))" -Encoding Ascii
