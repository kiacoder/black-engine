param(
    [string]$Glslc = "glslc",
    [string]$SpirvVal = "spirv-val"
)

$ErrorActionPreference = "Stop"
$generator = Join-Path $PSScriptRoot "verify_black_horizon_pbr_spirv.py"
python $generator --write --glslc $Glslc --spirv-val $SpirvVal
if ($LASTEXITCODE -ne 0) {
    throw "Horizon PBR shader regeneration failed: $LASTEXITCODE"
}
