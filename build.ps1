# Builds PitWall-ETS2.exe and runs the tests. Usage: .\build.ps1 [-Clean] [-NoTests]
param([switch]$Clean, [switch]$NoTests)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
& "$root\scripts\bootstrap.ps1"
$env:PATH = "$root\.tools\llvm\m\bin;$root\.tools\py\bin;$env:PATH"
$env:PYTHONPATH = "$root\.tools\py"
$build = "$root\build"
if ($Clean -and (Test-Path $build)) { Remove-Item -Recurse -Force $build }
if (-not (Test-Path "$build\build.ninja")) {
    cmake -S $root -B $build -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_RC_COMPILER=windres
    if ($LASTEXITCODE) { exit 1 }
}
cmake --build $build
if ($LASTEXITCODE) { exit 1 }
if (-not $NoTests) { ctest --test-dir $build --output-on-failure -j 4; if ($LASTEXITCODE) { exit 1 } }
Write-Host "Ready: $build\PitWall-ETS2.exe"
