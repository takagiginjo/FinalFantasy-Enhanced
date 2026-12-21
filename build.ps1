param(
    [Parameter(Mandatory = $true)]
    [string]$ReshadeRoot,
    [Parameter(Mandatory = $true)]
    [string]$DxcPath,
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$cmake = Get-Command cmake -ErrorAction Stop

if (-not (Test-Path (Join-Path $ReshadeRoot 'include/reshade.hpp'))) {
    throw "ReShade headers not found under $ReshadeRoot"
}
if (-not (Test-Path $DxcPath)) {
    throw "DXC not found: $DxcPath"
}

& $cmake.Source -S $root -B (Join-Path $root 'build') -A x64 `
    "-DRESHADE_ROOT=$ReshadeRoot" "-DDXC_EXECUTABLE=$DxcPath"
if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed.' }

& $cmake.Source --build (Join-Path $root 'build') --config $Configuration --parallel
if ($LASTEXITCODE -ne 0) { throw 'Build failed.' }

Write-Host "Build output: $(Join-Path $root "build/out/$Configuration/FF7RebirthCameraMotionBlur.addon")"
