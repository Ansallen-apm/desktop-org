# Builds DesktopOrg and runs the unit tests. Needs Visual Studio 2022 with C++ tools (any edition).
param([switch]$Release)
$ErrorActionPreference = 'Stop'
$config = if ($Release) { 'Release' } else { 'Debug' }

$cmake = (Get-Command cmake -ErrorAction SilentlyContinue).Source
if (-not $cmake) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $cmake = & $vswhere -latest -products * -find 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe' | Select-Object -First 1
    }
}
if (-not $cmake) { Write-Error 'CMake not found. Install Visual Studio 2022 with "Desktop development with C++".' }

$build = Join-Path $PSScriptRoot 'build'
& $cmake -S $PSScriptRoot -B $build -G 'Visual Studio 17 2022' -A x64
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& $cmake --build $build --config $config --parallel
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& (Join-Path (Split-Path $cmake) 'ctest.exe') --test-dir $build -C $config --output-on-failure
if ($LASTEXITCODE) { exit $LASTEXITCODE }
Write-Host "Built $build\$config\DesktopOrg.exe" -ForegroundColor Green
