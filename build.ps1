# Configures, builds and tests from any PowerShell prompt: it enters the
# Visual Studio developer shell itself, so no "x64 Native Tools" prompt is needed.
param([ValidateSet('release','debug')][string]$Configuration = 'release', [switch]$SkipTests)
$ErrorActionPreference = 'Stop'
$preset = $Configuration
if ($env:OS -eq 'Windows_NT') {
    $vswhere = "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe"
    $env:Path = (Split-Path -Parent $vswhere) + [IO.Path]::PathSeparator + $env:Path
    $installation = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $installation) { throw 'Visual Studio C++ build tools are required.' }
    $dev = Join-Path $installation 'Common7/Tools/Launch-VsDevShell.ps1'
    & $dev -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
} else {
    $preset = "$Configuration-unix"
}
Push-Location $PSScriptRoot
try {
    cmake --preset $preset
    if ($LASTEXITCODE) { throw 'CMake configuration failed.' }
    cmake --build --preset $preset --parallel
    if ($LASTEXITCODE) { throw 'Build failed.' }
    if (-not $SkipTests) {
        ctest --preset $preset
        if ($LASTEXITCODE) { throw 'Tests failed.' }
    }
} finally { Pop-Location }
